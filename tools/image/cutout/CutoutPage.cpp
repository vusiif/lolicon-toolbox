#include "CutoutPage.h"
#include "ImageIoHelpers.h"
#include "ImagePreviewHelpers.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaSlider.h>
#include <ElaFlowLayout.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QColorDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>
#include <QCheckBox>
#include <QtConcurrentRun>

namespace cutout {

class CutoutCanvas : public QWidget {
    Q_OBJECT
public:
    explicit CutoutCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(240);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setCursor(Qt::CrossCursor);
        ui::onThemeChanged(this, [this] { update(); });
    }

    void setImage(const QImage& img) {
        m_image = img;
        update();
    }

    const QImage& image() const { return m_image; }

signals:
    void canvasClicked(const QPoint& imgPoint);

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (m_image.isNull() || event->button() != Qt::LeftButton) return;

        QRect targetRect = calculateTargetRect();
        if (targetRect.contains(event->pos())) {
            double scaleX = static_cast<double>(m_image.width()) / targetRect.width();
            double scaleY = static_cast<double>(m_image.height()) / targetRect.height();
            int imgX = std::clamp(static_cast<int>((event->pos().x() - targetRect.x()) * scaleX), 0, m_image.width() - 1);
            int imgY = std::clamp(static_cast<int>((event->pos().y() - targetRect.y()) * scaleY), 0, m_image.height() - 1);
            emit canvasClicked(QPoint(imgX, imgY));
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const QRect r = rect();
        p.save();
        p.setClipPath(image_common::previewFramePath(r));
        image_common::paintCheckerboard(p, r, 12);

        if (m_image.isNull()) {
            p.setPen(ui::activePalette().textSecondary);
            p.drawText(r.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                       tr("Drag & drop an image here, or click Open Image\nClick on the background to sample color / set magic wand seed"));
        } else {
            QRect targetRect = calculateTargetRect();
            p.drawImage(targetRect, m_image);
        }
        p.restore();

        image_common::paintPreviewFrame(p, r, /*fillWell=*/false, /*useStrongBorder=*/false);
    }

private:
    QRect calculateTargetRect() const {
        if (m_image.isNull()) return rect();
        QSize scaled = m_image.size().scaled(size().shrunkBy(QMargins(8, 8, 8, 8)), Qt::KeepAspectRatio);
        int x = (width() - scaled.width()) / 2;
        int y = (height() - scaled.height()) / 2;
        return QRect(x, y, scaled.width(), scaled.height());
    }

    QImage m_image;
};

CutoutPage::CutoutPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("cutoutPage");
    setAcceptDrops(true);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(scroll);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    if (auto* viewport = scroll->viewport()) viewport->setAutoFillBackground(false);

    setupUI(content);
    ui::onThemeChanged(this, [this] { updateSwatches(); });
    retranslate();

    m_debounceTimer = new QTimer(this);
    m_debounceTimer->setSingleShot(true);
    m_debounceTimer->setInterval(100);
    connect(m_debounceTimer, &QTimer::timeout, this, &CutoutPage::processCutout);

    m_processWatcher = new QFutureWatcher<CutoutResult>(this);
    connect(m_processWatcher, &QFutureWatcher<CutoutResult>::finished, this, [this] {
        if (m_pendingRevision != m_processRevision) {
            return;
        }
        const auto res = m_processWatcher->result();
        if (res.resultImage.isNull() && res.summary == QLatin1String("Cancelled")) {
            return;
        }
        m_lastResult = res;
        m_lastWidth = m_sourceImage.width();
        m_lastHeight = m_sourceImage.height();
        m_hasResult = true;
        m_resultImage = res.resultImage;
        if (m_canvas) {
            m_canvas->setImage(m_resultImage);
        }
        updateStatLabel();
    });

    // Create a demo sample image with white background and colored circles
    QImage demo(400, 300, QImage::Format_ARGB32);
    demo.fill(Qt::white);
    {
        QPainter p(&demo);
        p.setRenderHint(QPainter::Antialiasing);
        // Outer blue circle
        p.setBrush(QColor(67, 142, 219));
        p.setPen(Qt::NoPen);
        p.drawEllipse(QPoint(200, 150), 90, 90);
        // Inner white circle (to test magic wand protection!)
        p.setBrush(Qt::white);
        p.drawEllipse(QPoint(200, 150), 40, 40);
        // Center red dot
        p.setBrush(QColor(217, 30, 24));
        p.drawEllipse(QPoint(200, 150), 18, 18);
    }
    m_sourceImage = demo;
    processCutout();
}

CutoutPage::~CutoutPage() {
    if (m_debounceTimer) {
        m_debounceTimer->stop();
    }
    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_relaxed);
    }
    if (m_processWatcher) {
        m_processWatcher->disconnect(this);
        if (m_processWatcher->isRunning()) {
            m_processWatcher->waitForFinished();
        }
    }
}

void CutoutPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        updateStatLabel();
    }
}

void CutoutPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    if (m_workspaceLayout) {
        m_workspaceLayout->setDirection(event->size().width() >= 840
            ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    }
}

void CutoutPage::retranslate() {
    m_title->setText(tr("Smart Cutout & Chroma Key"));
    m_hint->setText(tr("Local offline background cutout, green/blue screen chroma keying, connected magic wand, edge feathering, and ID photo background replacement."));

    if (m_openBtn) m_openBtn->setText(tr("📂 Open Image..."));
    if (m_saveBtn) m_saveBtn->setText(tr("💾 Save PNG..."));
    if (m_copyBtn) m_copyBtn->setText(tr("📋 Copy to Clipboard"));
    if (m_presetsLabel) m_presetsLabel->setText(tr("Presets:"));

    if (m_pWhiteBtn) m_pWhiteBtn->setText(tr("White to Transparent"));
    if (m_pIdBlueBtn) m_pIdBlueBtn->setText(tr("ID to Blue"));
    if (m_pIdRedBtn) m_pIdRedBtn->setText(tr("ID to Red"));
    if (m_pGreenBtn) m_pGreenBtn->setText(tr("Green Screen"));

    if (m_modeLabel) m_modeLabel->setText(tr("Cutout Mode:"));
    if (m_modeCombo) {
        const int cur = m_modeCombo->currentIndex();
        m_modeCombo->blockSignals(true);
        m_modeCombo->clear();
        m_modeCombo->addItem(tr("Magic Wand (Connected Flood Fill)"), static_cast<int>(CutoutMode::ConnectedFloodFill));
        m_modeCombo->addItem(tr("Global Chroma Key"), static_cast<int>(CutoutMode::GlobalChroma));
        m_modeCombo->setCurrentIndex(cur >= 0 ? cur : 0);
        m_modeCombo->blockSignals(false);
    }

    if (m_keyColorLabel) m_keyColorLabel->setText(tr("Key Color to Remove:"));
    if (m_pickKeyBtn) m_pickKeyBtn->setText(tr("Pick Color..."));

    if (m_metricLabel) m_metricLabel->setText(tr("Metric:"));
    if (m_metricCombo) {
        const int cur = m_metricCombo->currentIndex();
        m_metricCombo->blockSignals(true);
        m_metricCombo->clear();
        m_metricCombo->addItem(tr("CIELAB (Perceptual ΔE)"), static_cast<int>(ColorMetric::CieLab));
        m_metricCombo->addItem(tr("Weighted RGB"), static_cast<int>(ColorMetric::PerceptualRgb));
        m_metricCombo->addItem(tr("Euclidean RGB"), static_cast<int>(ColorMetric::EuclideanRgb));
        m_metricCombo->setCurrentIndex(cur >= 0 ? cur : 0);
        m_metricCombo->blockSignals(false);
    }

    if (m_toleranceLabel) m_toleranceLabel->setText(tr("Tolerance:"));
    if (m_featherLabel) m_featherLabel->setText(tr("Feathering (Edge Smooth):"));
    if (m_featherValLabel && m_featherSlider) {
        m_featherValLabel->setText(tr("%1 px").arg(m_featherSlider->value()));
    }

    if (m_bgReplacementLabel) m_bgReplacementLabel->setText(tr("Replace BG with:"));
    if (m_bgReplacementCombo) {
        const int cur = m_bgReplacementCombo->currentIndex();
        m_bgReplacementCombo->blockSignals(true);
        m_bgReplacementCombo->clear();
        m_bgReplacementCombo->addItem(tr("Transparent"), "transparent");
        m_bgReplacementCombo->addItem(tr("ID Photo Blue (#438EDB)"), "#438EDB");
        m_bgReplacementCombo->addItem(tr("ID Photo Red (#D91E18)"), "#D91E18");
        m_bgReplacementCombo->addItem(tr("Solid White (#FFFFFF)"), "#FFFFFF");
        m_bgReplacementCombo->addItem(tr("Custom Color..."), "custom");
        m_bgReplacementCombo->setCurrentIndex(cur >= 0 ? cur : 0);
        m_bgReplacementCombo->blockSignals(false);
    }

    if (m_invertCheck) m_invertCheck->setText(tr("Invert Mask"));
    if (m_cvsHeaderLabel) m_cvsHeaderLabel->setText(tr("Interactive Cutout Preview (Click on canvas to sample key color & set seed):"));
}

void CutoutPage::setupUI(QWidget* content) {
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

    m_workspaceLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_workspaceLayout->setObjectName("cutoutWorkspace");
    m_workspaceLayout->setSpacing(14);
    contentLayout->addLayout(m_workspaceLayout, 1);

    auto* canvasCard = new QFrame(content);
    ui::styleCard(canvasCard);
    auto* cvsLayout = new QVBoxLayout(canvasCard);
    cvsLayout->setContentsMargins(14, 12, 14, 12);
    cvsLayout->setSpacing(8);
    m_workspaceLayout->addWidget(canvasCard, 5);

    auto* fileRow = new ElaFlowLayout(0, 8, 8);
    fileRow->setIsAnimation(false);
    m_openBtn = new ElaPushButton({}, canvasCard);
    connect(m_openBtn, &ElaPushButton::clicked, this, &CutoutPage::openImage);
    fileRow->addWidget(m_openBtn);

    m_saveBtn = new ElaPushButton({}, canvasCard);
    ui::primaryButton(m_saveBtn);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &CutoutPage::saveImage);
    fileRow->addWidget(m_saveBtn);

    m_copyBtn = new ElaPushButton({}, canvasCard);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &CutoutPage::copyToClipboard);
    fileRow->addWidget(m_copyBtn);
    cvsLayout->addLayout(fileRow);

    m_cvsHeaderLabel = ui::label({}, 10, ui::Tone::Primary, canvasCard);
    m_cvsHeaderLabel->setWordWrap(true);
    cvsLayout->addWidget(m_cvsHeaderLabel);

    m_canvas = new CutoutCanvas(canvasCard);
    m_canvas->setObjectName("cutoutCanvas");
    connect(m_canvas, &CutoutCanvas::canvasClicked, this, &CutoutPage::onCanvasClicked);
    cvsLayout->addWidget(m_canvas, 1);

    m_statLabel = ui::label({}, 9, ui::Tone::Secondary, canvasCard);
    m_statLabel->setWordWrap(true);
    cvsLayout->addWidget(m_statLabel);

    auto* ctrlCard = new QFrame(content);
    ui::styleCard(ctrlCard);
    auto* ctrlLayout = new QVBoxLayout(ctrlCard);
    ctrlLayout->setContentsMargins(14, 12, 14, 12);
    ctrlLayout->setSpacing(12);
    m_workspaceLayout->addWidget(ctrlCard, 4, Qt::AlignTop);

    m_presetsLabel = ui::label({}, 11, ui::Tone::Primary, ctrlCard);
    ctrlLayout->addWidget(m_presetsLabel);
    auto* presetRow = new ElaFlowLayout(0, 8, 6);
    presetRow->setIsAnimation(false);

    m_pWhiteBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pWhiteBtn, &ElaPushButton::clicked, this, [this] { applyPreset("white_trans"); });
    presetRow->addWidget(m_pWhiteBtn);

    m_pIdBlueBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pIdBlueBtn, &ElaPushButton::clicked, this, [this] { applyPreset("id_blue"); });
    presetRow->addWidget(m_pIdBlueBtn);

    m_pIdRedBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pIdRedBtn, &ElaPushButton::clicked, this, [this] { applyPreset("id_red"); });
    presetRow->addWidget(m_pIdRedBtn);

    m_pGreenBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pGreenBtn, &ElaPushButton::clicked, this, [this] { applyPreset("green_screen"); });
    presetRow->addWidget(m_pGreenBtn);
    ctrlLayout->addLayout(presetRow);

    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(10);
    m_modeLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    m_modeCombo = new ElaComboBox(ctrlCard);
    connect(m_modeCombo, &ElaComboBox::currentIndexChanged, this, &CutoutPage::processCutout);
    form->addRow(m_modeLabel, m_modeCombo);

    m_keyColorLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    auto* keyColorRow = new QHBoxLayout;

    m_keyColorBox = new QFrame(ctrlCard);
    m_keyColorBox->setFixedSize(28, 28);
    image_common::applyColorSwatchStyle(m_keyColorBox, m_keyColor);
    keyColorRow->addWidget(m_keyColorBox);

    m_pickKeyBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pickKeyBtn, &ElaPushButton::clicked, this, &CutoutPage::pickKeyColor);
    keyColorRow->addWidget(m_pickKeyBtn);
    keyColorRow->addStretch();
    form->addRow(m_keyColorLabel, keyColorRow);

    m_metricLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    m_metricCombo = new ElaComboBox(ctrlCard);
    connect(m_metricCombo, &ElaComboBox::currentIndexChanged, this, &CutoutPage::processCutout);
    form->addRow(m_metricLabel, m_metricCombo);

    m_toleranceLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    auto* toleranceRow = new QHBoxLayout;
    m_toleranceSlider = new ElaSlider(Qt::Horizontal, ctrlCard);
    m_toleranceSlider->setRange(0, 100);
    m_toleranceSlider->setValue(25);
    m_toleranceValLabel = ui::label("25", 10, ui::Tone::Secondary, ctrlCard);
    m_toleranceValLabel->setMinimumWidth(m_toleranceValLabel->fontMetrics().horizontalAdvance("100"));
    connect(m_toleranceSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_toleranceValLabel->setText(QString::number(v));
        scheduleCutout();
    });
    toleranceRow->addWidget(m_toleranceSlider, 1);
    toleranceRow->addWidget(m_toleranceValLabel);
    form->addRow(m_toleranceLabel, toleranceRow);

    m_featherLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    auto* featherRow = new QHBoxLayout;
    m_featherSlider = new ElaSlider(Qt::Horizontal, ctrlCard);
    m_featherSlider->setRange(0, 10);
    m_featherSlider->setValue(2);
    m_featherValLabel = ui::label(tr("%1 px").arg(2), 10, ui::Tone::Secondary, ctrlCard);
    m_featherValLabel->setMinimumWidth(m_featherValLabel->fontMetrics().horizontalAdvance(tr("%1 px").arg(10)));
    connect(m_featherSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_featherValLabel->setText(tr("%1 px").arg(v));
        scheduleCutout();
    });
    featherRow->addWidget(m_featherSlider, 1);
    featherRow->addWidget(m_featherValLabel);
    form->addRow(m_featherLabel, featherRow);

    m_bgReplacementLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    auto* replacementRow = new QHBoxLayout;
    m_bgReplacementCombo = new ElaComboBox(ctrlCard);
    connect(m_bgReplacementCombo, &ElaComboBox::currentIndexChanged, this, [this](int index) {
        QString data = m_bgReplacementCombo->currentData().toString();
        if (data == "custom") {
            pickBgColor();
            return;
        }
        m_lastBgIndex = index;
        if (data == "transparent") {
            m_replacementColor = Qt::transparent;
        } else {
            m_replacementColor = QColor(data);
        }
        updateSwatches();
        processCutout();
    });
    replacementRow->addWidget(m_bgReplacementCombo, 1);

    m_bgColorBox = new QFrame(ctrlCard);
    m_bgColorBox->setFixedSize(24, 24);
    image_common::applyColorSwatchStyle(m_bgColorBox, m_replacementColor);
    replacementRow->addWidget(m_bgColorBox);
    form->addRow(m_bgReplacementLabel, replacementRow);

    m_invertCheck = new QCheckBox({}, ctrlCard);
    connect(m_invertCheck, &QCheckBox::toggled, this, &CutoutPage::processCutout);
    form->addRow(m_invertCheck);
    ctrlLayout->addLayout(form);
}

void CutoutPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void CutoutPage::loadImageFromPath(const QString& path) {
    if (path.isEmpty()) return;
    QString err;
    QImage img = image_common::loadImageWithCap(path, &err);
    if (!img.isNull()) {
        m_sourceImage = img;
        m_seedPoint = QPoint(0, 0);
        m_keyColor = m_sourceImage.pixelColor(0, 0);
        updateSwatches();
        processCutout();
    } else if (!err.isEmpty() && m_statLabel) {
        m_statLabel->setText(tr("Failed to load image: %1").arg(err));
    }
}

void CutoutPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    loadImageFromPath(urls.first().toLocalFile());
}

void CutoutPage::openImage() {
    QString path = QFileDialog::getOpenFileName(this, tr("Open Image for Cutout"), "", tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
    if (path.isEmpty()) return;

    loadImageFromPath(path);
}

void CutoutPage::saveImage() {
    if (m_resultImage.isNull()) return;

    QString path = QFileDialog::getSaveFileName(
        this, tr("Save Cutout Image"), "cutout_result.png",
        tr("PNG Image (*.png);;JPEG Image (*.jpg)"), nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty()) return;

    switch (image_common::saveImageNewOnly(m_resultImage, path)) {
    case image_common::SaveStatus::AlreadyExists:
        if (m_statLabel) {
            m_statLabel->setText(tr("File already exists. Aborted to avoid accidental overwrite: %1").arg(path));
        }
        break;
    case image_common::SaveStatus::Saved:
        if (m_statLabel) {
            m_statLabel->setText(tr("Saved successfully to: %1").arg(path));
        }
        break;
    case image_common::SaveStatus::Failed:
        if (m_statLabel) {
            m_statLabel->setText(tr("Failed to save image: %1").arg(path));
        }
        break;
    }
}

void CutoutPage::copyToClipboard() {
    if (!m_resultImage.isNull()) {
        qApp->clipboard()->setImage(m_resultImage);
    }
}

void CutoutPage::onCanvasClicked(const QPoint& pt) {
    if (!m_sourceImage.rect().contains(pt)) return;
    m_seedPoint = pt;
    m_keyColor = m_sourceImage.pixelColor(pt);
    updateSwatches();
    processCutout();
}

void CutoutPage::pickKeyColor() {
    QColor c = QColorDialog::getColor(m_keyColor, this, tr("Select Key Color to Remove"));
    if (c.isValid()) {
        m_keyColor = c;
        updateSwatches();
        processCutout();
    }
}

void CutoutPage::pickBgColor() {
    const QColor initial = (m_replacementColor.alpha() > 0) ? m_replacementColor : QColor(Qt::blue);
    QColor c = QColorDialog::getColor(initial, this, tr("Select Background Replacement Color"));
    if (c.isValid()) {
        m_replacementColor = c;
        m_lastBgIndex = m_bgReplacementCombo->currentIndex();
        updateSwatches();
        processCutout();
    } else if (m_bgReplacementCombo) {
        const QSignalBlocker blocker(m_bgReplacementCombo);
        m_bgReplacementCombo->setCurrentIndex(m_lastBgIndex);
    }
}

void CutoutPage::updateSwatches() {
    image_common::applyColorSwatchStyle(m_keyColorBox, m_keyColor);
    image_common::applyColorSwatchStyle(m_bgColorBox, m_replacementColor);
}

void CutoutPage::updateStatLabel() {
    if (!m_statLabel) return;
    if (m_processWatcher && m_processWatcher->isRunning()) {
        m_statLabel->setText(tr("Processing cutout..."));
        return;
    }
    if (!m_hasResult) return;
    if (!m_lastResult.resultImage.isNull() && m_lastWidth > 0 && m_lastHeight > 0) {
        m_statLabel->setText(tr("Removed %1 pixels (%2%) from %3x%4 image")
                                 .arg(m_lastResult.removedPixels)
                                 .arg(QString::number(m_lastResult.removedPercentage, 'f', 1))
                                 .arg(m_lastWidth)
                                 .arg(m_lastHeight));
    } else {
        m_statLabel->setText(m_lastResult.summary);
    }
}

void CutoutPage::applyPreset(const QString& presetName) {
    const QSignalBlocker blockTol(m_toleranceSlider);
    const QSignalBlocker blockFeather(m_featherSlider);
    const QSignalBlocker blockBg(m_bgReplacementCombo);
    const QSignalBlocker blockMode(m_modeCombo);

    if (presetName == "white_trans") {
        m_keyColor = Qt::white;
        m_replacementColor = Qt::transparent;
        m_toleranceSlider->setValue(25);
        m_featherSlider->setValue(2);
        m_bgReplacementCombo->setCurrentIndex(0);
    } else if (presetName == "id_blue") {
        m_keyColor = Qt::white;
        m_replacementColor = QColor("#438EDB");
        m_toleranceSlider->setValue(28);
        m_featherSlider->setValue(2);
        m_bgReplacementCombo->setCurrentIndex(1);
    } else if (presetName == "id_red") {
        m_keyColor = Qt::white;
        m_replacementColor = QColor("#D91E18");
        m_toleranceSlider->setValue(28);
        m_featherSlider->setValue(2);
        m_bgReplacementCombo->setCurrentIndex(2);
    } else if (presetName == "green_screen") {
        m_keyColor = QColor(0, 255, 0);
        m_replacementColor = Qt::transparent;
        m_modeCombo->setCurrentIndex(1); // Global chroma
        m_toleranceSlider->setValue(35);
        m_featherSlider->setValue(3);
        m_bgReplacementCombo->setCurrentIndex(0);
    }

    m_lastBgIndex = m_bgReplacementCombo->currentIndex();
    m_toleranceValLabel->setText(QString::number(m_toleranceSlider->value()));
    m_featherValLabel->setText(tr("%1 px").arg(m_featherSlider->value()));
    updateSwatches();
    processCutout();
}

void CutoutPage::scheduleCutout() {
    if (m_debounceTimer) {
        m_debounceTimer->start();
    } else {
        processCutout();
    }
}

void CutoutPage::processCutout() {
    if (m_debounceTimer) {
        m_debounceTimer->stop();
    }
    if (m_sourceImage.isNull() || !m_canvas) return;

    const quint64 rev = ++m_processRevision;

    CutoutOptions opts;
    opts.keyColor = m_keyColor;
    opts.mode = static_cast<CutoutMode>(m_modeCombo->currentData().toInt());
    opts.metric = static_cast<ColorMetric>(m_metricCombo->currentData().toInt());
    opts.tolerance = m_toleranceSlider->value();
    opts.featherRadius = m_featherSlider->value();
    opts.seedPoint = m_seedPoint;
    opts.invert = m_invertCheck->isChecked();
    opts.replacementBgColor = m_replacementColor;

    const QImage srcCopy = m_sourceImage;
    if (m_cancelToken) {
        m_cancelToken->store(true, std::memory_order_relaxed);
    }
    if (!m_processWatcher) {
        auto res = CutoutEngine::process(srcCopy, opts);
        m_lastResult = res;
        m_lastWidth = srcCopy.width();
        m_lastHeight = srcCopy.height();
        m_hasResult = true;
        m_resultImage = res.resultImage;
        m_canvas->setImage(m_resultImage);
        updateStatLabel();
        return;
    }

    m_pendingRevision = rev;
    m_cancelToken = std::make_shared<std::atomic_bool>(false);
    const auto token = m_cancelToken;
    if (m_statLabel) {
        m_statLabel->setText(tr("Processing cutout..."));
    }
    m_processWatcher->setFuture(QtConcurrent::run([srcCopy, opts, token]() {
        return CutoutEngine::process(srcCopy, opts, token.get());
    }));
}

} // namespace cutout

#include "CutoutPage.moc"
