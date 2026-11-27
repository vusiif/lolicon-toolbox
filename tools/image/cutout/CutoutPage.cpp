#include "CutoutPage.h"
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
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QVBoxLayout>
#include <QCheckBox>

namespace cutout {

class CutoutCanvas : public QWidget {
    Q_OBJECT
public:
    explicit CutoutCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumSize(320, 260);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setCursor(Qt::CrossCursor);
    }

    void setImage(const QImage& img) {
        m_image = img;
        update();
    }

    const QImage& image() const { return m_image; }

signals:
    void canvasClicked(const QPoint& imgPoint, const QColor& color);

protected:
    void mousePressEvent(QMouseEvent* event) override {
        if (m_image.isNull() || event->button() != Qt::LeftButton) return;

        QRect targetRect = calculateTargetRect();
        if (targetRect.contains(event->pos())) {
            double scaleX = static_cast<double>(m_image.width()) / targetRect.width();
            double scaleY = static_cast<double>(m_image.height()) / targetRect.height();
            int imgX = std::clamp(static_cast<int>((event->pos().x() - targetRect.x()) * scaleX), 0, m_image.width() - 1);
            int imgY = std::clamp(static_cast<int>((event->pos().y() - targetRect.y()) * scaleY), 0, m_image.height() - 1);
            QColor c(m_image.pixel(imgX, imgY));
            emit canvasClicked(QPoint(imgX, imgY), c);
        }
    }

    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        // Draw checkerboard background
        drawCheckerboard(p);

        if (m_image.isNull()) {
            p.setPen(QColor(160, 160, 170));
            p.drawText(rect(), Qt::AlignCenter, tr("Drag & drop an image here, or click Open Image\nClick on the background to sample color / set magic wand seed"));
            return;
        }

        QRect targetRect = calculateTargetRect();
        p.drawImage(targetRect, m_image);

        // Frame border
        p.setPen(QColor(60, 60, 75));
        p.drawRect(rect().adjusted(0, 0, -1, -1));
    }

private:
    QRect calculateTargetRect() const {
        if (m_image.isNull()) return rect();
        QSize scaled = m_image.size().scaled(size().shrunkBy(QMargins(8, 8, 8, 8)), Qt::KeepAspectRatio);
        int x = (width() - scaled.width()) / 2;
        int y = (height() - scaled.height()) / 2;
        return QRect(x, y, scaled.width(), scaled.height());
    }

    void drawCheckerboard(QPainter& p) {
        int sq = 12;
        bool isDark = (eTheme->getThemeMode() == ElaThemeType::Dark);
        QColor c1 = isDark ? QColor(28, 28, 36) : QColor(245, 245, 250);
        QColor c2 = isDark ? QColor(36, 36, 46) : QColor(228, 228, 235);

        for (int y = 0; y < height(); y += sq) {
            for (int x = 0; x < width(); x += sq) {
                p.fillRect(x, y, sq, sq, ((x / sq + y / sq) % 2 == 0) ? c1 : c2);
            }
        }
    }

    QImage m_image;
};

CutoutPage::CutoutPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("cutoutPage");
    setAcceptDrops(true);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    scroll->setWidgetResizable(true);
    outerLayout->addWidget(scroll);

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

    setupUI(content);
    retranslate();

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

void CutoutPage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        processCutout();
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
    contentLayout->setContentsMargins(20, 20, 20, 20);
    contentLayout->setSpacing(16);

    // Title & Hint
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Controls Card
    auto* ctrlCard = new QFrame(content);
    ui::styleCard(ctrlCard);
    auto* ctrlLayout = new QVBoxLayout(ctrlCard);
    ctrlLayout->setContentsMargins(16, 14, 16, 14);
    ctrlLayout->setSpacing(12);

    // Top buttons flow: Open, Save, Copy & Presets
    auto* fileRow = new ElaFlowLayout(0, 8, 8);
    fileRow->setIsAnimation(false);
    m_openBtn = new ElaPushButton({}, ctrlCard);
    connect(m_openBtn, &ElaPushButton::clicked, this, &CutoutPage::openImage);
    fileRow->addWidget(m_openBtn);

    m_saveBtn = new ElaPushButton({}, ctrlCard);
    ui::primaryButton(m_saveBtn);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &CutoutPage::saveImage);
    fileRow->addWidget(m_saveBtn);

    m_copyBtn = new ElaPushButton({}, ctrlCard);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &CutoutPage::copyToClipboard);
    fileRow->addWidget(m_copyBtn);

    // Presets
    m_presetsLabel = ui::label({}, 9, ui::Tone::Secondary, ctrlCard);
    fileRow->addWidget(m_presetsLabel);

    m_pWhiteBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pWhiteBtn, &ElaPushButton::clicked, this, [this] { applyPreset("white_trans"); });
    fileRow->addWidget(m_pWhiteBtn);

    m_pIdBlueBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pIdBlueBtn, &ElaPushButton::clicked, this, [this] { applyPreset("id_blue"); });
    fileRow->addWidget(m_pIdBlueBtn);

    m_pIdRedBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pIdRedBtn, &ElaPushButton::clicked, this, [this] { applyPreset("id_red"); });
    fileRow->addWidget(m_pIdRedBtn);

    m_pGreenBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pGreenBtn, &ElaPushButton::clicked, this, [this] { applyPreset("green_screen"); });
    fileRow->addWidget(m_pGreenBtn);

    ctrlLayout->addLayout(fileRow);

    // Configuration Flow 1: Mode, Key Color, Metric
    auto* row1 = new ElaFlowLayout(0, 10, 8);
    row1->setIsAnimation(false);
    m_modeLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    row1->addWidget(m_modeLabel);
    m_modeCombo = new ElaComboBox(ctrlCard);
    m_modeCombo->setMinimumWidth(140);
    connect(m_modeCombo, &ElaComboBox::currentIndexChanged, this, &CutoutPage::processCutout);
    row1->addWidget(m_modeCombo);

    m_keyColorLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    row1->addWidget(m_keyColorLabel);

    m_keyColorBox = new QFrame(ctrlCard);
    m_keyColorBox->setFixedSize(28, 28);
    m_keyColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_keyColor.name()));
    row1->addWidget(m_keyColorBox);

    m_pickKeyBtn = new ElaPushButton({}, ctrlCard);
    connect(m_pickKeyBtn, &ElaPushButton::clicked, this, &CutoutPage::pickKeyColor);
    row1->addWidget(m_pickKeyBtn);

    m_metricLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    row1->addWidget(m_metricLabel);
    m_metricCombo = new ElaComboBox(ctrlCard);
    connect(m_metricCombo, &ElaComboBox::currentIndexChanged, this, &CutoutPage::processCutout);
    row1->addWidget(m_metricCombo);

    ctrlLayout->addLayout(row1);

    // Configuration Flow 2: Tolerance & Feathering Sliders, Replacement BG
    auto* row2 = new ElaFlowLayout(0, 10, 8);
    row2->setIsAnimation(false);
    m_toleranceLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    row2->addWidget(m_toleranceLabel);
    m_toleranceSlider = new ElaSlider(Qt::Horizontal, ctrlCard);
    m_toleranceSlider->setRange(0, 100);
    m_toleranceSlider->setValue(25);
    m_toleranceSlider->setMinimumWidth(120);
    m_toleranceValLabel = ui::label("25", 10, ui::Tone::Secondary, ctrlCard);
    connect(m_toleranceSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_toleranceValLabel->setText(QString::number(v));
        processCutout();
    });
    row2->addWidget(m_toleranceSlider);
    row2->addWidget(m_toleranceValLabel);

    m_featherLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    row2->addWidget(m_featherLabel);
    m_featherSlider = new ElaSlider(Qt::Horizontal, ctrlCard);
    m_featherSlider->setRange(0, 10);
    m_featherSlider->setValue(2);
    m_featherSlider->setMinimumWidth(100);
    m_featherValLabel = ui::label("2 px", 10, ui::Tone::Secondary, ctrlCard);
    connect(m_featherSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_featherValLabel->setText(QString("%1 px").arg(v));
        processCutout();
    });
    row2->addWidget(m_featherSlider);
    row2->addWidget(m_featherValLabel);

    m_bgReplacementLabel = ui::label({}, 10, ui::Tone::Primary, ctrlCard);
    row2->addWidget(m_bgReplacementLabel);
    m_bgReplacementCombo = new ElaComboBox(ctrlCard);
    connect(m_bgReplacementCombo, &ElaComboBox::currentIndexChanged, this, [this](int) {
        QString data = m_bgReplacementCombo->currentData().toString();
        if (data == "transparent") {
            m_replacementColor = Qt::transparent;
        } else if (data == "custom") {
            pickBgColor();
        } else {
            m_replacementColor = QColor(data);
        }
        m_bgColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;")
            .arg(m_replacementColor.alpha() > 0 ? m_replacementColor.name() : "transparent"));
        processCutout();
    });
    row2->addWidget(m_bgReplacementCombo);

    m_bgColorBox = new QFrame(ctrlCard);
    m_bgColorBox->setFixedSize(24, 24);
    m_bgColorBox->setStyleSheet("background: transparent; border: 1px solid #555; border-radius: 4px;");
    row2->addWidget(m_bgColorBox);

    m_invertCheck = new QCheckBox({}, ctrlCard);
    connect(m_invertCheck, &QCheckBox::toggled, this, &CutoutPage::processCutout);
    row2->addWidget(m_invertCheck);

    ctrlLayout->addLayout(row2);

    contentLayout->addWidget(ctrlCard);

    // Interactive Preview Canvas Card
    auto* canvasCard = new QFrame(content);
    ui::styleCard(canvasCard);
    auto* cvsLayout = new QVBoxLayout(canvasCard);
    cvsLayout->setContentsMargins(14, 12, 14, 12);
    cvsLayout->setSpacing(8);

    auto* cvsHeader = new QHBoxLayout;
    m_cvsHeaderLabel = ui::label({}, 10, ui::Tone::Primary, canvasCard);
    cvsHeader->addWidget(m_cvsHeaderLabel);
    m_statLabel = ui::label("", 9, ui::Tone::Secondary, canvasCard);
    cvsHeader->addStretch();
    cvsHeader->addWidget(m_statLabel);
    cvsLayout->addLayout(cvsHeader);

    m_canvas = new CutoutCanvas(canvasCard);
    m_canvas->setMinimumHeight(340);
    connect(m_canvas, &CutoutCanvas::canvasClicked, this, &CutoutPage::onCanvasClicked);
    cvsLayout->addWidget(m_canvas);

    contentLayout->addWidget(canvasCard);
}

void CutoutPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void CutoutPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    QString localPath = urls.first().toLocalFile();
    QImage img(localPath);
    if (!img.isNull()) {
        m_sourceImage = img;
        m_seedPoint = QPoint(0, 0);
        m_keyColor = QColor(m_sourceImage.pixel(0, 0));
        m_keyColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_keyColor.name()));
        processCutout();
    }
}

void CutoutPage::openImage() {
    QString path = QFileDialog::getOpenFileName(this, tr("Open Image for Cutout"), "", tr("Images (*.png *.jpg *.jpeg *.bmp *.webp)"));
    if (path.isEmpty()) return;

    QImage img(path);
    if (!img.isNull()) {
        m_sourceImage = img;
        m_seedPoint = QPoint(0, 0);
        m_keyColor = QColor(m_sourceImage.pixel(0, 0));
        m_keyColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_keyColor.name()));
        processCutout();
    }
}

void CutoutPage::saveImage() {
    if (m_resultImage.isNull()) return;

    QString path = QFileDialog::getSaveFileName(this, tr("Save Cutout Image"), "cutout_result.png", tr("PNG Image (*.png);;JPEG Image (*.jpg)"));
    if (path.isEmpty()) return;

    m_resultImage.save(path);
}

void CutoutPage::copyToClipboard() {
    if (!m_resultImage.isNull()) {
        qApp->clipboard()->setImage(m_resultImage);
    }
}

void CutoutPage::onCanvasClicked(const QPoint& pt, const QColor& color) {
    m_seedPoint = pt;
    m_keyColor = color;
    m_keyColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_keyColor.name()));
    processCutout();
}

void CutoutPage::pickKeyColor() {
    QColor c = QColorDialog::getColor(m_keyColor, this, tr("Select Key Color to Remove"));
    if (c.isValid()) {
        m_keyColor = c;
        m_keyColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_keyColor.name()));
        processCutout();
    }
}

void CutoutPage::pickBgColor() {
    QColor c = QColorDialog::getColor(Qt::blue, this, tr("Select Background Replacement Color"));
    if (c.isValid()) {
        m_replacementColor = c;
        m_bgColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_replacementColor.name()));
        processCutout();
    }
}

void CutoutPage::applyPreset(const QString& presetName) {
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

    m_keyColorBox->setStyleSheet(QString("background: %1; border: 1px solid #555; border-radius: 4px;").arg(m_keyColor.name()));
    processCutout();
}

void CutoutPage::processCutout() {
    if (m_sourceImage.isNull() || !m_canvas) return;

    CutoutOptions opts;
    opts.keyColor = m_keyColor;
    opts.mode = static_cast<CutoutMode>(m_modeCombo->currentData().toInt());
    opts.metric = static_cast<ColorMetric>(m_metricCombo->currentData().toInt());
    opts.tolerance = m_toleranceSlider->value();
    opts.featherRadius = m_featherSlider->value();
    opts.seedPoint = m_seedPoint;
    opts.invert = m_invertCheck->isChecked();
    opts.replacementBgColor = m_replacementColor;

    auto res = CutoutEngine::process(m_sourceImage, opts);
    m_resultImage = res.resultImage;

    m_canvas->setImage(m_resultImage);
    m_statLabel->setText(res.summary);
}

} // namespace cutout

#include "CutoutPage.moc"
