#include "CharacterArtPage.h"
#include "../common/ImagePreviewHelpers.h"
#include "UiTheme.h"
#include "fun_progress/FunProgressBar.h"
#include "services/AppSettings.h"
#include <ElaPushButton.h>
#include <ElaSpinBox.h>
#include <ElaDoubleSpinBox.h>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaScrollArea.h>
#include <ElaFlowLayout.h>
#include <ElaTheme.h>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QBoxLayout>
#include <QLabel>
#include <QCheckBox>
#include <QPainter>
#include <QBuffer>
#include <QEvent>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QtConcurrentRun>

class ArtCanvas : public QWidget {
public:
    explicit ArtCanvas(QWidget* parent = nullptr) : QWidget(parent) {
        ui::onThemeChanged(this, [this] { update(); });
    }
    void setImage(const QImage& image) { m_image = image; updateSize(); }
    void setZoom(const int percent) { m_zoom = percent / 100.0; updateSize(); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        const auto pal = ui::activePalette();
        painter.fillRect(rect(), m_image.isNull() ? pal.wellBg : pal.surfaceBg);
        if (!m_image.isNull()) {
            painter.scale(m_zoom, m_zoom);
            painter.drawImage(0, 0, m_image);
        }
    }
private:
    void updateSize() { setFixedSize(m_image.isNull() ? QSize(1, 1) : QSize(qRound(m_image.width() * m_zoom), qRound(m_image.height() * m_zoom))); update(); }
    QImage m_image; double m_zoom = 1;
};
using namespace characterart;

CharacterArtPage::CharacterArtPage(QWidget* parent, AppSettings* settings)
    : ToolPage(parent), m_settings(settings), m_ai(new CharacterArtAi(settings, this)), m_font(loadFont()) {
    setObjectName("characterArtPage");
    m_copyWriter = [](const QString& text) { auto* clipboard = QApplication::clipboard(); clipboard->setText(text); return clipboard->ownsClipboard(); };
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {32, 28, 32, 28}, 12);
    Q_UNUSED(scroll);
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content); m_hint->setWordWrap(true);
    m_info = ui::label({}, 10, ui::Tone::Secondary, content); m_info->setWordWrap(true); m_info->setTextFormat(Qt::PlainText);
    m_status = ui::label({}, 10, ui::Tone::Secondary, content); m_status->setWordWrap(true); m_status->setTextFormat(Qt::PlainText); m_status->setObjectName("artStatus");
    const auto button = [content](const char* name) { auto* w = new ElaPushButton(content); w->setObjectName(name); return w; };
    m_open = button("artOpen"); m_generate = button("artGenerate"); ui::primaryButton(m_generate);
    m_aiPolish = button("artAiPolish"); m_stop = button("artCancel"); m_clear = button("artClear");
    m_copy = button("artCopy"); m_txt = button("artSaveText"); m_png = button("artSavePng");
    auto* actions = new ElaFlowLayout(0, 8, 6);
    actions->setIsAnimation(false);
    for (auto* b : {m_open, m_generate, m_aiPolish, m_stop, m_clear}) actions->addWidget(b);

    auto label = [content] { return ui::label({}, 10, ui::Tone::Secondary, content); };
    m_modeLabel = label();
    m_mode = new ElaComboBox(content); m_mode->setObjectName("artMode");
    m_mode->addItem(QString(), QStringLiteral("classic"));
    m_mode->addItem(QString(), QStringLiteral("silhouette"));
    m_mode->addItem(QString(), QStringLiteral("poetic"));
    m_mode->addItem(QString(), QStringLiteral("ai"));

    m_columns = new ElaSpinBox(content); m_columns->setObjectName("artColumns"); m_columns->setRange(10, MaxColumns); m_columns->setValue(m_classicColumns);
    m_palette = new ElaComboBox(content); m_palette->setObjectName("artPalette");
    for (const auto& palette : m_font.palettes) m_palette->addItem({}, palette.id);
    m_palette->addItem(QString(), QStringLiteral("custom"));
    m_custom = new ElaLineEdit(content); m_custom->setObjectName("artCustomCharacters"); m_custom->setMaxLength(2048);
    m_lastDefaultCustom = tr("春夏秋冬山水风月");
    m_custom->setText(m_lastDefaultCustom); m_customLabel = label();
    m_includeSpace = new QCheckBox(content); m_includeSpace->setObjectName("artIncludeSpace"); m_includeSpace->setChecked(true);

    m_autoThreshold = new QCheckBox(content); m_autoThreshold->setObjectName("artAutoThreshold"); m_autoThreshold->setChecked(true);
    m_blankThreshold = new ElaDoubleSpinBox(content); m_blankThreshold->setObjectName("artBlankThreshold");
    m_blankThreshold->setRange(0.05, 0.98); m_blankThreshold->setSingleStep(0.05); m_blankThreshold->setValue(0.85);
    m_thresholdLabel = label();
    m_denoise = new QCheckBox(content); m_denoise->setObjectName("artDenoise"); m_denoise->setChecked(true);
    m_repeatText = new QCheckBox(content); m_repeatText->setObjectName("artRepeatText"); m_repeatText->setChecked(true);
    m_silhouetteLabel = label();
    m_silhouetteText = new ElaPlainTextEdit(content); m_silhouetteText->setObjectName("artSilhouetteText");
    m_silhouetteText->setFixedHeight(88);
    m_lastDefaultSilhouette = tr("春风吹过山谷，云影落在清溪之上。远峰如墨，近树含烟，岁月静静流淌在字里行间。");
    m_silhouetteText->setPlainText(m_lastDefaultSilhouette);

    m_fluencyLabel = label();
    m_fluency = new ElaDoubleSpinBox(content); m_fluency->setObjectName("artFluency");
    m_fluency->setRange(0.0, 1.0); m_fluency->setSingleStep(0.1); m_fluency->setValue(0.5);
    m_allowPunct = new QCheckBox(content); m_allowPunct->setObjectName("artAllowPunct"); m_allowPunct->setChecked(true);

    m_aiThemeLabel = label();
    m_aiThemeRow = new QWidget(content);
    auto* themeLayout = new QHBoxLayout(m_aiThemeRow);
    themeLayout->setContentsMargins(0, 0, 0, 0);
    themeLayout->setSpacing(8);
    m_aiTheme = new ElaLineEdit(m_aiThemeRow); m_aiTheme->setObjectName("artAiTheme");
    m_aiTheme->setMaxLength(CharacterArtAi::MaxThemeUnits);
    m_aiVision = new ElaPushButton(m_aiThemeRow); m_aiVision->setObjectName("artAiVision");
    themeLayout->addWidget(m_aiTheme, 1);
    themeLayout->addWidget(m_aiVision);
    m_aiStyleLabel = label();
    m_aiStyle = new ElaComboBox(content); m_aiStyle->setObjectName("artAiStyle");
    m_aiStyle->addItem(QString(), QStringLiteral("prose"));
    m_aiStyle->addItem(QString(), QStringLiteral("poem"));
    m_aiStyle->addItem(QString(), QStringLiteral("classical"));
    m_aiStyle->addItem(QString(), QStringLiteral("casual"));
    m_aiHint = ui::label({}, 9, ui::Tone::Secondary, content);
    m_aiHint->setObjectName("artAiHint");
    m_aiHint->setWordWrap(true);
    m_aiHint->setTextFormat(Qt::PlainText);

    m_brightness = new ElaDoubleSpinBox(content); m_brightness->setObjectName("artBrightness"); m_brightness->setRange(-1, 1); m_brightness->setSingleStep(.1);
    m_contrast = new ElaDoubleSpinBox(content); m_contrast->setObjectName("artContrast"); m_contrast->setRange(0, 3); m_contrast->setSingleStep(.1); m_contrast->setValue(1);
    m_zoom = new ElaSpinBox(content); m_zoom->setObjectName("artZoom"); m_zoom->setRange(25, 200); m_zoom->setSingleStep(25); m_zoom->setValue(100); m_zoom->setSuffix("%");
    m_invert = new QCheckBox(content); m_invert->setObjectName("artInvert");
    m_columnsLabel = label(); m_paletteLabel = label(); m_brightnessLabel = label(); m_contrastLabel = label(); m_zoomLabel = label();

    m_form = new QFormLayout;
    m_form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    m_form->addRow(m_modeLabel, m_mode);
    m_form->addRow(m_columnsLabel, m_columns);
    m_form->addRow(m_paletteLabel, m_palette);
    m_form->addRow(m_customLabel, m_custom);
    m_form->addRow(m_includeSpace);
    m_form->addRow(m_autoThreshold);
    m_form->addRow(m_thresholdLabel, m_blankThreshold);
    m_form->addRow(m_denoise);
    m_form->addRow(m_repeatText);
    m_form->addRow(m_silhouetteLabel, m_silhouetteText);
    m_form->addRow(m_fluencyLabel, m_fluency);
    m_form->addRow(m_allowPunct);
    m_form->addRow(m_aiThemeLabel, m_aiThemeRow);
    m_form->addRow(m_aiStyleLabel, m_aiStyle);
    m_form->addRow(m_aiHint);
    m_form->addRow(m_brightnessLabel, m_brightness);
    m_form->addRow(m_contrastLabel, m_contrast);
    m_form->addRow(m_zoomLabel, m_zoom);
    m_form->addRow(m_invert);

    m_sourcePreview = new QLabel(content);
    m_sourcePreview->setObjectName("artSourcePreview");
    m_sourcePreview->setAlignment(Qt::AlignCenter);
    m_sourcePreview->setFixedSize(160, 160);
    image_common::styleThumbnailPreview(m_sourcePreview);
    m_optionsLayout = new QBoxLayout(QBoxLayout::LeftToRight);
    m_optionsLayout->setSpacing(12);
    m_optionsLayout->addLayout(m_form, 1);
    m_optionsLayout->addWidget(m_sourcePreview, 0, Qt::AlignTop | Qt::AlignHCenter);
    auto* preview = new ElaScrollArea(content);
    preview->setObjectName("artPreview");
    preview->setFrameShape(QFrame::NoFrame);
    preview->setMinimumHeight(200);
    preview->setMaximumHeight(420);
    preview->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    preview->setWidgetResizable(false);
    preview->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    preview->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    const auto stylePreviewArea = [preview] {
        const auto pal = ui::activePalette();
        const auto metrics = ui::activeMetrics();
        preview->setStyleSheet(QStringLiteral(
                                   "#artPreview { background-color: %1; border: %2px solid %3; border-radius: %4px; }")
                                   .arg(pal.wellBg.name(QColor::HexArgb))
                                   .arg(std::max(1, metrics.borderWidth))
                                   .arg(pal.border.name(QColor::HexArgb))
                                   .arg(std::max(0, metrics.radiusMd)));
        if (auto* vp = preview->viewport()) {
            vp->setStyleSheet(QStringLiteral("background-color: %1;").arg(pal.wellBg.name(QColor::HexArgb)));
        }
    };
    stylePreviewArea();
    ui::onThemeChanged(preview, stylePreviewArea);
    m_canvas = new ArtCanvas(preview);
    preview->setWidget(m_canvas);
    m_canvas->setImage({});
    auto* exports = new ElaFlowLayout(0, 8, 6);
    exports->setIsAnimation(false);
    for (auto* b : {m_copy, m_txt, m_png}) exports->addWidget(b);
    m_progress = new ui::FunProgressBar(content);
    m_progress->setObjectName(QStringLiteral("characterArtProgress"));
    m_progress->setRange(0, 0);
    m_progress->hide();
    layout->addWidget(m_title); layout->addWidget(m_hint); layout->addLayout(actions); layout->addWidget(m_info); layout->addLayout(m_optionsLayout); layout->addWidget(preview); layout->addLayout(exports); layout->addWidget(m_status); layout->addWidget(m_progress); layout->addStretch();

    connect(m_open, &ElaPushButton::clicked, this, [this] { if (const auto path = QFileDialog::getOpenFileName(this, tr("Open image"), {}, tr("Images (*.png *.jpg *.jpeg)")); !path.isEmpty()) openImage(path); });
    connect(m_generate, &ElaPushButton::clicked, this, &CharacterArtPage::generate);
    connect(m_aiPolish, &ElaPushButton::clicked, this, [this] {
        if (!m_ai || !m_ai->canPolish() || isBusy()) return;
        m_message.clear();
        m_aiProgress.clear();
        m_ai->startPolish();
        refresh();
    });
    connect(m_aiVision, &ElaPushButton::clicked, this, [this] {
        if (!m_ai || isBusy() || m_source.isNull()) return;
        invalidate();
        m_ai->recognizeTheme(m_source);
        refresh();
    });
    connect(m_stop, &ElaPushButton::clicked, this, [this] { invalidate(); m_message = tr("Generation cancelled."); refresh(); });
    connect(m_clear, &ElaPushButton::clicked, this, [this] { invalidate(); m_source = {}; m_path.clear(); m_sourcePreview->clear(); refresh(); });
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this] { updateModeState(); });
    connect(m_columns, qOverload<int>(&QSpinBox::valueChanged), this, [this](const int value) {
        if (isReadableMode()) m_readableColumns = value;
        else m_classicColumns = value;
        invalidate();
    });
    connect(m_palette, &QComboBox::currentIndexChanged, this, [this] { updateCustom(); });
    connect(m_custom, &QLineEdit::textChanged, this, [this] { updateCustom(); });
    connect(m_includeSpace, &QCheckBox::toggled, this, [this] { updateCustom(); });
    connect(m_autoThreshold, &QCheckBox::toggled, this, [this] { invalidate(); });
    connect(m_blankThreshold, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &CharacterArtPage::invalidate);
    connect(m_denoise, &QCheckBox::toggled, this, &CharacterArtPage::invalidate);
    connect(m_repeatText, &QCheckBox::toggled, this, &CharacterArtPage::invalidate);
    connect(m_silhouetteText, &QPlainTextEdit::textChanged, this, [this] {
        m_silhouetteError.clear();
        m_silhouetteUnsupported.clear();
        invalidate();
    });
    connect(m_fluency, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &CharacterArtPage::invalidate);
    connect(m_allowPunct, &QCheckBox::toggled, this, &CharacterArtPage::invalidate);
    connect(m_aiTheme, &QLineEdit::textChanged, this, [this] { invalidate(); });
    connect(m_aiStyle, &QComboBox::currentIndexChanged, this, [this] { invalidate(); });
    connect(m_brightness, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &CharacterArtPage::invalidate);
    connect(m_contrast, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &CharacterArtPage::invalidate);
    connect(m_invert, &QCheckBox::toggled, this, &CharacterArtPage::invalidate);
    connect(m_zoom, qOverload<int>(&QSpinBox::valueChanged), this, [this](const int value) { m_canvas->setZoom(value); });
    connect(m_copy, &ElaPushButton::clicked, this, [this] { if (m_result.success()) { m_message = m_copyWriter(m_result.text) ? tr("Text copied.") : tr("Could not obtain clipboard ownership. Retry copying."); refresh(); } });
    connect(m_txt, &ElaPushButton::clicked, this, [this] { if (const auto path = QFileDialog::getSaveFileName(this, tr("Save TXT"), "character-art.txt", tr("Text files (*.txt)"), nullptr, QFileDialog::DontConfirmOverwrite); !path.isEmpty()) saveText(path); });
    connect(m_png, &ElaPushButton::clicked, this, [this] { if (const auto path = QFileDialog::getSaveFileName(this, tr("Export PNG"), "character-art.png", tr("PNG images (*.png)"), nullptr, QFileDialog::DontConfirmOverwrite); !path.isEmpty()) savePng(path); });

    if (m_settings) {
        connect(m_settings, &AppSettings::aiConfigurationChanged, this, [this] { invalidate(); });
    }
    connect(m_ai, &CharacterArtAi::progressChanged, this, [this](const QString& text) {
        m_aiProgress = text;
        refresh();
    });
    connect(m_ai, &CharacterArtAi::themeRecognized, this, [this](const AiThemeSuggestion& suggestion) {
        m_aiProgress.clear();
        {
            const QSignalBlocker blockTheme(m_aiTheme);
            m_aiTheme->setText(suggestion.theme);
        }
        const int styleIdx = m_aiStyle->findData(suggestion.style);
        if (styleIdx >= 0) {
            const QSignalBlocker blockStyle(m_aiStyle);
            m_aiStyle->setCurrentIndex(styleIdx);
        }
        m_message = tr("AI recognized theme: %1. Edit if needed, then click Generate.")
                        .arg(suggestion.summary.isEmpty() ? suggestion.theme : suggestion.summary);
        refresh();
    });
    connect(m_ai, &CharacterArtAi::completed, this, [this](const AiArtResult& aiRes) {
        m_aiProgress.clear();
        m_aiStats = aiRes;
        m_result = aiRes.art;
        m_message = m_result.error;
        if (m_result.success()) {
            m_rendered = characterart::render(m_result, m_resultFont);
            if (m_rendered.isNull()) {
                m_result = {};
                m_aiStats.reset();
                m_message = tr("Could not render the character art.");
            }
            m_canvas->setImage(m_rendered);
        }
        refresh();
    });
    connect(m_ai, &CharacterArtAi::failed, this, [this](const QString& error) {
        m_aiProgress.clear();
        m_message = error;
        refresh();
    });
    connect(m_ai, &CharacterArtAi::cancelled, this, [this] {
        m_aiProgress.clear();
        m_message = tr("Generation cancelled.");
        refresh();
    });

    connect(&m_worker, &QFutureWatcher<Work>::finished, this, [this] {
        if (m_submitted != m_revision) { refresh(); return; }
        if (const auto work = m_worker.result(); work.loading) {
            m_source = work.loaded.image; m_message = work.loaded.error;
            if (!m_source.isNull()) m_sourcePreview->setPixmap(QPixmap::fromImage(m_source.scaled(160, 160, Qt::KeepAspectRatio, Qt::SmoothTransformation)));
        } else if (work.aiGrid) {
            if (!work.aiGrid->valid()) {
                m_message = work.aiGrid->error;
            } else {
                m_ai->startDraft(*work.aiGrid, m_font, m_lexicon, m_pendingAiOptions);
            }
        } else {
            m_silhouetteStats = work.silhouette;
            m_poeticStats = work.poetic;
            if (work.poetic) m_result = work.poetic->art;
            else if (work.silhouette) m_result = work.silhouette->art;
            else m_result = work.result;
            m_message = m_result.error;
            if (m_result.success()) {
                m_rendered = characterart::render(m_result, m_resultFont);
                if (m_rendered.isNull()) {
                    m_result = {};
                    m_silhouetteStats.reset();
                    m_poeticStats.reset();
                    m_message = tr("Could not render the character art.");
                }
                m_canvas->setImage(m_rendered);
            }
        }
        refresh();
    });
    retranslate();
    updateModeState();
}

bool CharacterArtPage::isSilhouetteMode() const {
    return m_mode && m_mode->currentData().toString() == QLatin1String("silhouette");
}

bool CharacterArtPage::isPoeticMode() const {
    return m_mode && m_mode->currentData().toString() == QLatin1String("poetic");
}

bool CharacterArtPage::isAiMode() const {
    return m_mode && m_mode->currentData().toString() == QLatin1String("ai");
}

bool CharacterArtPage::isReadableMode() const {
    return isSilhouetteMode() || isPoeticMode() || isAiMode();
}

bool CharacterArtPage::isBusy() const {
    return m_worker.isRunning() || (m_ai && m_ai->isBusy());
}

void CharacterArtPage::updateModeState() {
    m_silhouetteError.clear();
    m_silhouetteUnsupported.clear();
    const bool readable = isReadableMode();
    const bool silhouette = isSilhouetteMode();
    const bool poetic = isPoeticMode();
    const bool aiMode = isAiMode();
    {
        const QSignalBlocker block(m_columns);
        if (readable) {
            m_columns->setRange(MinReadableColumns, MaxReadableColumns);
            m_columns->setValue(m_readableColumns);
        } else {
            m_columns->setRange(10, MaxColumns);
            m_columns->setValue(m_classicColumns);
        }
    }
    m_form->setRowVisible(m_palette, !readable);
    m_form->setRowVisible(m_autoThreshold, readable);
    m_form->setRowVisible(m_blankThreshold, readable);
    m_form->setRowVisible(m_denoise, readable);
    m_form->setRowVisible(m_repeatText, silhouette);
    m_form->setRowVisible(m_silhouetteText, silhouette);
    m_form->setRowVisible(m_fluency, poetic);
    m_form->setRowVisible(m_allowPunct, poetic);
    m_form->setRowVisible(m_aiThemeRow, aiMode);
    m_form->setRowVisible(m_aiStyle, aiMode);
    m_form->setRowVisible(m_aiHint, aiMode);
    updateCustom();
}

void CharacterArtPage::updateCustom() {
    invalidate(); m_customError.clear(); m_customUnsupported.clear();
    const bool readable = isReadableMode();
    const bool custom = !readable && m_palette->currentData().toString() == "custom";
    m_form->setRowVisible(m_custom, custom);
    m_form->setRowVisible(m_includeSpace, custom);
    if (readable) {
        m_resultFont = m_font;
        m_resultFont.cell = m_font.fullCell();
    } else if (custom) {
        const auto calibrated = calibrateCustom(m_font, m_custom->text(), m_includeSpace->isChecked());
        m_customUnsupported = calibrated.unsupported;
        m_customError = calibrated.unsupported.isEmpty() ? calibrated.error : QStringLiteral("unsupported");
        m_resultFont = calibrated.font;
        if (calibrated.success()) { m_resultFont.palettes = {calibrated.palette}; }
    } else {
        m_resultFont = m_font;
    }
    refresh();
}

CharacterArtPage::~CharacterArtPage() {
    if (m_cancel) m_cancel->store(true);
    if (m_ai) { m_ai->disconnect(this); m_ai->reset(); }
    m_worker.disconnect(this);
    if (m_worker.isRunning()) m_worker.waitForFinished();
}

void CharacterArtPage::onDeactivated() { if (isBusy()) invalidate(); }

void CharacterArtPage::invalidate() {
    ++m_revision;
    if (m_cancel) m_cancel->store(true);
    if (m_ai) m_ai->reset();
    m_aiProgress.clear();
    m_result = {};
    m_silhouetteStats.reset();
    m_poeticStats.reset();
    m_aiStats.reset();
    m_rendered = {};
    m_canvas->setImage({});
    m_message.clear();
    refresh();
}

void CharacterArtPage::openImage(const QString& path) {
    if (isBusy() || !m_font.valid()) return;
    invalidate(); m_source = {}; m_sourcePreview->clear(); m_path = path; m_submitted = m_revision;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_worker.setFuture(QtConcurrent::run([path] { Work work; work.loading = true; work.loaded = loadImage(path); return work; }));
    refresh();
}

void CharacterArtPage::generate() {
    if (m_source.isNull() || isBusy() || !m_font.valid()) return;
    if (isSilhouetteMode()) {
        m_silhouetteError.clear();
        m_silhouetteUnsupported.clear();
        const auto normalized = normalizeSimplifiedText(m_font, m_silhouetteText->toPlainText());
        if (!normalized.valid()) {
            invalidate();
            m_silhouetteUnsupported = normalized.unsupported;
            m_silhouetteError = normalized.unsupported.isEmpty() ? normalized.error : QStringLiteral("unsupported");
            refresh();
            return;
        }
        invalidate();
        m_submitted = m_revision;
        m_cancel = std::make_shared<std::atomic_bool>(false);
        const LayoutOptions layoutOptions{
            .columns = m_columns->value(),
            .brightness = m_brightness->value(),
            .contrast = m_contrast->value(),
            .inverted = m_invert->isChecked(),
            .autoThreshold = m_autoThreshold->isChecked(),
            .blankThreshold = m_blankThreshold->value(),
            .denoise = m_denoise->isChecked()
        };
        const SilhouetteOptions silhouetteOptions{
            .repeatText = m_repeatText->isChecked(),
            .avoidLeadingPunct = true
        };
        const auto source = m_source;
        const auto fullCell = m_font.fullCell();
        const auto cancel = m_cancel;
        m_worker.setFuture(QtConcurrent::run([source, layoutOptions, silhouetteOptions, normalized, fullCell, cancel] {
            Work work;
            const auto grid = buildReadableGrid(source, layoutOptions, fullCell, cancel);
            work.silhouette = generateSilhouette(grid, normalized, silhouetteOptions);
            return work;
        }));
        refresh();
        return;
    }

    if (isPoeticMode()) {
        if (!m_lexicon) {
            m_lexicon = std::make_shared<DensityLexicon>(buildDensityLexicon(m_font));
        }
        if (!m_lexicon->valid()) {
            invalidate();
            m_message = m_lexicon->error;
            refresh();
            return;
        }
        invalidate();
        m_submitted = m_revision;
        m_cancel = std::make_shared<std::atomic_bool>(false);
        const LayoutOptions layoutOptions{
            .columns = m_columns->value(),
            .brightness = m_brightness->value(),
            .contrast = m_contrast->value(),
            .inverted = m_invert->isChecked(),
            .autoThreshold = m_autoThreshold->isChecked(),
            .blankThreshold = m_blankThreshold->value(),
            .denoise = m_denoise->isChecked()
        };
        const OfflineWordOptions wordOptions{
            .fluency = m_fluency->value(),
            .repeatPenalty = 0.8,
            .allowPunctuation = m_allowPunct->isChecked()
        };
        const auto source = m_source;
        const auto fullCell = m_font.fullCell();
        const auto lexicon = m_lexicon;
        const auto cancel = m_cancel;
        m_worker.setFuture(QtConcurrent::run([source, layoutOptions, wordOptions, lexicon, fullCell, cancel] {
            Work work;
            const auto grid = buildReadableGrid(source, layoutOptions, fullCell, cancel);
            work.poetic = generateOfflineWordArt(grid, *lexicon, wordOptions, cancel);
            return work;
        }));
        refresh();
        return;
    }

    if (isAiMode()) {
        if (!m_ai || !m_ai->configured()) {
            invalidate();
            m_message = tr("Configure the AI API address and model in Settings before using AI readable art.");
            refresh();
            return;
        }
        const QString theme = m_aiTheme->text().trimmed();
        if (theme.isEmpty()) {
            invalidate();
            m_message = tr("Enter a theme or keywords for AI generation.");
            refresh();
            return;
        }
        if (!m_lexicon) {
            m_lexicon = std::make_shared<DensityLexicon>(buildDensityLexicon(m_font));
        }
        if (!m_lexicon->valid()) {
            invalidate();
            m_message = m_lexicon->error;
            refresh();
            return;
        }
        invalidate();
        m_submitted = m_revision;
        m_cancel = std::make_shared<std::atomic_bool>(false);
        m_pendingAiOptions = AiArtOptions{.theme = theme, .style = m_aiStyle->currentData().toString()};
        const LayoutOptions layoutOptions{
            .columns = m_columns->value(),
            .brightness = m_brightness->value(),
            .contrast = m_contrast->value(),
            .inverted = m_invert->isChecked(),
            .autoThreshold = m_autoThreshold->isChecked(),
            .blankThreshold = m_blankThreshold->value(),
            .denoise = m_denoise->isChecked()
        };
        const auto source = m_source;
        const auto fullCell = m_font.fullCell();
        const auto cancel = m_cancel;
        m_worker.setFuture(QtConcurrent::run([source, layoutOptions, fullCell, cancel] {
            Work work;
            work.aiGrid = buildReadableGrid(source, layoutOptions, fullCell, cancel);
            return work;
        }));
        refresh();
        return;
    }

    if (!m_customError.isEmpty()) return;
    invalidate(); m_submitted = m_revision; m_cancel = std::make_shared<std::atomic_bool>(false);
    const Options options{.columns = m_columns->value(), .brightness = m_brightness->value(), .contrast = m_contrast->value(), .inverted = m_invert->isChecked()};
    const bool custom = m_palette->currentData().toString() == "custom";
    const auto source = m_source;
    const auto palette = custom ? m_resultFont.palettes.first() : m_font.palettes[m_palette->currentIndex()];
    const auto cell = m_resultFont.cell;
    const auto cancel = m_cancel;
    m_worker.setFuture(QtConcurrent::run([source, options, palette, cell, cancel] { Work work; work.result = characterart::generate(source, options, palette, cell, cancel); return work; }));
    refresh();
}

bool CharacterArtPage::saveText(const QString& path) {
    if (!m_result.success()) return false;
    QString error; const bool ok = saveNewFile(path, m_result.text.toUtf8(), error); m_message = ok ? tr("Saved a new file.") : error; refresh(); return ok;
}

bool CharacterArtPage::savePng(const QString& path) {
    if (!m_result.success() || m_rendered.isNull()) return false;
    QByteArray bytes; QBuffer buffer(&bytes); buffer.open(QIODevice::WriteOnly);
    if (!m_rendered.save(&buffer, "PNG")) { m_message = tr("Could not encode PNG."); refresh(); return false; }
    QString error; const bool ok = saveNewFile(path, bytes, error); m_message = ok ? tr("Saved a new file.") : error; refresh(); return ok;
}

void CharacterArtPage::refresh() {
    const bool busy = isBusy();
    if (m_progress) m_progress->setVisible(busy);
    const bool readable = isReadableMode();
    const bool silhouette = isSilhouetteMode();
    const bool poetic = isPoeticMode();
    const bool aiMode = isAiMode();
    const bool aiReady = m_ai && m_ai->configured();
    const bool canGenerate = !busy && !m_source.isNull() && m_font.valid() &&
                             (silhouette ? !m_silhouetteText->toPlainText().trimmed().isEmpty()
                                         : (poetic ? true
                                                   : (aiMode ? (aiReady && !m_aiTheme->text().trimmed().isEmpty())
                                                             : m_customError.isEmpty())));
    m_open->setEnabled(!busy && m_font.valid());
    m_generate->setEnabled(canGenerate);
    const bool showPolish = aiMode && m_ai && m_ai->canPolish();
    m_aiPolish->setVisible(showPolish);
    m_aiPolish->setEnabled(showPolish && !busy);
    if (showPolish) m_aiPolish->setText(tr("Polish shading (%1)").arg(m_ai->polishCandidateCount()));
    m_stop->setEnabled(busy);
    // Parameter edits must not invalidate a pending image load and lose the selection.
    const bool loading = m_worker.isRunning() && m_source.isNull();
    for (auto* field : {static_cast<QWidget*>(m_mode), static_cast<QWidget*>(m_columns), static_cast<QWidget*>(m_palette),
                        static_cast<QWidget*>(m_brightness), static_cast<QWidget*>(m_contrast), static_cast<QWidget*>(m_invert),
                        static_cast<QWidget*>(m_autoThreshold), static_cast<QWidget*>(m_denoise), static_cast<QWidget*>(m_repeatText),
                        static_cast<QWidget*>(m_silhouetteText), static_cast<QWidget*>(m_fluency), static_cast<QWidget*>(m_allowPunct),
                        static_cast<QWidget*>(m_aiTheme), static_cast<QWidget*>(m_aiStyle)}) {
        field->setEnabled(!loading);
    }
    m_aiVision->setEnabled(!busy && !m_source.isNull() && m_font.valid() && aiReady);
    m_blankThreshold->setEnabled(!loading && !m_autoThreshold->isChecked());
    m_custom->setEnabled(!loading);
    m_includeSpace->setEnabled(!loading);
    for (auto* b : {m_copy, m_txt, m_png}) b->setEnabled(!busy && m_result.success());
    m_clear->setEnabled(busy || !m_path.isEmpty());

    m_aiHint->setText(aiReady
        ? tr("AI drafting sends only your theme and span density profiles to %1 (no image pixels). Clicking “Recognize theme from image” uploads a compressed thumbnail (≤512 px, ≤128 KiB).").arg(m_ai->targetSummary())
        : tr("Configure the AI API address and model in Settings → AI API. Offline modes work without AI."));

    m_info->setText(m_source.isNull()
        ? tr("Select a PNG or JPEG image. Nothing is uploaded.")
        : tr("%1 · %2 × %3 pixels · Sarasa cell %4 × %5")
              .arg(QFileInfo(m_path).fileName())
              .arg(m_source.width())
              .arg(m_source.height())
              .arg(m_resultFont.cell.width())
              .arg(m_resultFont.cell.height()));

    QString message;
    if (!m_font.valid()) message = m_font.error;
    else if (!readable && !m_customUnsupported.isEmpty()) message = tr("Sarasa Fixed SC cannot render these grapheme clusters in the fixed grid: %1").arg(m_customUnsupported.join(" "));
    else if (!readable && !m_customError.isEmpty()) message = m_customError;
    else if (silhouette && !m_silhouetteUnsupported.isEmpty()) message = tr("Silhouette mode only accepts Simplified Chinese and full-width punctuation in Sarasa Fixed SC. Unsupported: %1").arg(m_silhouetteUnsupported.join(" "));
    else if (silhouette && !m_silhouetteError.isEmpty()) message = m_silhouetteError;
    else if (busy && !m_aiProgress.isEmpty()) message = m_aiProgress;
    else if (busy) message = tr("Working… You can cancel or clear.");
    else if (!m_message.isEmpty()) message = m_message;
    else if (m_result.success() && m_aiStats) {
        QString detail = tr("Generated %1 × %2 AI readable art (%3/%4 AI spans, density MAE %5, r=%6).")
                             .arg(m_result.columns)
                             .arg(m_result.rows)
                             .arg(m_aiStats->aiSpans)
                             .arg(m_aiStats->totalSpans)
                             .arg(m_aiStats->meanAbsError, 0, 'f', 3)
                             .arg(m_aiStats->correlation, 0, 'f', 2);
        if (m_aiStats->polishedSpans > 0) {
            detail += ' ' + tr("Pass 2 improved %1 spans.").arg(m_aiStats->polishedSpans);
        } else if (m_aiStats->fallbackSpans > 0) {
            detail += ' ' + tr("%1 spans used offline fallback.").arg(m_aiStats->fallbackSpans);
        }
        message = detail;
    } else if (m_result.success() && m_poeticStats) {
        const int multiPct = m_poeticStats->foregroundCells > 0
                                 ? qRound(100.0 * m_poeticStats->multiCharCells / m_poeticStats->foregroundCells)
                                 : 0;
        message = tr("Generated %1 × %2 offline word mosaic (%3 foreground cells, %4 words, %5% multi-char, density MAE %6, r=%7).")
                      .arg(m_result.columns)
                      .arg(m_result.rows)
                      .arg(m_poeticStats->foregroundCells)
                      .arg(m_poeticStats->wordCount)
                      .arg(multiPct)
                      .arg(m_poeticStats->meanAbsError, 0, 'f', 3)
                      .arg(m_poeticStats->correlation, 0, 'f', 2);
    } else if (m_result.success() && m_silhouetteStats) {
        QString detail = tr("Generated %1 × %2 full-width grid (%3/%4 foreground cells filled, blank threshold %5).")
                             .arg(m_result.columns)
                             .arg(m_result.rows)
                             .arg(m_silhouetteStats->filledCells)
                             .arg(m_silhouetteStats->foregroundCells)
                             .arg(m_silhouetteStats->usedThreshold, 0, 'f', 2);
        if (m_silhouetteStats->repeated) detail += ' ' + tr("Source text was repeated to fill the silhouette.");
        else if (m_silhouetteStats->truncated) detail += ' ' + tr("Remaining source text did not fit and was truncated.");
        message = detail;
    } else if (m_result.success()) message = tr("Generated %1 columns × %2 rows. TXT uses UTF-8; PNG preserves the Sarasa layout.").arg(m_result.columns).arg(m_result.rows);
    else message = tr("Choose an image and click Generate.");
    m_status->setText(QCoreApplication::translate("CharacterArtErrors", message.toUtf8().constData()));
}

void CharacterArtPage::retranslate() {
    m_title->setText(tr("Character Art Generator"));
    m_hint->setText(tr("Local image-to-text conversion using Sarasa Fixed SC. Copied text may look different in another font; PNG keeps the exact preview layout."));
    m_open->setText(tr("Open image")); m_generate->setText(tr("Generate")); m_stop->setText(tr("Cancel")); m_clear->setText(tr("Clear"));
    m_copy->setText(tr("Copy text")); m_txt->setText(tr("Save TXT")); m_png->setText(tr("Export PNG"));
    m_modeLabel->setText(tr("Mode"));
    if (m_mode->count() > 0) m_mode->setItemText(0, tr("Classic character art"));
    if (m_mode->count() > 1) m_mode->setItemText(1, tr("Silhouette text (Simplified Chinese)"));
    if (m_mode->count() > 2) m_mode->setItemText(2, tr("Offline word mosaic (Simplified Chinese)"));
    if (m_mode->count() > 3) m_mode->setItemText(3, tr("AI readable art (Simplified Chinese)"));
    m_columnsLabel->setText(tr("Columns")); m_paletteLabel->setText(tr("Character set"));
    m_brightnessLabel->setText(tr("Brightness")); m_contrastLabel->setText(tr("Contrast")); m_zoomLabel->setText(tr("Preview zoom")); m_invert->setText(tr("Invert"));
    if (m_palette->count() > 0) m_palette->setItemText(0, tr("Basic"));
    if (m_palette->count() > 1) m_palette->setItemText(1, tr("Dense"));
    if (m_palette->count() > 2) m_palette->setItemText(2, tr("Custom"));
    m_customLabel->setText(tr("Custom characters")); m_includeSpace->setText(tr("Include blank space"));
    m_custom->setToolTip(tr("Up to 128 distinct grapheme clusters. Density is calibrated automatically; narrow glyphs are padded in TXT to match the fixed grid."));
    m_autoThreshold->setText(tr("Auto blank threshold"));
    m_thresholdLabel->setText(tr("Blank threshold"));
    m_denoise->setText(tr("Smooth isolated specks"));
    m_repeatText->setText(tr("Repeat text to fill silhouette"));
    m_silhouetteLabel->setText(tr("Silhouette text"));
    m_silhouetteText->setPlaceholderText(tr("Enter Simplified Chinese text (ASCII punctuation is converted to full-width automatically)."));
    m_fluencyLabel->setText(tr("Word fluency"));
    m_fluency->setToolTip(tr("0.0 maximizes pixel density fidelity; 1.0 prefers multi-character idioms and common phrases."));
    m_allowPunct->setText(tr("Insert full-width punctuation in light areas"));
    m_aiThemeLabel->setText(tr("Theme / keywords"));
    m_aiTheme->setPlaceholderText(tr("e.g. Autumn night cat, misty mountain rain, neon street"));
    m_aiVision->setText(tr("Recognize theme from image"));
    m_aiVision->setToolTip(tr("Explicitly upload a compressed thumbnail (≤512 px, ≤128 KiB) to a vision-capable model to fill the theme and style."));
    m_aiStyleLabel->setText(tr("Writing style"));
    if (m_aiStyle->count() > 0) m_aiStyle->setItemText(0, tr("Modern prose"));
    if (m_aiStyle->count() > 1) m_aiStyle->setItemText(1, tr("Modern poetry"));
    if (m_aiStyle->count() > 2) m_aiStyle->setItemText(2, tr("Classical literary"));
    if (m_aiStyle->count() > 3) m_aiStyle->setItemText(3, tr("Light essay"));

    const QString newDefaultCustom = tr("春夏秋冬山水风月");
    if (m_custom && m_custom->text() == m_lastDefaultCustom && m_lastDefaultCustom != newDefaultCustom) {
        const QSignalBlocker blocker(m_custom);
        m_custom->setText(newDefaultCustom);
    }
    m_lastDefaultCustom = newDefaultCustom;

    const QString newDefaultSilhouette = tr("春风吹过山谷，云影落在清溪之上。远峰如墨，近树含烟，岁月静静流淌在字里行间。");
    if (m_silhouetteText && m_silhouetteText->toPlainText() == m_lastDefaultSilhouette && m_lastDefaultSilhouette != newDefaultSilhouette) {
        const QSignalBlocker blocker(m_silhouetteText);
        m_silhouetteText->setPlainText(newDefaultSilhouette);
    }
    m_lastDefaultSilhouette = newDefaultSilhouette;
}

void CharacterArtPage::changeEvent(QEvent* event) { ToolPage::changeEvent(event); if (event->type() == QEvent::LanguageChange) { retranslate(); refresh(); } }

void CharacterArtPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    if (m_optionsLayout) {
        const auto dir = event->size().width() >= 760 ? QBoxLayout::LeftToRight : QBoxLayout::TopToBottom;
        if (m_optionsLayout->direction() != dir) {
            m_optionsLayout->setDirection(dir);
        }
    }
}
