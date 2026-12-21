#include "ThemeStudioPage.h"

#include "ThemePreviewWidget.h"
#include "ThemeStudioAudit.h"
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
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

namespace theme_studio {
namespace {

constexpr int kSingleColumnBreakpoint = 760;
constexpr int kDebounceMs = 120;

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

void applySubtleTabStyle(ElaPushButton* button, const bool selected)
{
    if (!button) return;
    button->setProperty("tbSegBound", true);
    button->setProperty("tbPrimaryFill", false);
    const auto light = ui::themeManager()
        ? ui::themeManager()->effectivePalette(false)
        : theme::ThemePalette::classicLight();
    const auto dark = ui::themeManager()
        ? ui::themeManager()->effectivePalette(true)
        : theme::ThemePalette::classicDark();
    const QColor lHover = theme::ThemeColorMath::blend(light.surfaceBg, light.primary, 0.08);
    const QColor dHover = theme::ThemeColorMath::blend(dark.surfaceBg, dark.primary, 0.12);
    const QColor lPress = theme::ThemeColorMath::blend(light.surfaceBg, light.primary, 0.14);
    const QColor dPress = theme::ThemeColorMath::blend(dark.surfaceBg, dark.primary, 0.20);

    button->setLightDefaultColor(selected ? light.primaryTint : Qt::transparent);
    button->setLightHoverColor(selected ? light.primaryTint : lHover);
    button->setLightPressColor(lPress);
    button->setLightTextColor(selected ? light.primaryTintText : light.textSecondary);

    button->setDarkDefaultColor(selected ? dark.primaryTint : Qt::transparent);
    button->setDarkHoverColor(selected ? dark.primaryTint : dHover);
    button->setDarkPressColor(dPress);
    button->setDarkTextColor(selected ? dark.primaryTintText : dark.textSecondary);
    button->update();
}

}  // namespace

ThemeStudioPage::ThemeStudioPage(QWidget* parent, theme::ThemeManager* themeManager, AppSettings* settings)
    : ToolPage(parent),
      m_themeManager(themeManager ? themeManager : ui::themeManager()),
      m_settings(settings)
{
    setObjectName(QStringLiteral("themeStudioPage"));

    m_refreshTimer = new QTimer(this);
    m_refreshTimer->setSingleShot(true);
    m_refreshTimer->setInterval(kDebounceMs);
    connect(m_refreshTimer, &QTimer::timeout, this, &ThemeStudioPage::updatePreviewsAndAudits);

    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {22, 18, 22, 24}, 14);
    m_scroll = scroll;
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(this);
    content->setMinimumWidth(0);

    m_titleLabel = ui::label({}, 18, ui::Tone::Primary, content);
    layout->addWidget(m_titleLabel);

    m_subtitleLabel = ui::label({}, 10, ui::Tone::Secondary, content);
    layout->addWidget(m_subtitleLabel);

    // Top workflow toolbar card
    auto* actionCard = ui::makeCard(content);
    auto* actionOuter = new QVBoxLayout(actionCard);
    actionOuter->setContentsMargins(16, 12, 16, 12);
    actionOuter->setSpacing(10);

    auto* templateHost = new QWidget(actionCard);
    auto* templateRow = new ElaFlowLayout(templateHost, 0, 8, 8);
    templateRow->setContentsMargins(0, 0, 0, 0);
    m_templateCombo = new ElaComboBox(templateHost);
    m_templateCombo->setObjectName(QStringLiteral("studioTemplateCombo"));
    m_templateCombo->setMinimumWidth(180);
    m_templateCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_loadTemplateBtn = new ElaPushButton(templateHost);
    m_loadTemplateBtn->setObjectName(QStringLiteral("studioLoadTemplateBtn"));
    templateRow->addWidget(m_templateCombo);
    templateRow->addWidget(m_loadTemplateBtn);
    actionOuter->addWidget(templateHost);

    auto* buttonsHost = new QWidget(actionCard);
    auto* buttonsRow = new ElaFlowLayout(buttonsHost, 0, 8, 8);
    buttonsRow->setContentsMargins(0, 0, 0, 0);
    m_tryOnBtn = new ElaPushButton(buttonsHost);
    m_tryOnBtn->setObjectName(QStringLiteral("studioTryOnBtn"));
    m_tryOnBtn->setCheckable(true);
    ui::styleSegmentedButton(m_tryOnBtn, false);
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
    auto* previewCard = ui::makeCard(content);
    auto* previewOuter = new QVBoxLayout(previewCard);
    previewOuter->setContentsMargins(16, 14, 16, 14);
    previewOuter->setSpacing(10);

    m_previewGrid = new QGridLayout;
    m_previewGrid->setContentsMargins(0, 0, 0, 0);
    m_previewGrid->setSpacing(12);
    m_previewLight = new ui::ThemePreviewWidget(false, previewCard);
    m_previewLight->setObjectName(QStringLiteral("studioPreviewLight"));
    m_previewDark = new ui::ThemePreviewWidget(true, previewCard);
    m_previewDark->setObjectName(QStringLiteral("studioPreviewDark"));
    m_previewGrid->addWidget(m_previewLight, 0, 0);
    m_previewGrid->addWidget(m_previewDark, 0, 1);
    m_previewGrid->setColumnStretch(0, 1);
    m_previewGrid->setColumnStretch(1, 1);
    previewOuter->addLayout(m_previewGrid);

    auto* auditHost = new QWidget(previewCard);
    auto* auditRow = new ElaFlowLayout(auditHost, 0, 10, 8);
    auditRow->setContentsMargins(0, 0, 0, 0);
    auto* auditTextWrap = new QWidget(auditHost);
    auto* auditCol = new QVBoxLayout(auditTextWrap);
    auditCol->setContentsMargins(0, 0, 0, 0);
    auditCol->setSpacing(2);
    m_contrastTitle = ui::label({}, 10, ui::Tone::Primary, auditTextWrap);
    m_contrastSummary = ui::label({}, 9, ui::Tone::Secondary, auditTextWrap);
    m_contrastSummary->setObjectName(QStringLiteral("studioContrastSummary"));
    auditCol->addWidget(m_contrastTitle);
    auditCol->addWidget(m_contrastSummary);
    m_fixContrastBtn = new ElaPushButton(auditHost);
    m_fixContrastBtn->setObjectName(QStringLiteral("studioFixContrastBtn"));
    auditRow->addWidget(auditTextWrap);
    auditRow->addWidget(m_fixContrastBtn);
    previewOuter->addWidget(auditHost);
    layout->addWidget(previewCard);

    // Editor tabs (wrapping ElaFlowLayout + subtle tint style distinct from primary Save CTA)
    auto* tabHost = new QWidget(content);
    auto* tabRow = new ElaFlowLayout(tabHost, 0, 8, 8);
    tabRow->setContentsMargins(0, 0, 0, 0);
    m_tabIdentityBtn = new ElaPushButton(tabHost);
    m_tabIdentityBtn->setObjectName(QStringLiteral("studioTabIdentity"));
    m_tabIdentityBtn->setCheckable(true);
    m_tabColorsBtn = new ElaPushButton(tabHost);
    m_tabColorsBtn->setObjectName(QStringLiteral("studioTabColors"));
    m_tabColorsBtn->setCheckable(true);
    m_tabQssBtn = new ElaPushButton(tabHost);
    m_tabQssBtn->setObjectName(QStringLiteral("studioTabQss"));
    m_tabQssBtn->setCheckable(true);
    tabRow->addWidget(m_tabIdentityBtn);
    tabRow->addWidget(m_tabColorsBtn);
    tabRow->addWidget(m_tabQssBtn);
    layout->addWidget(tabHost);

    m_tabs = new QStackedWidget(content);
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
    ui::onThemeChanged(this, [this] {
        applyStudioTabStyles();
        refreshSwatches();
    });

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
    updateResponsiveGrids(m_scroll->viewport()->width());
    retranslate();
}

ThemeStudioPage::~ThemeStudioPage()
{
    stopTryOnPreview();
}

void ThemeStudioPage::hideEvent(QHideEvent* event)
{
    if (m_tryOnActive && !(window() && window()->isMinimized())) {
        stopTryOnPreview();
    }
    ToolPage::hideEvent(event);
}

void ThemeStudioPage::updateResponsiveGrids(const int viewportWidth)
{
    const bool single = (viewportWidth > 0 && viewportWidth < kSingleColumnBreakpoint);
    m_singleColumnLayout = single;

    if (m_previewGrid && m_previewLight && m_previewDark) {
        m_previewGrid->removeWidget(m_previewLight);
        m_previewGrid->removeWidget(m_previewDark);
        if (single) {
            m_previewGrid->addWidget(m_previewLight, 0, 0);
            m_previewGrid->addWidget(m_previewDark, 1, 0);
            m_previewGrid->setColumnStretch(0, 1);
            m_previewGrid->setColumnStretch(1, 0);
        } else {
            m_previewGrid->addWidget(m_previewLight, 0, 0);
            m_previewGrid->addWidget(m_previewDark, 0, 1);
            m_previewGrid->setColumnStretch(0, 1);
            m_previewGrid->setColumnStretch(1, 1);
        }
    }

    if (m_tokenGrid) {
        while (QLayoutItem* item = m_tokenGrid->takeAt(0)) delete item;
        const int cols = single ? 1 : 2;
        for (int i = 0; i < m_tokenRows.size(); ++i) {
            m_tokenGrid->addWidget(m_tokenRows[i].cellWidget, i / cols, i % cols);
        }
        m_tokenGrid->setColumnStretch(0, 1);
        m_tokenGrid->setColumnStretch(1, single ? 0 : 1);
    }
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
        copy.id = ThemeStudioAudit::sanitizeSlug(copy.id + QStringLiteral("-custom"));
        copy.builtIn = false;
        copy.sourceDir.clear();
        const QString enName = copy.name.value(QStringLiteral("en"), copy.id);
        copy.name[QStringLiteral("en")] = enName + QStringLiteral(" Custom");
        if (copy.name.contains(QStringLiteral("zh_CN"))) {
            copy.name[QStringLiteral("zh_CN")] += QString::fromUtf8("（自定义）");
        }
        if (copy.name.contains(QStringLiteral("zh_TW"))) {
            copy.name[QStringLiteral("zh_TW")] += QString::fromUtf8("（自訂）");
        }
    }
    loadDraft(copy);
    setStatus(tr("Loaded template '%1'.").arg(templateId));
}

void ThemeStudioPage::loadDraft(const theme::ThemeManifest& manifest)
{
    if (m_refreshTimer) m_refreshTimer->stop();
    m_draft = manifest;
    m_draft.builtIn = false;
    syncUiFromDraft();
    updatePreviewsAndAudits();
}

void ThemeStudioPage::selectTab(const int index)
{
    m_currentTab = std::clamp(index, 0, 2);
    m_tabs->setCurrentIndex(m_currentTab);
    applyStudioTabStyles();
}

void ThemeStudioPage::applyStudioTabStyles()
{
    const std::array<ElaPushButton*, 3> btns{m_tabIdentityBtn, m_tabColorsBtn, m_tabQssBtn};
    for (int i = 0; i < 3; ++i) {
        if (!btns[i]) continue;
        btns[i]->setChecked(i == m_currentTab);
        applySubtleTabStyle(btns[i], i == m_currentTab);
    }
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
        const QColor c = ThemeStudioAudit::tokenColor(pal, row.key);
        styleSwatch(row.swatch, c);
        row.hexEdit->setText(c.name(QColor::HexRgb).toUpper());
    }
    m_syncing = false;
}

void ThemeStudioPage::refreshSwatches()
{
    QColor brand;
    if (!ThemeStudioAudit::parseStrictHexColor(m_brandHexEdit->text(), &brand)) {
        brand = m_draft.light.primary;
    }
    styleSwatch(m_brandSwatchBtn, brand);
    const theme::ThemePalette& pal = m_editingDarkPalette ? m_draft.dark : m_draft.light;
    for (const auto& row : m_tokenRows) {
        styleSwatch(row.swatch, ThemeStudioAudit::tokenColor(pal, row.key));
    }
}

void ThemeStudioPage::syncAccentListFromDraft()
{
    m_accentList->clear();
    for (const auto& acc : m_draft.accents) {
        m_accentList->addItem(QStringLiteral("%1 (%2) — Light %3 / Dark %4")
            .arg(acc.name, acc.id, acc.light.name().toUpper(), acc.dark.name().toUpper()));
    }
}

void ThemeStudioPage::setTokenColor(const QString& key, const QColor& color)
{
    if (!color.isValid()) return;
    theme::ThemePalette& pal = m_editingDarkPalette ? m_draft.dark : m_draft.light;
    if (QColor* field = ThemeStudioAudit::mutableTokenField(pal, key)) {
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
    scheduleAuditRefresh();
}

void ThemeStudioPage::scheduleAuditRefresh()
{
    if (m_refreshTimer) {
        m_refreshTimer->start();
    } else {
        updatePreviewsAndAudits();
    }
}

void ThemeStudioPage::applyContrastFix()
{
    ThemeStudioAudit::fixPaletteContrast(m_draft.light);
    ThemeStudioAudit::fixPaletteContrast(m_draft.dark);
    syncTokenEditorsFromDraft();
    updatePreviewsAndAudits();
}

void ThemeStudioPage::updatePreviewsAndAudits()
{
    if (m_refreshTimer) m_refreshTimer->stop();
    m_previewLight->setManifest(m_draft);
    m_previewDark->setManifest(m_draft);

    const auto report = ThemeStudioAudit::auditManifest(m_draft);
    const bool pass = report.allPass();
    const QString tag = pass ? QStringLiteral("[AA PASS]") : QStringLiteral("[AA FAIL]");
    const QString detail = pass
        ? tr("%1 %2/%3 pairs passed · min contrast %4:1")
              .arg(tag).arg(report.passCount).arg(report.totalPairs).arg(report.worstRatio, 0, 'f', 2)
        : tr("%1 %2/%3 pairs passed · lowest: %4 (%5:1)")
              .arg(tag).arg(report.passCount).arg(report.totalPairs)
              .arg(report.worstFailureLabel).arg(report.worstRatio, 0, 'f', 2);
    m_contrastSummary->setText(detail);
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
        m_qssStatus->setText(tr("Unsafe QSS blocked (ignored in live preview): %1").arg(qssErr));
        ui::setTone(m_qssStatus, ui::Tone::Danger);
    }

    m_jsonPreview->setPlainText(QString::fromUtf8(QJsonDocument(m_draft.toJson()).toJson(QJsonDocument::Indented)));

    if (m_tryOnActive) {
        updateTryOnPreview();
    }
}

void ThemeStudioPage::updateTryOnPreview()
{
    if (!m_themeManager) return;
    theme::ThemeManifest previewCopy = m_draft;
    if (!previewCopy.overrideQss.isEmpty() && !theme::ThemePackage::validateSafeQss(previewCopy.overrideQss)) {
        // Strip unsafe QSS so MainWindow never retains stale dirty QSS during preview.
        previewCopy.overrideQss.clear();
    }
    m_themeManager->setPreviewTheme(previewCopy);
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

    // Save first so try-on state stays intact on failure; then atomically activate without double flash.
    if (!m_themeManager->saveUserTheme(m_draft, error)) {
        return false;
    }
    if (m_settings) {
        m_settings->setActiveThemeId(m_draft.id);
        m_settings->setActiveAccentId({});
    }
    m_themeManager->setActiveTheme(m_draft.id, {});
    stopTryOnPreview();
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

void ThemeStudioPage::changeEvent(QEvent* event)
{
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
}

bool ThemeStudioPage::eventFilter(QObject* watched, QEvent* event)
{
    if (m_scroll && watched == m_scroll->viewport() && event->type() == QEvent::Resize) {
        const auto* re = static_cast<QResizeEvent*>(event);
        updateResponsiveGrids(re->size().width());
    }
    return ToolPage::eventFilter(watched, event);
}

}  // namespace theme_studio
