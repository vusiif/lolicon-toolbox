#include "ImageCarrierPage.h"
#include "ImageCarrier.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>

#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QTabWidget>
#include <QImageReader>

namespace carrier {

namespace {

QString formatBytes(qint64 bytes) {
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024 * 1024 * 1024) return QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
    return QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

void showPreview(QLabel* preview, const QString& path) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const auto size = reader.size();
    if (size.isValid()) reader.setScaledSize(size.scaled(preview->size(), Qt::KeepAspectRatio));
    const auto image = reader.read();
    if (!image.isNull()) {
        preview->setPixmap(QPixmap::fromImage(image.scaled(preview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    } else {
        preview->clear();
    }
    preview->setVisible(!image.isNull());
}

} // namespace

ImageCarrierPage::ImageCarrierPage(QWidget* parent)
    : ToolPage(parent) {
    setObjectName("imageCarrierPage");
    setAcceptDrops(true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(scroll);
    outer->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(20, 20, 20, 20);
    layout->setSpacing(12);

    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    layout->addWidget(m_title);
    layout->addWidget(m_hint);

    m_tabWidget = new QTabWidget(content);
    m_tabWidget->setObjectName("carrierModes");
    m_tabWidget->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Maximum);
    ui::styleTabWidget(m_tabWidget);
    layout->addWidget(m_tabWidget);
    layout->addStretch();

    // ==========================================
    // Tab 1: Pack Mode (制作图种)
    // ==========================================
    m_packTab = new QWidget(m_tabWidget);
    auto* packLayout = new QVBoxLayout(m_packTab);
    packLayout->setContentsMargins(12, 12, 12, 12);
    packLayout->setSpacing(10);

    auto* packInputs = new QFrame(m_packTab);
    ui::styleCard(packInputs);
    auto* packInputsLayout = new QVBoxLayout(packInputs);
    packInputsLayout->setContentsMargins(14, 12, 14, 12);
    packInputsLayout->setSpacing(8);

    auto* coverRow = new QHBoxLayout;
    m_coverEdit = new ElaLineEdit(m_packTab);
    m_coverEdit->setObjectName("carrierCover");
    m_coverEdit->setPlaceholderText(tr("Choose or drop an image"));
    m_coverBrowseBtn = new ElaPushButton(m_packTab);
    coverRow->addWidget(m_coverEdit, 1);
    coverRow->addWidget(m_coverBrowseBtn);

    m_coverPreview = new QLabel(m_packTab);
    m_coverPreview->setObjectName("carrierCoverPreview");
    m_coverPreview->setFixedSize(140, 100);
    m_coverPreview->setAlignment(Qt::AlignCenter);
    m_coverPreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    m_coverPreview->hide();

    auto* payloadRow = new QHBoxLayout;
    m_payloadEdit = new ElaLineEdit(m_packTab);
    m_payloadEdit->setObjectName("carrierPayload");
    m_payloadEdit->setPlaceholderText(tr("Choose or drop a file"));
    m_payloadBrowseBtn = new ElaPushButton(m_packTab);
    payloadRow->addWidget(m_payloadEdit, 1);
    payloadRow->addWidget(m_payloadBrowseBtn);

    m_payloadInfoLabel = ui::label({}, 10, ui::Tone::Secondary, m_packTab);
    m_payloadInfoLabel->setTextFormat(Qt::PlainText);
    m_payloadInfoLabel->hide();

    auto* packActionRow = new QHBoxLayout;
    m_packBtn = new ElaPushButton(m_packTab);
    m_packBtn->setObjectName("carrierPack");
    ui::primaryButton(m_packBtn);
    m_packBtn->setEnabled(false);
    packActionRow->addWidget(m_packBtn);
    packActionRow->addStretch();

    m_packStatusLabel = ui::label({}, 10, ui::Tone::Secondary, m_packTab);
    m_packStatusLabel->setTextFormat(Qt::PlainText);

    m_coverStepLabel = ui::label({}, 11, ui::Tone::Primary, m_packTab);
    packInputsLayout->addWidget(m_coverStepLabel);
    packInputsLayout->addLayout(coverRow);
    packInputsLayout->addWidget(m_coverPreview, 0, Qt::AlignLeft);
    m_payloadStepLabel = ui::label({}, 11, ui::Tone::Primary, m_packTab);
    packInputsLayout->addWidget(m_payloadStepLabel);
    packInputsLayout->addLayout(payloadRow);
    packInputsLayout->addWidget(m_payloadInfoLabel);
    packLayout->addWidget(packInputs);
    packLayout->addLayout(packActionRow);
    packLayout->addWidget(m_packStatusLabel);
    packLayout->addStretch();

    m_tabWidget->addTab(m_packTab, QString());

    // ==========================================
    // Tab 2: Unpack Mode (解析与提取)
    // ==========================================
    m_unpackTab = new QWidget(m_tabWidget);
    auto* unpackLayout = new QVBoxLayout(m_unpackTab);
    unpackLayout->setContentsMargins(12, 12, 12, 12);
    unpackLayout->setSpacing(10);

    auto* inspectRow = new QHBoxLayout;
    m_inspectEdit = new ElaLineEdit(m_unpackTab);
    m_inspectEdit->setObjectName("carrierInspect");
    m_inspectBrowseBtn = new ElaPushButton(m_unpackTab);
    inspectRow->addWidget(m_inspectEdit, 1);
    inspectRow->addWidget(m_inspectBrowseBtn);

    auto* resultCard = new QFrame(m_unpackTab);
    ui::styleCard(resultCard);
    m_inspectResult = resultCard;
    auto* resultLayout = new QVBoxLayout(resultCard);
    resultLayout->setContentsMargins(14, 12, 14, 12);
    resultLayout->setSpacing(8);

    m_inspectPreview = new QLabel(resultCard);
    m_inspectPreview->setObjectName("carrierInspectPreview");
    m_inspectPreview->setFixedSize(140, 100);
    m_inspectPreview->setAlignment(Qt::AlignCenter);
    m_inspectPreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    m_inspectPreview->hide();

    m_analysisSummaryLabel = ui::label({}, 11, ui::Tone::Primary, resultCard);
    m_analysisSummaryLabel->setObjectName("carrierAnalysisSummary");
    m_imageInfoLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_payloadInfoUnpackLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);

    m_unpackActions = new QWidget(resultCard);
    auto* unpackActionRow = new ElaFlowLayout(m_unpackActions, 0, 8, 6);
    unpackActionRow->setIsAnimation(false);
    m_extractPayloadBtn = new ElaPushButton(m_unpackActions);
    m_extractPayloadBtn->setObjectName("carrierExtractPayload");
    ui::primaryButton(m_extractPayloadBtn);
    m_extractPayloadBtn->setEnabled(false);

    m_extractCleanImageBtn = new ElaPushButton(m_unpackActions);
    m_extractCleanImageBtn->setEnabled(false);

    unpackActionRow->addWidget(m_extractPayloadBtn);
    unpackActionRow->addWidget(m_extractCleanImageBtn);

    m_unpackStatusLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    for (auto* label : {m_analysisSummaryLabel, m_imageInfoLabel, m_payloadInfoUnpackLabel, m_unpackStatusLabel}) {
        label->setTextFormat(Qt::PlainText);
        label->setWordWrap(true);
    }

    m_inspectStepLabel = ui::label({}, 11, ui::Tone::Primary, m_unpackTab);
    unpackLayout->addWidget(m_inspectStepLabel);
    unpackLayout->addLayout(inspectRow);
    resultLayout->addWidget(m_analysisSummaryLabel);
    resultLayout->addWidget(m_inspectPreview, 0, Qt::AlignLeft);
    resultLayout->addWidget(m_imageInfoLabel);
    resultLayout->addWidget(m_payloadInfoUnpackLabel);
    resultLayout->addWidget(m_unpackActions);
    resultLayout->addWidget(m_unpackStatusLabel);
    unpackLayout->addWidget(resultCard);
    unpackLayout->addStretch();

    m_tabWidget->addTab(m_unpackTab, QString());

    // Connect signals
    connect(m_coverBrowseBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::chooseCoverImage);
    connect(m_payloadBrowseBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::choosePayloadFile);
    connect(m_packBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::packCarrier);

    connect(m_inspectBrowseBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::chooseInspectFile);
    connect(m_extractPayloadBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::extractPayloadAction);
    connect(m_extractCleanImageBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::extractCleanImageAction);

    connect(m_coverEdit, &ElaLineEdit::textChanged, this, [this] {
        m_coverPreview->hide();
        m_packStatusLabel->clear();
        updatePackButtonState();
    });
    connect(m_coverEdit, &ElaLineEdit::editingFinished, this, [this] {
        showPreview(m_coverPreview, m_coverEdit->text().trimmed());
    });
    connect(m_payloadEdit, &ElaLineEdit::textChanged, this, [this] {
        updatePackButtonState();
        m_packStatusLabel->clear();
        const QFileInfo file(m_payloadEdit->text().trimmed());
        m_payloadInfoLabel->setVisible(file.isFile());
        if (file.isFile()) m_payloadInfoLabel->setText(tr("File: %1 (%2)").arg(file.fileName(), formatBytes(file.size())));
    });
    connect(m_inspectEdit, &ElaLineEdit::textChanged, this, &ImageCarrierPage::clearAll);
    connect(m_inspectEdit, &ElaLineEdit::editingFinished, this, [this] {
        const auto path = m_inspectEdit->text().trimmed();
        if (!path.isEmpty() && path != m_currentAnalysis.filePath) inspectFile(path);
    });

    clearAll();
    retranslate();
}

void ImageCarrierPage::retranslate() {
    m_title->setText(tr("Image Carrier"));
    m_hint->setText(tr("Attach a file to an image or extract an existing attachment."));

    m_tabWidget->setTabText(0, tr("Pack Carrier Image"));
    m_tabWidget->setTabText(1, ui::tabText(tr("Inspect & Unpack")));

    if (m_coverStepLabel) m_coverStepLabel->setText(tr("Cover image"));
    if (m_payloadStepLabel) m_payloadStepLabel->setText(tr("Attachment"));
    if (m_inspectStepLabel) m_inspectStepLabel->setText(tr("Select or Drop Image to Inspect:"));

    if (m_coverEdit) m_coverEdit->setPlaceholderText(tr("Choose or drop an image"));
    if (m_payloadEdit) m_payloadEdit->setPlaceholderText(tr("Choose or drop a file"));
    if (m_inspectEdit) m_inspectEdit->setPlaceholderText(tr("Choose or drop a carrier"));

    m_coverBrowseBtn->setText(tr("Browse..."));
    m_payloadBrowseBtn->setText(tr("Browse..."));
    m_packBtn->setText(tr("Create Carrier Image..."));

    m_inspectBrowseBtn->setText(tr("Browse..."));
    m_extractPayloadBtn->setText(tr("Extract Hidden Archive..."));
    m_extractCleanImageBtn->setText(tr("Extract Clean Image..."));
}

void ImageCarrierPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void ImageCarrierPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    const QString localPath = urls.first().toLocalFile();
    if (localPath.isEmpty()) return;

    // If currently on pack tab, auto assign depending on file extension
    if (m_tabWidget->currentIndex() == 0) {
        if (localPath.endsWith(".png", Qt::CaseInsensitive) || localPath.endsWith(".jpg", Qt::CaseInsensitive) ||
            localPath.endsWith(".jpeg", Qt::CaseInsensitive) || localPath.endsWith(".webp", Qt::CaseInsensitive) ||
            localPath.endsWith(".gif", Qt::CaseInsensitive)) {
            m_coverEdit->setText(localPath);
            showPreview(m_coverPreview, localPath);
        } else {
            m_payloadEdit->setText(localPath);
        }
    } else {
        inspectFile(localPath);
    }
    event->acceptProposedAction();
}

void ImageCarrierPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
}

void ImageCarrierPage::chooseCoverImage() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Cover Image"), {}, tr("Images (*.png *.jpg *.jpeg *.webp *.gif)"));
    if (!path.isEmpty()) {
        m_coverEdit->setText(path);
        showPreview(m_coverPreview, path);
    }
}

void ImageCarrierPage::choosePayloadFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select File to Hide"), {}, tr("All Files (*.*)"));
    if (!path.isEmpty()) {
        m_payloadEdit->setText(path);
    }
}

void ImageCarrierPage::updatePackButtonState() {
    const bool valid = QFileInfo(m_coverEdit->text().trimmed()).isFile() &&
                       QFileInfo(m_payloadEdit->text().trimmed()).isFile();
    m_packBtn->setEnabled(valid);
}

void ImageCarrierPage::packCarrier() {
    const QString coverPath = m_coverEdit->text().trimmed();
    const QString payloadPath = m_payloadEdit->text().trimmed();

    const QFileInfo coverInfo(coverPath);
    const QString defaultOut = QStringLiteral("%1_carrier.%2")
                                   .arg(coverInfo.completeBaseName())
                                   .arg(coverInfo.suffix());

    const QString outPath = QFileDialog::getSaveFileName(
        this, tr("Save Carrier Image"), defaultOut,
        tr("Images (*.%1)").arg(coverInfo.suffix()), nullptr, QFileDialog::DontConfirmOverwrite);

    if (outPath.isEmpty()) return;

    PackOptions opt;
    opt.imagePath = coverPath;
    opt.payloadPath = payloadPath;
    opt.outputPath = outPath;

    const auto res = ImageCarrier::pack(opt);
    ui::setTone(m_packStatusLabel, res.success ? ui::Tone::Success : ui::Tone::Danger);
    if (res.success) {
        m_packStatusLabel->setText(tr("Successfully created carrier image! Saved to: %1 (%2)")
                                       .arg(outPath, formatBytes(res.totalBytes)));
    } else {
        m_packStatusLabel->setText(tr("Failed to create carrier image: %1").arg(res.error));
    }
}

void ImageCarrierPage::chooseInspectFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select Image to Inspect"), {}, tr("Images (*.png *.jpg *.jpeg *.webp *.gif)"));
    if (!path.isEmpty()) {
        inspectFile(path);
    }
}

void ImageCarrierPage::inspectFile(const QString& path) {
    clearAll();
    m_inspectEdit->setText(path);

    showPreview(m_inspectPreview, path);

    m_currentAnalysis = ImageCarrier::analyze(path);
    m_inspectResult->show();
    if (!m_currentAnalysis.success()) {
        ui::setTone(m_analysisSummaryLabel, ui::Tone::Danger);
        m_analysisSummaryLabel->setText(tr("Analysis Error: %1").arg(m_currentAnalysis.error));
        return;
    }

    m_imageInfoLabel->show();
    m_payloadInfoUnpackLabel->show();
    m_imageInfoLabel->setText(
        tr("Carrier Format: %1 | Image Stream Size: %2 | Total File Size: %3")
            .arg(m_currentAnalysis.boundary.formatName,
                 formatBytes(m_currentAnalysis.boundary.imageBytes),
                 formatBytes(m_currentAnalysis.totalFileSize)));

    if (m_currentAnalysis.hasHiddenPayload) {
        ui::setTone(m_analysisSummaryLabel, ui::Tone::Primary);
        m_analysisSummaryLabel->setText(tr("Hidden Data Detected!"));
        m_payloadInfoUnpackLabel->setText(
            tr("Payload Type: %1 | Offset: %2 | Hidden Size: %3")
                .arg(m_currentAnalysis.payloadTypeName)
                .arg(m_currentAnalysis.payloadOffset)
                .arg(formatBytes(m_currentAnalysis.payloadBytes)));
        m_extractPayloadBtn->setEnabled(true);
        m_extractCleanImageBtn->setEnabled(true);
        m_unpackActions->show();
    } else {
        ui::setTone(m_analysisSummaryLabel, ui::Tone::Success);
        m_analysisSummaryLabel->setText(tr("Clean Image (No Hidden Data Detected)"));
        m_payloadInfoUnpackLabel->setText(tr("File contains only valid image stream data."));
    }
}

void ImageCarrierPage::extractPayloadAction() {
    if (!m_currentAnalysis.success() || !m_currentAnalysis.hasHiddenPayload) return;

    const QFileInfo fi(m_currentAnalysis.filePath);
    const QString defaultName = QStringLiteral("%1_extracted%2")
                                    .arg(fi.completeBaseName(), m_currentAnalysis.suggestedExtension);

    const QString dest = QFileDialog::getSaveFileName(
        this, tr("Save Extracted Payload"), defaultName, tr("All Files (*.*)"),
        nullptr, QFileDialog::DontConfirmOverwrite);

    if (dest.isEmpty()) return;

    QString error;
    const bool success = ImageCarrier::extractPayload(m_currentAnalysis.filePath, dest, error);
    m_unpackStatusLabel->show();
    ui::setTone(m_unpackStatusLabel, success ? ui::Tone::Success : ui::Tone::Danger);
    if (success) {
        m_unpackStatusLabel->setText(tr("Hidden payload successfully extracted to: %1").arg(dest));
    } else {
        m_unpackStatusLabel->setText(tr("Extraction failed: %1").arg(error));
    }
}

void ImageCarrierPage::extractCleanImageAction() {
    if (!m_currentAnalysis.success()) return;

    const QFileInfo fi(m_currentAnalysis.filePath);
    const QString defaultName = QStringLiteral("%1_clean.%2")
                                    .arg(fi.completeBaseName(), fi.suffix());

    const QString dest = QFileDialog::getSaveFileName(
        this, tr("Save Clean Image"), defaultName, tr("Images (*.%1)").arg(fi.suffix()),
        nullptr, QFileDialog::DontConfirmOverwrite);

    if (dest.isEmpty()) return;

    QString error;
    const bool success = ImageCarrier::extractCleanImage(m_currentAnalysis.filePath, dest, error);
    m_unpackStatusLabel->show();
    ui::setTone(m_unpackStatusLabel, success ? ui::Tone::Success : ui::Tone::Danger);
    if (success) {
        m_unpackStatusLabel->setText(tr("Clean image successfully saved to: %1").arg(dest));
    } else {
        m_unpackStatusLabel->setText(tr("Extraction failed: %1").arg(error));
    }
}

void ImageCarrierPage::clearAll() {
    m_currentAnalysis = {};
    m_inspectResult->hide();
    m_unpackActions->hide();
    m_inspectPreview->clear();
    m_inspectPreview->hide();
    m_analysisSummaryLabel->clear();
    m_imageInfoLabel->clear();
    m_imageInfoLabel->hide();
    m_payloadInfoUnpackLabel->clear();
    m_payloadInfoUnpackLabel->hide();
    m_unpackStatusLabel->clear();
    m_unpackStatusLabel->hide();
    m_extractPayloadBtn->setEnabled(false);
    m_extractCleanImageBtn->setEnabled(false);
}

} // namespace carrier
