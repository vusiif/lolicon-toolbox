#include "PhantomTankPage.h"
#include "PhantomTank.h"
#include "UiTheme.h"

#include <ElaPushButton.h>
#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaSlider.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>
#include <QResizeEvent>
#include <QTimer>

namespace phantom {

namespace {
constexpr qint64 MaxPhantomInputPixels = 25'000'000;

QImage loadImageWithCap(const QString& path, QString* errorOut) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize declaredSize = reader.size();
    if (declaredSize.isValid() && declaredSize.width() > 0 && declaredSize.height() > 0) {
        if (static_cast<qint64>(declaredSize.width()) * declaredSize.height() > MaxPhantomInputPixels) {
            if (errorOut) {
                *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
                                .arg(declaredSize.width()).arg(declaredSize.height());
            }
            return {};
        }
    }
    QImage img = reader.read();
    if (img.isNull()) {
        if (errorOut) {
            *errorOut = reader.errorString();
        }
        return {};
    }
    if (static_cast<qint64>(img.width()) * img.height() > MaxPhantomInputPixels) {
        if (errorOut) {
            *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
                            .arg(img.width()).arg(img.height());
        }
        return {};
    }
    return img;
}
} // namespace

class PhantomPreviewCanvas : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(phantom::PhantomPreviewCanvas)

public:
    void retranslate() {
        setAccessibleDescription(tr("Generated Phantom Tank preview will appear here"));
        update();
    }

    enum class BgMode {
        White,
        Black,
        Checkerboard,
        SliderValue
    };

    explicit PhantomPreviewCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(240);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setImage(const QImage& img) {
        m_image = img;
        update();
    }

    void setBgMode(BgMode mode) {
        m_bgMode = mode;
        update();
    }

    void setLuminance(int lum) {
        m_luminance = std::clamp(lum, 0, 255);
        if (m_bgMode == BgMode::SliderValue) {
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        // Draw background
        const QRect r = rect();
        if (m_bgMode == BgMode::White) {
            p.fillRect(r, Qt::white);
        } else if (m_bgMode == BgMode::Black) {
            p.fillRect(r, Qt::black);
        } else if (m_bgMode == BgMode::SliderValue) {
            p.fillRect(r, QColor(m_luminance, m_luminance, m_luminance));
        } else {
            // Checkerboard
            const int sz = 12;
            for (int y = 0; y < r.height(); y += sz) {
                for (int x = 0; x < r.width(); x += sz) {
                    const bool odd = ((x / sz) + (y / sz)) % 2 == 1;
                    p.fillRect(x, y, sz, sz, odd ? QColor(220, 220, 220) : Qt::white);
                }
            }
        }

        // Draw image
        if (!m_image.isNull()) {
            const QSize scaledSize = m_image.size().scaled(r.size() - QSize(16, 16), Qt::KeepAspectRatio);
            const int px = (r.width() - scaledSize.width()) / 2;
            const int py = (r.height() - scaledSize.height()) / 2;
            const QRect imgRect(px, py, scaledSize.width(), scaledSize.height());
            p.drawImage(imgRect, m_image);
        } else {
            const bool darkBackground = m_bgMode == BgMode::Black ||
                (m_bgMode == BgMode::SliderValue && m_luminance < 140);
            p.setPen(darkBackground ? QColor(235, 235, 235) : QColor(52, 52, 52));
            p.drawText(r.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                       accessibleDescription());
        }

        // Outer border
        p.setPen(QColor(128, 128, 128, 60));
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }

private:
    QImage m_image;
    BgMode m_bgMode{BgMode::White};
    int m_luminance{255};
};

PhantomTankPage::PhantomTankPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("phantomTankPage");
    setAcceptDrops(true);

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(scroll);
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

    auto* mainLayout = new QVBoxLayout(content);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(14);

    // Header
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    mainLayout->addWidget(m_title);
    mainLayout->addWidget(m_hint);

    m_workspaceLayout = new QBoxLayout(QBoxLayout::TopToBottom);
    m_workspaceLayout->setObjectName("phantomWorkspace");
    m_workspaceLayout->setSpacing(14);
    mainLayout->addLayout(m_workspaceLayout, 1);

    // Left Column: Source Cards & Parameters
    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(14);
    m_workspaceLayout->addLayout(leftCol, 4);

    // Card 1: Dual Image Inputs
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 14, 14, 14);
    inputCardLayout->setSpacing(10);

    auto* sourcesRow = new QGridLayout;
    sourcesRow->setSpacing(12);
    sourcesRow->setColumnStretch(0, 1);
    sourcesRow->setColumnStretch(1, 1);

    // Surface Input
    m_surfaceTitleLabel = ui::label({}, 11, ui::Tone::Primary, inputCard);
    m_surfaceTitleLabel->setWordWrap(true);
    m_surfacePreview = new QLabel(inputCard);
    m_surfacePreview->setFixedSize(128, 96);
    m_surfacePreview->setAlignment(Qt::AlignCenter);
    m_surfacePreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    m_surfaceInfoLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    m_surfaceBrowseBtn = new ElaPushButton({}, inputCard);
    sourcesRow->addWidget(m_surfaceTitleLabel, 0, 0);
    sourcesRow->addWidget(m_surfacePreview, 1, 0, Qt::AlignHCenter);
    sourcesRow->addWidget(m_surfaceInfoLabel, 2, 0);
    sourcesRow->addWidget(m_surfaceBrowseBtn, 3, 0);

    // Hidden Input
    m_hiddenTitleLabel = ui::label({}, 11, ui::Tone::Primary, inputCard);
    m_hiddenTitleLabel->setWordWrap(true);
    m_hiddenPreview = new QLabel(inputCard);
    m_hiddenPreview->setFixedSize(128, 96);
    m_hiddenPreview->setAlignment(Qt::AlignCenter);
    m_hiddenPreview->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    m_hiddenInfoLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    m_hiddenBrowseBtn = new ElaPushButton({}, inputCard);
    sourcesRow->addWidget(m_hiddenTitleLabel, 0, 1);
    sourcesRow->addWidget(m_hiddenPreview, 1, 1, Qt::AlignHCenter);
    sourcesRow->addWidget(m_hiddenInfoLabel, 2, 1);
    sourcesRow->addWidget(m_hiddenBrowseBtn, 3, 1);

    m_swapBtn = new ElaPushButton({}, inputCard);
    inputCardLayout->addLayout(sourcesRow);
    inputCardLayout->addWidget(m_swapBtn, 0, Qt::AlignHCenter);
    leftCol->addWidget(inputCard);

    // Card 2: Parameters
    auto* paramCard = new QFrame(content);
    ui::styleCard(paramCard);
    auto* paramLayout = new QFormLayout(paramCard);
    paramLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    paramLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    paramLayout->setContentsMargins(14, 14, 14, 14);
    paramLayout->setSpacing(10);

    m_modeCombo = new ElaComboBox(paramCard);
    m_modeCombo->addItem(QString(), 0);
    m_modeCombo->addItem(QString(), 1);
    m_modeCombo->addItem(QString(), 2);
    m_modeCombo->addItem(QString(), 3);
    m_modeLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_modeLabel, m_modeCombo);

    m_alignCombo = new ElaComboBox(paramCard);
    m_alignCombo->addItem(QString(), 0);
    m_alignCombo->addItem(QString(), 1);
    m_alignCombo->addItem(QString(), 2);
    m_alignLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_alignLabel, m_alignCombo);

    m_sizeCombo = new ElaComboBox(paramCard);
    m_sizeCombo->addItem(QString(), static_cast<int>(SizeMode::SurfaceImageSize));
    m_sizeCombo->addItem(QString(), static_cast<int>(SizeMode::HiddenImageSize));
    m_sizeCombo->addItem(QString(), static_cast<int>(SizeMode::FitBoundingBox));
    m_sizeLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_sizeLabel, m_sizeCombo);

    // White Min Luminance
    auto* whiteRow = new QHBoxLayout;
    m_whiteMinSlider = new ElaSlider(Qt::Horizontal, paramCard);
    m_whiteMinSlider->setRange(30, 220);
    m_whiteMinSlider->setValue(128);
    m_whiteMinValLabel = ui::label("128", 10, ui::Tone::Secondary, paramCard);
    m_whiteMinValLabel->setFixedWidth(30);
    whiteRow->addWidget(m_whiteMinSlider, 1);
    whiteRow->addWidget(m_whiteMinValLabel);
    m_whiteMinLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_whiteMinLabel, whiteRow);

    // Black Max Luminance
    auto* blackRow = new QHBoxLayout;
    m_blackMaxSlider = new ElaSlider(Qt::Horizontal, paramCard);
    m_blackMaxSlider->setRange(30, 220);
    m_blackMaxSlider->setValue(128);
    m_blackMaxValLabel = ui::label("128", 10, ui::Tone::Secondary, paramCard);
    m_blackMaxValLabel->setFixedWidth(30);
    blackRow->addWidget(m_blackMaxSlider, 1);
    blackRow->addWidget(m_blackMaxValLabel);
    m_blackMaxLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_blackMaxLabel, blackRow);

    // Surface Brightness & Contrast
    auto* sBriRow = new QHBoxLayout;
    m_surfaceBriSlider = new ElaSlider(Qt::Horizontal, paramCard);
    m_surfaceBriSlider->setRange(-50, 50);
    m_surfaceBriSlider->setValue(0);
    m_surfaceBriValLabel = ui::label("0", 10, ui::Tone::Secondary, paramCard);
    m_surfaceBriValLabel->setFixedWidth(30);
    sBriRow->addWidget(m_surfaceBriSlider, 1);
    sBriRow->addWidget(m_surfaceBriValLabel);
    m_surfaceBriLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_surfaceBriLabel, sBriRow);

    auto* sConRow = new QHBoxLayout;
    m_surfaceConSlider = new ElaSlider(Qt::Horizontal, paramCard);
    m_surfaceConSlider->setRange(-50, 50);
    m_surfaceConSlider->setValue(0);
    m_surfaceConValLabel = ui::label("0", 10, ui::Tone::Secondary, paramCard);
    m_surfaceConValLabel->setFixedWidth(30);
    sConRow->addWidget(m_surfaceConSlider, 1);
    sConRow->addWidget(m_surfaceConValLabel);
    m_surfaceConLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_surfaceConLabel, sConRow);

    // Hidden Brightness & Contrast
    auto* hBriRow = new QHBoxLayout;
    m_hiddenBriSlider = new ElaSlider(Qt::Horizontal, paramCard);
    m_hiddenBriSlider->setRange(-50, 50);
    m_hiddenBriSlider->setValue(0);
    m_hiddenBriValLabel = ui::label("0", 10, ui::Tone::Secondary, paramCard);
    m_hiddenBriValLabel->setFixedWidth(30);
    hBriRow->addWidget(m_hiddenBriSlider, 1);
    hBriRow->addWidget(m_hiddenBriValLabel);
    m_hiddenBriLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_hiddenBriLabel, hBriRow);

    auto* hConRow = new QHBoxLayout;
    m_hiddenConSlider = new ElaSlider(Qt::Horizontal, paramCard);
    m_hiddenConSlider->setRange(-50, 50);
    m_hiddenConSlider->setValue(0);
    m_hiddenConValLabel = ui::label("0", 10, ui::Tone::Secondary, paramCard);
    m_hiddenConValLabel->setFixedWidth(30);
    hConRow->addWidget(m_hiddenConSlider, 1);
    hConRow->addWidget(m_hiddenConValLabel);
    m_hiddenConLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_hiddenConLabel, hConRow);

    auto* actionBtnRow = new ElaFlowLayout(0, 8, 6);
    actionBtnRow->setIsAnimation(false);
    m_autoTuneBtn = new ElaPushButton(tr("✨ Auto Optimize"), paramCard);
    m_autoTuneBtn->setEnabled(false);
    m_generateBtn = new ElaPushButton(tr("Generate Phantom Tank"), paramCard);
    ui::primaryButton(m_generateBtn);
    m_generateBtn->setEnabled(false);
    actionBtnRow->addWidget(m_autoTuneBtn);
    actionBtnRow->addWidget(m_generateBtn);
    paramLayout->addRow(actionBtnRow);

    leftCol->addWidget(paramCard);
    leftCol->addStretch();

    // Right Column: Live Dual-State Preview & Export
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(12);
    m_workspaceLayout->addLayout(rightCol, 5);

    auto* previewCard = new QFrame(content);
    ui::styleCard(previewCard);
    auto* previewCardLayout = new QVBoxLayout(previewCard);
    previewCardLayout->setContentsMargins(14, 14, 14, 14);
    previewCardLayout->setSpacing(10);

    // Preview canvas
    m_previewCanvas = new PhantomPreviewCanvas(previewCard);
    m_previewCanvas->setObjectName("phantomCanvas");
    previewCardLayout->addWidget(m_previewCanvas, 1);

    // Background Controls Row
    auto* bgControlRow = new ElaFlowLayout(0, 8, 6);
    bgControlRow->setIsAnimation(false);

    m_bgWhiteBtn = new ElaPushButton(tr("White BG"), previewCard);
    m_bgBlackBtn = new ElaPushButton(tr("Black BG"), previewCard);
    m_bgGridBtn = new ElaPushButton(tr("Grid BG"), previewCard);
    m_fadeAnimBtn = new ElaPushButton(tr("Auto Transition"), previewCard);

    bgControlRow->addWidget(m_bgWhiteBtn);
    bgControlRow->addWidget(m_bgBlackBtn);
    bgControlRow->addWidget(m_bgGridBtn);
    bgControlRow->addWidget(m_fadeAnimBtn);
    previewCardLayout->addLayout(bgControlRow);

    // Dynamic slider row
    auto* sliderRow = new QHBoxLayout;
    m_bgBrightnessLabel = ui::label({}, 9, ui::Tone::Secondary, previewCard);
    sliderRow->addWidget(m_bgBrightnessLabel);
    m_bgSlider = new ElaSlider(Qt::Horizontal, previewCard);
    m_bgSlider->setRange(0, 255);
    m_bgSlider->setValue(255);
    m_bgValLabel = ui::label("255 (White)", 9, ui::Tone::Secondary, previewCard);
    m_bgValLabel->setFixedWidth(75);
    sliderRow->addWidget(m_bgSlider, 1);
    sliderRow->addWidget(m_bgValLabel);
    previewCardLayout->addLayout(sliderRow);

    // Export Row
    auto* exportRow = new ElaFlowLayout(0, 8, 6);
    exportRow->setIsAnimation(false);
    m_saveBtn = new ElaPushButton(tr("Save As PNG..."), previewCard);
    ui::primaryButton(m_saveBtn);
    m_saveBtn->setEnabled(false);
    m_copyBtn = new ElaPushButton(tr("Copy to Clipboard"), previewCard);
    m_copyBtn->setEnabled(false);

    exportRow->addWidget(m_saveBtn);
    exportRow->addWidget(m_copyBtn);
    previewCardLayout->addLayout(exportRow);

    m_statusLabel = ui::label({}, 9, ui::Tone::Secondary, previewCard);
    m_statusLabel->setWordWrap(true);
    previewCardLayout->addWidget(m_statusLabel);

    rightCol->addWidget(previewCard, 1);

    // Timer for auto-fade
    m_fadeTimer = new QTimer(this);
    m_fadeTimer->setInterval(25);
    connect(m_fadeTimer, &QTimer::timeout, this, &PhantomTankPage::onFadeTimerTick);

    // Connects
    connect(m_surfaceBrowseBtn, &ElaPushButton::clicked, this, &PhantomTankPage::chooseSurfaceImage);
    connect(m_hiddenBrowseBtn, &ElaPushButton::clicked, this, &PhantomTankPage::chooseHiddenImage);
    connect(m_swapBtn, &ElaPushButton::clicked, this, &PhantomTankPage::swapImages);
    connect(m_generateBtn, &ElaPushButton::clicked, this, &PhantomTankPage::generatePhantom);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &PhantomTankPage::savePhantomImage);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &PhantomTankPage::copyToClipboard);

    connect(m_whiteMinSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_whiteMinValLabel->setText(QString::number(v));
    });
    connect(m_blackMaxSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_blackMaxValLabel->setText(QString::number(v));
    });

    connect(m_surfaceBriSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_surfaceBriValLabel->setText(QString::number(v));
    });
    connect(m_surfaceConSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_surfaceConValLabel->setText(QString::number(v));
    });
    connect(m_hiddenBriSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_hiddenBriValLabel->setText(QString::number(v));
    });
    connect(m_hiddenConSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_hiddenConValLabel->setText(QString::number(v));
    });
    connect(m_autoTuneBtn, &ElaPushButton::clicked, this, &PhantomTankPage::onAutoOptimizeClicked);

    connect(m_bgWhiteBtn, &ElaPushButton::clicked, this, [this] {
        m_previewCanvas->setBgMode(PhantomPreviewCanvas::BgMode::White);
        m_bgSlider->setValue(255);
        m_bgValLabel->setText("255 (White)");
    });
    connect(m_bgBlackBtn, &ElaPushButton::clicked, this, [this] {
        m_previewCanvas->setBgMode(PhantomPreviewCanvas::BgMode::Black);
        m_bgSlider->setValue(0);
        m_bgValLabel->setText("0 (Black)");
    });
    connect(m_bgGridBtn, &ElaPushButton::clicked, this, [this] {
        m_previewCanvas->setBgMode(PhantomPreviewCanvas::BgMode::Checkerboard);
    });
    connect(m_fadeAnimBtn, &ElaPushButton::clicked, this, &PhantomTankPage::toggleFadeAnimation);

    connect(m_bgSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_previewCanvas->setBgMode(PhantomPreviewCanvas::BgMode::SliderValue);
        m_previewCanvas->setLuminance(v);
        m_bgValLabel->setText(QString("%1").arg(v));
    });

    retranslate();
}

void PhantomTankPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    QWidget::changeEvent(event);
}

void PhantomTankPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    if (m_workspaceLayout) {
        m_workspaceLayout->setDirection(event->size().width() >= 840
            ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    }
}

void PhantomTankPage::retranslate() {
    m_previewCanvas->retranslate();
    m_title->setText(tr("Phantom Tank Maker & Previewer"));
    m_hint->setText(tr("Synthesize dual-state images that reveal completely different visuals on white and black backgrounds using Alpha inverse blending."));

    if (m_surfaceTitleLabel) m_surfaceTitleLabel->setText(tr("Surface Image (White BG)"));
    if (m_hiddenTitleLabel) m_hiddenTitleLabel->setText(tr("Hidden Image (Black BG)"));
    if (m_surfaceBrowseBtn) m_surfaceBrowseBtn->setText(tr("Choose Surface..."));
    if (m_hiddenBrowseBtn) m_hiddenBrowseBtn->setText(tr("Choose Hidden..."));
    if (m_surfaceInfoLabel) {
        m_surfaceInfoLabel->setText(m_surfaceImg.isNull()
            ? tr("No image loaded")
            : tr("%1x%2 px").arg(m_surfaceImg.width()).arg(m_surfaceImg.height()));
    }
    if (m_hiddenInfoLabel) {
        m_hiddenInfoLabel->setText(m_hiddenImg.isNull()
            ? tr("No image loaded")
            : tr("%1x%2 px").arg(m_hiddenImg.width()).arg(m_hiddenImg.height()));
    }

    if (m_modeLabel) m_modeLabel->setText(tr("Synthesis Mode:"));
    if (m_alignLabel) m_alignLabel->setText(tr("Alignment:"));
    if (m_sizeLabel) m_sizeLabel->setText(tr("Output Size:"));
    if (m_whiteMinLabel) m_whiteMinLabel->setText(tr("Surface Min Brightness:"));
    if (m_blackMaxLabel) m_blackMaxLabel->setText(tr("Hidden Max Brightness:"));
    if (m_surfaceBriLabel) m_surfaceBriLabel->setText(tr("Surface Brightness:"));
    if (m_surfaceConLabel) m_surfaceConLabel->setText(tr("Surface Contrast:"));
    if (m_hiddenBriLabel) m_hiddenBriLabel->setText(tr("Hidden Brightness:"));
    if (m_hiddenConLabel) m_hiddenConLabel->setText(tr("Hidden Contrast:"));
    if (m_bgBrightnessLabel) m_bgBrightnessLabel->setText(tr("Background Brightness:"));

    m_modeCombo->setItemText(0, tr("Grayscale (Classic & Purest)"));
    m_modeCombo->setItemText(1, tr("Color Surface (Color On White)"));
    m_modeCombo->setItemText(2, tr("Color Hidden (Color On Black)"));
    m_modeCombo->setItemText(3, tr("Full Color (Dual Color)"));

    m_alignCombo->setItemText(0, tr("Keep Aspect Ratio (Fit)"));
    m_alignCombo->setItemText(1, tr("Crop Center (Fill)"));
    m_alignCombo->setItemText(2, tr("Stretch to Fill"));

    m_sizeCombo->setItemText(0, tr("Match Surface Image Size"));
    m_sizeCombo->setItemText(1, tr("Match Hidden Image Size"));
    m_sizeCombo->setItemText(2, tr("Fit Bounding Box"));

    m_swapBtn->setText(tr("<-> Swap"));
    m_autoTuneBtn->setText(tr("✨ Auto Optimize"));
    m_generateBtn->setText(tr("Generate Phantom Tank"));
    m_bgWhiteBtn->setText(tr("White BG"));
    m_bgBlackBtn->setText(tr("Black BG"));
    m_bgGridBtn->setText(tr("Grid BG"));
    m_fadeAnimBtn->setText(m_fadeTimer->isActive() ? tr("Stop Transition") : tr("Auto Transition"));
    m_saveBtn->setText(tr("Save As PNG..."));
    m_copyBtn->setText(tr("Copy to Clipboard"));
}

void PhantomTankPage::chooseSurfaceImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Surface Image"), QString(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!file.isEmpty()) {
        loadSurfaceImage(file);
    }
}

void PhantomTankPage::chooseHiddenImage() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Hidden Image"), QString(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!file.isEmpty()) {
        loadHiddenImage(file);
    }
}

void PhantomTankPage::loadSurfaceImage(const QString& path) {
    QString err;
    QImage img = loadImageWithCap(path, &err);
    if (!img.isNull()) {
        m_surfaceImg = img;
        m_surfacePreview->setPixmap(QPixmap::fromImage(
            img.scaled(m_surfacePreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_surfaceInfoLabel->setText(tr("%1x%2 px").arg(img.width()).arg(img.height()));
        updateControlsState();
    } else if (!err.isEmpty() && m_statusLabel) {
        m_statusLabel->setText(tr("Failed to load surface image: %1").arg(err));
    }
}

void PhantomTankPage::loadHiddenImage(const QString& path) {
    QString err;
    QImage img = loadImageWithCap(path, &err);
    if (!img.isNull()) {
        m_hiddenImg = img;
        m_hiddenPreview->setPixmap(QPixmap::fromImage(
            img.scaled(m_hiddenPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_hiddenInfoLabel->setText(tr("%1x%2 px").arg(img.width()).arg(img.height()));
        updateControlsState();
    } else if (!err.isEmpty() && m_statusLabel) {
        m_statusLabel->setText(tr("Failed to load hidden image: %1").arg(err));
    }
}

void PhantomTankPage::swapImages() {
    std::swap(m_surfaceImg, m_hiddenImg);
    if (!m_surfaceImg.isNull()) {
        m_surfacePreview->setPixmap(QPixmap::fromImage(
            m_surfaceImg.scaled(m_surfacePreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_surfaceInfoLabel->setText(tr("%1x%2 px").arg(m_surfaceImg.width()).arg(m_surfaceImg.height()));
    } else {
        m_surfacePreview->clear();
        m_surfaceInfoLabel->setText(tr("No image loaded"));
    }

    if (!m_hiddenImg.isNull()) {
        m_hiddenPreview->setPixmap(QPixmap::fromImage(
            m_hiddenImg.scaled(m_hiddenPreview->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_hiddenInfoLabel->setText(tr("%1x%2 px").arg(m_hiddenImg.width()).arg(m_hiddenImg.height()));
    } else {
        m_hiddenPreview->clear();
        m_hiddenInfoLabel->setText(tr("No image loaded"));
    }

    updateControlsState();
    if (!m_surfaceImg.isNull() && !m_hiddenImg.isNull()) {
        generatePhantom();
    }
}

void PhantomTankPage::updateControlsState() {
    const bool canGenerate = !m_surfaceImg.isNull() && !m_hiddenImg.isNull();
    m_generateBtn->setEnabled(canGenerate);
    m_autoTuneBtn->setEnabled(canGenerate);
}

void PhantomTankPage::onAutoOptimizeClicked() {
    if (m_surfaceImg.isNull() || m_hiddenImg.isNull()) return;

    const auto tune = PhantomTank::autoOptimize(m_surfaceImg, m_hiddenImg);
    m_whiteMinSlider->setValue(tune.whiteMin);
    m_blackMaxSlider->setValue(tune.blackMax);
    m_surfaceBriSlider->setValue(tune.surfaceBrightness);
    m_surfaceConSlider->setValue(tune.surfaceContrast);
    m_hiddenBriSlider->setValue(tune.hiddenBrightness);
    m_hiddenConSlider->setValue(tune.hiddenContrast);

    m_statusLabel->setText(tr("Auto-optimized! Surface Y=%1 σ=%2 | Hidden Y=%3 σ=%4")
                               .arg(QString::number(tune.surfaceStats.mean, 'f', 1))
                               .arg(QString::number(tune.surfaceStats.stdDev, 'f', 1))
                               .arg(QString::number(tune.hiddenStats.mean, 'f', 1))
                               .arg(QString::number(tune.hiddenStats.stdDev, 'f', 1)));

    generatePhantom();
}

void PhantomTankPage::generatePhantom() {
    if (m_surfaceImg.isNull() || m_hiddenImg.isNull()) return;

    PhantomOptions opts;
    opts.mode = static_cast<Mode>(m_modeCombo->currentData().toInt());
    opts.alignMode = static_cast<AlignMode>(m_alignCombo->currentData().toInt());
    opts.sizeMode = static_cast<SizeMode>(m_sizeCombo->currentData().toInt());
    opts.whiteMin = m_whiteMinSlider->value();
    opts.blackMax = m_blackMaxSlider->value();
    opts.surfaceBrightness = m_surfaceBriSlider->value();
    opts.surfaceContrast = m_surfaceConSlider->value();
    opts.hiddenBrightness = m_hiddenBriSlider->value();
    opts.hiddenContrast = m_hiddenConSlider->value();

    m_statusLabel->setText(tr("Synthesizing Phantom Tank..."));
    const auto result = PhantomTank::generate(m_surfaceImg, m_hiddenImg, opts);

    if (result.success) {
        m_phantomImg = result.resultImage;
        m_previewCanvas->setImage(m_phantomImg);
        m_saveBtn->setEnabled(true);
        m_copyBtn->setEnabled(true);
        m_statusLabel->setText(tr("Synthesized successfully: %1x%2 px (32-bit ARGB PNG)")
                                   .arg(m_phantomImg.width()).arg(m_phantomImg.height()));
    } else {
        m_statusLabel->setText(tr("Generation failed: %1").arg(result.errorMessage));
    }
}

void PhantomTankPage::savePhantomImage() {
    if (m_phantomImg.isNull()) return;

    const QString dest = QFileDialog::getSaveFileName(
        this, tr("Save Phantom Tank PNG"), "phantom_tank.png",
        tr("PNG Images (*.png)"), nullptr, QFileDialog::DontConfirmOverwrite);

    if (dest.isEmpty()) return;

    QFileInfo fi(dest);
    if (fi.exists()) {
        m_statusLabel->setText(tr("File already exists. Aborted to avoid accidental overwrite: %1").arg(dest));
        return;
    }

    if (m_phantomImg.save(dest, "PNG")) {
        m_statusLabel->setText(tr("Saved successfully to: %1").arg(dest));
    } else {
        m_statusLabel->setText(tr("Failed to save image."));
    }
}

void PhantomTankPage::copyToClipboard() {
    if (m_phantomImg.isNull()) return;
    QApplication::clipboard()->setImage(m_phantomImg);
    m_statusLabel->setText(tr("Image copied to clipboard!"));
}

void PhantomTankPage::toggleFadeAnimation() {
    if (m_fadeTimer->isActive()) {
        m_fadeTimer->stop();
        m_fadeAnimBtn->setText(tr("Auto Transition"));
    } else {
        m_fadeTimer->start();
        m_fadeAnimBtn->setText(tr("Stop Transition"));
    }
}

void PhantomTankPage::onFadeTimerTick() {
    int cur = m_bgSlider->value();
    cur += m_fadeDirection;
    if (cur >= 255) {
        cur = 255;
        m_fadeDirection = -4;
    } else if (cur <= 0) {
        cur = 0;
        m_fadeDirection = 4;
    }
    m_bgSlider->setValue(cur);
}

void PhantomTankPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void PhantomTankPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    for (int i = 0; i < urls.size(); ++i) {
        const QString localPath = urls.at(i).toLocalFile();
        if (localPath.isEmpty()) continue;
        if (m_surfaceImg.isNull() || (urls.size() > 1 && i == 0)) {
            loadSurfaceImage(localPath);
        } else if (m_hiddenImg.isNull() || urls.size() == 1 || i == 1) {
            loadHiddenImage(localPath);
        }
    }

    if (!m_surfaceImg.isNull() && !m_hiddenImg.isNull()) {
        generatePhantom();
    }
}

} // namespace phantom
