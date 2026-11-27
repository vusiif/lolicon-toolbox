#include "PdfImageExtractorPage.h"
#include "PdfImageExtractor.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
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
#include <QMimeData>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QCheckBox>
#include <QMenu>
#include <QtConcurrentRun>

namespace pdfextract {

namespace {

class ImageCardWidget : public QWidget {
    Q_OBJECT
public:
    ImageCardWidget(const ImageEntry& entry,
                    const std::function<void(bool)>& onToggled,
                    const std::function<void()>& onCopyRequested,
                    QWidget* parent = nullptr)
        : QWidget(parent), m_entry(entry), m_onToggled(onToggled), m_onCopyRequested(onCopyRequested) {
        setObjectName("pdfImageCard");
        setContextMenuPolicy(Qt::CustomContextMenu);

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(8, 8, 8, 8);
        layout->setSpacing(4);

        // Header with Checkbox and Page Badge
        auto* headerLayout = new QHBoxLayout;
        m_checkBox = new QCheckBox(this);
        m_checkBox->setChecked(entry.selected);
        connect(m_checkBox, &QCheckBox::toggled, this, [this](bool checked) {
            if (m_onToggled) m_onToggled(checked);
        });

        auto* pageLabel = new QLabel(tr("P.%1").arg(entry.pageNumber), this);
        pageLabel->setStyleSheet("color: #888888; font-size: 11px;");

        headerLayout->addWidget(m_checkBox);
        headerLayout->addStretch();
        headerLayout->addWidget(pageLabel);
        layout->addLayout(headerLayout);

        // Thumbnail Preview
        m_imageLabel = new QLabel(this);
        m_imageLabel->setFixedSize(160, 120);
        m_imageLabel->setAlignment(Qt::AlignCenter);
        m_imageLabel->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");

        if (!entry.thumbnail.isNull()) {
            m_imageLabel->setPixmap(QPixmap::fromImage(
                entry.thumbnail.scaled(156, 116, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        } else {
            m_imageLabel->setText(tr("No Preview"));
        }
        layout->addWidget(m_imageLabel, 0, Qt::AlignCenter);

        // Dimensions and Format info
        auto* infoLabel = new QLabel(QStringLiteral("%1 × %2  %3")
                                         .arg(entry.width)
                                         .arg(entry.height)
                                         .arg(entry.formatName),
                                     this);
        infoLabel->setAlignment(Qt::AlignCenter);
        infoLabel->setStyleSheet("font-size: 11px; font-weight: 500;");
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
    ImageEntry m_entry;
    QCheckBox* m_checkBox = nullptr;
    QLabel* m_imageLabel = nullptr;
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
    scroll->setWidgetResizable(true);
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
    layout->setContentsMargins(32, 28, 32, 28);
    layout->setSpacing(14);

    // Title & Hint
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    layout->addWidget(m_title);
    layout->addWidget(m_hint);

    // File Input & Scan Actions
    auto* inputLayout = new QHBoxLayout;
    m_pathEdit = new ElaLineEdit(content);
    m_pathEdit->setObjectName("pdfPathEdit");
    m_pathEdit->setPlaceholderText(tr("Select or drop a PDF file here..."));

    m_browseBtn = new ElaPushButton(content);
    m_browseBtn->setObjectName("pdfBrowseBtn");

    m_scanBtn = new ElaPushButton(content);
    m_scanBtn->setObjectName("pdfScanBtn");
    ui::primaryButton(m_scanBtn);

    m_cancelBtn = new ElaPushButton(content);
    m_cancelBtn->setObjectName("pdfCancelBtn");
    m_cancelBtn->setEnabled(false);

    m_clearBtn = new ElaPushButton(content);
    m_clearBtn->setObjectName("pdfClearBtn");

    inputLayout->addWidget(m_pathEdit, 1);
    inputLayout->addWidget(m_browseBtn);
    inputLayout->addWidget(m_scanBtn);
    inputLayout->addWidget(m_cancelBtn);
    inputLayout->addWidget(m_clearBtn);
    layout->addLayout(inputLayout);

    // Filters & Selection Toolbar
    auto* toolLayout = new QHBoxLayout;
    m_minDimLabel = ui::label({}, 10, ui::Tone::Secondary, content);
    m_minDimSpin = new ElaSpinBox(content);
    m_minDimSpin->setRange(1, 4096);
    m_minDimSpin->setValue(32);
    m_minDimSpin->setSuffix(QStringLiteral(" px"));

    m_selectAllBtn = new ElaPushButton(content);
    m_selectNoneBtn = new ElaPushButton(content);
    m_invertSelectBtn = new ElaPushButton(content);

    m_exportBtn = new ElaPushButton(content);
    m_exportBtn->setObjectName("pdfExportBtn");
    ui::primaryButton(m_exportBtn);
    m_exportBtn->setEnabled(false);

    toolLayout->addWidget(m_minDimLabel);
    toolLayout->addWidget(m_minDimSpin);
    toolLayout->addSpacing(16);
    toolLayout->addWidget(m_selectAllBtn);
    toolLayout->addWidget(m_selectNoneBtn);
    toolLayout->addWidget(m_invertSelectBtn);
    toolLayout->addStretch();
    toolLayout->addWidget(m_exportBtn);
    layout->addLayout(toolLayout);

    // Status label & Progress Bar
    m_statusLabel = ui::label({}, 10, ui::Tone::Secondary, content);
    m_statusLabel->setWordWrap(true);
    m_statusLabel->setObjectName("pdfStatusLabel");
    layout->addWidget(m_statusLabel);

    m_progressBar = new ElaProgressBar(content);
    m_progressBar->setVisible(false);
    layout->addWidget(m_progressBar);

    // Grid Container for Image Cards
    m_gridContainer = new QWidget(content);
    m_gridLayout = new QGridLayout(m_gridContainer);
    m_gridLayout->setContentsMargins(0, 8, 0, 8);
    m_gridLayout->setSpacing(12);
    layout->addWidget(m_gridContainer);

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

    retranslate();
    refreshControls();
}

PdfImageExtractorPage::~PdfImageExtractorPage() {
    cancelOperation();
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
    m_exportBtn->setText(tr("Export Selected Images..."));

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

    m_currentPdfPath = path;
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    m_isScanning = true;

    // Clear previous results
    clearAll();
    m_pathEdit->setText(path);

    m_progressBar->setVisible(true);
    m_progressBar->setValue(0);
    m_statusLabel->setText(tr("Analyzing PDF pages and extracting image streams..."));
    refreshControls();

    ScanOptions options;
    options.minWidth = m_minDimSpin->value();
    options.minHeight = m_minDimSpin->value();

    const auto cancelToken = m_cancelToken;
    auto future = QtConcurrent::run([path, options, cancelToken] {
        return PdfImageExtractor::scan(path, options, cancelToken);
    });
    m_scanWatcher.setFuture(future);
}

void PdfImageExtractorPage::cancelOperation() {
    if (m_cancelToken) {
        m_cancelToken->store(true);
    }
}

void PdfImageExtractorPage::clearAll() {
    cancelOperation();
    m_scanResult = {};
    m_exportResult = {};
    m_statusLabel->clear();
    m_progressBar->setVisible(false);

    // Clear grid
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }

    refreshControls();
}

void PdfImageExtractorPage::selectAll(bool select) {
    for (auto& img : m_scanResult.images) {
        img.selected = select;
    }
    for (int i = 0; i < m_gridLayout->count(); ++i) {
        if (auto* card = qobject_cast<ImageCardWidget*>(m_gridLayout->itemAt(i)->widget())) {
            card->setSelectedState(select);
        }
    }
    updateSelectedCount();
}

void PdfImageExtractorPage::invertSelection() {
    for (auto& img : m_scanResult.images) {
        img.selected = !img.selected;
    }
    for (int i = 0; i < m_gridLayout->count(); ++i) {
        if (auto* card = qobject_cast<ImageCardWidget*>(m_gridLayout->itemAt(i)->widget())) {
            const int idx = i;
            if (idx < m_scanResult.images.size()) {
                card->setSelectedState(m_scanResult.images[idx].selected);
            }
        }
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
    } else {
        m_exportBtn->setEnabled(selected > 0 && !m_isScanning && !m_isExporting);
        m_exportBtn->setText(tr("Export Selected (%1)...").arg(selected));
    }
}

void PdfImageExtractorPage::onScanFinished() {
    m_isScanning = false;
    m_progressBar->setVisible(false);

    m_scanResult = m_scanWatcher.result();
    if (m_scanResult.cancelled) {
        m_statusLabel->setText(tr("Scan cancelled."));
    } else if (!m_scanResult.success()) {
        m_statusLabel->setText(tr("Scan failed: %1").arg(m_scanResult.error));
    } else {
        m_statusLabel->setText(
            tr("Scan complete: Found %1 images across %2 pages.")
                .arg(m_scanResult.images.size())
                .arg(m_scanResult.pageCount));
        rebuildGrid();
    }

    refreshControls();
    updateSelectedCount();
}

void PdfImageExtractorPage::rebuildGrid() {
    // Clear old items
    while (QLayoutItem* item = m_gridLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }

    const int columns = 4;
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
            [this, entry] {
                // Copy full image to clipboard
                const QImage fullImg = PdfImageExtractor::extractFullImage(
                    m_currentPdfPath, entry.pageNumber, entry.objectIndex);
                if (!fullImg.isNull()) {
                    QApplication::clipboard()->setImage(fullImg);
                    m_statusLabel->setText(tr("Image from page %1 copied to clipboard.").arg(entry.pageNumber));
                }
            },
            m_gridContainer);

        m_gridLayout->addWidget(card, i / columns, i % columns);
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
    m_progressBar->setValue(0);
    m_statusLabel->setText(tr("Exporting images..."));
    refreshControls();

    const QString path = m_currentPdfPath;
    const QList<ImageEntry> images = m_scanResult.images;
    const auto cancelToken = m_cancelToken;

    auto future = QtConcurrent::run([path, images, dir, cancelToken] {
        return PdfImageExtractor::exportImages(path, images, dir, cancelToken);
    });
    m_exportWatcher.setFuture(future);
}

void PdfImageExtractorPage::onExportFinished() {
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
