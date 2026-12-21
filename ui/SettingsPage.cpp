#include "SettingsPage.h"

#include "SettingsApiTab.h"
#include "SettingsNavigationTab.h"
#include "ThemeChoiceCard.h"
#include "UiTheme.h"
#include "fun_progress/FunProgressBar.h"
#include "fun_progress/FunProgressCatalog.h"
#include "services/AppSettings.h"
#include "theme/ThemeColorMath.h"
#include "theme/ThemeManager.h"
#include "theme/ThemePackage.h"

#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

namespace {

QString sanitizeCloneBaseSlug(QString raw, const int maxLen)
{
    raw = raw.trimmed().toLower();
    raw.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("-"));
    raw.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (raw.isEmpty() || !raw.at(0).isLetterOrNumber()) {
        raw = QStringLiteral("theme");
    }
    return raw.left(std::max(1, maxLen));
}

void applySubtleTabColors(ElaPushButton* button, const bool selected)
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

SettingsPage::SettingsPage(AppSettings& settings, QWidget* parent,
                           const ToolRegistry* tools,
                           NavigationManager* navigation,
                           theme::ThemeManager* themeManager)
    : QWidget(parent),
      m_settings(settings),
      m_themeManager(themeManager ? themeManager : ui::themeManager())
{
    setObjectName(QStringLiteral("settingsPage"));
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {22, 20, 22, 24}, 14);
    m_scroll = scroll;
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(this);
    content->setMinimumWidth(0);

    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    layout->addWidget(m_title);

    auto* tabContainer = new QWidget(content);
    auto* tabRow = new ElaFlowLayout(tabContainer, 0, 8, 8);
    tabRow->setContentsMargins(0, 0, 0, 0);
    m_tabAppearance = new ElaPushButton(tabContainer);
    m_tabAppearance->setObjectName(QStringLiteral("settingsTabAppearance"));
    m_tabAppearance->setCheckable(true);
    m_tabApi = new ElaPushButton(tabContainer);
    m_tabApi->setObjectName(QStringLiteral("settingsTabApi"));
    m_tabApi->setCheckable(true);
    m_tabNavigation = new ElaPushButton(tabContainer);
    m_tabNavigation->setObjectName(QStringLiteral("settingsTabNavigation"));
    m_tabNavigation->setCheckable(true);
    tabRow->addWidget(m_tabAppearance);
    tabRow->addWidget(m_tabApi);
    tabRow->addWidget(m_tabNavigation);
    layout->addWidget(tabContainer);

    m_tabs = new QStackedWidget(content);
    m_tabs->addWidget(buildAppearanceTab());
    m_apiTab = new SettingsApiTab(m_settings, this);
    m_tabs->addWidget(m_apiTab);
    m_navTab = new SettingsNavigationTab(
        m_settings, tools, navigation,
        [this](const QString& title, const QString& text) { return confirmDestructive(title, text); },
        this);
    connect(m_navTab, &SettingsNavigationTab::navigationResetRequested,
            this, &SettingsPage::navigationResetRequested);
    m_tabs->addWidget(m_navTab);
    layout->addWidget(m_tabs, 1);

    connect(m_tabAppearance, &ElaPushButton::clicked, this, [this] { selectTab(0); });
    connect(m_tabApi, &ElaPushButton::clicked, this, [this] { selectTab(1); });
    connect(m_tabNavigation, &ElaPushButton::clicked, this, [this] { selectTab(2); });

    retranslate();
    synchronize();
    selectTab(0);
    m_navTab->updateResponsiveLayout(m_scroll->viewport()->width());

    connect(m_language, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_settings.setLocale(m_language->currentData().toString())) {
            m_error->setText(tr("Could not load translation."));
            ui::setTone(m_error, ui::Tone::Danger);
            synchronize();
        } else {
            m_error->clear();
        }
    });
    connect(m_theme, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.setThemePreference(m_theme->currentData().toString());
    });
    connect(&settings, &AppSettings::localeChanged, this, &SettingsPage::synchronize);
    connect(&settings, &AppSettings::themePreferenceChanged, this, &SettingsPage::synchronize);
    connect(&settings, &AppSettings::themeChanged, this, &SettingsPage::synchronize);
    connect(&settings, &AppSettings::activeThemeChanged, this, &SettingsPage::synchronizeThemeUi);
    connect(&settings, &AppSettings::progressBarStyleChanged, this, &SettingsPage::synchronize);
    if (m_themeManager) {
        connect(m_themeManager, &theme::ThemeManager::themesChanged, this, &SettingsPage::refreshThemeList);
        connect(m_themeManager, &theme::ThemeManager::activeThemeChanged, this, &SettingsPage::synchronizeThemeUi);
    }
    ui::onThemeChanged(this, [this] {
        applyTabStyles();
        const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
        for (auto* w : m_themeCards) {
            if (auto* card = dynamic_cast<ThemeChoiceCard*>(w)) {
                card->setDarkMode(isDark);
            }
        }
        if (m_navTab) m_navTab->updateButtonStates();
    });
}

QWidget* SettingsPage::buildAppearanceTab()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(14);

    auto row = [page, layout](QLabel*& label, ElaComboBox*& combo, const char* name) {
        auto* card = new QFrame(page);
        ui::styleCard(card);
        auto* box = new QHBoxLayout(card);
        box->setContentsMargins(16, 14, 16, 14);
        box->setSpacing(10);
        label = ui::label({}, 11, ui::Tone::Primary, card);
        combo = new ElaComboBox(card);
        combo->setObjectName(name);
        combo->setMinimumWidth(130);
        combo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        box->addWidget(label, 1);
        box->addWidget(combo, 1);
        layout->addWidget(card);
    };

    row(m_languageLabel, m_language, "languageCombo");
    m_language->addItem(QString(), QStringLiteral("system"));
    m_language->addItem("English", "en");
    m_language->addItem(QString::fromUtf8("简体中文"), "zh_CN");
    m_language->addItem(QString::fromUtf8("繁體中文"), "zh_TW");

    row(m_themeLabel, m_theme, "themeCombo");
    m_theme->addItem(QString(), QStringLiteral("system"));
    m_theme->addItem(QString(), QStringLiteral("light"));
    m_theme->addItem(QString(), QStringLiteral("dark"));

    auto* themeCard = ui::makeCard(page);
    auto* themeBox = new QVBoxLayout(themeCard);
    themeBox->setContentsMargins(16, 16, 16, 16);
    themeBox->setSpacing(10);

    m_uiThemeHeading = ui::label({}, 13, ui::Tone::Primary, themeCard);
    themeBox->addWidget(m_uiThemeHeading);

    m_themeCardHost = new QWidget(themeCard);
    m_themeCardHost->setObjectName(QStringLiteral("uiThemeCardPicker"));
    m_themeCardLayout = new ElaFlowLayout(m_themeCardHost, 0, 8, 8);
    m_themeCardLayout->setContentsMargins(0, 2, 0, 4);
    themeBox->addWidget(m_themeCardHost);

    auto* themeForm = new QFormLayout;
    themeForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    themeForm->setRowWrapPolicy(QFormLayout::WrapLongRows);
    m_uiThemeLabel = ui::label({}, 10, ui::Tone::Secondary, themeCard);
    m_uiThemeCombo = new ElaComboBox(themeCard);
    m_uiThemeCombo->setObjectName(QStringLiteral("uiThemeCombo"));
    m_uiThemeCombo->setMinimumWidth(130);
    themeForm->addRow(m_uiThemeLabel, m_uiThemeCombo);

    m_uiAccentLabel = ui::label({}, 10, ui::Tone::Secondary, themeCard);
    m_uiAccentCombo = new ElaComboBox(themeCard);
    m_uiAccentCombo->setObjectName(QStringLiteral("uiAccentCombo"));
    m_uiAccentCombo->setMinimumWidth(130);
    themeForm->addRow(m_uiAccentLabel, m_uiAccentCombo);
    themeBox->addLayout(themeForm);

    m_uiThemeDesc = ui::label({}, 10, ui::Tone::Secondary, themeCard);
    themeBox->addWidget(m_uiThemeDesc);

    auto* btnHost = new QWidget(themeCard);
    auto* btnRow = new ElaFlowLayout(btnHost, 0, 8, 8);
    btnRow->setContentsMargins(0, 2, 0, 0);
    m_importThemeBtn = new ElaPushButton(btnHost);
    m_importThemeBtn->setObjectName(QStringLiteral("importThemeButton"));
    m_cloneThemeBtn = new ElaPushButton(btnHost);
    m_cloneThemeBtn->setObjectName(QStringLiteral("cloneThemeButton"));
    m_exportThemeBtn = new ElaPushButton(btnHost);
    m_exportThemeBtn->setObjectName(QStringLiteral("exportThemeButton"));
    m_deleteThemeBtn = new ElaPushButton(btnHost);
    m_deleteThemeBtn->setObjectName(QStringLiteral("deleteThemeButton"));
    m_openStudioBtn = new ElaPushButton(btnHost);
    m_openStudioBtn->setObjectName(QStringLiteral("openThemeStudioButton"));
    ui::primaryButton(m_openStudioBtn);
    btnRow->addWidget(m_openStudioBtn);
    btnRow->addWidget(m_importThemeBtn);
    btnRow->addWidget(m_cloneThemeBtn);
    btnRow->addWidget(m_exportThemeBtn);
    btnRow->addWidget(m_deleteThemeBtn);
    themeBox->addWidget(btnHost);
    connect(m_openStudioBtn, &ElaPushButton::clicked, this, &SettingsPage::openThemeStudioRequested);

    m_uiThemeStatus = ui::label({}, 10, ui::Tone::Secondary, themeCard);
    m_uiThemeStatus->setObjectName(QStringLiteral("uiThemeStatus"));
    themeBox->addWidget(m_uiThemeStatus);
    layout->addWidget(themeCard);

    // Loading Progress Bar Style card
    auto* progCard = ui::makeCard(page);
    auto* progBox = new QVBoxLayout(progCard);
    progBox->setContentsMargins(16, 14, 16, 14);
    progBox->setSpacing(10);
    m_progressHeading = ui::label({}, 13, ui::Tone::Primary, progCard);
    progBox->addWidget(m_progressHeading);

    auto* progRow = new QHBoxLayout;
    progRow->setSpacing(10);
    m_progressStyleLabel = ui::label({}, 10, ui::Tone::Secondary, progCard);
    m_progressStyleCombo = new ElaComboBox(progCard);
    m_progressStyleCombo->setObjectName(QStringLiteral("progressBarStyleCombo"));
    m_progressStyleCombo->setMinimumWidth(140);
    m_progressStyleCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    progRow->addWidget(m_progressStyleLabel, 0);
    progRow->addWidget(m_progressStyleCombo, 1);
    progBox->addLayout(progRow);

    m_progressPreview = new ui::FunProgressBar(progCard, ui::FunProgressBar::DisplayMode::Inline);
    m_progressPreview->setObjectName(QStringLiteral("settingsProgressPreview"));
    m_progressPreview->setRange(0, 0);
    progBox->addWidget(m_progressPreview);

    auto* progFoot = new QHBoxLayout;
    progFoot->setSpacing(10);
    m_progressDesc = ui::label({}, 9, ui::Tone::Secondary, progCard);
    m_openProgressGalleryBtn = new ElaPushButton(progCard);
    m_openProgressGalleryBtn->setObjectName(QStringLiteral("openProgressGalleryButton"));
    progFoot->addWidget(m_progressDesc, 1);
    progFoot->addWidget(m_openProgressGalleryBtn, 0);
    progBox->addLayout(progFoot);
    layout->addWidget(progCard);

    connect(m_progressStyleCombo, &QComboBox::currentIndexChanged, this, [this] {
        const QString styleId = m_progressStyleCombo->currentData().toString();
        if (!styleId.isEmpty()) {
            m_settings.setProgressBarStyle(styleId);
        }
    });
    connect(m_openProgressGalleryBtn, &ElaPushButton::clicked,
            this, &SettingsPage::openProgressGalleryRequested);

    m_error = ui::label({}, 10, ui::Tone::Danger, page);
    layout->addWidget(m_error);
    layout->addStretch(1);

    connect(m_uiThemeCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_themeManager) return;
        const QString id = m_uiThemeCombo->currentData().toString();
        if (id.isEmpty()) return;
        m_settings.setActiveThemeId(id);
        m_settings.setActiveAccentId({});
        m_themeManager->setActiveTheme(id, {});
    });
    connect(m_uiAccentCombo, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_themeManager || !m_uiAccentCombo->isEnabled()) return;
        const QString accentId = m_uiAccentCombo->currentData().toString();
        m_settings.setActiveAccentId(accentId);
        m_themeManager->setActiveAccent(accentId);
    });
    connect(m_importThemeBtn, &ElaPushButton::clicked, this, [this] {
        if (!m_themeManager) return;
        const QString path = QFileDialog::getOpenFileName(
            this, tr("Import UI Theme Package"), {}, tr("Toolbox Theme Packages (*.tbtheme *.zip)"));
        if (path.isEmpty()) return;

        const auto inspected = theme::ThemePackage::inspectPackage(path);
        if (!inspected.ok) {
            m_uiThemeStatus->setText(tr("Import failed: %1").arg(inspected.error));
            ui::setTone(m_uiThemeStatus, ui::Tone::Danger);
            return;
        }
        if (const auto existing = m_themeManager->findTheme(inspected.manifest.id); existing && !existing->builtIn) {
            if (!confirmDestructive(
                    tr("Overwrite Custom Theme"),
                    tr("A custom theme named '%1' already exists. Overwrite it?")
                        .arg(existing->localizedName(m_settings.locale())))) {
                return;
            }
        }

        QString err;
        const auto imported = m_themeManager->importPackage(path, &err);
        if (!imported) {
            m_uiThemeStatus->setText(tr("Import failed: %1").arg(err));
            ui::setTone(m_uiThemeStatus, ui::Tone::Danger);
            return;
        }
        m_settings.setActiveThemeId(imported->id);
        m_settings.setActiveAccentId({});
        m_themeManager->setActiveTheme(imported->id, {});
        refreshThemeList();
        m_uiThemeStatus->setText(tr("Imported and activated theme: %1").arg(imported->localizedName(m_settings.locale())));
        ui::setTone(m_uiThemeStatus, ui::Tone::Success);
    });
    connect(m_cloneThemeBtn, &ElaPushButton::clicked, this, [this] {
        if (!m_themeManager) return;
        const QString sourceId = m_themeManager->activeThemeId();
        const auto sourceTheme = m_themeManager->findTheme(sourceId);
        const QString sourceName = sourceTheme
            ? sourceTheme->localizedName(m_settings.locale())
            : m_themeManager->activeTheme().localizedName(m_settings.locale());
        bool ok = false;
        const QString newName = QInputDialog::getText(
            this, tr("Clone Theme"), tr("Name for your custom copy:"), QLineEdit::Normal,
            sourceName + tr(" Copy"), &ok).trimmed();
        if (!ok || newName.isEmpty()) return;

        // Keep total ID length <= 48 chars including "-custom" and any numeric suffix.
        const QString suffixTag = QStringLiteral("-custom");
        QString candidateId = sanitizeCloneBaseSlug(sourceId, 48 - suffixTag.size()) + suffixTag;
        for (int n = 2; m_themeManager->findTheme(candidateId).has_value() && n < 100; ++n) {
            const QString num = QString::number(n);
            candidateId = sanitizeCloneBaseSlug(sourceId, 48 - suffixTag.size() - num.size()) + suffixTag + num;
        }
        QString err;
        const auto cloned = m_themeManager->cloneTheme(sourceId, candidateId, newName, &err);
        if (!cloned) {
            m_uiThemeStatus->setText(tr("Clone failed: %1").arg(err));
            ui::setTone(m_uiThemeStatus, ui::Tone::Danger);
            return;
        }
        m_settings.setActiveThemeId(cloned->id);
        m_settings.setActiveAccentId({});
        m_themeManager->setActiveTheme(cloned->id, {});
        refreshThemeList();
        m_uiThemeStatus->setText(tr("Created custom theme %1 in %2").arg(cloned->id, cloned->sourceDir));
        ui::setTone(m_uiThemeStatus, ui::Tone::Success);
    });
    connect(m_exportThemeBtn, &ElaPushButton::clicked, this, [this] {
        if (!m_themeManager || m_themeManager->isPreviewActive()) return;
        const QString id = m_themeManager->activeThemeId();
        const QString dest = QFileDialog::getSaveFileName(
            this, tr("Export Theme Package"), id + QStringLiteral(".tbtheme"),
            tr("Toolbox Theme Package (*.tbtheme)"));
        if (dest.isEmpty()) return;
        QString err;
        if (!m_themeManager->exportTheme(id, dest, &err)) {
            m_uiThemeStatus->setText(tr("Export failed: %1").arg(err));
            ui::setTone(m_uiThemeStatus, ui::Tone::Danger);
            return;
        }
        m_uiThemeStatus->setText(tr("Exported theme package to %1").arg(dest));
        ui::setTone(m_uiThemeStatus, ui::Tone::Success);
    });
    connect(m_deleteThemeBtn, &ElaPushButton::clicked, this, [this] {
        if (!m_themeManager || m_themeManager->isPreviewActive()) return;
        const QString id = m_themeManager->activeThemeId();
        const auto saved = m_themeManager->findTheme(id);
        if (!saved || saved->builtIn) return;
        if (!confirmDestructive(
                tr("Delete Custom Theme"),
                tr("Delete custom theme '%1'? This cannot be undone.")
                    .arg(saved->localizedName(m_settings.locale())))) {
            return;
        }
        QString err;
        if (!m_themeManager->deleteUserTheme(id, &err)) {
            m_uiThemeStatus->setText(tr("Delete failed: %1").arg(err));
            ui::setTone(m_uiThemeStatus, ui::Tone::Danger);
            return;
        }
        m_settings.setActiveThemeId(m_themeManager->activeThemeId());
        m_settings.setActiveAccentId(m_themeManager->activeAccentId());
        refreshThemeList();
        m_uiThemeStatus->setText(tr("Removed custom theme %1.").arg(id));
        ui::setTone(m_uiThemeStatus, ui::Tone::Secondary);
    });

    const bool hasMgr = m_themeManager != nullptr;
    m_uiThemeCombo->setEnabled(hasMgr);
    m_importThemeBtn->setEnabled(hasMgr);
    m_cloneThemeBtn->setEnabled(hasMgr);
    m_exportThemeBtn->setEnabled(hasMgr);
    m_deleteThemeBtn->setEnabled(false);

    return page;
}

bool SettingsPage::confirmDestructive(const QString& title, const QString& text) const
{
    if (window() && window()->testAttribute(Qt::WA_DontShowOnScreen)) {
        return true;
    }
    return QMessageBox::question(
               const_cast<SettingsPage*>(this), title, text,
               QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
        == QMessageBox::Yes;
}

void SettingsPage::selectTab(const int index)
{
    m_currentTab = std::clamp(index, 0, 2);
    m_tabs->setCurrentIndex(m_currentTab);
    applyTabStyles();
}

void SettingsPage::applyTabStyles()
{
    const std::array<ElaPushButton*, 3> btns{m_tabAppearance, m_tabApi, m_tabNavigation};
    for (int i = 0; i < 3; ++i) {
        if (!btns[i]) continue;
        btns[i]->setChecked(i == m_currentTab);
        applySubtleTabColors(btns[i], i == m_currentTab);
    }
}

void SettingsPage::refreshNavigationView()
{
    if (m_navTab) m_navTab->refreshNavigationView();
}

void SettingsPage::updateThemeCardSizing()
{
    if (!m_themeCardHost || m_themeCards.isEmpty()) return;
    const int avail = m_themeCardHost->width() > 0
        ? m_themeCardHost->width()
        : (m_scroll && m_scroll->viewport()->width() > 0 ? m_scroll->viewport()->width() - 80 : 0);
    if (avail <= 0) return;

    constexpr int gap = 8;
    const int count = static_cast<int>(m_themeCards.size());
    int cardW = 164;
    if (avail >= 800 && count >= 5) {
        // Fit all 5 built-in cards cleanly on 1 row at 1280x800 (no 4+1 orphan row).
        cardW = std::clamp((avail - gap * 4) / 5, 148, 210);
    } else if (avail >= 480) {
        const int cols = std::max(2, std::min(count, avail / 168));
        cardW = std::clamp((avail - gap * (cols - 1)) / cols, 144, 196);
    } else {
        cardW = std::clamp((avail - gap) / 2, 138, 180);
    }
    for (auto* w : m_themeCards) {
        if (w) w->setFixedWidth(cardW);
    }
}

void SettingsPage::refreshThemeList()
{
    if (!m_themeManager || !m_uiThemeCombo) return;
    const QSignalBlocker blocker(m_uiThemeCombo);
    m_uiThemeCombo->clear();

    if (m_themeCardLayout) {
        for (auto* card : m_themeCards) {
            m_themeCardLayout->removeWidget(card);
            card->setObjectName(QString());
            card->hide();
            card->setParent(nullptr);
            card->deleteLater();
        }
        m_themeCards.clear();
    }

    const QString loc = m_settings.locale();
    const QString activeId = m_themeManager->activeThemeId();
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;

    for (const auto& t : m_themeManager->themes()) {
        const QString badge = t.builtIn ? tr("Built-in") : tr("Custom");
        const QString displayName = t.localizedName(loc);
        m_uiThemeCombo->addItem(QStringLiteral("%1 (%2)").arg(displayName, badge), t.id);

        if (m_themeCardLayout && m_themeCardHost) {
            auto* card = new ThemeChoiceCard(t, displayName, t.id == activeId, isDark, m_themeCardHost);
            const QString tid = t.id;
            card->onClicked = [this, tid] {
                if (!m_themeManager) return;
                m_settings.setActiveThemeId(tid);
                m_settings.setActiveAccentId({});
                m_themeManager->setActiveTheme(tid, {});
            };
            m_themeCardLayout->addWidget(card);
            m_themeCards.append(card);
        }
    }
    m_lastThemeListLocale = loc;
    m_themeCardsBuilt = true;
    if (m_themeCardHost) m_themeCardHost->setVisible(!m_themeCards.isEmpty());
    updateThemeCardSizing();
    synchronizeThemeUi();
}

void SettingsPage::synchronizeThemeUi()
{
    if (!m_themeManager || !m_uiThemeCombo) return;
    const bool previewActive = m_themeManager->isPreviewActive();
    const QString savedId = m_themeManager->activeThemeId();
    const auto savedOpt = m_themeManager->findTheme(savedId);
    const theme::ThemeManifest active = savedOpt.value_or(m_themeManager->activeTheme());

    {
        const QSignalBlocker blocker(m_uiThemeCombo);
        const int idx = m_uiThemeCombo->findData(savedId);
        if (idx >= 0) m_uiThemeCombo->setCurrentIndex(idx);
    }
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    for (auto* w : m_themeCards) {
        if (auto* card = dynamic_cast<ThemeChoiceCard*>(w)) {
            card->setActive(card->themeId() == savedId);
            card->setDarkMode(isDark);
        }
    }
    {
        const QSignalBlocker blocker(m_uiAccentCombo);
        m_uiAccentCombo->clear();
        if (active.accents.isEmpty()) {
            m_uiAccentCombo->addItem(tr("Theme default"), QString());
            m_uiAccentCombo->setEnabled(false);
        } else {
            m_uiAccentCombo->addItem(tr("Theme default"), QString());
            for (const auto& acc : active.accents) {
                m_uiAccentCombo->addItem(acc.name.isEmpty() ? acc.id : acc.name, acc.id);
            }
            const int accIdx = m_uiAccentCombo->findData(m_themeManager->activeAccentId());
            m_uiAccentCombo->setCurrentIndex(std::max(0, accIdx));
            m_uiAccentCombo->setEnabled(!previewActive);
        }
    }
    const QString desc = active.localizedDescription(m_settings.locale());
    const QString author = active.author.isEmpty() ? tr("Unknown author") : active.author;
    const QString shellLabel = ThemeChoiceCard::localizedShellName(active.layout.shell);
    m_uiThemeDesc->setText(desc.isEmpty()
        ? tr("Author: %1 · Version %2 · Shell: %3").arg(author, active.version, shellLabel)
        : QStringLiteral("%1\n%2").arg(desc, tr("Author: %1 · Version %2 · Shell: %3").arg(author, active.version, shellLabel)));
    m_deleteThemeBtn->setEnabled(!previewActive && !active.builtIn);
    m_exportThemeBtn->setEnabled(!previewActive);
}

void SettingsPage::populateProgressStyleCombo()
{
    if (!m_progressStyleCombo) return;
    const QSignalBlocker blocker(m_progressStyleCombo);
    m_progressStyleCombo->clear();
    m_progressStyleCombo->addItem(tr("Random Fun (Default)"), QStringLiteral("random"));
    m_progressStyleCombo->addItem(tr("Classic Minimal"), QStringLiteral("classic"));
    for (const auto& info : ui::allFunProgressStyles()) {
        const QString label = QStringLiteral("%1 · %2")
            .arg(info.index, 2, 10, QLatin1Char('0'))
            .arg(ui::localizedFunProgressName(info));
        m_progressStyleCombo->addItem(label, info.id);
    }
    const int idx = m_progressStyleCombo->findData(m_settings.progressBarStyle());
    m_progressStyleCombo->setCurrentIndex(std::max(0, idx));
}

void SettingsPage::synchronize()
{
    const QSignalBlocker languageBlock(m_language);
    m_language->setCurrentIndex(m_language->findData(m_settings.localePreference()));
    const QSignalBlocker themeBlock(m_theme);
    m_theme->setCurrentIndex(m_theme->findData(m_settings.themePreference()));
    if (m_progressStyleCombo) {
        const QSignalBlocker progBlock(m_progressStyleCombo);
        const int idx = m_progressStyleCombo->findData(m_settings.progressBarStyle());
        if (idx >= 0) m_progressStyleCombo->setCurrentIndex(idx);
    }

    if (!m_themeCardsBuilt || m_lastThemeListLocale != m_settings.locale()) {
        refreshThemeList();
    } else {
        synchronizeThemeUi();
    }
}

void SettingsPage::retranslate()
{
    const QSignalBlocker blocker(m_language);
    const QSignalBlocker themeBlocker(m_theme);
    m_title->setText(tr("Settings"));
    ui::setButtonText(m_tabAppearance, tr("Appearance & Themes"));
    ui::setButtonText(m_tabApi, tr("AI & Audio APIs"));
    ui::setButtonText(m_tabNavigation, tr("Navigation"));

    m_languageLabel->setText(tr("Display Language"));
    m_language->setItemText(0, tr("Follow system"));
    m_themeLabel->setText(tr("Theme"));
    m_theme->setItemText(0, tr("Follow system"));
    m_theme->setItemText(1, tr("Light"));
    m_theme->setItemText(2, tr("Dark"));

    m_uiThemeHeading->setText(tr("UI Theme Packages"));
    m_uiThemeLabel->setText(tr("Active theme"));
    m_uiAccentLabel->setText(tr("Accent preset"));
    ui::setButtonText(m_openStudioBtn, tr("Open Theme Studio"));
    ui::setButtonText(m_importThemeBtn, tr("Import .tbtheme…"));
    ui::setButtonText(m_cloneThemeBtn, tr("Clone as custom"));
    ui::setButtonText(m_exportThemeBtn, tr("Export .tbtheme…"));
    ui::setButtonText(m_deleteThemeBtn, tr("Delete"));

    if (m_progressHeading) m_progressHeading->setText(tr("Loading Progress Bar"));
    if (m_progressStyleLabel) m_progressStyleLabel->setText(tr("Style"));
    if (m_progressDesc) m_progressDesc->setText(tr("Applies to long-running tool tasks. Real progress percentage is always shown accurately."));
    if (m_openProgressGalleryBtn) ui::setButtonText(m_openProgressGalleryBtn, tr("Open Progress Gallery"));
    populateProgressStyleCombo();

    if (m_apiTab) m_apiTab->retranslate();
    if (m_navTab) m_navTab->retranslate();
    refreshThemeList();
}

void SettingsPage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}

bool SettingsPage::eventFilter(QObject* watched, QEvent* event)
{
    if (m_scroll && watched == m_scroll->viewport() && event->type() == QEvent::Resize) {
        const auto* re = static_cast<QResizeEvent*>(event);
        updateThemeCardSizing();
        if (m_navTab) m_navTab->updateResponsiveLayout(re->size().width());
    }
    return QWidget::eventFilter(watched, event);
}
