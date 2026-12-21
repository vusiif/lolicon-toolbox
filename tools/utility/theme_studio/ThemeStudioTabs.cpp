#include "ThemeStudioPage.h"

#include "ThemeStudioAudit.h"
#include "UiTheme.h"
#include "theme/ThemeColorMath.h"

#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>

#include <QColorDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace theme_studio {
namespace {

void styleSwatch(QToolButton* btn, const QColor& color)
{
    if (!btn) return;
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const int radius = std::min(m.radiusSm, 5);
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { background: %1; border: 1px solid %2; border-radius: %3px; }"
        "QToolButton:focus { border: 2px solid %4; }")
        .arg(color.name(QColor::HexRgb), p.borderStrong.name())
        .arg(radius)
        .arg(p.primary.name()));
}

QWidget* makeMetricPair(QWidget* parent, QLabel* label, QSpinBox* spin)
{
    auto* wrap = new QWidget(parent);
    auto* row = new QHBoxLayout(wrap);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);
    row->addWidget(label);
    row->addWidget(spin);
    return wrap;
}

}  // namespace

QWidget* ThemeStudioPage::buildIdentityTab()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(12);

    auto* metaCard = ui::makeCard(page);
    auto* form = new QFormLayout(metaCard);
    form->setContentsMargins(16, 14, 16, 14);
    form->setSpacing(10);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);

    auto addEdit = [&](QLabel*& lbl, ElaLineEdit*& edit, const char* objName) {
        lbl = ui::label({}, 10, ui::Tone::Secondary, metaCard);
        edit = new ElaLineEdit(metaCard);
        edit->setObjectName(QString::fromLatin1(objName));
        edit->setMinimumWidth(140);
        form->addRow(lbl, edit);
    };
    addEdit(m_idLabel, m_idEdit, "studioIdEdit");
    addEdit(m_nameEnLabel, m_nameEnEdit, "studioNameEnEdit");
    addEdit(m_nameZhCnLabel, m_nameZhCnEdit, "studioNameZhCnEdit");
    addEdit(m_nameZhTwLabel, m_nameZhTwEdit, "studioNameZhTwEdit");
    addEdit(m_descEnLabel, m_descEnEdit, "studioDescEnEdit");
    addEdit(m_authorLabel, m_authorEdit, "studioAuthorEdit");
    addEdit(m_versionLabel, m_versionEdit, "studioVersionEdit");
    layout->addWidget(metaCard);

    auto* layoutCard = ui::makeCard(page);
    auto* lform = new QFormLayout(layoutCard);
    lform->setContentsMargins(16, 14, 16, 14);
    lform->setSpacing(10);
    lform->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    lform->setRowWrapPolicy(QFormLayout::WrapLongRows);

    m_shellLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_shellCombo = new ElaComboBox(layoutCard);
    m_shellCombo->setObjectName(QStringLiteral("studioShellCombo"));
    m_shellCombo->addItem(QString(), QStringLiteral("classic"));
    m_shellCombo->addItem(QString(), QStringLiteral("workbench"));
    m_shellCombo->addItem(QString(), QStringLiteral("top-nav"));
    m_shellCombo->addItem(QString(), QStringLiteral("rail-drawer"));
    m_shellCombo->addItem(QString(), QStringLiteral("inset-canvas"));
    m_shellCombo->addItem(QString(), QStringLiteral("sidebar"));
    lform->addRow(m_shellLabel, m_shellCombo);

    m_homeLayoutLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_homeLayoutCombo = new ElaComboBox(layoutCard);
    m_homeLayoutCombo->setObjectName(QStringLiteral("studioHomeLayoutCombo"));
    m_homeLayoutCombo->addItem(QString(), QStringLiteral("cards"));
    m_homeLayoutCombo->addItem(QString(), QStringLiteral("workbench"));
    m_homeLayoutCombo->addItem(QString(), QStringLiteral("chapters"));
    m_homeLayoutCombo->addItem(QString(), QStringLiteral("matrix"));
    m_homeLayoutCombo->addItem(QString(), QStringLiteral("bento"));
    m_homeLayoutCombo->addItem(QString(), QStringLiteral("list"));
    lform->addRow(m_homeLayoutLabel, m_homeLayoutCombo);

    m_sidebarWidthLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_sidebarWidthSpin = new QSpinBox(layoutCard);
    m_sidebarWidthSpin->setObjectName(QStringLiteral("studioSidebarWidthSpin"));
    m_sidebarWidthSpin->setRange(180, 320);
    m_sidebarWidthSpin->setSuffix(QStringLiteral(" px"));
    lform->addRow(m_sidebarWidthLabel, m_sidebarWidthSpin);

    m_densityLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_densityCombo = new ElaComboBox(layoutCard);
    m_densityCombo->setObjectName(QStringLiteral("studioDensityCombo"));
    m_densityCombo->addItem(QString(), QStringLiteral("compact"));
    m_densityCombo->addItem(QString(), QStringLiteral("comfortable"));
    m_densityCombo->addItem(QString(), QStringLiteral("spacious"));
    lform->addRow(m_densityLabel, m_densityCombo);

    m_typographyLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_typographyCombo = new ElaComboBox(layoutCard);
    m_typographyCombo->setObjectName(QStringLiteral("studioTypographyCombo"));
    m_typographyCombo->addItem(QString(), QStringLiteral("sans"));
    m_typographyCombo->addItem(QString(), QStringLiteral("serif"));
    m_typographyCombo->addItem(QString(), QStringLiteral("mono"));
    lform->addRow(m_typographyLabel, m_typographyCombo);

    m_buttonStyleLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_buttonStyleCombo = new ElaComboBox(layoutCard);
    m_buttonStyleCombo->setObjectName(QStringLiteral("studioButtonStyleCombo"));
    m_buttonStyleCombo->addItem(QString(), QStringLiteral("fluent"));
    m_buttonStyleCombo->addItem(QString(), QStringLiteral("flat"));
    m_buttonStyleCombo->addItem(QString(), QStringLiteral("industrial"));
    m_buttonStyleCombo->addItem(QString(), QStringLiteral("pill"));
    lform->addRow(m_buttonStyleLabel, m_buttonStyleCombo);

    auto* metricsHost = new QWidget(layoutCard);
    auto* metricsRow = new ElaFlowLayout(metricsHost, 0, 12, 8);
    metricsRow->setContentsMargins(0, 0, 0, 0);
    m_radiusSmLabel = ui::label({}, 9, ui::Tone::Secondary, metricsHost);
    m_radiusSmSpin = new QSpinBox(metricsHost);
    m_radiusSmSpin->setObjectName(QStringLiteral("studioRadiusSmSpin"));
    m_radiusSmSpin->setRange(0, 16);
    m_radiusMdLabel = ui::label({}, 9, ui::Tone::Secondary, metricsHost);
    m_radiusMdSpin = new QSpinBox(metricsHost);
    m_radiusMdSpin->setObjectName(QStringLiteral("studioRadiusMdSpin"));
    m_radiusMdSpin->setRange(0, 20);
    m_radiusLgLabel = ui::label({}, 9, ui::Tone::Secondary, metricsHost);
    m_radiusLgSpin = new QSpinBox(metricsHost);
    m_radiusLgSpin->setObjectName(QStringLiteral("studioRadiusLgSpin"));
    m_radiusLgSpin->setRange(0, 24);
    m_borderWidthLabel = ui::label({}, 9, ui::Tone::Secondary, metricsHost);
    m_borderWidthSpin = new QSpinBox(metricsHost);
    m_borderWidthSpin->setObjectName(QStringLiteral("studioBorderWidthSpin"));
    m_borderWidthSpin->setRange(0, 3);
    metricsRow->addWidget(makeMetricPair(metricsHost, m_radiusSmLabel, m_radiusSmSpin));
    metricsRow->addWidget(makeMetricPair(metricsHost, m_radiusMdLabel, m_radiusMdSpin));
    metricsRow->addWidget(makeMetricPair(metricsHost, m_radiusLgLabel, m_radiusLgSpin));
    metricsRow->addWidget(makeMetricPair(metricsHost, m_borderWidthLabel, m_borderWidthSpin));
    lform->addRow(metricsHost);
    layout->addWidget(layoutCard);

    auto bindText = [this](ElaLineEdit* edit, auto setter) {
        connect(edit, &QLineEdit::textChanged, this, [this, setter](const QString& text) {
            if (m_syncing) return;
            setter(text);
            scheduleAuditRefresh();
        });
    };
    bindText(m_idEdit, [this](const QString& t) { m_draft.id = t.trimmed(); });
    bindText(m_nameEnEdit, [this](const QString& t) { m_draft.name[QStringLiteral("en")] = t.trimmed(); });
    bindText(m_nameZhCnEdit, [this](const QString& t) {
        if (t.trimmed().isEmpty()) m_draft.name.remove(QStringLiteral("zh_CN"));
        else m_draft.name[QStringLiteral("zh_CN")] = t.trimmed();
    });
    bindText(m_nameZhTwEdit, [this](const QString& t) {
        if (t.trimmed().isEmpty()) m_draft.name.remove(QStringLiteral("zh_TW"));
        else m_draft.name[QStringLiteral("zh_TW")] = t.trimmed();
    });
    bindText(m_descEnEdit, [this](const QString& t) { m_draft.description[QStringLiteral("en")] = t.trimmed(); });
    bindText(m_authorEdit, [this](const QString& t) { m_draft.author = t.trimmed(); });
    bindText(m_versionEdit, [this](const QString& t) { m_draft.version = t.trimmed(); });

    connect(m_shellCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.layout.shell = m_shellCombo->currentData().toString();
        scheduleAuditRefresh();
    });
    connect(m_homeLayoutCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.layout.homeLayout = m_homeLayoutCombo->currentData().toString();
        scheduleAuditRefresh();
    });
    connect(m_sidebarWidthSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.layout.sidebarWidth = v;
        scheduleAuditRefresh();
    });
    connect(m_densityCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.layout.density = m_densityCombo->currentData().toString();
        scheduleAuditRefresh();
    });
    connect(m_typographyCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.metrics.typography = m_typographyCombo->currentData().toString();
        scheduleAuditRefresh();
    });
    connect(m_buttonStyleCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.metrics.buttonStyle = m_buttonStyleCombo->currentData().toString();
        m_draft.metrics.shadowStyle = (m_draft.metrics.buttonStyle == QLatin1String("fluent"))
            ? QStringLiteral("subtle")
            : QStringLiteral("none");
        scheduleAuditRefresh();
    });
    connect(m_radiusSmSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.radiusSm = v;
        scheduleAuditRefresh();
    });
    connect(m_radiusMdSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.radiusMd = v;
        scheduleAuditRefresh();
    });
    connect(m_radiusLgSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.radiusLg = v;
        scheduleAuditRefresh();
    });
    connect(m_borderWidthSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.borderWidth = v;
        scheduleAuditRefresh();
    });

    return page;
}

QWidget* ThemeStudioPage::buildColorsTab()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(12);

    // Algorithmic brand generator card
    auto* genCard = ui::makeCard(page);
    auto* genLayout = new QVBoxLayout(genCard);
    genLayout->setContentsMargins(16, 14, 16, 14);
    genLayout->setSpacing(10);

    m_generatorHeading = ui::label({}, 12, ui::Tone::Primary, genCard);
    genLayout->addWidget(m_generatorHeading);

    auto* genHost = new QWidget(genCard);
    auto* genRow = new ElaFlowLayout(genHost, 0, 8, 8);
    genRow->setContentsMargins(0, 0, 0, 0);
    m_brandSwatchBtn = new QToolButton(genHost);
    m_brandSwatchBtn->setObjectName(QStringLiteral("studioBrandPickBtn"));
    m_brandSwatchBtn->setFixedSize(32, 32);
    m_brandSwatchBtn->setCursor(Qt::PointingHandCursor);
    styleSwatch(m_brandSwatchBtn, QColor(QStringLiteral("#2563EB")));

    m_brandHexEdit = new ElaLineEdit(genHost);
    m_brandHexEdit->setObjectName(QStringLiteral("studioBrandHexEdit"));
    m_brandHexEdit->setFont(ui::monoFont(9));
    m_brandHexEdit->setText(QStringLiteral("#2563EB"));
    m_brandHexEdit->setFixedWidth(104);

    m_greyTempCombo = new ElaComboBox(genHost);
    m_greyTempCombo->setObjectName(QStringLiteral("studioGreyTempCombo"));
    m_greyTempCombo->addItem(QString(), static_cast<int>(theme::GreyTemperature::Cool));
    m_greyTempCombo->addItem(QString(), static_cast<int>(theme::GreyTemperature::Neutral));
    m_greyTempCombo->addItem(QString(), static_cast<int>(theme::GreyTemperature::Warm));

    m_generateBtn = new ElaPushButton(genHost);
    m_generateBtn->setObjectName(QStringLiteral("studioGeneratePaletteBtn"));
    ui::primaryButton(m_generateBtn);

    genRow->addWidget(m_brandSwatchBtn);
    genRow->addWidget(m_brandHexEdit);
    genRow->addWidget(m_greyTempCombo);
    genRow->addWidget(m_generateBtn);
    genLayout->addWidget(genHost);
    layout->addWidget(genCard);

    connect(m_brandHexEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        QColor c;
        if (ThemeStudioAudit::parseStrictHexColor(text, &c)) {
            styleSwatch(m_brandSwatchBtn, c);
        }
    });
    connect(m_brandSwatchBtn, &QToolButton::clicked, this, [this] {
        QColor current;
        if (!ThemeStudioAudit::parseStrictHexColor(m_brandHexEdit->text(), &current)) {
            current = QColor(QStringLiteral("#2563EB"));
        }
        const QColor picked = QColorDialog::getColor(current, this, tr("Choose Brand Primary Color"));
        if (picked.isValid()) {
            m_brandHexEdit->setText(picked.name(QColor::HexRgb).toUpper());
        }
    });
    connect(m_generateBtn, &ElaPushButton::clicked, this, [this] {
        QColor brand;
        if (!ThemeStudioAudit::parseStrictHexColor(m_brandHexEdit->text(), &brand)) {
            setStatus(tr("Please enter a valid #RRGGBB brand hex color."), true);
            return;
        }
        const auto temp = static_cast<theme::GreyTemperature>(m_greyTempCombo->currentData().toInt());
        m_draft.light = theme::ThemePalette::generateFromBrand(brand, temp, false);
        m_draft.dark = theme::ThemePalette::generateFromBrand(brand, temp, true);
        syncTokenEditorsFromDraft();
        updatePreviewsAndAudits();
        setStatus(tr("Generated Light and Dark semantic palettes from %1.").arg(brand.name().toUpper()), false, true);
    });

    // Token fine-tuner card
    auto* tokCard = ui::makeCard(page);
    auto* tokLayout = new QVBoxLayout(tokCard);
    tokLayout->setContentsMargins(16, 14, 16, 14);
    tokLayout->setSpacing(10);

    auto* tokHeaderHost = new QWidget(tokCard);
    auto* tokHeader = new ElaFlowLayout(tokHeaderHost, 0, 8, 6);
    tokHeader->setContentsMargins(0, 0, 0, 0);
    m_tokensHeading = ui::label({}, 12, ui::Tone::Primary, tokHeaderHost);
    m_editLightBtn = new ElaPushButton(tokHeaderHost);
    m_editLightBtn->setObjectName(QStringLiteral("studioEditLightBtn"));
    m_editLightBtn->setCheckable(true);
    m_editDarkBtn = new ElaPushButton(tokHeaderHost);
    m_editDarkBtn->setObjectName(QStringLiteral("studioEditDarkBtn"));
    m_editDarkBtn->setCheckable(true);
    tokHeader->addWidget(m_tokensHeading);
    tokHeader->addWidget(m_editLightBtn);
    tokHeader->addWidget(m_editDarkBtn);
    tokLayout->addWidget(tokHeaderHost);

    m_tokenGrid = new QGridLayout;
    m_tokenGrid->setSpacing(8);
    for (const auto& def : ThemeStudioAudit::tokenDefinitions()) {
        auto* cell = new QWidget(tokCard);
        auto* cellRow = new QHBoxLayout(cell);
        cellRow->setContentsMargins(0, 0, 0, 0);
        cellRow->setSpacing(6);
        auto* lbl = ui::label(tr(def.labelSource), 9, ui::Tone::Secondary, cell);
        lbl->setWordWrap(false);
        auto* swatch = new QToolButton(cell);
        swatch->setFixedSize(26, 26);
        swatch->setCursor(Qt::PointingHandCursor);
        auto* edit = new ElaLineEdit(cell);
        edit->setObjectName(QStringLiteral("studioToken_") + def.key);
        edit->setFont(ui::monoFont(9));
        edit->setFixedWidth(92);
        cellRow->addWidget(lbl, 1);
        cellRow->addWidget(swatch);
        cellRow->addWidget(edit);

        const QString key = def.key;
        m_tokenRows.append({key, def.labelSource, lbl, swatch, edit, cell});

        connect(swatch, &QToolButton::clicked, this, [this, key] {
            const theme::ThemePalette& pal = m_editingDarkPalette ? m_draft.dark : m_draft.light;
            const QColor cur = ThemeStudioAudit::tokenColor(pal, key);
            const QColor picked = QColorDialog::getColor(cur, this, tr("Pick color for %1").arg(key));
            if (picked.isValid()) {
                setTokenColor(key, picked);
            }
        });
        connect(edit, &QLineEdit::textEdited, this, [this, key](const QString& text) {
            if (m_syncing) return;
            QColor parsed;
            if (ThemeStudioAudit::parseStrictHexColor(text, &parsed)) {
                setTokenColor(key, parsed);
            }
        });
    }
    tokLayout->addLayout(m_tokenGrid);
    layout->addWidget(tokCard);

    connect(m_editLightBtn, &ElaPushButton::clicked, this, [this] {
        m_editingDarkPalette = false;
        ui::styleSegmentedButton(m_editLightBtn, true);
        ui::styleSegmentedButton(m_editDarkBtn, false);
        syncTokenEditorsFromDraft();
    });
    connect(m_editDarkBtn, &ElaPushButton::clicked, this, [this] {
        m_editingDarkPalette = true;
        ui::styleSegmentedButton(m_editLightBtn, false);
        ui::styleSegmentedButton(m_editDarkBtn, true);
        syncTokenEditorsFromDraft();
    });
    ui::styleSegmentedButton(m_editLightBtn, true);
    ui::styleSegmentedButton(m_editDarkBtn, false);

    // Accent presets card
    auto* accCard = ui::makeCard(page);
    auto* accLayout = new QVBoxLayout(accCard);
    accLayout->setContentsMargins(16, 14, 16, 14);
    accLayout->setSpacing(8);

    m_accentsHeading = ui::label({}, 12, ui::Tone::Primary, accCard);
    accLayout->addWidget(m_accentsHeading);

    m_accentList = new QListWidget(accCard);
    m_accentList->setObjectName(QStringLiteral("studioAccentList"));
    m_accentList->setFixedHeight(84);
    accLayout->addWidget(m_accentList);

    auto* accHost = new QWidget(accCard);
    auto* accRow = new ElaFlowLayout(accHost, 0, 6, 6);
    accRow->setContentsMargins(0, 0, 0, 0);
    m_accentNameEdit = new ElaLineEdit(accHost);
    m_accentNameEdit->setObjectName(QStringLiteral("studioAccentNameEdit"));
    m_accentNameEdit->setMinimumWidth(140);
    m_accentLightEdit = new ElaLineEdit(accHost);
    m_accentLightEdit->setObjectName(QStringLiteral("studioAccentLightEdit"));
    m_accentLightEdit->setFont(ui::monoFont(9));
    m_accentLightEdit->setFixedWidth(92);
    m_accentDarkEdit = new ElaLineEdit(accHost);
    m_accentDarkEdit->setObjectName(QStringLiteral("studioAccentDarkEdit"));
    m_accentDarkEdit->setFont(ui::monoFont(9));
    m_accentDarkEdit->setFixedWidth(92);
    m_addAccentBtn = new ElaPushButton(accHost);
    m_addAccentBtn->setObjectName(QStringLiteral("studioAddAccentBtn"));
    m_removeAccentBtn = new ElaPushButton(accHost);
    m_removeAccentBtn->setObjectName(QStringLiteral("studioRemoveAccentBtn"));
    accRow->addWidget(m_accentNameEdit);
    accRow->addWidget(m_accentLightEdit);
    accRow->addWidget(m_accentDarkEdit);
    accRow->addWidget(m_addAccentBtn);
    accRow->addWidget(m_removeAccentBtn);
    accLayout->addWidget(accHost);
    layout->addWidget(accCard);

    connect(m_addAccentBtn, &ElaPushButton::clicked, this, [this] {
        const QString name = m_accentNameEdit->text().trimmed();
        QColor lc, dc;
        if (name.isEmpty()
            || !ThemeStudioAudit::parseStrictHexColor(m_accentLightEdit->text(), &lc)
            || !ThemeStudioAudit::parseStrictHexColor(m_accentDarkEdit->text(), &dc)) {
            setStatus(tr("Enter accent name plus valid Light and Dark #RRGGBB colors."), true);
            return;
        }
        theme::ThemeAccentPreset preset;
        preset.id = ThemeStudioAudit::uniqueAccentSlug(name, m_draft.accents);
        preset.name = name;
        preset.light = lc;
        preset.lightHover = theme::ThemeColorMath::blend(lc, Qt::black, 0.14);
        preset.dark = dc;
        preset.darkHover = theme::ThemeColorMath::blend(dc, Qt::white, 0.14);
        m_draft.accents.append(preset);
        m_accentNameEdit->clear();
        syncAccentListFromDraft();
        updatePreviewsAndAudits();
    });
    connect(m_removeAccentBtn, &ElaPushButton::clicked, this, [this] {
        const int row = m_accentList->currentRow();
        if (row < 0 || row >= m_draft.accents.size()) return;
        m_draft.accents.removeAt(row);
        syncAccentListFromDraft();
        updatePreviewsAndAudits();
    });

    return page;
}

QWidget* ThemeStudioPage::buildQssTab()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(12);

    auto* qssCard = ui::makeCard(page);
    auto* qssLayout = new QVBoxLayout(qssCard);
    qssLayout->setContentsMargins(16, 14, 16, 14);
    qssLayout->setSpacing(8);

    m_qssHeading = ui::label({}, 12, ui::Tone::Primary, qssCard);
    m_qssHint = ui::label({}, 9, ui::Tone::Secondary, qssCard);
    m_qssEdit = new QPlainTextEdit(qssCard);
    m_qssEdit->setObjectName(QStringLiteral("studioQssEdit"));
    m_qssEdit->setFont(ui::monoFont(9));
    m_qssEdit->setMinimumHeight(120);
    m_qssStatus = ui::label({}, 9, ui::Tone::Secondary, qssCard);
    m_qssStatus->setObjectName(QStringLiteral("studioQssStatus"));

    qssLayout->addWidget(m_qssHeading);
    qssLayout->addWidget(m_qssHint);
    qssLayout->addWidget(m_qssEdit);
    qssLayout->addWidget(m_qssStatus);
    layout->addWidget(qssCard);

    auto* jsonCard = ui::makeCard(page);
    auto* jsonLayout = new QVBoxLayout(jsonCard);
    jsonLayout->setContentsMargins(16, 14, 16, 14);
    jsonLayout->setSpacing(8);
    m_jsonHeading = ui::label({}, 12, ui::Tone::Primary, jsonCard);
    m_jsonPreview = new QPlainTextEdit(jsonCard);
    m_jsonPreview->setObjectName(QStringLiteral("studioJsonPreview"));
    m_jsonPreview->setFont(ui::monoFont(9));
    m_jsonPreview->setReadOnly(true);
    m_jsonPreview->setMinimumHeight(140);
    jsonLayout->addWidget(m_jsonHeading);
    jsonLayout->addWidget(m_jsonPreview);
    layout->addWidget(jsonCard);

    connect(m_qssEdit, &QPlainTextEdit::textChanged, this, [this] {
        if (m_syncing) return;
        m_draft.overrideQss = m_qssEdit->toPlainText();
        scheduleAuditRefresh();
    });

    return page;
}


void ThemeStudioPage::retranslate()
{
    m_titleLabel->setText(tr("Theme Studio"));
    m_subtitleLabel->setText(tr("Design, audit WCAG contrast, live-preview, and export shareable .tbtheme packages."));

    ui::setButtonText(m_loadTemplateBtn, tr("Load Template"));
    ui::setButtonText(m_tryOnBtn, tr("Try on Window"));
    ui::setButtonText(m_saveBtn, tr("Save & Activate"));
    ui::setButtonText(m_exportBtn, tr("Export .tbtheme"));

    m_contrastTitle->setText(tr("Live WCAG 2.1 Contrast Audit (AA >= 4.5:1)"));
    ui::setButtonText(m_fixContrastBtn, tr("Fix Contrast"));

    ui::setButtonText(m_tabIdentityBtn, tr("Identity & Layout"));
    ui::setButtonText(m_tabColorsBtn, tr("Colors & Accents"));
    ui::setButtonText(m_tabQssBtn, tr("Safe QSS & JSON"));

    m_idLabel->setText(tr("Theme ID"));
    m_nameEnLabel->setText(tr("Name (English)"));
    m_nameZhCnLabel->setText(tr("Name (Simplified Chinese)"));
    m_nameZhTwLabel->setText(tr("Name (Traditional Chinese)"));
    m_descEnLabel->setText(tr("Description"));
    m_authorLabel->setText(tr("Author"));
    m_versionLabel->setText(tr("Version"));

    m_shellLabel->setText(tr("Shell Layout"));
    m_shellCombo->setItemText(0, tr("Classic"));
    m_shellCombo->setItemText(1, tr("Workbench (IDE + Status Bar)"));
    m_shellCombo->setItemText(2, tr("Top Nav (No Sidebar)"));
    m_shellCombo->setItemText(3, tr("Rail + Drawer"));
    m_shellCombo->setItemText(4, tr("Inset Canvas"));
    m_shellCombo->setItemText(5, tr("Sidebar (Legacy)"));

    m_homeLayoutLabel->setText(tr("Home View"));
    m_homeLayoutCombo->setItemText(0, tr("Cards"));
    m_homeLayoutCombo->setItemText(1, tr("Workbench"));
    m_homeLayoutCombo->setItemText(2, tr("Chapters"));
    m_homeLayoutCombo->setItemText(3, tr("Numbered Matrix"));
    m_homeLayoutCombo->setItemText(4, tr("Bento Hero"));
    m_homeLayoutCombo->setItemText(5, tr("Compact List"));

    m_sidebarWidthLabel->setText(tr("Sidebar Width"));
    m_densityLabel->setText(tr("Density"));
    m_densityCombo->setItemText(0, tr("Compact"));
    m_densityCombo->setItemText(1, tr("Comfortable"));
    m_densityCombo->setItemText(2, tr("Spacious"));

    m_typographyLabel->setText(tr("Typography"));
    m_typographyCombo->setItemText(0, tr("Sans (Default)"));
    m_typographyCombo->setItemText(1, tr("Serif (Editorial)"));
    m_typographyCombo->setItemText(2, tr("Monospace (Technical)"));

    m_buttonStyleLabel->setText(tr("Button Style"));
    m_buttonStyleCombo->setItemText(0, tr("Fluent (Soft Shadow)"));
    m_buttonStyleCombo->setItemText(1, tr("Flat (1px Crisp Border)"));
    m_buttonStyleCombo->setItemText(2, tr("Industrial (Sharp Hard Edge)"));
    m_buttonStyleCombo->setItemText(3, tr("Pill (Rounded Capsule)"));

    m_radiusSmLabel->setText(tr("Radius Sm"));
    m_radiusMdLabel->setText(tr("Md"));
    m_radiusLgLabel->setText(tr("Lg"));
    m_borderWidthLabel->setText(tr("Border"));

    m_generatorHeading->setText(tr("Algorithmic Palette Generator"));
    m_greyTempCombo->setItemText(0, tr("Cool"));
    m_greyTempCombo->setItemText(1, tr("Neutral"));
    m_greyTempCombo->setItemText(2, tr("Warm"));
    ui::setButtonText(m_generateBtn, tr("Generate Light & Dark"));
    m_tokensHeading->setText(tr("Fine-Tune Semantic Tokens"));
    ui::setButtonText(m_editLightBtn, tr("Light Tokens"));
    ui::setButtonText(m_editDarkBtn, tr("Dark Tokens"));

    for (auto& row : m_tokenRows) {
        if (row.label && row.labelSource) {
            row.label->setText(tr(row.labelSource));
        }
    }

    m_accentsHeading->setText(tr("Live Accent Presets"));
    m_accentNameEdit->setPlaceholderText(tr("Accent name (e.g. Emerald)"));
    m_accentLightEdit->setPlaceholderText(QStringLiteral("#0A7B6D"));
    m_accentDarkEdit->setPlaceholderText(QStringLiteral("#14B8A6"));
    ui::setButtonText(m_addAccentBtn, tr("Add"));
    ui::setButtonText(m_removeAccentBtn, tr("Remove"));

    m_qssHeading->setText(tr("Optional Safe QSS Override"));
    m_qssHint->setText(tr("Available tokens: {{primary}}, {{surface_bg}}, {{canvas_bg}}, {{border}}, {{text_primary}}, {{radius_md}}. External URLs and @import are blocked."));
    m_jsonHeading->setText(tr("Generated theme.json Manifest Preview"));

    populateTemplateCombo();
    updatePreviewsAndAudits();
}

}  // namespace theme_studio
