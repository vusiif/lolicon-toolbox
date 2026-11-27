#include "ImageCarrierPage.h"
#include "ImageCarrier.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaLineEdit.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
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

} // namespace

ImageCarrierPage::ImageCarrierPage(QWidget* parent)
    : ToolPage(parent) {
    setObjectName("imageCarrierPage");
    setAcceptDrops(true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(32, 28, 32, 28);
    layout->setSpacing(16);

    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    layout->addWidget(m_title);
    layout->addWidget(m_hint);

    m_tabWidget = new QTabWidget(content);
    ui::styleTabWidget(m_tabWidget);
    layout->addWidget(m_tabWidget);

    // ==========================================
    // Tab 1: Pack Mode (制作图种)
    // ==========================================
    m_packTab = new QWidget(m_tabWidget);
    auto* packLayout = new QVBoxLayout(m_packTab);
    packLayout->setContentsMargins(16, 16, 16, 16);
    packLayout->setSpacing(14);

    auto* coverRow = new QHBoxLayout;
    m_coverEdit = new ElaLineEdit(m_packTab);
    m_coverEdit->setPlaceholderText(tr("Select or drop a cover image (PNG, JPEG, WebP, GIF)..."));
    m_coverBrowseBtn = new ElaPushButton(m_packTab);
    coverRow->addWidget(m_coverEdit, 1);
    coverRow->addWidget(m_coverBrowseBtn);

    auto* coverPreviewRow = new QHBoxLayout;
    m_coverPreview = new QLabel(m_packTab);
    m_coverPreview->setFixedSize(140, 100);
    m_coverPreview->setAlignment(Qt::AlignCenter);
    m_coverPreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    coverPreviewRow->addWidget(m_coverPreview);
    coverPreviewRow->addStretch();

    auto* payloadRow = new QHBoxLayout;
    m_payloadEdit = new ElaLineEdit(m_packTab);
    m_payloadEdit->setPlaceholderText(tr("Select an archive or data file to hide (.zip, .7z, .rar, etc.)..."));
    m_payloadBrowseBtn = new ElaPushButton(m_packTab);
    payloadRow->addWidget(m_payloadEdit, 1);
    payloadRow->addWidget(m_payloadBrowseBtn);

    m_payloadInfoLabel = ui::label({}, 10, ui::Tone::Secondary, m_packTab);

    auto* packActionRow = new QHBoxLayout;
    m_packBtn = new ElaPushButton(m_packTab);
    ui::primaryButton(m_packBtn);
    m_packBtn->setEnabled(false);
    packActionRow->addWidget(m_packBtn);
    packActionRow->addStretch();

    m_packStatusLabel = ui::label({}, 10, ui::Tone::Secondary, m_packTab);
    m_packStatusLabel->setWordWrap(true);

    m_coverStepLabel = ui::label({}, 11, ui::Tone::Primary, m_packTab);
    packLayout->addWidget(m_coverStepLabel);
    packLayout->addLayout(coverRow);
    packLayout->addLayout(coverPreviewRow);
    m_payloadStepLabel = ui::label({}, 11, ui::Tone::Primary, m_packTab);
    packLayout->addWidget(m_payloadStepLabel);
    packLayout->addLayout(payloadRow);
    packLayout->addWidget(m_payloadInfoLabel);
    packLayout->addSpacing(8);
    packLayout->addLayout(packActionRow);
    packLayout->addWidget(m_packStatusLabel);
    packLayout->addStretch();

    m_tabWidget->addTab(m_packTab, QString());

    // ==========================================
    // Tab 2: Unpack Mode (解析与提取)
    // ==========================================
    m_unpackTab = new QWidget(m_tabWidget);
    auto* unpackLayout = new QVBoxLayout(m_unpackTab);
    unpackLayout->setContentsMargins(16, 16, 16, 16);
    unpackLayout->setSpacing(14);

    auto* inspectRow = new QHBoxLayout;
    m_inspectEdit = new ElaLineEdit(m_unpackTab);
    m_inspectBrowseBtn = new ElaPushButton(m_unpackTab);
    inspectRow->addWidget(m_inspectEdit, 1);
    inspectRow->addWidget(m_inspectBrowseBtn);

    auto* inspectPreviewRow = new QHBoxLayout;
    m_inspectPreview = new QLabel(m_unpackTab);
    m_inspectPreview->setFixedSize(140, 100);
    m_inspectPreview->setAlignment(Qt::AlignCenter);
    m_inspectPreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    inspectPreviewRow->addWidget(m_inspectPreview);
    inspectPreviewRow->addStretch();

    m_analysisSummaryLabel = ui::label({}, 11, ui::Tone::Primary, m_unpackTab);
    m_imageInfoLabel = ui::label({}, 10, ui::Tone::Secondary, m_unpackTab);
    m_payloadInfoUnpackLabel = ui::label({}, 10, ui::Tone::Secondary, m_unpackTab);

    auto* unpackActionRow = new QHBoxLayout;
    m_extractPayloadBtn = new ElaPushButton(m_unpackTab);
    ui::primaryButton(m_extractPayloadBtn);
    m_extractPayloadBtn->setEnabled(false);

    m_extractCleanImageBtn = new ElaPushButton(m_unpackTab);
    m_extractCleanImageBtn->setEnabled(false);

    unpackActionRow->addWidget(m_extractPayloadBtn);
    unpackActionRow->addWidget(m_extractCleanImageBtn);
    unpackActionRow->addStretch();

    m_unpackStatusLabel = ui::label({}, 10, ui::Tone::Secondary, m_unpackTab);
    m_unpackStatusLabel->setWordWrap(true);

    m_inspectStepLabel = ui::label({}, 11, ui::Tone::Primary, m_unpackTab);
    unpackLayout->addWidget(m_inspectStepLabel);
    unpackLayout->addLayout(inspectRow);
    unpackLayout->addLayout(inspectPreviewRow);
    unpackLayout->addSpacing(8);
    unpackLayout->addWidget(m_analysisSummaryLabel);
    unpackLayout->addWidget(m_imageInfoLabel);
    unpackLayout->addWidget(m_payloadInfoUnpackLabel);
    unpackLayout->addSpacing(8);
    unpackLayout->addLayout(unpackActionRow);
    unpackLayout->addWidget(m_unpackStatusLabel);
    unpackLayout->addStretch();

    m_tabWidget->addTab(m_unpackTab, QString());

    // Connect signals
    connect(m_coverBrowseBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::chooseCoverImage);
    connect(m_payloadBrowseBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::choosePayloadFile);
    connect(m_packBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::packCarrier);

    connect(m_inspectBrowseBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::chooseInspectFile);
    connect(m_extractPayloadBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::extractPayloadAction);
    connect(m_extractCleanImageBtn, &ElaPushButton::clicked, this, &ImageCarrierPage::extractCleanImageAction);

    connect(m_coverEdit, &ElaLineEdit::textChanged, this, &ImageCarrierPage::updatePackButtonState);
    connect(m_payloadEdit, &ElaLineEdit::textChanged, this, &ImageCarrierPage::updatePackButtonState);

    retranslate();
}

void ImageCarrierPage::retranslate() {
    m_title->setText(tr("Image Carrier & Steganography"));
    m_hint->setText(tr("Pack archives or hidden data into images, or detect and unpack hidden files from carrier images."));

    m_tabWidget->setTabText(0, tr("Pack Carrier Image"));
    m_tabWidget->setTabText(1, tr("Inspect & Unpack"));

    if (m_coverStepLabel) m_coverStepLabel->setText(tr("1. Choose Cover Image:"));
    if (m_payloadStepLabel) m_payloadStepLabel->setText(tr("2. Choose File to Hide:"));
    if (m_inspectStepLabel) m_inspectStepLabel->setText(tr("Select or Drop Image to Inspect:"));

    if (m_coverEdit) m_coverEdit->setPlaceholderText(tr("Select or drop a cover image (PNG, JPEG, WebP, GIF)..."));
    if (m_payloadEdit) m_payloadEdit->setPlaceholderText(tr("Select an archive or data file to hide (.zip, .7z, .rar, etc.)..."));
    if (m_inspectEdit) m_inspectEdit->setPlaceholderText(tr("Select or drop a carrier image to inspect..."));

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
            QImage img(localPath);
            if (!img.isNull()) {
                m_coverPreview->setPixmap(QPixmap::fromImage(
                    img.scaled(m_coverPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
            }
        } else {
            m_payloadEdit->setText(localPath);
            m_payloadInfoLabel->setText(tr("File: %1 (%2)").arg(QFileInfo(localPath).fileName(), formatBytes(QFileInfo(localPath).size())));
        }
        updatePackButtonState();
    } else {
        // Unpack tab
        m_inspectEdit->setText(localPath);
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
        QImage img(path);
        if (!img.isNull()) {
            m_coverPreview->setPixmap(QPixmap::fromImage(
                img.scaled(m_coverPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        }
        updatePackButtonState();
    }
}

void ImageCarrierPage::choosePayloadFile() {
    const QString path = QFileDialog::getOpenFileName(
        this, tr("Select File to Hide"), {}, tr("All Files (*.*)"));
    if (!path.isEmpty()) {
        m_payloadEdit->setText(path);
        m_payloadInfoLabel->setText(tr("File: %1 (%2)").arg(QFileInfo(path).fileName(), formatBytes(QFileInfo(path).size())));
        updatePackButtonState();
    }
}

void ImageCarrierPage::updatePackButtonState() {
    const bool valid = !m_coverEdit->text().trimmed().isEmpty() &&
                       QFile::exists(m_coverEdit->text().trimmed()) &&
                       !m_payloadEdit->text().trimmed().isEmpty() &&
                       QFile::exists(m_payloadEdit->text().trimmed());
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
        m_inspectEdit->setText(path);
        inspectFile(path);
    }
}

void ImageCarrierPage::inspectFile(const QString& path) {
    clearAll();
    m_inspectEdit->setText(path);

    QImage img(path);
    if (!img.isNull()) {
        m_inspectPreview->setPixmap(QPixmap::fromImage(
            img.scaled(m_inspectPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
    } else {
        m_inspectPreview->setText(tr("No Preview"));
    }

    m_currentAnalysis = ImageCarrier::analyze(path);
    if (!m_currentAnalysis.success()) {
        m_analysisSummaryLabel->setText(tr("Analysis Error: %1").arg(m_currentAnalysis.error));
        m_imageInfoLabel->clear();
        m_payloadInfoUnpackLabel->clear();
        m_extractPayloadBtn->setEnabled(false);
        m_extractCleanImageBtn->setEnabled(false);
        return;
    }

    m_imageInfoLabel->setText(
        tr("Carrier Format: %1 | Image Stream Size: %2 | Total File Size: %3")
            .arg(m_currentAnalysis.boundary.formatName,
                 formatBytes(m_currentAnalysis.boundary.imageBytes),
                 formatBytes(m_currentAnalysis.totalFileSize)));

    if (m_currentAnalysis.hasHiddenPayload) {
        m_analysisSummaryLabel->setText(tr("Hidden Data Detected!"));
        m_payloadInfoUnpackLabel->setText(
            tr("Payload Type: %1 | Offset: %2 | Hidden Size: %3")
                .arg(m_currentAnalysis.payloadTypeName)
                .arg(m_currentAnalysis.payloadOffset)
                .arg(formatBytes(m_currentAnalysis.payloadBytes)));
        m_extractPayloadBtn->setEnabled(true);
        m_extractCleanImageBtn->setEnabled(true);
    } else {
        m_analysisSummaryLabel->setText(tr("Clean Image (No Hidden Data Detected)"));
        m_payloadInfoUnpackLabel->setText(tr("File contains only valid image stream data."));
        m_extractPayloadBtn->setEnabled(false);
        m_extractCleanImageBtn->setEnabled(false);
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
    if (ImageCarrier::extractPayload(m_currentAnalysis.filePath, dest, error)) {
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
    if (ImageCarrier::extractCleanImage(m_currentAnalysis.filePath, dest, error)) {
        m_unpackStatusLabel->setText(tr("Clean image successfully saved to: %1").arg(dest));
    } else {
        m_unpackStatusLabel->setText(tr("Extraction failed: %1").arg(error));
    }
}

void ImageCarrierPage::clearAll() {
    m_currentAnalysis = {};
    m_inspectPreview->clear();
    m_analysisSummaryLabel->clear();
    m_imageInfoLabel->clear();
    m_payloadInfoUnpackLabel->clear();
    m_unpackStatusLabel->clear();
    m_extractPayloadBtn->setEnabled(false);
    m_extractCleanImageBtn->setEnabled(false);
}

} // namespace carrier
