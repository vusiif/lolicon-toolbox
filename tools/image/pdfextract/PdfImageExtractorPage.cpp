#include "PdfImageExtractorPage.h"
#include "PdfImageExtractor.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaFlowLayout.h>
#include <ElaSpinBox.h>
#include <ElaProgressBar.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFrame>
#include <QMimeData>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QCheckBox>
#include <QMenu>
#include <QPointer>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QtAlgorithms>
#include <algorithm>
#include <utility>
#include <QtConcurrentRun>

namespace pdfextract {

namespace {

constexpr int PageMargin = 16;

class ImageCardWidget : public QWidget {
    Q_OBJECT
public:
    static constexpr int Width = 164;

    ImageCardWidget(const ImageEntry& entry,
                    const std::function<void(bool)>& onToggled,
                    const std::function<void()>& onCopyRequested,
                    QWidget* parent = nullptr)
        : QWidget(parent), m_onToggled(onToggled), m_onCopyRequested(onCopyRequested) {
        setObjectName("pdfImageCard");
        setFixedWidth(Width);
        setContextMenuPolicy(Qt::CustomContextMenu);

        auto* outer = new QVBoxLayout(this);
        outer->setContentsMargins(0, 0, 0, 0);
        auto* frame = new QFrame(this);
        ui::styleCard(frame);
        outer->addWidget(frame);

        auto* layout = new QVBoxLayout(frame);
        layout->setContentsMargins(8, 8, 8, 8);
        layout->setSpacing(4);

        // Header with Checkbox and Page Badge
        auto* headerLayout = new QHBoxLayout;
        m_checkBox = new QCheckBox(frame);
        m_checkBox->setAccessibleName(tr("P.%1").arg(entry.pageNumber));
        m_checkBox->setChecked(entry.selected);
        connect(m_checkBox, &QCheckBox::toggled, this, [this](bool checked) {
            if (m_onToggled) m_onToggled(checked);
        });

        auto* pageLabel = ui::label(tr("P.%1").arg(entry.pageNumber), 9, ui::Tone::Secondary, frame);

        headerLayout->addWidget(m_checkBox);
        headerLayout->addStretch();
        headerLayout->addWidget(pageLabel);
        layout->addLayout(headerLayout);

        // Thumbnail Preview
        auto* thumbnail = new QLabel(frame);
        thumbnail->setFixedSize(144, 108);
        thumbnail->setAlignment(Qt::AlignCenter);
        thumbnail->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");

        if (!entry.thumbnail.isNull()) {
            thumbnail->setPixmap(QPixmap::fromImage(
                entry.thumbnail.scaled(140, 104, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        } else {
            thumbnail->setText(tr("No Preview"));
        }
        layout->addWidget(thumbnail, 0, Qt::AlignCenter);

        // Dimensions and Format info
        auto* infoLabel = ui::label(QStringLiteral("%1 × %2  %3")
                                         .arg(entry.width)
                                         .arg(entry.height)
                                         .arg(entry.formatName),
                                     9, ui::Tone::Primary, frame);
        infoLabel->setAlignment(Qt::AlignCenter);
        infoLabel->setWordWrap(true);
        layout->addWidget(infoLabel);

        connect(this, &QWidget::customContextMenuRequested, this, &ImageCardWidget::showContextMenu);
    }

    void setSelectedState(bool selected) {
        const QSignalBlocker blocker(m_checkBox);
        m_checkBox->setChecked(selected);
    }

private slots:
    void showContextMenu(const QPoint& pos) {
        QMenu menu(this);
        auto* copyAction = menu.addAction(tr("Copy Full Image to Clipboard"));
        connect(copyAction, &QAction::triggered, this, [this] {
            if (m_onCopyRequested) m_onCopyRequested();
        });
        menu.exec(mapToGlobal(pos));
    }

private:
    QCheckBox* m_checkBox = nullptr;
    std::function<void(bool)> m_onToggled;
    std::function<void()> m_onCopyRequested;
};

} // namespace

PdfImageExtractorPage::PdfImageExtractorPage(QWidget* parent)
    : ToolPage(parent) {
    setObjectName("pdfImageExtractorPage");
    setAcceptDrops(true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("pdfPageScroll");
    ui::styleToolScrollArea(scroll);
    outer->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);

    auto backdrop = [this, scroll, content] {
        auto palette = qApp->palette();
        const auto background = eTheme->getThemeColor(eTheme->getThemeMode(), ElaThemeType::WindowBase);
        palette.setColor(QPalette::Window, background);
        palette.setColor(QPalette::Base, background);
        for (auto* widget : {static_cast<QWidget*>(this), content, scroll->viewport()}) {
            widget->setPalette(palette);
            widget->setAutoFillBackground(true);
        }
    };
    connect(eTheme, &ElaTheme::themeModeChanged, this, backdrop);
    backdrop();

    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(PageMargin, PageMargin, PageMargin, PageMargin);
    layout->setSpacing(14);

    // Title & Hint
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    layout->addWidget(m_title);
    layout->addWidget(m_hint);

    // File Input & Scan Actions
    auto* inputLayout = new QHBoxLayout;
    inputLayout->setSpacing(8);
    m_pathEdit = new ElaLineEdit(content);
    m_pathEdit->setObjectName("pdfPathEdit");
    m_pathEdit->setPlaceholderText(tr("Select or drop a PDF file here..."));

    m_browseBtn = new ElaPushButton(content);
    m_browseBtn->setObjectName("pdfBrowseBtn");
    inputLayout->addWidget(m_pathEdit, 1);
    inputLayout->addWidget(m_browseBtn);
    layout->addLayout(inputLayout);

    auto* scanActions = new ElaFlowLayout(0, 8, 6);
    scanActions->setIsAnimation(false);
    m_scanBtn = new ElaPushButton(content);
    m_scanBtn->setObjectName("pdfScanBtn");
    ui::primaryButton(m_scanBtn);

    m_cancelBtn = new ElaPushButton(content);
    m_cancelBtn->setObjectName("pdfCancelBtn");
    m_cancelBtn->setEnabled(false);

    m_clearBtn = new ElaPushButton(content);
    m_clearBtn->setObjectName("pdfClearBtn");

    scanActions->addWidget(m_scanBtn);
    scanActions->addWidget(m_cancelBtn);
    scanActions->addWidget(m_clearBtn);
    layout->addLayout(scanActions);

    // Filters & Selection Toolbar
    auto* filterLayout = new QHBoxLayout;
    filterLayout->setSpacing(8);
    m_minDimLabel = ui::label({}, 10, ui::Tone::Secondary, content);
    m_minDimSpin = new ElaSpinBox(content);
    m_minDimSpin->setRange(1, 4096);
    m_minDimSpin->setValue(32);
    m_minDimSpin->setSuffix(QStringLiteral(" px"));
    m_minDimLabel->setBuddy(m_minDimSpin);
    filterLayout->addWidget(m_minDimLabel);
    filterLayout->addWidget(m_minDimSpin);
    filterLayout->addStretch();
    layout->addLayout(filterLayout);

    auto* selectionActions = new ElaFlowLayout(0, 8, 6);
    selectionActions->setIsAnimation(false);
    m_selectAllBtn = new ElaPushButton(content);
    m_selectAllBtn->setObjectName("pdfSelectAllBtn");
    m_selectNoneBtn = new ElaPushButton(content);
    m_selectNoneBtn->setObjectName("pdfSelectNoneBtn");
    m_invertSelectBtn = new ElaPushButton(content);

    m_exportBtn = new ElaPushButton(content);
    m_exportBtn->setObjectName("pdfExportBtn");
    ui::primaryButton(m_exportBtn);
    m_exportBtn->setEnabled(false);

    selectionActions->addWidget(m_selectAllBtn);
    selectionActions->addWidget(m_selectNoneBtn);
    selectionActions->addWidget(m_invertSelectBtn);
    selectionActions->addWidget(m_exportBtn);
    layout->addLayout(selectionActions);

    // Status label & Progress Bar
    m_statusLabel = ui::label({}, 10, ui::Tone::Secondary, content);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setTextFormat(Qt::PlainText);
    auto statusPolicy = m_statusLabel->sizePolicy();
    statusPolicy.setHorizontalPolicy(QSizePolicy::Ignored);
    m_statusLabel->setSizePolicy(statusPolicy);
    m_statusLabel->setObjectName("pdfStatusLabel");
    layout->addWidget(m_statusLabel);

    m_progressBar = new ElaProgressBar(content);
    m_progressBar->setVisible(false);
    layout->addWidget(m_progressBar);

    // Grid Container for Image Cards
    m_gridContainer = new QWidget(content);
    m_gridLayout = new QGridLayout(m_gridContainer);
    m_gridLayout->setObjectName("pdfGalleryLayout");
    m_gridLayout->setContentsMargins(0, 8, 0, 8);
    m_gridLayout->setSpacing(12);
    m_gridLayout->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    layout->addWidget(m_gridContainer);
    m_galleryViewport = scroll->viewport();
    m_galleryViewport->installEventFilter(this);

    layout->addStretch();

    // Signal connections
    connect(m_browseBtn, &ElaPushButton::clicked, this, &PdfImageExtractorPage::chooseFile);
    connect(m_scanBtn, &ElaPushButton::clicked, this, &PdfImageExtractorPage::startScan);
    connect(m_cancelBtn, &ElaPushButton::clicked, this, &PdfImageExtractorPage::cancelOperation);
    connect(m_clearBtn, &ElaPushButton::clicked, this, &PdfImageExtractorPage::clearAll);
    connect(m_selectAllBtn, &ElaPushButton::clicked, this, [this] { selectAll(true); });
    connect(m_selectNoneBtn, &ElaPushButton::clicked, this, [this] { selectAll(false); });
    connect(m_invertSelectBtn, &ElaPushButton::clicked, this, &PdfImageExtractorPage::invertSelection);
    connect(m_exportBtn, &ElaPushButton::clicked, this, &PdfImageExtractorPage::exportSelected);

    connect(&m_scanWatcher, &QFutureWatcher<ScanResult>::finished, this, &PdfImageExtractorPage::onScanFinished);
    connect(&m_exportWatcher, &QFutureWatcher<ExtractionResult>::finished, this, &PdfImageExtractorPage::onExportFinished);
    connect(&m_copyWatcher, &QFutureWatcher<CopyResult>::finished, this, &PdfImageExtractorPage::onCopyFinished);

    retranslate();
    refreshControls();
}

PdfImageExtractorPage::~PdfImageExtractorPage() {
    cancelOperation();
    m_scanWatcher.waitForFinished();
    m_exportWatcher.waitForFinished();
    m_copyWatcher.waitForFinished();
}

void PdfImageExtractorPage::onDeactivated() {
    cancelOperation();
}

void PdfImageExtractorPage::retranslate() {
    m_title->setText(tr("PDF Image Extractor"));
    m_hint->setText(tr("Extract original embedded images from PDF documents without loss of resolution, or batch export selected images."));
    m_browseBtn->setText(tr("Browse..."));
    m_scanBtn->setText(tr("Scan Images"));
    m_cancelBtn->setText(tr("Cancel"));
    m_clearBtn->setText(tr("Clear"));

    m_minDimLabel->setText(tr("Min dimension:"));
    m_selectAllBtn->setText(tr("Select All"));
    m_selectNoneBtn->setText(tr("Deselect All"));
    m_invertSelectBtn->setText(tr("Invert"));

    updateSelectedCount();
}

void PdfImageExtractorPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        const auto urls = event->mimeData()->urls();
        if (!urls.isEmpty() && urls.first().toLocalFile().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
            event->acceptProposedAction();
        }
    }
}

void PdfImageExtractorPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (!urls.isEmpty()) {
        const QString path = urls.first().toLocalFile();
        if (path.endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) {
            m_pathEdit->setText(path);
            startScan();
            event->acceptProposedAction();
        }
    }
}

void PdfImageExtractorPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
}

bool PdfImageExtractorPage::eventFilter(QObject* watched, QEvent* event) {
    if (watched == m_galleryViewport && event->type() == QEvent::Resize) {
        layoutGallery(static_cast<QResizeEvent*>(event)->size().width());
    }
    return ToolPage::eventFilter(watched, event);
}

void PdfImageExtractorPage::chooseFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select PDF File"), {}, tr("PDF Documents (*.pdf)"));
    if (!path.isEmpty()) {
        m_pathEdit->setText(path);
        startScan();
    }
}

void PdfImageExtractorPage::startScan() {
    const QString path = m_pathEdit->text().trimmed();
    if (path.isEmpty() || !QFile::exists(path)) {
        m_statusLabel->setText(tr("Please select a valid PDF file."));
        return;
    }

    if (m_isScanning || m_isExporting) return;

    // Clear previous results before creating the new cancellation token.
    clearAll();
    m_currentPdfPath = path;
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_isScanning = true;

    m_pathEdit->setText(path);

    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_statusLabel->setText(tr("Analyzing PDF pages and extracting image streams..."));
    refreshControls();

    ScanOptions options;
    options.minWidth = m_minDimSpin->value();
    options.minHeight = m_minDimSpin->value();

    const auto cancelToken = m_cancelToken;
    const quint64 opGen = ++m_operationGeneration;
    QPointer<PdfImageExtractorPage> self(this);
    ProgressCallback progress = [self, opGen, cancelToken](int current, int total, const QString& status) {
        if (cancelToken && cancelToken->load()) return;
        QMetaObject::invokeMethod(self, [self, opGen, current, total, status]() {
            if (!self || self->m_operationGeneration != opGen || !self->m_isScanning) return;
            if (total > 0) {
                self->m_progressBar->setRange(0, total);
                self->m_progressBar->setValue(current);
            }
            if (!status.isEmpty()) {
                self->m_statusLabel->setText(status);
            }
        }, Qt::QueuedConnection);
    };

    auto future = QtConcurrent::run([path, options, cancelToken, progress] {
        return PdfImageExtractor::scan(path, options, cancelToken, progress);
    });
    m_scanWatcher.setFuture(future);
}

void PdfImageExtractorPage::cancelOperation() {
    ++m_operationGeneration;
    ++m_copyGeneration;
    if (m_cancelToken) {
        m_cancelToken->store(true);
    }
    if (m_copyCancelToken) {
        m_copyCancelToken->store(true);
    }
}

void PdfImageExtractorPage::clearAll() {
    cancelOperation();
    m_scanResult = {};
    m_exportResult = {};
    m_statusLabel->clear();
    m_progressBar->setVisible(false);

    clearGrid();

    refreshControls();
}

void PdfImageExtractorPage::selectAll(bool select) {
    for (auto& img : m_scanResult.images) {
        img.selected = select;
    }
    for (auto* card : m_imageCards) {
        static_cast<ImageCardWidget*>(card)->setSelectedState(select);
    }
    updateSelectedCount();
}

void PdfImageExtractorPage::invertSelection() {
    for (auto& img : m_scanResult.images) {
        img.selected = !img.selected;
    }
    for (qsizetype i = 0; i < m_imageCards.size(); ++i) {
        static_cast<ImageCardWidget*>(m_imageCards[i])->setSelectedState(m_scanResult.images[i].selected);
    }
    updateSelectedCount();
}

void PdfImageExtractorPage::updateSelectedCount() {
    int selected = 0;
    for (const auto& img : m_scanResult.images) {
        if (img.selected) ++selected;
    }
    if (m_scanResult.images.isEmpty()) {
        m_exportBtn->setEnabled(false);
        m_exportBtn->setText(tr("Export Selected Images..."));
    } else {
        m_exportBtn->setEnabled(selected > 0 && !m_isScanning && !m_isExporting);
        m_exportBtn->setText(tr("Export Selected (%1)...").arg(selected));
    }
}

void PdfImageExtractorPage::onScanFinished() {
    ++m_operationGeneration;
    m_isScanning = false;
    m_progressBar->setVisible(false);

    m_scanResult = m_scanWatcher.result();
    if (m_scanResult.cancelled) {
        m_scanResult.images.clear();
        m_statusLabel->setText(tr("Scan cancelled."));
    } else if (!m_scanResult.success()) {
        m_scanResult.images.clear();
        m_statusLabel->setText(tr("Scan failed: %1").arg(m_scanResult.error));
    } else {
        if (m_scanResult.truncated) {
            m_statusLabel->setText(
                tr("Scan complete (truncated to limit). Images %1 · Pages %2")
                    .arg(m_scanResult.images.size())
                    .arg(m_scanResult.pageCount));
        } else {
            m_statusLabel->setText(
                tr("Scan complete. Images %1 · Pages %2")
                    .arg(m_scanResult.images.size())
                    .arg(m_scanResult.pageCount));
        }
        rebuildGrid();
    }

    refreshControls();
    updateSelectedCount();
}

void PdfImageExtractorPage::rebuildGrid() {
    clearGrid();
    for (int i = 0; i < m_scanResult.images.size(); ++i) {
        const auto& entry = m_scanResult.images[i];
        const int index = i;

        auto* card = new ImageCardWidget(
            entry,
            [this, index](bool checked) {
                if (index < m_scanResult.images.size()) {
                    m_scanResult.images[index].selected = checked;
                    updateSelectedCount();
                }
            },
            [this, page = entry.pageNumber, object = entry.objectIndex] {
                copyFullImageAsync(page, object);
            },
            m_gridContainer);

        m_imageCards.append(card);
    }
    layoutGallery(m_galleryViewport->width());
}

void PdfImageExtractorPage::clearGrid() {
    const auto cards = std::exchange(m_imageCards, {});
    m_gridColumns = 0;
    qDeleteAll(cards);
}

void PdfImageExtractorPage::layoutGallery(int viewportWidth) {
    if (m_imageCards.isEmpty()) return;
    const int spacing = m_gridLayout->spacing();
    const int width = viewportWidth - 2 * PageMargin;
    const int columns = std::clamp((width + spacing) / (ImageCardWidget::Width + spacing), 1, 4);
    if (columns == m_gridColumns) return;

    m_gridColumns = columns;
    for (auto* card : m_imageCards) {
        m_gridLayout->removeWidget(card);
    }
    for (int i = 0; i < m_imageCards.size(); ++i) {
        m_gridLayout->addWidget(m_imageCards[i], i / columns, i % columns);
    }
}

void PdfImageExtractorPage::copyFullImageAsync(int pageNumber, int objectIndex) {
    if (m_currentPdfPath.isEmpty()) return;
    if (m_copyCancelToken) {
        m_copyCancelToken->store(true);
    }
    const quint64 gen = ++m_copyGeneration;
    m_copyCancelToken = std::make_shared<std::atomic_bool>(false);
    const auto cancelToken = m_copyCancelToken;
    const QString path = m_currentPdfPath;

    m_statusLabel->setText(tr("Extracting full image from page %1...").arg(pageNumber));
    auto future = QtConcurrent::run([path, pageNumber, objectIndex, cancelToken, gen] {
        CopyResult res;
        res.pageNumber = pageNumber;
        res.generation = gen;
        res.image = PdfImageExtractor::extractFullImage(path, pageNumber, objectIndex, cancelToken);
        res.cancelled = cancelToken && cancelToken->load();
        return res;
    });
    m_copyWatcher.setFuture(future);
}

void PdfImageExtractorPage::onCopyFinished() {
    const CopyResult res = m_copyWatcher.result();
    if (res.generation != m_copyGeneration || res.cancelled) {
        return;
    }
    if (!res.image.isNull()) {
        QApplication::clipboard()->setImage(res.image);
        m_statusLabel->setText(tr("Image from page %1 copied to clipboard.").arg(res.pageNumber));
    } else {
        m_statusLabel->setText(tr("Failed to extract image from page %1.").arg(res.pageNumber));
    }
}

void PdfImageExtractorPage::exportSelected() {
    if (m_isScanning || m_isExporting || m_scanResult.images.isEmpty()) return;

    const QString dir = QFileDialog::getExistingDirectory(
        this, tr("Select Destination Folder for Exported Images"));
    if (dir.isEmpty()) return;

    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_isExporting = true;
    m_progressBar->setVisible(true);
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_statusLabel->setText(tr("Exporting images..."));
    refreshControls();

    const QString path = m_currentPdfPath;
    const QList<ImageEntry> images = m_scanResult.images;
    const auto cancelToken = m_cancelToken;
    const quint64 opGen = ++m_operationGeneration;
    QPointer<PdfImageExtractorPage> self(this);
    ProgressCallback progress = [self, opGen, cancelToken](int current, int total, const QString& status) {
        if (cancelToken && cancelToken->load()) return;
        QMetaObject::invokeMethod(self, [self, opGen, current, total, status]() {
            if (!self || self->m_operationGeneration != opGen || !self->m_isExporting) return;
            if (total > 0) {
                self->m_progressBar->setRange(0, total);
                self->m_progressBar->setValue(current);
            }
            if (!status.isEmpty()) {
                self->m_statusLabel->setText(status);
            }
        }, Qt::QueuedConnection);
    };

    auto future = QtConcurrent::run([path, images, dir, cancelToken, progress] {
        return PdfImageExtractor::exportImages(path, images, dir, cancelToken, progress);
    });
    m_exportWatcher.setFuture(future);
}

void PdfImageExtractorPage::onExportFinished() {
    ++m_operationGeneration;
    m_isExporting = false;
    m_progressBar->setVisible(false);

    m_exportResult = m_exportWatcher.result();
    if (m_exportResult.cancelled) {
        m_statusLabel->setText(tr("Export cancelled. Partial images may have been saved."));
    } else if (!m_exportResult.success()) {
        m_statusLabel->setText(tr("Export completed with errors: %1 saved, %2 failed.")
                                   .arg(m_exportResult.exportedCount)
                                   .arg(m_exportResult.failedCount));
    } else {
        m_statusLabel->setText(
            tr("Export succeeded! %1 images successfully saved to %2")
                .arg(m_exportResult.exportedCount)
                .arg(m_exportResult.targetDir));
    }

    refreshControls();
    updateSelectedCount();
}

void PdfImageExtractorPage::refreshControls() {
    const bool busy = m_isScanning || m_isExporting;
    m_browseBtn->setEnabled(!busy);
    m_scanBtn->setEnabled(!busy);
    m_cancelBtn->setEnabled(busy);
    m_clearBtn->setEnabled(!busy);
    m_minDimSpin->setEnabled(!busy);
    m_selectAllBtn->setEnabled(!busy && !m_scanResult.images.isEmpty());
    m_selectNoneBtn->setEnabled(!busy && !m_scanResult.images.isEmpty());
    m_invertSelectBtn->setEnabled(!busy && !m_scanResult.images.isEmpty());
    updateSelectedCount();
}

} // namespace pdfextract

#include "PdfImageExtractorPage.moc"
