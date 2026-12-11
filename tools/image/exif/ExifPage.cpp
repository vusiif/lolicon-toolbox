#include "ExifPage.h"
#include "ExifEngine.h"
#include "UiTheme.h"

#include <QTabWidget>
#include <ElaLineEdit.h>
#include <ElaFlowLayout.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>

#include <QApplication>
#include <QClipboard>
#include <QDesktopServices>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImageReader>
#include <QLabel>
#include <QMimeData>
#include <QPixmap>
#include <QResizeEvent>
#include <QTableWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace exif_tool {

namespace {

QString formatBytes(qint64 bytes) {
    if (bytes < 1024) return QString("%1 B").arg(bytes);
    if (bytes < 1024 * 1024) return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    if (bytes < 1024 * 1024 * 1024) return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 2);
    return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

} // namespace

ExifPage::ExifPage(QWidget* parent) : ToolPage(parent)
{
    setObjectName("exifPage");
    setAcceptDrops(true);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setObjectName("exifPageScroll");
    ui::styleToolScrollArea(scroll);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(16, 16, 16, 16);
    contentLayout->setSpacing(14);

    // Title & Hint
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Tabs
    m_tabWidget = new QTabWidget(content);
    m_tabWidget->setObjectName("exifTabs");
    ui::styleTabWidget(m_tabWidget);
    contentLayout->addWidget(m_tabWidget, 1);

    setupSingleTab();
    setupBatchTab();

    retranslateUi();
}

void ExifPage::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void ExifPage::dropEvent(QDropEvent* event)
{
    QStringList paths;
    for (const auto& url : event->mimeData()->urls()) {
        if (url.isLocalFile()) paths.append(url.toLocalFile());
    }
    if (paths.isEmpty()) return;

    if (m_tabWidget->currentIndex() == 1 || paths.size() > 1) {
        m_tabWidget->setCurrentIndex(1);
        addBatchFiles(paths);
    } else {
        onInspectPath(paths.first());
    }
    event->acceptProposedAction();
}

void ExifPage::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();
    }
    ToolPage::changeEvent(event);
}

void ExifPage::resizeEvent(QResizeEvent* event)
{
    ToolPage::resizeEvent(event);
    const auto direction = event->size().width() >= 720 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
    if (m_overviewLayout) m_overviewLayout->setDirection(direction);
    if (m_rawToolsLayout) m_rawToolsLayout->setDirection(direction);
}

void ExifPage::setupSingleTab()
{
    m_singleTab = new QWidget(m_tabWidget);
    auto* layout = new QVBoxLayout(m_singleTab);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(14);

    // File selection row
    auto* fileRow = new QHBoxLayout;
    fileRow->setSpacing(8);
    m_pathEdit = new ElaLineEdit(m_singleTab);
    m_pathEdit->setObjectName("exifPathEdit");
    m_pathEdit->setReadOnly(true);
    fileRow->addWidget(m_pathEdit, 1);

    m_browseBtn = new ElaPushButton(m_singleTab);
    m_browseBtn->setObjectName("exifBrowseBtn");
    m_browseBtn->setCursor(Qt::PointingHandCursor);
    connect(m_browseBtn, &ElaPushButton::clicked, this, &ExifPage::onBrowseSingleImage);
    fileRow->addWidget(m_browseBtn);
    layout->addLayout(fileRow);

    auto* stripActions = new ElaFlowLayout(0, 8, 6);
    stripActions->setIsAnimation(false);
    m_stripSingleBtn = new ElaPushButton(m_singleTab);
    m_stripSingleBtn->setObjectName("exifStripSingleBtn");
    m_stripSingleBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_stripSingleBtn);
    m_stripSingleBtn->setEnabled(false);
    connect(m_stripSingleBtn, &ElaPushButton::clicked, this, &ExifPage::onStripSingleImage);
    stripActions->addWidget(m_stripSingleBtn);
    layout->addLayout(stripActions);

    m_singleStatusLabel = ui::label({}, 9, ui::Tone::Secondary, m_singleTab);
    layout->addWidget(m_singleStatusLabel);

    m_overviewLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_overviewLayout->setObjectName("exifOverviewLayout");
    m_overviewLayout->setSpacing(14);

    auto* previewCard = new QFrame(m_singleTab);
    ui::styleCard(previewCard);
    auto* previewLayout = new QVBoxLayout(previewCard);
    previewLayout->setContentsMargins(12, 12, 12, 12);
    previewLayout->setSpacing(8);

    m_previewImage = new QLabel(previewCard);
    m_previewImage->setObjectName("exifPreviewImage");
    m_previewImage->setAlignment(Qt::AlignCenter);
    m_previewImage->setFixedHeight(184);
    m_previewImage->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_previewImage->setStyleSheet("background: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    previewLayout->addWidget(m_previewImage);

    m_fileInfoLabel = ui::label({}, 9, ui::Tone::Secondary, previewCard);
    m_fileInfoLabel->setAlignment(Qt::AlignCenter);
    previewLayout->addWidget(m_fileInfoLabel);

    m_overviewLayout->addWidget(previewCard, 2, Qt::AlignTop);

    // Right Column: Privacy Risk & Metadata Cards
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(12);

    // 1. GPS Card
    m_gpsCard = new QFrame(m_singleTab);
    ui::styleCard(m_gpsCard);
    auto* gpsLayout = new QVBoxLayout(m_gpsCard);
    gpsLayout->setContentsMargins(14, 12, 14, 12);
    gpsLayout->setSpacing(6);

    m_gpsTitleLabel = ui::label({}, 11, ui::Tone::Primary, m_gpsCard);
    gpsLayout->addWidget(m_gpsTitleLabel);
    auto* gpsActions = new ElaFlowLayout(0, 8, 6);
    gpsActions->setIsAnimation(false);

    m_copyGpsBtn = new ElaPushButton(m_gpsCard);
    m_copyGpsBtn->setCursor(Qt::PointingHandCursor);
    m_copyGpsBtn->setVisible(false);
    connect(m_copyGpsBtn, &ElaPushButton::clicked, this, &ExifPage::onCopyGps);
    gpsActions->addWidget(m_copyGpsBtn);

    m_openMapBtn = new ElaPushButton(m_gpsCard);
    m_openMapBtn->setCursor(Qt::PointingHandCursor);
    m_openMapBtn->setVisible(false);
    connect(m_openMapBtn, &ElaPushButton::clicked, this, &ExifPage::onOpenMap);
    gpsActions->addWidget(m_openMapBtn);

    m_gpsCoordsLabel = ui::label({}, 10, ui::Tone::Secondary, m_gpsCard);
    gpsLayout->addWidget(m_gpsCoordsLabel);
    m_gpsAltitudeLabel = ui::label({}, 9, ui::Tone::Secondary, m_gpsCard);
    gpsLayout->addWidget(m_gpsAltitudeLabel);
    m_gpsTimeLabel = ui::label({}, 9, ui::Tone::Secondary, m_gpsCard);
    gpsLayout->addWidget(m_gpsTimeLabel);
    gpsLayout->addLayout(gpsActions);

    rightCol->addWidget(m_gpsCard);

    // 2. Camera Card
    m_cameraCard = new QFrame(m_singleTab);
    ui::styleCard(m_cameraCard);
    auto* cameraLayout = new QVBoxLayout(m_cameraCard);
    cameraLayout->setContentsMargins(14, 12, 14, 12);
    cameraLayout->setSpacing(6);

    m_cameraTitleLabel = ui::label({}, 11, ui::Tone::Primary, m_cameraCard);
    cameraLayout->addWidget(m_cameraTitleLabel);

    m_deviceLabel = ui::label({}, 10, ui::Tone::Secondary, m_cameraCard);
    cameraLayout->addWidget(m_deviceLabel);
    m_lensLabel = ui::label({}, 9, ui::Tone::Secondary, m_cameraCard);
    cameraLayout->addWidget(m_lensLabel);
    m_paramsLabel = ui::label({}, 9, ui::Tone::Secondary, m_cameraCard);
    cameraLayout->addWidget(m_paramsLabel);
    m_softwareLabel = ui::label({}, 9, ui::Tone::Secondary, m_cameraCard);
    cameraLayout->addWidget(m_softwareLabel);

    rightCol->addWidget(m_cameraCard);

    // 3. Timestamps Card
    m_timeCard = new QFrame(m_singleTab);
    ui::styleCard(m_timeCard);
    auto* timeLayout = new QVBoxLayout(m_timeCard);
    timeLayout->setContentsMargins(14, 12, 14, 12);
    timeLayout->setSpacing(6);

    m_timeTitleLabel = ui::label({}, 11, ui::Tone::Primary, m_timeCard);
    timeLayout->addWidget(m_timeTitleLabel);

    m_timeOriginalLabel = ui::label({}, 9, ui::Tone::Secondary, m_timeCard);
    timeLayout->addWidget(m_timeOriginalLabel);
    m_timeDigitizedLabel = ui::label({}, 9, ui::Tone::Secondary, m_timeCard);
    timeLayout->addWidget(m_timeDigitizedLabel);
    m_timeFileLabel = ui::label({}, 9, ui::Tone::Secondary, m_timeCard);
    timeLayout->addWidget(m_timeFileLabel);

    rightCol->addWidget(m_timeCard);

    for (auto* label : {m_fileInfoLabel, m_gpsTitleLabel, m_gpsCoordsLabel, m_gpsAltitudeLabel, m_gpsTimeLabel,
                        m_cameraTitleLabel, m_deviceLabel, m_lensLabel, m_paramsLabel, m_softwareLabel,
                        m_timeTitleLabel, m_timeOriginalLabel, m_timeDigitizedLabel, m_timeFileLabel,
                        m_singleStatusLabel}) {
        label->setWordWrap(true);
        label->setTextFormat(Qt::PlainText);
        auto policy = label->sizePolicy();
        policy.setHorizontalPolicy(QSizePolicy::Ignored);
        label->setSizePolicy(policy);
    }
    m_overviewLayout->addLayout(rightCol, 3);
    layout->addLayout(m_overviewLayout);

    // Raw Metadata Table
    m_rawToolsLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_rawToolsLayout->setSpacing(8);
    m_rawTableTitle = ui::label({}, 11, ui::Tone::Primary, m_singleTab);
    m_rawTableTitle->setWordWrap(true);
    m_rawToolsLayout->addWidget(m_rawTableTitle, 1);

    m_rawFilterEdit = new ElaLineEdit(m_singleTab);
    connect(m_rawFilterEdit, &ElaLineEdit::textChanged, this, &ExifPage::onFilterRawTags);
    m_rawToolsLayout->addWidget(m_rawFilterEdit);
    layout->addLayout(m_rawToolsLayout);

    m_rawTable = new QTableWidget(0, 2, m_singleTab);
    ui::styleTableWidget(m_rawTable);
    m_rawTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_rawTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_rawTable->setMinimumHeight(180);
    layout->addWidget(m_rawTable);

    m_tabWidget->addTab(m_singleTab, QString());
}

void ExifPage::setupBatchTab()
{
    m_batchTab = new QWidget(m_tabWidget);
    auto* layout = new QVBoxLayout(m_batchTab);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(12);

    auto* fileActions = new ElaFlowLayout(0, 8, 6);
    fileActions->setIsAnimation(false);

    m_addBatchBtn = new ElaPushButton(m_batchTab);
    m_addBatchBtn->setCursor(Qt::PointingHandCursor);
    connect(m_addBatchBtn, &ElaPushButton::clicked, this, &ExifPage::onAddBatchFiles);
    fileActions->addWidget(m_addBatchBtn);

    m_clearBatchBtn = new ElaPushButton(m_batchTab);
    m_clearBatchBtn->setEnabled(false);
    m_clearBatchBtn->setCursor(Qt::PointingHandCursor);
    connect(m_clearBatchBtn, &ElaPushButton::clicked, this, &ExifPage::onClearBatch);
    fileActions->addWidget(m_clearBatchBtn);
    layout->addLayout(fileActions);

    auto* destinationRow = new QHBoxLayout;
    destinationRow->setSpacing(8);
    m_batchOutputDirEdit = new ElaLineEdit(m_batchTab);
    m_batchOutputDirEdit->setObjectName("exifBatchOutputDirEdit");
    m_batchOutputDirEdit->setReadOnly(true);
    destinationRow->addWidget(m_batchOutputDirEdit, 1);

    m_browseBatchDirBtn = new ElaPushButton(m_batchTab);
    m_browseBatchDirBtn->setCursor(Qt::PointingHandCursor);
    connect(m_browseBatchDirBtn, &ElaPushButton::clicked, this, &ExifPage::onBrowseBatchDir);
    destinationRow->addWidget(m_browseBatchDirBtn);
    layout->addLayout(destinationRow);

    auto* batchActions = new ElaFlowLayout(0, 8, 6);
    batchActions->setIsAnimation(false);
    m_runBatchBtn = new ElaPushButton(m_batchTab);
    m_runBatchBtn->setObjectName("exifRunBatchBtn");
    m_runBatchBtn->setCursor(Qt::PointingHandCursor);
    ui::primaryButton(m_runBatchBtn);
    m_runBatchBtn->setEnabled(false);
    connect(m_runBatchBtn, &ElaPushButton::clicked, this, &ExifPage::onRunBatchStrip);
    batchActions->addWidget(m_runBatchBtn);
    layout->addLayout(batchActions);

    m_batchStatusLabel = ui::label({}, 9, ui::Tone::Secondary, m_batchTab);
    m_batchStatusLabel->setWordWrap(true);
    layout->addWidget(m_batchStatusLabel);

    m_batchTable = new QTableWidget(0, 7, m_batchTab);
    m_batchTable->setObjectName("exifBatchTable");
    ui::styleTableWidget(m_batchTable);
    m_batchTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_batchTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_batchTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_batchTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_batchTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_batchTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    m_batchTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
    m_batchTable->setMinimumHeight(280);
    layout->addWidget(m_batchTable);

    m_tabWidget->addTab(m_batchTab, QString());
}

void ExifPage::onBrowseSingleImage()
{
    QString filter = tr("Images (*.jpg *.jpeg *.png *.webp *.tif *.tiff);;All Files (*.*)");
    QString path = QFileDialog::getOpenFileName(this, tr("Select Image to Inspect"), QString(), filter);
    if (!path.isEmpty()) {
        onInspectPath(path);
    }
}

void ExifPage::onInspectPath(const QString& path)
{
    m_pathEdit->setText(path);
    m_currentMeta = ExifEngine::parse(path);
    displayMetadata(m_currentMeta);
}

void ExifPage::displayMetadata(const ExifMetadata& meta)
{
    m_stripSingleBtn->setEnabled(meta.isValid);
    m_singleStatusLabel->clear();

    // Preview image (scaled on decode to avoid loading huge full-resolution bitmaps)
    QImageReader reader(meta.filePath);
    reader.setAutoTransform(true);
    constexpr QSize maxPreviewSize(220, 176);
    const QSize imgSize = reader.size();
    if (imgSize.isValid()) {
        QSize targetSize = imgSize;
        if (targetSize.width() > maxPreviewSize.width() || targetSize.height() > maxPreviewSize.height()) {
            targetSize.scale(maxPreviewSize, Qt::KeepAspectRatio);
        }
        reader.setScaledSize(targetSize);
    }
    const QImage previewImg = reader.read();
    if (!previewImg.isNull()) {
        QPixmap pix = QPixmap::fromImage(previewImg);
        if (pix.width() > maxPreviewSize.width() || pix.height() > maxPreviewSize.height()) {
            pix = pix.scaled(maxPreviewSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        m_previewImage->setPixmap(pix);
    } else {
        m_previewImage->setPixmap(QPixmap());
        m_previewImage->setText(tr("No Preview Available"));
    }

    updateMetadataCards(meta);

    // Populate Raw Table
    m_rawFilterEdit->clear();
    onFilterRawTags(QString());
}

void ExifPage::updateMetadataCards(const ExifMetadata& meta)
{
    m_fileInfoLabel->setText(QString("%1 | %2 x %3 | %4")
        .arg(meta.fileFormat)
        .arg(meta.width)
        .arg(meta.height)
        .arg(formatBytes(meta.fileSizeBytes)));

    // GPS Card
    if (meta.gps.hasGps) {
        m_gpsTitleLabel->setText(tr("⚠️ GPS Geolocation Detected (Privacy Risk)"));
        ui::setTone(m_gpsTitleLabel, ui::Tone::Danger);
        m_gpsCoordsLabel->setText(tr("Coordinates: %1").arg(meta.gps.formattedCoordinates()));
        m_gpsAltitudeLabel->setText(meta.gps.hasAltitude ? tr("Altitude: %1 m").arg(meta.gps.altitude, 0, 'f', 1) : tr("Altitude: N/A"));
        m_gpsTimeLabel->setText(meta.gps.timestamp.isEmpty() ? tr("GPS Time: N/A") : tr("GPS Time: %1").arg(meta.gps.timestamp));
        m_copyGpsBtn->setVisible(true);
        m_openMapBtn->setVisible(true);
    } else {
        m_gpsTitleLabel->setText(tr("🛡️ No GPS Geolocation (Clean)"));
        ui::setTone(m_gpsTitleLabel, ui::Tone::Success);
        m_gpsCoordsLabel->setText(tr("No location coordinates found in this image."));
        m_gpsAltitudeLabel->clear();
        m_gpsTimeLabel->clear();
        m_copyGpsBtn->setVisible(false);
        m_openMapBtn->setVisible(false);
    }

    // Camera Card
    QString dev = meta.camera.deviceDescription();
    m_deviceLabel->setText(dev.isEmpty() ? tr("Device: Unknown") : tr("Device: %1").arg(dev));
    m_lensLabel->setText(meta.camera.lensModel.isEmpty() ? tr("Lens: Unknown") : tr("Lens: %1").arg(meta.camera.lensModel));

    QStringList params;
    if (!meta.camera.exposureTime.isEmpty()) params.append(meta.camera.exposureTime);
    if (!meta.camera.fNumber.isEmpty()) params.append(meta.camera.fNumber);
    if (!meta.camera.iso.isEmpty()) params.append(meta.camera.iso);
    if (!meta.camera.focalLength.isEmpty()) params.append(meta.camera.focalLength);
    m_paramsLabel->setText(params.isEmpty() ? tr("Shooting Parameters: N/A") : tr("Parameters: %1").arg(params.join(" | ")));
    m_softwareLabel->setText(meta.camera.software.isEmpty() ? tr("Software: N/A") : tr("Software: %1").arg(meta.camera.software));

    // Timestamps Card
    m_timeOriginalLabel->setText(meta.timestamps.dateTimeOriginal.isEmpty() ? tr("Original Captured: N/A") : tr("Original Captured: %1").arg(meta.timestamps.dateTimeOriginal));
    m_timeDigitizedLabel->setText(meta.timestamps.dateTimeDigitized.isEmpty() ? tr("Digitized Time: N/A") : tr("Digitized Time: %1").arg(meta.timestamps.dateTimeDigitized));
    m_timeFileLabel->setText(meta.timestamps.dateTime.isEmpty() ? tr("Modified Time: N/A") : tr("Modified Time: %1").arg(meta.timestamps.dateTime));
}

void ExifPage::onFilterRawTags(const QString& keyword)
{
    m_rawTable->setRowCount(0);
    QString kw = keyword.trimmed().toLower();

    for (auto it = m_currentMeta.rawTags.constBegin(); it != m_currentMeta.rawTags.constEnd(); ++it) {
        if (!kw.isEmpty() && !it.key().toLower().contains(kw) && !it.value().toLower().contains(kw)) {
            continue;
        }
        int r = m_rawTable->rowCount();
        m_rawTable->insertRow(r);
        auto* kItem = new QTableWidgetItem(it.key());
        kItem->setFont(QFont("Consolas", 9, QFont::Bold));
        m_rawTable->setItem(r, 0, kItem);
        m_rawTable->setItem(r, 1, new QTableWidgetItem(it.value()));
    }
}

void ExifPage::onCopyGps()
{
    if (m_currentMeta.gps.hasGps) {
        QGuiApplication::clipboard()->setText(m_currentMeta.gps.formattedCoordinates());
        m_copyGpsBtn->setText(tr("Copied!"));
        QTimer::singleShot(1200, m_copyGpsBtn, [btn = m_copyGpsBtn]() {
            if (btn) btn->setText(tr("Copy Coordinates"));
        });
    }
}

void ExifPage::onOpenMap()
{
    if (m_currentMeta.gps.hasGps) {
        QDesktopServices::openUrl(QUrl(m_currentMeta.gps.mapsUrl()));
    }
}

void ExifPage::onStripSingleImage()
{
    if (m_currentMeta.filePath.isEmpty()) return;

    QFileInfo fi(m_currentMeta.filePath);
    QString defaultOut = fi.dir().filePath(fi.completeBaseName() + "_clean." + fi.suffix());

    QString filter = QString("Images (*.%1);;All Files (*.*)").arg(fi.suffix());
    QString savePath = QFileDialog::getSaveFileName(this, tr("Save Clean Image (Privacy Stripped)"), defaultOut, filter,
                                                   nullptr, QFileDialog::DontConfirmOverwrite);
    if (savePath.isEmpty()) return;

    StripResult res = ExifEngine::strip(m_currentMeta.filePath, savePath);
    if (res.success) {
        qint64 diff = res.originalBytes - res.strippedBytes;
        m_singleStatusLabel->setText(tr("Successfully stripped metadata! Saved to: %1 (Saved %2)").arg(QFileInfo(savePath).fileName(), formatBytes(diff)));
        ui::setTone(m_singleStatusLabel, ui::Tone::Success);
    } else {
        m_singleStatusLabel->setText(tr("Strip failed: %1").arg(res.errorMessage));
        ui::setTone(m_singleStatusLabel, ui::Tone::Danger);
    }
}

void ExifPage::onAddBatchFiles()
{
    QString filter = tr("Images (*.jpg *.jpeg *.png *.webp *.tif *.tiff);;All Files (*.*)");
    addBatchFiles(QFileDialog::getOpenFileNames(this, tr("Select Images for Batch Stripping"), QString(), filter));
}

void ExifPage::addBatchFiles(const QStringList& paths)
{
    if (paths.isEmpty()) return;
    for (const auto& p : paths) {
        if (!p.isEmpty() && !m_batchFilePaths.contains(p)) {
            m_batchFilePaths.append(p);
            ExifMetadata m = ExifEngine::parse(p);
            int r = m_batchTable->rowCount();
            m_batchTable->insertRow(r);
            m_batchTable->setItem(r, 0, new QTableWidgetItem(QString::number(r + 1)));
            m_batchTable->setItem(r, 1, new QTableWidgetItem(QFileInfo(p).fileName()));
            m_batchTable->setItem(r, 2, new QTableWidgetItem(m.fileFormat));
            m_batchTable->setItem(r, 3, new QTableWidgetItem(formatBytes(m.fileSizeBytes)));
            m_batchTable->setItem(r, 4, new QTableWidgetItem(m.gps.hasGps ? tr("⚠️ GPS Found") : tr("Clean")));
            m_batchTable->setItem(r, 5, new QTableWidgetItem(m.camera.deviceDescription().isEmpty() ? "-" : m.camera.deviceDescription()));
            m_batchTable->setItem(r, 6, new QTableWidgetItem(tr("Ready")));
            m_batchRows.append({m.gps.hasGps, BatchRowState::Status::Ready, 0});
            m_batchLastSuccessCount = -1;
        }
    }
    m_clearBatchBtn->setEnabled(!m_batchFilePaths.isEmpty());
    m_runBatchBtn->setEnabled(!m_batchFilePaths.isEmpty());
    m_batchStatusLabel->setText(tr("%1 images loaded in queue.").arg(m_batchFilePaths.size()));
}

void ExifPage::onClearBatch()
{
    m_batchFilePaths.clear();
    m_batchRows.clear();
    m_batchLastSuccessCount = -1;
    m_batchTable->setRowCount(0);
    m_clearBatchBtn->setEnabled(false);
    m_runBatchBtn->setEnabled(false);
    m_batchStatusLabel->clear();
}

void ExifPage::onBrowseBatchDir()
{
    QString dir = QFileDialog::getExistingDirectory(this, tr("Choose Batch Output Directory"));
    if (!dir.isEmpty()) {
        m_batchOutputDirEdit->setText(dir);
    }
}

void ExifPage::onRunBatchStrip()
{
    if (m_batchFilePaths.isEmpty()) return;

    const auto results = ExifEngine::batchStrip(m_batchFilePaths, m_batchOutputDirEdit->text().trimmed());
    int count = 0;
    for (int r = 0; r < results.size(); ++r) {
        const auto& res = results.at(r);
        if (res.success) {
            count++;
            const qint64 saved = res.originalBytes - res.strippedBytes;
            if (r < m_batchRows.size()) {
                m_batchRows[r].status = BatchRowState::Status::Stripped;
                m_batchRows[r].savedBytes = saved;
            }
            auto* status = new QTableWidgetItem(tr("Stripped (%1)").arg(formatBytes(saved)));
            status->setToolTip(res.outputPath);
            m_batchTable->setItem(r, 6, status);
        } else {
            if (r < m_batchRows.size()) {
                m_batchRows[r].status = BatchRowState::Status::Failed;
                m_batchRows[r].savedBytes = 0;
            }
            auto* status = new QTableWidgetItem(tr("Failed"));
            status->setToolTip(res.errorMessage);
            m_batchTable->setItem(r, 6, status);
        }
    }
    m_batchLastSuccessCount = count;
    m_batchStatusLabel->setText(tr("Batch complete! Successfully stripped %1 / %2 images.").arg(count).arg(m_batchFilePaths.size()));
    ui::setTone(m_batchStatusLabel, count == results.size() ? ui::Tone::Success : ui::Tone::Danger);
}

void ExifPage::retranslateUi()
{
    m_title->setText(tr("Image Metadata"));
    m_hint->setText(tr("Inspect camera data, dates, and location. Remove metadata before sharing."));

    m_tabWidget->setTabText(0, tr("Single Image"));
    m_tabWidget->setTabText(1, tr("Batch Cleanup"));

    m_pathEdit->setPlaceholderText(tr("Select or drag & drop an image to inspect (JPEG, PNG, WebP, TIFF)..."));
    m_browseBtn->setText(tr("Browse..."));

    m_cameraTitleLabel->setText(tr("📷 Device & Shooting Specifications"));
    m_timeTitleLabel->setText(tr("🕒 Capture & Modification Timestamps"));
    ui::setButtonText(m_stripSingleBtn, tr("⚡ Losslessly Strip Privacy Metadata & Save As..."));
    m_copyGpsBtn->setText(tr("Copy Coordinates"));
    m_openMapBtn->setText(tr("View on Map"));

    m_rawTableTitle->setText(tr("Full Raw Metadata Tags:"));
    m_rawFilterEdit->setPlaceholderText(tr("Filter metadata tags..."));
    m_rawTable->setHorizontalHeaderLabels({tr("Tag Name"), tr("Tag Value")});

    // Batch Tab
    m_addBatchBtn->setText(tr("Add Images..."));
    m_clearBatchBtn->setText(tr("Clear List"));
    m_batchOutputDirEdit->setPlaceholderText(tr("Default: Same folder with _clean suffix"));
    m_browseBatchDirBtn->setText(tr("Choose Output Dir..."));
    m_runBatchBtn->setText(tr("🚀 Strip All Privacy Metadata Now"));
    m_batchTable->setHorizontalHeaderLabels({tr("#"), tr("File Name"), tr("Format"), tr("Size"), tr("GPS Privacy"), tr("Device Model"), tr("Status")});

    if (m_currentMeta.isValid) {
        updateMetadataCards(m_currentMeta);
        if (m_previewImage->pixmap().isNull()) {
            m_previewImage->setText(tr("No Preview Available"));
        }
    } else {
        m_previewImage->setText(tr("Drag & Drop Image Here"));
        m_fileInfoLabel->setText(tr("No image loaded"));
        m_gpsTitleLabel->setText(tr("GPS Geolocation"));
        m_gpsCoordsLabel->setText(tr("No location coordinates found."));
        m_deviceLabel->setText(tr("Device: -"));
        m_lensLabel->setText(tr("Lens: -"));
        m_paramsLabel->setText(tr("Parameters: -"));
        m_softwareLabel->setText(tr("Software: -"));
        m_timeOriginalLabel->setText(tr("Original Captured: -"));
        m_timeDigitizedLabel->setText(tr("Digitized Time: -"));
        m_timeFileLabel->setText(tr("Modified Time: -"));
    }

    for (int r = 0; r < m_batchRows.size() && r < m_batchTable->rowCount(); ++r) {
        const auto& row = m_batchRows.at(r);
        if (auto* gpsItem = m_batchTable->item(r, 4)) {
            gpsItem->setText(row.hasGps ? tr("⚠️ GPS Found") : tr("Clean"));
        }
        if (auto* statusItem = m_batchTable->item(r, 6)) {
            switch (row.status) {
            case BatchRowState::Status::Ready:
                statusItem->setText(tr("Ready"));
                break;
            case BatchRowState::Status::Stripped:
                statusItem->setText(tr("Stripped (%1)").arg(formatBytes(row.savedBytes)));
                break;
            case BatchRowState::Status::Failed:
                statusItem->setText(tr("Failed"));
                break;
            }
        }
    }
    if (!m_batchFilePaths.isEmpty()) {
        if (m_batchLastSuccessCount >= 0) {
            m_batchStatusLabel->setText(tr("Batch complete! Successfully stripped %1 / %2 images.")
                                            .arg(m_batchLastSuccessCount)
                                            .arg(m_batchFilePaths.size()));
        } else {
            m_batchStatusLabel->setText(tr("%1 images loaded in queue.").arg(m_batchFilePaths.size()));
        }
    }
}

} // namespace exif_tool
