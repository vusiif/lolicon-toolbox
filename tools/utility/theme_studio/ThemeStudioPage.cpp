#include "ThemeStudioPage.h"

#include "ThemePreviewWidget.h"
#include "UiTheme.h"
#include "services/AppSettings.h"
#include "theme/ThemeColorMath.h"
#include "theme/ThemeManager.h"
#include "theme/ThemePackage.h"

#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>

#include <QColorDialog>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace theme_studio {
namespace {

const QList<std::pair<QString, QString>> kTokenDefs = {
    {QStringLiteral("shell_bg"), QStringLiteral("shell_bg")},
    {QStringLiteral("canvas_bg"), QStringLiteral("canvas_bg")},
    {QStringLiteral("surface_bg"), QStringLiteral("surface_bg")},
    {QStringLiteral("well_bg"), QStringLiteral("well_bg")},
    {QStringLiteral("border"), QStringLiteral("border")},
    {QStringLiteral("border_strong"), QStringLiteral("border_strong")},
    {QStringLiteral("text_primary"), QStringLiteral("text_primary")},
    {QStringLiteral("text_secondary"), QStringLiteral("text_secondary")},
    {QStringLiteral("text_muted"), QStringLiteral("text_muted")},
    {QStringLiteral("primary"), QStringLiteral("primary")},
    {QStringLiteral("primary_hover"), QStringLiteral("primary_hover")},
    {QStringLiteral("primary_text"), QStringLiteral("primary_text")},
    {QStringLiteral("primary_tint"), QStringLiteral("primary_tint")},
    {QStringLiteral("primary_tint_text"), QStringLiteral("primary_tint_text")},
    {QStringLiteral("success"), QStringLiteral("success")},
    {QStringLiteral("danger"), QStringLiteral("danger")},
    {QStringLiteral("warning"), QStringLiteral("warning")},
};

QColor* mutableTokenField(theme::ThemePalette& pal, const QString& key)
{
    if (key == QLatin1String("shell_bg")) return &pal.shellBg;
    if (key == QLatin1String("canvas_bg")) return &pal.canvasBg;
    if (key == QLatin1String("surface_bg")) return &pal.surfaceBg;
    if (key == QLatin1String("well_bg")) return &pal.wellBg;
    if (key == QLatin1String("border")) return &pal.border;
    if (key == QLatin1String("border_strong")) return &pal.borderStrong;
    if (key == QLatin1String("text_primary")) return &pal.textPrimary;
    if (key == QLatin1String("text_secondary")) return &pal.textSecondary;
    if (key == QLatin1String("text_muted")) return &pal.textMuted;
    if (key == QLatin1String("primary")) return &pal.primary;
    if (key == QLatin1String("primary_hover")) return &pal.primaryHover;
    if (key == QLatin1String("primary_text")) return &pal.primaryText;
    if (key == QLatin1String("primary_tint")) return &pal.primaryTint;
    if (key == QLatin1String("primary_tint_text")) return &pal.primaryTintText;
    if (key == QLatin1String("success")) return &pal.success;
    if (key == QLatin1String("danger")) return &pal.danger;
    if (key == QLatin1String("warning")) return &pal.warning;
    return nullptr;
}

QString sanitizeSlug(QString raw)
{
    raw = raw.trimmed().toLower();
    raw.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("-"));
    raw.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (raw.isEmpty() || !raw.at(0).isLetterOrNumber()) {
        raw.prepend(QStringLiteral("custom-"));
    }
    return raw.left(44);
}

void styleSwatch(QToolButton* btn, const QColor& color)
{
    if (!btn) return;
    btn->setStyleSheet(QStringLiteral(
        "QToolButton { background: %1; border: 1px solid #888888; border-radius: 5px; }")
        .arg(color.name(QColor::HexRgb)));
}

void fixPaletteContrast(theme::ThemePalette& p)
{
    p.textPrimary = theme::ThemeColorMath::ensureContrast(p.textPrimary, p.surfaceBg, 4.5);
    p.textSecondary = theme::ThemeColorMath::ensureContrast(p.textSecondary, p.surfaceBg, 4.5);
    p.textMuted = theme::ThemeColorMath::ensureContrast(p.textMuted, p.surfaceBg, 4.5);
    p.primaryText = theme::ThemeColorMath::ensureContrast(p.primaryText, p.primary, 4.5);
    p.primaryTintText = theme::ThemeColorMath::ensureContrast(p.primaryTintText, p.primaryTint, 4.5);
    p.success = theme::ThemeColorMath::ensureContrast(p.success, p.surfaceBg, 4.5);
    p.danger = theme::ThemeColorMath::ensureContrast(p.danger, p.surfaceBg, 4.5);
    p.warning = theme::ThemeColorMath::ensureContrast(p.warning, p.surfaceBg, 4.5);
}

}  // namespace

ThemeStudioPage::ThemeStudioPage(QWidget* parent, theme::ThemeManager* themeManager, AppSettings* settings)
    : ToolPage(parent),
      m_themeManager(themeManager ? themeManager : ui::themeManager()),
      m_settings(settings)
{
    setObjectName(QStringLiteral("themeStudioPage"));

    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {28, 22, 28, 28}, 14);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    Q_UNUSED(content);

    m_titleLabel = ui::label({}, 18, ui::Tone::Primary, this);
    layout->addWidget(m_titleLabel);

    m_subtitleLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    layout->addWidget(m_subtitleLabel);

    // Top workflow toolbar card
    auto* actionCard = ui::makeCard(this);
    auto* actionOuter = new QVBoxLayout(actionCard);
    actionOuter->setContentsMargins(16, 12, 16, 12);
    actionOuter->setSpacing(10);

    auto* templateRow = new QHBoxLayout;
    templateRow->setSpacing(8);
    m_templateCombo = new ElaComboBox(actionCard);
    m_templateCombo->setObjectName(QStringLiteral("studioTemplateCombo"));
    m_templateCombo->setMinimumWidth(160);
    m_loadTemplateBtn = new ElaPushButton(actionCard);
    m_loadTemplateBtn->setObjectName(QStringLiteral("studioLoadTemplateBtn"));
    templateRow->addWidget(m_templateCombo, 1);
    templateRow->addWidget(m_loadTemplateBtn);
    actionOuter->addLayout(templateRow);

    auto* buttonsHost = new QWidget(actionCard);
    auto* buttonsRow = new ElaFlowLayout(buttonsHost, 0, 8, 8);
    buttonsRow->setContentsMargins(0, 0, 0, 0);
    m_tryOnBtn = new ElaPushButton(buttonsHost);
    m_tryOnBtn->setObjectName(QStringLiteral("studioTryOnBtn"));
    m_tryOnBtn->setCheckable(true);
    m_saveBtn = new ElaPushButton(buttonsHost);
    m_saveBtn->setObjectName(QStringLiteral("studioSaveBtn"));
    ui::primaryButton(m_saveBtn);
    m_exportBtn = new ElaPushButton(buttonsHost);
    m_exportBtn->setObjectName(QStringLiteral("studioExportBtn"));
    buttonsRow->addWidget(m_tryOnBtn);
    buttonsRow->addWidget(m_saveBtn);
    buttonsRow->addWidget(m_exportBtn);
    actionOuter->addWidget(buttonsHost);

    m_statusLabel = ui::label({}, 10, ui::Tone::Secondary, actionCard);
    m_statusLabel->setObjectName(QStringLiteral("studioStatusLabel"));
    actionOuter->addWidget(m_statusLabel);
    layout->addWidget(actionCard);

    // Live Light/Dark miniature previews + WCAG Contrast Audit card
    auto* previewCard = ui::makeCard(this);
    auto* previewOuter = new QVBoxLayout(previewCard);
    previewOuter->setContentsMargins(16, 14, 16, 14);
    previewOuter->setSpacing(10);

    auto* previewGrid = new QGridLayout;
    previewGrid->setContentsMargins(0, 0, 0, 0);
    previewGrid->setSpacing(12);
    m_previewLight = new ui::ThemePreviewWidget(false, previewCard);
    m_previewLight->setObjectName(QStringLiteral("studioPreviewLight"));
    m_previewDark = new ui::ThemePreviewWidget(true, previewCard);
    m_previewDark->setObjectName(QStringLiteral("studioPreviewDark"));
    previewGrid->addWidget(m_previewLight, 0, 0);
    previewGrid->addWidget(m_previewDark, 0, 1);
    previewGrid->setColumnStretch(0, 1);
    previewGrid->setColumnStretch(1, 1);
    previewOuter->addLayout(previewGrid);

    auto* auditRow = new QHBoxLayout;
    auditRow->setSpacing(10);
    auto* auditCol = new QVBoxLayout;
    auditCol->setSpacing(2);
    m_contrastTitle = ui::label({}, 10, ui::Tone::Primary, previewCard);
    m_contrastSummary = ui::label({}, 9, ui::Tone::Secondary, previewCard);
    m_contrastSummary->setObjectName(QStringLiteral("studioContrastSummary"));
    auditCol->addWidget(m_contrastTitle);
    auditCol->addWidget(m_contrastSummary);
    auditRow->addLayout(auditCol, 1);

    m_fixContrastBtn = new ElaPushButton(previewCard);
    m_fixContrastBtn->setObjectName(QStringLiteral("studioFixContrastBtn"));
    auditRow->addWidget(m_fixContrastBtn, 0, Qt::AlignVCenter);
    previewOuter->addLayout(auditRow);
    layout->addWidget(previewCard);

    // Editor segmented tabs
    auto* tabRow = new QHBoxLayout;
    tabRow->setSpacing(8);
    m_tabIdentityBtn = new ElaPushButton(this);
    m_tabIdentityBtn->setObjectName(QStringLiteral("studioTabIdentity"));
    m_tabIdentityBtn->setCheckable(true);
    m_tabColorsBtn = new ElaPushButton(this);
    m_tabColorsBtn->setObjectName(QStringLiteral("studioTabColors"));
    m_tabColorsBtn->setCheckable(true);
    m_tabQssBtn = new ElaPushButton(this);
    m_tabQssBtn->setObjectName(QStringLiteral("studioTabQss"));
    m_tabQssBtn->setCheckable(true);
    tabRow->addWidget(m_tabIdentityBtn);
    tabRow->addWidget(m_tabColorsBtn);
    tabRow->addWidget(m_tabQssBtn);
    tabRow->addStretch(1);
    layout->addLayout(tabRow);

    m_tabs = new QStackedWidget(this);
    m_tabs->addWidget(buildIdentityTab());
    m_tabs->addWidget(buildColorsTab());
    m_tabs->addWidget(buildQssTab());
    layout->addWidget(m_tabs);
    layout->addStretch(1);

    connect(m_tabIdentityBtn, &ElaPushButton::clicked, this, [this] { selectTab(0); });
    connect(m_tabColorsBtn, &ElaPushButton::clicked, this, [this] { selectTab(1); });
    connect(m_tabQssBtn, &ElaPushButton::clicked, this, [this] { selectTab(2); });

    connect(m_loadTemplateBtn, &ElaPushButton::clicked, this, [this] {
        loadTemplateById(m_templateCombo->currentData().toString());
    });
    connect(m_tryOnBtn, &ElaPushButton::toggled, this, [this](const bool checked) {
        m_tryOnActive = checked;
        ui::styleSegmentedButton(m_tryOnBtn, checked);
        if (checked) {
            updateTryOnPreview();
            setStatus(tr("Live try-on active. Leaving Theme Studio will automatically restore your saved theme."));
        } else {
            stopTryOnPreview();
            setStatus(tr("Live try-on disabled; restored your saved theme."));
        }
    });
    connect(m_fixContrastBtn, &ElaPushButton::clicked, this, [this] {
        applyContrastFix();
        setStatus(tr("Adjusted foreground colors to meet WCAG AA (>= 4.5:1) contrast."), false, true);
    });
    connect(m_saveBtn, &ElaPushButton::clicked, this, [this] {
        QString err;
        if (!saveCurrentTheme(&err)) {
            setStatus(tr("Save failed: %1").arg(err), true);
            return;
        }
        setStatus(tr("Saved and activated theme '%1'.").arg(m_draft.id), false, true);
    });
    connect(m_exportBtn, &ElaPushButton::clicked, this, [this] {
        const QString defaultFile = m_draft.id + QStringLiteral(".tbtheme");
        const QString path = QFileDialog::getSaveFileName(
            this, tr("Export Theme Package"), defaultFile, tr("Toolbox Theme Packages (*.tbtheme)"));
        if (path.isEmpty()) return;
        QString err;
        if (!exportCurrentThemeToPath(path, &err)) {
            setStatus(tr("Export failed: %1").arg(err), true);
            return;
        }
        setStatus(tr("Exported theme package to %1").arg(path), false, true);
    });

    if (m_themeManager) {
        connect(m_themeManager, &theme::ThemeManager::themesChanged, this, &ThemeStudioPage::populateTemplateCombo);
    }

    // Initialize default starter draft
    populateTemplateCombo();
    theme::ThemeManifest starter = theme::ThemeManifest::builtinClassic();
    starter.id = QStringLiteral("my-custom-theme");
    starter.builtIn = false;
    starter.author = QStringLiteral("Custom");
    starter.name = {
        {QStringLiteral("en"), QStringLiteral("My Custom Theme")},
        {QStringLiteral("zh_CN"), QStringLiteral("我的自定义主题")},
        {QStringLiteral("zh_TW"), QStringLiteral("我的自訂主題")},
    };
    starter.description = {{QStringLiteral("en"), QStringLiteral("Created with Toolbox Theme Studio.")}};
    loadDraft(starter);
    selectTab(0);
    retranslate();
}

ThemeStudioPage::~ThemeStudioPage()
{
    stopTryOnPreview();
}

void ThemeStudioPage::hideEvent(QHideEvent* event)
{
    if (m_tryOnActive) {
        stopTryOnPreview();
    }
    ToolPage::hideEvent(event);
}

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

    m_idLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_idEdit = new ElaLineEdit(metaCard);
    m_idEdit->setObjectName(QStringLiteral("studioIdEdit"));
    form->addRow(m_idLabel, m_idEdit);

    m_nameEnLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_nameEnEdit = new ElaLineEdit(metaCard);
    m_nameEnEdit->setObjectName(QStringLiteral("studioNameEnEdit"));
    form->addRow(m_nameEnLabel, m_nameEnEdit);

    m_nameZhCnLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_nameZhCnEdit = new ElaLineEdit(metaCard);
    m_nameZhCnEdit->setObjectName(QStringLiteral("studioNameZhCnEdit"));
    form->addRow(m_nameZhCnLabel, m_nameZhCnEdit);

    m_nameZhTwLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_nameZhTwEdit = new ElaLineEdit(metaCard);
    m_nameZhTwEdit->setObjectName(QStringLiteral("studioNameZhTwEdit"));
    form->addRow(m_nameZhTwLabel, m_nameZhTwEdit);

    m_descEnLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_descEnEdit = new ElaLineEdit(metaCard);
    m_descEnEdit->setObjectName(QStringLiteral("studioDescEnEdit"));
    form->addRow(m_descEnLabel, m_descEnEdit);

    m_authorLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_authorEdit = new ElaLineEdit(metaCard);
    m_authorEdit->setObjectName(QStringLiteral("studioAuthorEdit"));
    form->addRow(m_authorLabel, m_authorEdit);

    m_versionLabel = ui::label({}, 10, ui::Tone::Secondary, metaCard);
    m_versionEdit = new ElaLineEdit(metaCard);
    m_versionEdit->setObjectName(QStringLiteral("studioVersionEdit"));
    form->addRow(m_versionLabel, m_versionEdit);
    layout->addWidget(metaCard);

    auto* layoutCard = ui::makeCard(page);
    auto* lform = new QFormLayout(layoutCard);
    lform->setContentsMargins(16, 14, 16, 14);
    lform->setSpacing(10);
    lform->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_shellLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_shellCombo = new ElaComboBox(layoutCard);
    m_shellCombo->setObjectName(QStringLiteral("studioShellCombo"));
    m_shellCombo->addItem(QStringLiteral("Classic"), QStringLiteral("classic"));
    m_shellCombo->addItem(QStringLiteral("Workbench (IDE + Status Bar)"), QStringLiteral("workbench"));
    m_shellCombo->addItem(QStringLiteral("Top Nav (No Sidebar)"), QStringLiteral("top-nav"));
    m_shellCombo->addItem(QStringLiteral("Rail + Drawer"), QStringLiteral("rail-drawer"));
    m_shellCombo->addItem(QStringLiteral("Inset Canvas"), QStringLiteral("inset-canvas"));
    m_shellCombo->addItem(QStringLiteral("Sidebar (Legacy)"), QStringLiteral("sidebar"));
    lform->addRow(m_shellLabel, m_shellCombo);

    m_homeLayoutLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_homeLayoutCombo = new ElaComboBox(layoutCard);
    m_homeLayoutCombo->setObjectName(QStringLiteral("studioHomeLayoutCombo"));
    m_homeLayoutCombo->addItem(QStringLiteral("Cards"), QStringLiteral("cards"));
    m_homeLayoutCombo->addItem(QStringLiteral("Workbench"), QStringLiteral("workbench"));
    m_homeLayoutCombo->addItem(QStringLiteral("Chapters"), QStringLiteral("chapters"));
    m_homeLayoutCombo->addItem(QStringLiteral("Numbered Matrix"), QStringLiteral("matrix"));
    m_homeLayoutCombo->addItem(QStringLiteral("Bento Hero"), QStringLiteral("bento"));
    m_homeLayoutCombo->addItem(QStringLiteral("Compact List"), QStringLiteral("list"));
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
    m_densityCombo->addItem(QStringLiteral("Compact"), QStringLiteral("compact"));
    m_densityCombo->addItem(QStringLiteral("Comfortable"), QStringLiteral("comfortable"));
    m_densityCombo->addItem(QStringLiteral("Spacious"), QStringLiteral("spacious"));
    lform->addRow(m_densityLabel, m_densityCombo);

    m_typographyLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_typographyCombo = new ElaComboBox(layoutCard);
    m_typographyCombo->setObjectName(QStringLiteral("studioTypographyCombo"));
    m_typographyCombo->addItem(QStringLiteral("Sans (Default)"), QStringLiteral("sans"));
    m_typographyCombo->addItem(QStringLiteral("Serif (Editorial)"), QStringLiteral("serif"));
    m_typographyCombo->addItem(QStringLiteral("Monospace (Technical)"), QStringLiteral("mono"));
    lform->addRow(m_typographyLabel, m_typographyCombo);

    m_buttonStyleLabel = ui::label({}, 10, ui::Tone::Secondary, layoutCard);
    m_buttonStyleCombo = new ElaComboBox(layoutCard);
    m_buttonStyleCombo->setObjectName(QStringLiteral("studioButtonStyleCombo"));
    m_buttonStyleCombo->addItem(QStringLiteral("Fluent (Soft Shadow)"), QStringLiteral("fluent"));
    m_buttonStyleCombo->addItem(QStringLiteral("Flat (1px Crisp Border)"), QStringLiteral("flat"));
    m_buttonStyleCombo->addItem(QStringLiteral("Industrial (Sharp Hard Edge)"), QStringLiteral("industrial"));
    m_buttonStyleCombo->addItem(QStringLiteral("Pill (Rounded Capsule)"), QStringLiteral("pill"));
    lform->addRow(m_buttonStyleLabel, m_buttonStyleCombo);

    auto* metricsHost = new QWidget(layoutCard);
    auto* metricsRow = new ElaFlowLayout(metricsHost, 0, 8, 8);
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
    metricsRow->addWidget(m_radiusSmLabel);
    metricsRow->addWidget(m_radiusSmSpin);
    metricsRow->addWidget(m_radiusMdLabel);
    metricsRow->addWidget(m_radiusMdSpin);
    metricsRow->addWidget(m_radiusLgLabel);
    metricsRow->addWidget(m_radiusLgSpin);
    metricsRow->addWidget(m_borderWidthLabel);
    metricsRow->addWidget(m_borderWidthSpin);
    lform->addRow(metricsHost);
    layout->addWidget(layoutCard);

    auto bindText = [this](ElaLineEdit* edit, auto setter) {
        connect(edit, &QLineEdit::textChanged, this, [this, setter](const QString& text) {
            if (m_syncing) return;
            setter(text);
            updatePreviewsAndAudits();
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
        updatePreviewsAndAudits();
    });
    connect(m_homeLayoutCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.layout.homeLayout = m_homeLayoutCombo->currentData().toString();
        updatePreviewsAndAudits();
    });
    connect(m_sidebarWidthSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.layout.sidebarWidth = v;
        updatePreviewsAndAudits();
    });
    connect(m_densityCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.layout.density = m_densityCombo->currentData().toString();
        updatePreviewsAndAudits();
    });
    connect(m_typographyCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.metrics.typography = m_typographyCombo->currentData().toString();
        updatePreviewsAndAudits();
    });
    connect(m_buttonStyleCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (m_syncing) return;
        m_draft.metrics.buttonStyle = m_buttonStyleCombo->currentData().toString();
        m_draft.metrics.shadowStyle = (m_draft.metrics.buttonStyle == QLatin1String("fluent"))
            ? QStringLiteral("subtle")
            : QStringLiteral("none");
        updatePreviewsAndAudits();
    });
    connect(m_radiusSmSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.radiusSm = v;
        updatePreviewsAndAudits();
    });
    connect(m_radiusMdSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.radiusMd = v;
        updatePreviewsAndAudits();
    });
    connect(m_radiusLgSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.radiusLg = v;
        updatePreviewsAndAudits();
    });
    connect(m_borderWidthSpin, &QSpinBox::valueChanged, this, [this](const int v) {
        if (m_syncing) return;
        m_draft.metrics.borderWidth = v;
        updatePreviewsAndAudits();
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

    auto* genRow = new QHBoxLayout;
    genRow->setSpacing(8);
    m_brandSwatchBtn = new QToolButton(genCard);
    m_brandSwatchBtn->setObjectName(QStringLiteral("studioBrandPickBtn"));
    m_brandSwatchBtn->setFixedSize(32, 32);
    m_brandSwatchBtn->setCursor(Qt::PointingHandCursor);
    styleSwatch(m_brandSwatchBtn, QColor(QStringLiteral("#2563EB")));

    m_brandHexEdit = new ElaLineEdit(genCard);
    m_brandHexEdit->setObjectName(QStringLiteral("studioBrandHexEdit"));
    m_brandHexEdit->setText(QStringLiteral("#2563EB"));
    m_brandHexEdit->setFixedWidth(104);

    m_greyTempCombo = new ElaComboBox(genCard);
    m_greyTempCombo->setObjectName(QStringLiteral("studioGreyTempCombo"));
    m_greyTempCombo->addItem(QStringLiteral("Cool"), static_cast<int>(theme::GreyTemperature::Cool));
    m_greyTempCombo->addItem(QStringLiteral("Neutral"), static_cast<int>(theme::GreyTemperature::Neutral));
    m_greyTempCombo->addItem(QStringLiteral("Warm"), static_cast<int>(theme::GreyTemperature::Warm));

    m_generateBtn = new ElaPushButton(genCard);
    m_generateBtn->setObjectName(QStringLiteral("studioGeneratePaletteBtn"));
    ui::primaryButton(m_generateBtn);

    genRow->addWidget(m_brandSwatchBtn);
    genRow->addWidget(m_brandHexEdit);
    genRow->addWidget(m_greyTempCombo);
    genRow->addWidget(m_generateBtn);
    genRow->addStretch(1);
    genLayout->addLayout(genRow);
    layout->addWidget(genCard);

    connect(m_brandHexEdit, &QLineEdit::textChanged, this, [this](const QString& text) {
        const QColor c(text.trimmed());
        if (c.isValid()) styleSwatch(m_brandSwatchBtn, c);
    });
    connect(m_brandSwatchBtn, &QToolButton::clicked, this, [this] {
        const QColor current(m_brandHexEdit->text().trimmed());
        const QColor picked = QColorDialog::getColor(current.isValid() ? current : QColor(QStringLiteral("#2563EB")),
                                                     this, tr("Choose Brand Primary Color"));
        if (picked.isValid()) {
            m_brandHexEdit->setText(picked.name(QColor::HexRgb).toUpper());
        }
    });
    connect(m_generateBtn, &ElaPushButton::clicked, this, [this] {
        const QColor brand(m_brandHexEdit->text().trimmed());
        if (!brand.isValid()) {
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

    auto* tokHeader = new QHBoxLayout;
    m_tokensHeading = ui::label({}, 12, ui::Tone::Primary, tokCard);
    tokHeader->addWidget(m_tokensHeading, 1);
    m_editLightBtn = new ElaPushButton(tokCard);
    m_editLightBtn->setObjectName(QStringLiteral("studioEditLightBtn"));
    m_editLightBtn->setCheckable(true);
    m_editDarkBtn = new ElaPushButton(tokCard);
    m_editDarkBtn->setObjectName(QStringLiteral("studioEditDarkBtn"));
    m_editDarkBtn->setCheckable(true);
    tokHeader->addWidget(m_editLightBtn);
    tokHeader->addWidget(m_editDarkBtn);
    tokLayout->addLayout(tokHeader);

    auto* grid = new QGridLayout;
    grid->setSpacing(8);
    int idx = 0;
    for (const auto& [key, display] : kTokenDefs) {
        const int r = idx / 2;
        const int c = (idx % 2) * 3;
        auto* lbl = ui::label(display, 9, ui::Tone::Secondary, tokCard);
        auto* swatch = new QToolButton(tokCard);
        swatch->setFixedSize(26, 26);
        swatch->setCursor(Qt::PointingHandCursor);
        auto* edit = new ElaLineEdit(tokCard);
        edit->setObjectName(QStringLiteral("studioToken_") + key);
        edit->setFixedWidth(92);

        grid->addWidget(lbl, r, c);
        grid->addWidget(swatch, r, c + 1);
        grid->addWidget(edit, r, c + 2);

        m_tokenRows.append({key, swatch, edit});

        connect(swatch, &QToolButton::clicked, this, [this, key] {
            const theme::ThemePalette& pal = m_editingDarkPalette ? m_draft.dark : m_draft.light;
            const QColor cur = tokenColor(pal, key);
            const QColor picked = QColorDialog::getColor(cur, this, tr("Pick color for %1").arg(key));
            if (picked.isValid()) {
                setTokenColor(key, picked);
            }
        });
        connect(edit, &QLineEdit::textEdited, this, [this, key](const QString& text) {
            if (m_syncing) return;
            const QColor parsed(text.trimmed());
            if (parsed.isValid()) {
                setTokenColor(key, parsed);
            }
        });
        ++idx;
    }
    tokLayout->addLayout(grid);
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

    auto* accRow = new QHBoxLayout;
    accRow->setSpacing(6);
    m_accentNameEdit = new ElaLineEdit(accCard);
    m_accentNameEdit->setObjectName(QStringLiteral("studioAccentNameEdit"));
    m_accentLightEdit = new ElaLineEdit(accCard);
    m_accentLightEdit->setObjectName(QStringLiteral("studioAccentLightEdit"));
    m_accentLightEdit->setFixedWidth(92);
    m_accentDarkEdit = new ElaLineEdit(accCard);
    m_accentDarkEdit->setObjectName(QStringLiteral("studioAccentDarkEdit"));
    m_accentDarkEdit->setFixedWidth(92);
    m_addAccentBtn = new ElaPushButton(accCard);
    m_addAccentBtn->setObjectName(QStringLiteral("studioAddAccentBtn"));
    m_removeAccentBtn = new ElaPushButton(accCard);
    m_removeAccentBtn->setObjectName(QStringLiteral("studioRemoveAccentBtn"));
    accRow->addWidget(m_accentNameEdit, 1);
    accRow->addWidget(m_accentLightEdit);
    accRow->addWidget(m_accentDarkEdit);
    accRow->addWidget(m_addAccentBtn);
    accRow->addWidget(m_removeAccentBtn);
    accLayout->addLayout(accRow);
    layout->addWidget(accCard);

    connect(m_addAccentBtn, &ElaPushButton::clicked, this, [this] {
        const QString name = m_accentNameEdit->text().trimmed();
        const QColor lc(m_accentLightEdit->text().trimmed());
        const QColor dc(m_accentDarkEdit->text().trimmed());
        if (name.isEmpty() || !lc.isValid() || !dc.isValid()) {
            setStatus(tr("Enter accent name plus valid Light and Dark #RRGGBB colors."), true);
            return;
        }
        theme::ThemeAccentPreset preset;
        preset.id = sanitizeSlug(name);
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
    m_jsonPreview->setReadOnly(true);
    m_jsonPreview->setMinimumHeight(140);
    jsonLayout->addWidget(m_jsonHeading);
    jsonLayout->addWidget(m_jsonPreview);
    layout->addWidget(jsonCard);

    connect(m_qssEdit, &QPlainTextEdit::textChanged, this, [this] {
        if (m_syncing) return;
        m_draft.overrideQss = m_qssEdit->toPlainText();
        updatePreviewsAndAudits();
    });

    return page;
}

void ThemeStudioPage::populateTemplateCombo()
{
    if (!m_templateCombo) return;
    const QSignalBlocker blocker(m_templateCombo);
    const QString prev = m_templateCombo->currentData().toString();
    m_templateCombo->clear();
    m_templateCombo->addItem(tr("Blank Starter"), QStringLiteral("__blank__"));
    if (m_themeManager) {
        const QString loc = m_settings ? m_settings->locale() : QStringLiteral("en");
        for (const auto& t : m_themeManager->themes()) {
            const QString tag = t.builtIn ? tr("Official") : tr("Custom");
            m_templateCombo->addItem(QStringLiteral("%1 (%2)").arg(t.localizedName(loc), tag), t.id);
        }
    }
    const int idx = m_templateCombo->findData(prev);
    m_templateCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void ThemeStudioPage::loadTemplateById(const QString& templateId)
{
    if (templateId == QLatin1String("__blank__") || !m_themeManager) {
        theme::ThemeManifest m = theme::ThemeManifest::builtinClassic();
        m.id = QStringLiteral("my-custom-theme");
        m.builtIn = false;
        m.sourceDir.clear();
        m.name = {{QStringLiteral("en"), QStringLiteral("My Custom Theme")}};
        m.description = {{QStringLiteral("en"), QStringLiteral("Created with Toolbox Theme Studio.")}};
        loadDraft(m);
        setStatus(tr("Loaded blank starter template."));
        return;
    }

    const auto found = m_themeManager->findTheme(templateId);
    if (!found.has_value()) return;
    theme::ThemeManifest copy = *found;
    if (copy.builtIn) {
        copy.id = sanitizeSlug(copy.id + QStringLiteral("-custom"));
        copy.builtIn = false;
        copy.sourceDir.clear();
        const QString enName = copy.name.value(QStringLiteral("en"), copy.id);
        copy.name[QStringLiteral("en")] = enName + QStringLiteral(" Custom");
    }
    loadDraft(copy);
    setStatus(tr("Loaded template '%1'.").arg(templateId));
}

void ThemeStudioPage::loadDraft(const theme::ThemeManifest& manifest)
{
    m_draft = manifest;
    m_draft.builtIn = false;
    syncUiFromDraft();
    updatePreviewsAndAudits();
}

void ThemeStudioPage::selectTab(const int index)
{
    m_currentTab = std::clamp(index, 0, 2);
    m_tabs->setCurrentIndex(m_currentTab);
    ui::styleSegmentedButton(m_tabIdentityBtn, m_currentTab == 0);
    ui::styleSegmentedButton(m_tabColorsBtn, m_currentTab == 1);
    ui::styleSegmentedButton(m_tabQssBtn, m_currentTab == 2);
}

void ThemeStudioPage::syncUiFromDraft()
{
    m_syncing = true;
    m_idEdit->setText(m_draft.id);
    m_nameEnEdit->setText(m_draft.name.value(QStringLiteral("en")));
    m_nameZhCnEdit->setText(m_draft.name.value(QStringLiteral("zh_CN")));
    m_nameZhTwEdit->setText(m_draft.name.value(QStringLiteral("zh_TW")));
    m_descEnEdit->setText(m_draft.description.value(QStringLiteral("en")));
    m_authorEdit->setText(m_draft.author);
    m_versionEdit->setText(m_draft.version);

    if (const int idx = m_shellCombo->findData(m_draft.layout.shell); idx >= 0) m_shellCombo->setCurrentIndex(idx);
    if (const int idx = m_homeLayoutCombo->findData(m_draft.layout.homeLayout); idx >= 0) m_homeLayoutCombo->setCurrentIndex(idx);
    m_sidebarWidthSpin->setValue(m_draft.layout.sidebarWidth);
    if (const int idx = m_densityCombo->findData(m_draft.layout.density); idx >= 0) m_densityCombo->setCurrentIndex(idx);
    if (const int idx = m_typographyCombo->findData(m_draft.metrics.typography); idx >= 0) m_typographyCombo->setCurrentIndex(idx);
    if (const int idx = m_buttonStyleCombo->findData(m_draft.metrics.buttonStyle); idx >= 0) m_buttonStyleCombo->setCurrentIndex(idx);
    m_radiusSmSpin->setValue(m_draft.metrics.radiusSm);
    m_radiusMdSpin->setValue(m_draft.metrics.radiusMd);
    m_radiusLgSpin->setValue(m_draft.metrics.radiusLg);
    m_borderWidthSpin->setValue(m_draft.metrics.borderWidth);

    m_brandHexEdit->setText(m_draft.light.primary.name(QColor::HexRgb).toUpper());
    styleSwatch(m_brandSwatchBtn, m_draft.light.primary);
    m_qssEdit->setPlainText(m_draft.overrideQss);
    m_syncing = false;

    syncTokenEditorsFromDraft();
    syncAccentListFromDraft();
}

void ThemeStudioPage::syncTokenEditorsFromDraft()
{
    m_syncing = true;
    const theme::ThemePalette& pal = m_editingDarkPalette ? m_draft.dark : m_draft.light;
    for (const auto& row : m_tokenRows) {
        const QColor c = tokenColor(pal, row.key);
        styleSwatch(row.swatch, c);
        row.hexEdit->setText(c.name(QColor::HexRgb).toUpper());
    }
    m_syncing = false;
}

void ThemeStudioPage::syncAccentListFromDraft()
{
    m_accentList->clear();
    for (const auto& acc : m_draft.accents) {
        m_accentList->addItem(QStringLiteral("%1 (%2) — Light %3 / Dark %4")
            .arg(acc.name, acc.id, acc.light.name().toUpper(), acc.dark.name().toUpper()));
    }
}

QColor ThemeStudioPage::tokenColor(const theme::ThemePalette& pal, const QString& key) const
{
    if (key == QLatin1String("shell_bg")) return pal.shellBg;
    if (key == QLatin1String("canvas_bg")) return pal.canvasBg;
    if (key == QLatin1String("surface_bg")) return pal.surfaceBg;
    if (key == QLatin1String("well_bg")) return pal.wellBg;
    if (key == QLatin1String("border")) return pal.border;
    if (key == QLatin1String("border_strong")) return pal.borderStrong;
    if (key == QLatin1String("text_primary")) return pal.textPrimary;
    if (key == QLatin1String("text_secondary")) return pal.textSecondary;
    if (key == QLatin1String("text_muted")) return pal.textMuted;
    if (key == QLatin1String("primary")) return pal.primary;
    if (key == QLatin1String("primary_hover")) return pal.primaryHover;
    if (key == QLatin1String("primary_text")) return pal.primaryText;
    if (key == QLatin1String("primary_tint")) return pal.primaryTint;
    if (key == QLatin1String("primary_tint_text")) return pal.primaryTintText;
    if (key == QLatin1String("success")) return pal.success;
    if (key == QLatin1String("danger")) return pal.danger;
    if (key == QLatin1String("warning")) return pal.warning;
    return {};
}

void ThemeStudioPage::setTokenColor(const QString& key, const QColor& color)
{
    if (!color.isValid()) return;
    theme::ThemePalette& pal = m_editingDarkPalette ? m_draft.dark : m_draft.light;
    if (QColor* field = mutableTokenField(pal, key)) {
        *field = color;
    }
    for (const auto& row : m_tokenRows) {
        if (row.key == key) {
            styleSwatch(row.swatch, color);
            if (row.hexEdit->text().trimmed().compare(color.name(QColor::HexRgb), Qt::CaseInsensitive) != 0) {
                const QSignalBlocker b(row.hexEdit);
                row.hexEdit->setText(color.name(QColor::HexRgb).toUpper());
            }
            break;
        }
    }
    updatePreviewsAndAudits();
}

void ThemeStudioPage::applyContrastFix()
{
    fixPaletteContrast(m_draft.light);
    fixPaletteContrast(m_draft.dark);
    syncTokenEditorsFromDraft();
    updatePreviewsAndAudits();
}

void ThemeStudioPage::updatePreviewsAndAudits()
{
    m_previewLight->setManifest(m_draft);
    m_previewDark->setManifest(m_draft);

    auto checkPair = [](const QColor& fg, const QColor& bg) {
        return theme::ThemeColorMath::contrastRatio(fg, bg);
    };
    const double lTxt = checkPair(m_draft.light.textPrimary, m_draft.light.surfaceBg);
    const double lSec = checkPair(m_draft.light.textSecondary, m_draft.light.surfaceBg);
    const double lBtn = checkPair(m_draft.light.primaryText, m_draft.light.primary);
    const double dTxt = checkPair(m_draft.dark.textPrimary, m_draft.dark.surfaceBg);
    const double dSec = checkPair(m_draft.dark.textSecondary, m_draft.dark.surfaceBg);
    const double dBtn = checkPair(m_draft.dark.primaryText, m_draft.dark.primary);

    const double worst = std::min({lTxt, lSec, lBtn, dTxt, dSec, dBtn});
    const bool pass = worst >= 4.5;
    m_contrastSummary->setText(
        tr("Light: text %1:1 · secondary %2:1 · button %3:1  |  Dark: text %4:1 · secondary %5:1 · button %6:1")
            .arg(lTxt, 0, 'f', 2).arg(lSec, 0, 'f', 2).arg(lBtn, 0, 'f', 2)
            .arg(dTxt, 0, 'f', 2).arg(dSec, 0, 'f', 2).arg(dBtn, 0, 'f', 2));
    ui::setTone(m_contrastSummary, pass ? ui::Tone::Success : ui::Tone::Danger);

    // Validate QSS live
    QString qssErr;
    if (m_draft.overrideQss.trimmed().isEmpty()) {
        m_qssStatus->setText(tr("No custom QSS override (optional)."));
        ui::setTone(m_qssStatus, ui::Tone::Secondary);
    } else if (theme::ThemePackage::validateSafeQss(m_draft.overrideQss, &qssErr)) {
        m_qssStatus->setText(tr("Safe QSS check passed."));
        ui::setTone(m_qssStatus, ui::Tone::Success);
    } else {
        m_qssStatus->setText(tr("Unsafe QSS blocked: %1").arg(qssErr));
        ui::setTone(m_qssStatus, ui::Tone::Danger);
    }

    // Refresh JSON preview
    m_jsonPreview->setPlainText(QString::fromUtf8(QJsonDocument(m_draft.toJson()).toJson(QJsonDocument::Indented)));

    if (m_tryOnActive) {
        updateTryOnPreview();
    }
}

void ThemeStudioPage::updateTryOnPreview()
{
    if (!m_themeManager) return;
    if (!m_draft.overrideQss.isEmpty() && !theme::ThemePackage::validateSafeQss(m_draft.overrideQss)) {
        return;
    }
    m_themeManager->setPreviewTheme(m_draft);
}

void ThemeStudioPage::stopTryOnPreview()
{
    if (m_tryOnActive) {
        m_tryOnActive = false;
        if (m_tryOnBtn) {
            const QSignalBlocker blocker(m_tryOnBtn);
            m_tryOnBtn->setChecked(false);
            ui::styleSegmentedButton(m_tryOnBtn, false);
        }
    }
    if (m_themeManager && m_themeManager->isPreviewActive()) {
        m_themeManager->setPreviewTheme(std::nullopt);
    }
}

bool ThemeStudioPage::saveCurrentTheme(QString* error)
{
    if (!m_themeManager) {
        if (error) *error = tr("Theme manager is unavailable.");
        return false;
    }
    if (!theme::ThemeManifest::isValidId(m_draft.id)) {
        if (error) *error = tr("Theme ID must match [a-z0-9][a-z0-9_-]{0,47}.");
        return false;
    }
    if (!m_draft.overrideQss.isEmpty() && !theme::ThemePackage::validateSafeQss(m_draft.overrideQss, error)) {
        return false;
    }

    stopTryOnPreview();
    if (!m_themeManager->saveUserTheme(m_draft, error)) {
        return false;
    }
    m_themeManager->setActiveTheme(m_draft.id, {});
    if (m_settings) {
        m_settings->setActiveThemeId(m_draft.id);
        m_settings->setActiveAccentId({});
    }
    populateTemplateCombo();
    return true;
}

bool ThemeStudioPage::exportCurrentThemeToPath(const QString& destinationPath, QString* error)
{
    if (!theme::ThemeManifest::isValidId(m_draft.id)) {
        if (error) *error = tr("Theme ID must match [a-z0-9][a-z0-9_-]{0,47}.");
        return false;
    }
    if (!m_draft.overrideQss.isEmpty() && !theme::ThemePackage::validateSafeQss(m_draft.overrideQss, error)) {
        return false;
    }
    return theme::ThemePackage::exportPackage(m_draft, destinationPath, error);
}

void ThemeStudioPage::setStatus(const QString& text, const bool isError, const bool isSuccess)
{
    m_statusLabel->setText(text);
    ui::setTone(m_statusLabel, isError ? ui::Tone::Danger : (isSuccess ? ui::Tone::Success : ui::Tone::Secondary));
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
    m_homeLayoutLabel->setText(tr("Home View"));
    m_sidebarWidthLabel->setText(tr("Sidebar Width"));
    m_densityLabel->setText(tr("Density"));
    m_typographyLabel->setText(tr("Typography"));
    m_buttonStyleLabel->setText(tr("Button Style"));
    m_radiusSmLabel->setText(tr("Radius Sm"));
    m_radiusMdLabel->setText(tr("Md"));
    m_radiusLgLabel->setText(tr("Lg"));
    m_borderWidthLabel->setText(tr("Border"));

    m_generatorHeading->setText(tr("Algorithmic Palette Generator"));
    ui::setButtonText(m_generateBtn, tr("Generate Light & Dark"));
    m_tokensHeading->setText(tr("Fine-Tune Semantic Tokens"));
    ui::setButtonText(m_editLightBtn, tr("Light Tokens"));
    ui::setButtonText(m_editDarkBtn, tr("Dark Tokens"));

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

void ThemeStudioPage::changeEvent(QEvent* event)
{
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
}

}  // namespace theme_studio
