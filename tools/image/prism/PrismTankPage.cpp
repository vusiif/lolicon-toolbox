#include "PrismTankPage.h"
#include "PrismTank.h"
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

namespace prism {

namespace {
constexpr qint64 MaxPrismInputPixels = 25'000'000;

QImage loadImageWithCap(const QString& path, QString* errorOut) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize declaredSize = reader.size();
    if (declaredSize.isValid() && declaredSize.width() > 0 && declaredSize.height() > 0) {
        if (static_cast<qint64>(declaredSize.width()) * declaredSize.height() > MaxPrismInputPixels) {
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
    if (static_cast<qint64>(img.width()) * img.height() > MaxPrismInputPixels) {
        if (errorOut) {
            *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
                            .arg(img.width()).arg(img.height());
        }
        return {};
    }
    return img;
}
} // namespace

class PrismPreviewCanvas : public QWidget {
    Q_DECLARE_TR_FUNCTIONS(prism::PrismPreviewCanvas)

public:
    void retranslate() {
        setAccessibleDescription(tr("Generated Prism Tank preview will appear here"));
        update();
    }

    explicit PrismPreviewCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        setMinimumHeight(240);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }

    void setImage(const QImage& img) {
        m_image = img;
        m_cacheDirty = true;
        update();
    }

    void setGratingConfig(const GratingOverlayConfig& cfg) {
        m_grating = cfg;
        m_cacheDirty = true;
        update();
    }

    void setContrastConfig(const ContrastRevealerConfig& cfg) {
        m_contrastCfg = cfg;
        m_cacheDirty = true;
        update();
    }

    void setZoom(int zoomPercent) {
        m_zoom = std::clamp(zoomPercent, 10, 200) / 100.0;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);

        const QRect r = rect();
        p.fillRect(r, QColor(30, 30, 35));

        ensureCache();
        if (!m_cachedDisplay.isNull()) {
            const QSize baseSize = m_cachedDisplay.size().scaled(r.size() - QSize(16, 16), Qt::KeepAspectRatio);
            const int zw = std::max(1, static_cast<int>(std::round(baseSize.width() * m_zoom)));
            const int zh = std::max(1, static_cast<int>(std::round(baseSize.height() * m_zoom)));

            const int px = (r.width() - zw) / 2;
            const int py = (r.height() - zh) / 2;
            const QRect imgRect(px, py, zw, zh);

            p.drawImage(imgRect, m_cachedDisplay);
        } else {
            p.setPen(QColor(195, 195, 205));
            p.drawText(r.adjusted(16, 16, -16, -16), Qt::AlignCenter | Qt::TextWordWrap,
                       accessibleDescription());
        }

        p.setPen(QColor(128, 128, 128, 60));
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }

private:
    void ensureCache() {
        if (!m_cacheDirty) {
            return;
        }
        m_cacheDirty = false;
        if (m_image.isNull()) {
            m_cachedDisplay = {};
            return;
        }
        QImage displayed = m_image;
        if (m_grating.enabled) {
            displayed = PrismTank::applyGratingMask(displayed, m_grating);
        }
        if (m_contrastCfg.enabled) {
            displayed = PrismTank::applyContrastRevealer(displayed, m_contrastCfg);
        }
        m_cachedDisplay = displayed;
    }

    QImage m_image;
    QImage m_cachedDisplay;
    bool m_cacheDirty{true};
    GratingOverlayConfig m_grating;
    ContrastRevealerConfig m_contrastCfg;
    double m_zoom{1.0};
};

PrismTankPage::PrismTankPage(QWidget* parent) : ToolPage(parent) {
    setObjectName("prismTankPage");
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
    m_workspaceLayout->setObjectName("prismWorkspace");
    m_workspaceLayout->setSpacing(14);
    mainLayout->addLayout(m_workspaceLayout, 1);

    // Left Column: Inputs & Parameters
    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(14);
    m_workspaceLayout->addLayout(leftCol, 4);

    // Dual Input Card
    auto* inputCard = new QFrame(content);
    ui::styleCard(inputCard);
    auto* inputCardLayout = new QVBoxLayout(inputCard);
    inputCardLayout->setContentsMargins(14, 14, 14, 14);
    inputCardLayout->setSpacing(10);

    auto* sourcesRow = new QGridLayout;
    sourcesRow->setSpacing(12);
    sourcesRow->setColumnStretch(0, 1);
    sourcesRow->setColumnStretch(1, 1);

    // Image A
    m_titleA = ui::label({}, 11, ui::Tone::Primary, inputCard);
    m_titleA->setWordWrap(true);
    m_previewA = new QLabel(inputCard);
    m_previewA->setFixedSize(128, 96);
    m_previewA->setAlignment(Qt::AlignCenter);
    m_previewA->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    m_infoA = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    m_browseBtnA = new ElaPushButton({}, inputCard);
    sourcesRow->addWidget(m_titleA, 0, 0);
    sourcesRow->addWidget(m_previewA, 1, 0, Qt::AlignHCenter);
    sourcesRow->addWidget(m_infoA, 2, 0);
    sourcesRow->addWidget(m_browseBtnA, 3, 0);

    // Image B
    m_titleB = ui::label({}, 11, ui::Tone::Primary, inputCard);
    m_titleB->setWordWrap(true);
    m_previewB = new QLabel(inputCard);
    m_previewB->setFixedSize(128, 96);
    m_previewB->setAlignment(Qt::AlignCenter);
    m_previewB->setStyleSheet("background-color: rgba(128, 128, 128, 0.1); border-radius: 6px;");
    m_infoB = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    m_browseBtnB = new ElaPushButton({}, inputCard);
    sourcesRow->addWidget(m_titleB, 0, 1);
    sourcesRow->addWidget(m_previewB, 1, 1, Qt::AlignHCenter);
    sourcesRow->addWidget(m_infoB, 2, 1);
    sourcesRow->addWidget(m_browseBtnB, 3, 1);

    m_swapBtn = new ElaPushButton({}, inputCard);
    inputCardLayout->addLayout(sourcesRow);
    inputCardLayout->addWidget(m_swapBtn, 0, Qt::AlignHCenter);
    leftCol->addWidget(inputCard);

    // Parameters Card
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

    m_pitchCombo = new ElaComboBox(paramCard);
    m_pitchCombo->addItem(QString(), 1);
    m_pitchCombo->addItem(QString(), 2);
    m_pitchCombo->addItem(QString(), 3);
    m_pitchCombo->addItem(QString(), 4);
    m_pitchLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_pitchLabel, m_pitchCombo);

    m_alignCombo = new ElaComboBox(paramCard);
    m_alignCombo->addItem(QString(), 0);
    m_alignCombo->addItem(QString(), 1);
    m_alignCombo->addItem(QString(), 2);
    m_alignLabel = ui::label({}, 10, ui::Tone::Primary, paramCard);
    paramLayout->addRow(m_alignLabel, m_alignCombo);

    // Container for frequency controls (shown when mode == HighLowFrequency)
    m_freqContainer = new QWidget(paramCard);
    auto* freqLayout = new QFormLayout(m_freqContainer);
    freqLayout->setContentsMargins(0, 0, 0, 0);
    freqLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    freqLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    auto* blurRow = new QHBoxLayout;
    m_blurSlider = new ElaSlider(Qt::Horizontal, m_freqContainer);
    m_blurSlider->setRange(2, 30);
    m_blurSlider->setValue(8);
    m_blurValLabel = ui::label("8 px", 10, ui::Tone::Secondary, m_freqContainer);
    m_blurValLabel->setFixedWidth(40);
    blurRow->addWidget(m_blurSlider, 1);
    blurRow->addWidget(m_blurValLabel);
    m_blurLabel = ui::label({}, 10, ui::Tone::Primary, m_freqContainer);
    freqLayout->addRow(m_blurLabel, blurRow);

    auto* weightRow = new QHBoxLayout;
    m_weightSlider = new ElaSlider(Qt::Horizontal, m_freqContainer);
    m_weightSlider->setRange(10, 90);
    m_weightSlider->setValue(50);
    m_weightValLabel = ui::label("50%", 10, ui::Tone::Secondary, m_freqContainer);
    m_weightValLabel->setFixedWidth(40);
    weightRow->addWidget(m_weightSlider, 1);
    weightRow->addWidget(m_weightValLabel);
    m_weightLabel = ui::label({}, 10, ui::Tone::Primary, m_freqContainer);
    freqLayout->addRow(m_weightLabel, weightRow);

    m_freqContainer->setVisible(false);
    paramLayout->addRow(m_freqContainer);

    m_generateBtn = new ElaPushButton(tr("Synthesize Prism Tank"), paramCard);
    ui::primaryButton(m_generateBtn);
    m_generateBtn->setEnabled(false);
    paramLayout->addRow(m_generateBtn);

    leftCol->addWidget(paramCard);
    leftCol->addStretch();

    // Right Column: Preview & Revealer
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(12);
    m_workspaceLayout->addLayout(rightCol, 5);

    auto* previewCard = new QFrame(content);
    ui::styleCard(previewCard);
    auto* previewCardLayout = new QVBoxLayout(previewCard);
    previewCardLayout->setContentsMargins(14, 14, 14, 14);
    previewCardLayout->setSpacing(10);

    m_previewCanvas = new PrismPreviewCanvas(previewCard);
    m_previewCanvas->setObjectName("prismCanvas");
    previewCardLayout->addWidget(m_previewCanvas, 1);

    // Revealer Grating Controls
    auto* gratingBox = new ElaFlowLayout(0, 8, 6);
    gratingBox->setIsAnimation(false);

    m_toggleGratingBtn = new ElaPushButton(tr("Enable Virtual Grating"), previewCard);
    m_toggleGratingBtn->setCheckable(true);
    m_revealABtn = new ElaPushButton(tr("Reveal Image A"), previewCard);
    m_revealBBtn = new ElaPushButton(tr("Reveal Image B"), previewCard);

    gratingBox->addWidget(m_toggleGratingBtn);
    gratingBox->addWidget(m_revealABtn);
    gratingBox->addWidget(m_revealBBtn);
    previewCardLayout->addLayout(gratingBox);

    // Grating Phase Slider Row
    auto* phaseRow = new QHBoxLayout;
    m_phaseLabel = ui::label({}, 9, ui::Tone::Secondary, previewCard);
    phaseRow->addWidget(m_phaseLabel);
    m_phaseSlider = new ElaSlider(Qt::Horizontal, previewCard);
    m_phaseSlider->setRange(0, 10);
    m_phaseSlider->setValue(0);
    m_phaseValLabel = ui::label("0", 9, ui::Tone::Secondary, previewCard);
    m_phaseValLabel->setFixedWidth(30);
    phaseRow->addWidget(m_phaseSlider, 1);
    phaseRow->addWidget(m_phaseValLabel);
    previewCardLayout->addLayout(phaseRow);

    // Zoom Slider Row
    auto* zoomRow = new QHBoxLayout;
    m_zoomLabel = ui::label({}, 9, ui::Tone::Secondary, previewCard);
    zoomRow->addWidget(m_zoomLabel);
    m_zoomSlider = new ElaSlider(Qt::Horizontal, previewCard);
    m_zoomSlider->setRange(10, 200);
    m_zoomSlider->setValue(100);
    m_zoomValLabel = ui::label("100%", 9, ui::Tone::Secondary, previewCard);
    m_zoomValLabel->setFixedWidth(40);
    zoomRow->addWidget(m_zoomSlider, 1);
    zoomRow->addWidget(m_zoomValLabel);
    previewCardLayout->addLayout(zoomRow);

    // Community Dark-range & Contrast Revealer Controls
    auto* contrastBox = new ElaFlowLayout(0, 8, 6);
    contrastBox->setIsAnimation(false);
    m_toggleContrastBtn = new ElaPushButton(tr("Enable Contrast/Gamma Lens"), previewCard);
    m_toggleContrastBtn->setCheckable(true);
    m_invertBtn = new ElaPushButton(tr("Invert"), previewCard);
    m_invertBtn->setCheckable(true);
    m_thresholdBtn = new ElaPushButton(tr("Binarize"), previewCard);
    m_thresholdBtn->setCheckable(true);

    contrastBox->addWidget(m_toggleContrastBtn);
    contrastBox->addWidget(m_invertBtn);
    contrastBox->addWidget(m_thresholdBtn);
    previewCardLayout->addLayout(contrastBox);

    m_contrastContainer = new QWidget(previewCard);
    auto* ccLayout = new QVBoxLayout(m_contrastContainer);
    ccLayout->setContentsMargins(0, 0, 0, 0);
    ccLayout->setSpacing(4);

    auto* contrastRow = new QHBoxLayout;
    m_contrastLabel = ui::label({}, 9, ui::Tone::Secondary, m_contrastContainer);
    contrastRow->addWidget(m_contrastLabel);
    m_contrastSlider = new ElaSlider(Qt::Horizontal, m_contrastContainer);
    m_contrastSlider->setRange(-100, 100);
    m_contrastSlider->setValue(0);
    m_contrastValLabel = ui::label("0", 9, ui::Tone::Secondary, m_contrastContainer);
    m_contrastValLabel->setFixedWidth(30);
    contrastRow->addWidget(m_contrastSlider, 1);
    contrastRow->addWidget(m_contrastValLabel);
    ccLayout->addLayout(contrastRow);

    auto* gammaRow = new QHBoxLayout;
    m_gammaLabel = ui::label({}, 9, ui::Tone::Secondary, m_contrastContainer);
    gammaRow->addWidget(m_gammaLabel);
    m_gammaSlider = new ElaSlider(Qt::Horizontal, m_contrastContainer);
    m_gammaSlider->setRange(1, 50);
    m_gammaSlider->setValue(10);
    m_gammaValLabel = ui::label("1.0", 9, ui::Tone::Secondary, m_contrastContainer);
    m_gammaValLabel->setFixedWidth(30);
    gammaRow->addWidget(m_gammaSlider, 1);
    gammaRow->addWidget(m_gammaValLabel);
    ccLayout->addLayout(gammaRow);

    m_contrastContainer->setVisible(false);
    previewCardLayout->addWidget(m_contrastContainer);

    // Export Row
    auto* exportRow = new ElaFlowLayout(0, 8, 6);
    exportRow->setIsAnimation(false);
    m_saveBtn = new ElaPushButton(tr("Save Image..."), previewCard);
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

    // Connects
    connect(m_browseBtnA, &ElaPushButton::clicked, this, &PrismTankPage::chooseImageA);
    connect(m_browseBtnB, &ElaPushButton::clicked, this, &PrismTankPage::chooseImageB);
    connect(m_swapBtn, &ElaPushButton::clicked, this, &PrismTankPage::swapImages);
    connect(m_generateBtn, &ElaPushButton::clicked, this, &PrismTankPage::generatePrism);
    connect(m_saveBtn, &ElaPushButton::clicked, this, &PrismTankPage::savePrismImage);
    connect(m_copyBtn, &ElaPushButton::clicked, this, &PrismTankPage::copyToClipboard);

    connect(m_modeCombo, &ElaComboBox::currentIndexChanged, this, [this](int idx) {
        m_freqContainer->setVisible(idx == 3);
        const int pitch = m_pitchCombo->currentData().toInt();
        m_phaseSlider->setMaximum(std::max(1, pitch * 2 - 1));
        updateGratingFromUi();
    });

    connect(m_pitchCombo, &ElaComboBox::currentIndexChanged, this, [this] {
        const int pitch = m_pitchCombo->currentData().toInt();
        m_phaseSlider->setMaximum(std::max(1, pitch * 2 - 1));
        updateGratingFromUi();
    });

    connect(m_blurSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_blurValLabel->setText(QString("%1 px").arg(v));
    });
    connect(m_weightSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_weightValLabel->setText(QString("%1%").arg(v));
    });

    connect(m_toggleGratingBtn, &ElaPushButton::toggled, this, [this](bool enabled) {
        m_toggleGratingBtn->setText(enabled ? tr("Disable Grating") : tr("Enable Virtual Grating"));
        updateGratingFromUi();
    });

    connect(m_revealABtn, &ElaPushButton::clicked, this, [this] {
        m_phaseSlider->setValue(0);
    });

    connect(m_revealBBtn, &ElaPushButton::clicked, this, [this] {
        const int pitch = m_pitchCombo->currentData().toInt();
        m_phaseSlider->setValue(pitch);
    });

    connect(m_phaseSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_phaseValLabel->setText(QString::number(v));
        updateGratingFromUi();
    });

    connect(m_zoomSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_zoomValLabel->setText(QString("%1%").arg(v));
        m_previewCanvas->setZoom(v);
    });

    connect(m_toggleContrastBtn, &ElaPushButton::toggled, this, [this](bool enabled) {
        m_toggleContrastBtn->setText(enabled ? tr("Disable Contrast Lens") : tr("Enable Contrast/Gamma Lens"));
        m_contrastContainer->setVisible(enabled);
        updateContrastFromUi();
    });

    connect(m_invertBtn, &ElaPushButton::toggled, this, [this](bool inverted) {
        m_invertBtn->setText(inverted ? tr("Normal") : tr("Invert"));
        updateContrastFromUi();
    });

    connect(m_thresholdBtn, &ElaPushButton::toggled, this, [this](bool thresh) {
        m_thresholdBtn->setText(thresh ? tr("Continuous") : tr("Binarize"));
        updateContrastFromUi();
    });

    connect(m_contrastSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_contrastValLabel->setText(QString::number(v));
        updateContrastFromUi();
    });

    connect(m_gammaSlider, &ElaSlider::valueChanged, this, [this](int v) {
        m_gammaValLabel->setText(QString::number(v / 10.0, 'f', 1));
        updateContrastFromUi();
    });

    retranslate();
}

void PrismTankPage::changeEvent(QEvent* event) {
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    QWidget::changeEvent(event);
}

void PrismTankPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    if (m_workspaceLayout) {
        m_workspaceLayout->setDirection(event->size().width() >= 840
            ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom);
    }
}

void PrismTankPage::retranslate() {
    m_previewCanvas->retranslate();
    m_title->setText(tr("Prism Tank"));
    m_hint->setText(tr("Combine two images and use the reveal preview to see each one."));

    if (m_titleA) m_titleA->setText(tr("Image A (Primary / Low-Freq)"));
    if (m_titleB) m_titleB->setText(tr("Image B (Secondary / High-Freq)"));
    if (m_browseBtnA) m_browseBtnA->setText(tr("Choose Image A..."));
    if (m_browseBtnB) m_browseBtnB->setText(tr("Choose Image B..."));
    if (m_infoA) {
        m_infoA->setText(m_imageA.isNull()
            ? tr("No image loaded")
            : tr("%1x%2 px").arg(m_imageA.width()).arg(m_imageA.height()));
    }
    if (m_infoB) {
        m_infoB->setText(m_imageB.isNull()
            ? tr("No image loaded")
            : tr("%1x%2 px").arg(m_imageB.width()).arg(m_imageB.height()));
    }

    if (m_modeLabel) m_modeLabel->setText(tr("Synthesis Mode:"));
    if (m_pitchLabel) m_pitchLabel->setText(tr("Grating Pitch:"));
    if (m_alignLabel) m_alignLabel->setText(tr("Alignment:"));
    if (m_blurLabel) m_blurLabel->setText(tr("Blur Cutoff:"));
    if (m_weightLabel) m_weightLabel->setText(tr("High-Freq Weight:"));
    if (m_phaseLabel) m_phaseLabel->setText(tr("Grating Phase Offset:"));
    if (m_zoomLabel) m_zoomLabel->setText(tr("Preview Zoom Scale:"));
    if (m_contrastLabel) m_contrastLabel->setText(tr("Contrast Boost:"));
    if (m_gammaLabel) m_gammaLabel->setText(tr("Gamma (Dark Tone Boost):"));

    m_modeCombo->setItemText(0, tr("Checkerboard Interleaving (1x1 Moiré)"));
    m_modeCombo->setItemText(1, tr("Vertical Optical Slit Grating"));
    m_modeCombo->setItemText(2, tr("Horizontal Optical Slit Grating"));
    m_modeCombo->setItemText(3, tr("High-Low Frequency Hybrid (Vision Trick)"));

    m_pitchCombo->setItemText(0, tr("1 Pixel (Finest Grid)"));
    m_pitchCombo->setItemText(1, tr("2 Pixels"));
    m_pitchCombo->setItemText(2, tr("3 Pixels"));
    m_pitchCombo->setItemText(3, tr("4 Pixels"));

    m_alignCombo->setItemText(0, tr("Keep Aspect Ratio (Fit)"));
    m_alignCombo->setItemText(1, tr("Crop Center (Fill)"));
    m_alignCombo->setItemText(2, tr("Stretch to Fill"));

    m_swapBtn->setText(tr("<-> Swap"));
    m_generateBtn->setText(tr("Synthesize Prism Tank"));
    m_revealABtn->setText(tr("Reveal Image A"));
    m_revealBBtn->setText(tr("Reveal Image B"));
    m_saveBtn->setText(tr("Save Image..."));
    m_copyBtn->setText(tr("Copy to Clipboard"));
    m_toggleGratingBtn->setText(m_toggleGratingBtn->isChecked() ? tr("Disable Grating") : tr("Enable Virtual Grating"));
    m_toggleContrastBtn->setText(m_toggleContrastBtn->isChecked() ? tr("Disable Contrast Lens") : tr("Enable Contrast/Gamma Lens"));
    m_invertBtn->setText(m_invertBtn->isChecked() ? tr("Normal") : tr("Invert"));
    m_thresholdBtn->setText(m_thresholdBtn->isChecked() ? tr("Continuous") : tr("Binarize"));
}

void PrismTankPage::updateContrastFromUi() {
    ContrastRevealerConfig cfg;
    cfg.enabled = m_toggleContrastBtn->isChecked();
    cfg.contrast = m_contrastSlider->value();
    cfg.gamma = m_gammaSlider->value() / 10.0;
    cfg.invert = m_invertBtn->isChecked();
    cfg.threshold = m_thresholdBtn->isChecked();
    cfg.thresholdVal = 128;
    m_previewCanvas->setContrastConfig(cfg);
}

void PrismTankPage::updateGratingFromUi() {
    GratingOverlayConfig cfg;
    cfg.enabled = m_toggleGratingBtn->isChecked();
    cfg.gratingType = static_cast<SynthesisMode>(m_modeCombo->currentData().toInt());
    cfg.pitch = m_pitchCombo->currentData().toInt();
    cfg.offset = m_phaseSlider->value();
    cfg.maskColor = Qt::black;
    m_previewCanvas->setGratingConfig(cfg);
}

void PrismTankPage::chooseImageA() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Image A"), QString(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!file.isEmpty()) {
        loadImageA(file);
    }
}

void PrismTankPage::chooseImageB() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Select Image B"), QString(),
        tr("Images (*.png *.jpg *.jpeg *.webp *.bmp)"));
    if (!file.isEmpty()) {
        loadImageB(file);
    }
}

void PrismTankPage::loadImageA(const QString& path) {
    QString err;
    QImage img = loadImageWithCap(path, &err);
    if (!img.isNull()) {
        m_imageA = img;
        m_previewA->setPixmap(QPixmap::fromImage(
            img.scaled(m_previewA->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_infoA->setText(tr("%1x%2 px").arg(img.width()).arg(img.height()));
        updateControlsState();
    } else if (!err.isEmpty() && m_statusLabel) {
        m_statusLabel->setText(tr("Failed to load Image A: %1").arg(err));
    }
}

void PrismTankPage::loadImageB(const QString& path) {
    QString err;
    QImage img = loadImageWithCap(path, &err);
    if (!img.isNull()) {
        m_imageB = img;
        m_previewB->setPixmap(QPixmap::fromImage(
            img.scaled(m_previewB->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_infoB->setText(tr("%1x%2 px").arg(img.width()).arg(img.height()));
        updateControlsState();
    } else if (!err.isEmpty() && m_statusLabel) {
        m_statusLabel->setText(tr("Failed to load Image B: %1").arg(err));
    }
}

void PrismTankPage::swapImages() {
    std::swap(m_imageA, m_imageB);
    if (!m_imageA.isNull()) {
        m_previewA->setPixmap(QPixmap::fromImage(
            m_imageA.scaled(m_previewA->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_infoA->setText(tr("%1x%2 px").arg(m_imageA.width()).arg(m_imageA.height()));
    } else {
        m_previewA->clear();
        m_infoA->setText(tr("No image loaded"));
    }

    if (!m_imageB.isNull()) {
        m_previewB->setPixmap(QPixmap::fromImage(
            m_imageB.scaled(m_previewB->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        m_infoB->setText(tr("%1x%2 px").arg(m_imageB.width()).arg(m_imageB.height()));
    } else {
        m_previewB->clear();
        m_infoB->setText(tr("No image loaded"));
    }

    updateControlsState();
    if (!m_imageA.isNull() && !m_imageB.isNull()) {
        generatePrism();
    }
}

void PrismTankPage::updateControlsState() {
    const bool canGenerate = !m_imageA.isNull() && !m_imageB.isNull();
    m_generateBtn->setEnabled(canGenerate);
}

void PrismTankPage::generatePrism() {
    if (m_imageA.isNull() || m_imageB.isNull()) return;

    PrismOptions opts;
    opts.mode = static_cast<SynthesisMode>(m_modeCombo->currentData().toInt());
    opts.pitch = m_pitchCombo->currentData().toInt();
    opts.alignMode = static_cast<AlignMode>(m_alignCombo->currentData().toInt());
    opts.blurRadius = m_blurSlider->value();
    opts.blendWeight = m_weightSlider->value() / 100.0;

    m_statusLabel->setText(tr("Synthesizing Prism Tank..."));
    const auto result = PrismTank::generate(m_imageA, m_imageB, opts);

    if (result.success) {
        m_prismImg = result.resultImage;
        m_previewCanvas->setImage(m_prismImg);
        m_saveBtn->setEnabled(true);
        m_copyBtn->setEnabled(true);
        updateGratingFromUi();
        m_statusLabel->setText(tr("Synthesized successfully: %1x%2 px")
                                   .arg(m_prismImg.width()).arg(m_prismImg.height()));
    } else {
        m_statusLabel->setText(tr("Generation failed: %1").arg(result.errorMessage));
    }
}

void PrismTankPage::savePrismImage() {
    if (m_prismImg.isNull()) return;

    const QString dest = QFileDialog::getSaveFileName(
        this, tr("Save Prism Tank Image"), "prism_tank.png",
        tr("PNG Images (*.png);;JPEG Images (*.jpg)"),
        nullptr, QFileDialog::DontConfirmOverwrite);

    if (dest.isEmpty()) return;

    QFileInfo fi(dest);
    if (fi.exists()) {
        m_statusLabel->setText(tr("File already exists. Aborted to avoid accidental overwrite: %1").arg(dest));
        return;
    }

    if (m_prismImg.save(dest)) {
        m_statusLabel->setText(tr("Saved successfully to: %1").arg(dest));
    } else {
        m_statusLabel->setText(tr("Failed to save image."));
    }
}

void PrismTankPage::copyToClipboard() {
    if (m_prismImg.isNull()) return;
    QApplication::clipboard()->setImage(m_prismImg);
    m_statusLabel->setText(tr("Image copied to clipboard!"));
}

void PrismTankPage::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void PrismTankPage::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (urls.isEmpty()) return;

    if (urls.size() == 1) {
        const QString localPath = urls.first().toLocalFile();
        if (!localPath.isEmpty()) {
            QString err;
            QImage img = loadImageWithCap(localPath, &err);
            if (!img.isNull()) {
                if (m_imageA.isNull()) {
                    loadImageA(localPath);
                } else if (m_imageB.isNull()) {
                    loadImageB(localPath);
                    generatePrism();
                    return;
                }
                m_prismImg = img;
                m_previewCanvas->setImage(m_prismImg);
                m_saveBtn->setEnabled(true);
                m_copyBtn->setEnabled(true);
                m_statusLabel->setText(tr("Loaded image for inspection & decoding: %1x%2 px").arg(img.width()).arg(img.height()));
                return;
            } else if (!err.isEmpty() && m_statusLabel) {
                m_statusLabel->setText(tr("Failed to load image: %1").arg(err));
                return;
            }
        }
    }

    for (int i = 0; i < urls.size(); ++i) {
        const QString localPath = urls.at(i).toLocalFile();
        if (localPath.isEmpty()) continue;
        if (m_imageA.isNull() || i == 0) {
            loadImageA(localPath);
        } else if (m_imageB.isNull() || i == 1) {
            loadImageB(localPath);
        }
    }

    if (!m_imageA.isNull() && !m_imageB.isNull()) {
        generatePrism();
    }
}

} // namespace prism
