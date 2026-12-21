#include "SettingsPage.h"
#include "ThemePreviewWidget.h"
#include "UiTheme.h"
#include "navigation/NavigationManager.h"
#include "services/AppSettings.h"
#include "theme/ThemeColorMath.h"
#include "theme/ThemeManager.h"
#include "tool/ToolRegistry.h"
#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>
#include <QCoreApplication>
#include <QEvent>
#include <QFileDialog>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>
#include "ai/AiService.h"
#include <algorithm>
#include <functional>

namespace {
// Provider model IDs vary ("mimo-v2.5-tts-voicedesign", "...-voice-design"); match the concept, not one ID.
bool looksLikeVoiceDesign(const QString& id) {
    auto folded = id.toLower(); folded.remove('-'); folded.remove('_');
    return folded.contains("voicedesign");
}
QString originKey(const QString& urlText) {
    const QUrl url(urlText.trimmed(), QUrl::StrictMode);
    if (!url.isValid() || url.scheme().isEmpty() || url.host().isEmpty()) return {};
    const QString scheme = url.scheme().toLower();
    const QString host = url.host().toLower();
    int port = url.port(-1);
    if ((scheme == QLatin1String("https") && port == 443) || (scheme == QLatin1String("http") && port == 80)) {
        port = -1;
    }
    return port >= 0 ? QStringLiteral("%1://%2:%3").arg(scheme, host).arg(port)
                     : QStringLiteral("%1://%2").arg(scheme, host);
}

class ThemeChoiceCard : public QFrame {
public:
    ThemeChoiceCard(const theme::ThemeManifest& manifest, const QString& displayName,
                    const bool active, const bool darkMode, QWidget* parent = nullptr)
        : QFrame(parent), m_themeId(manifest.id), m_active(active)
    {
        setObjectName(QStringLiteral("themeCard_") + manifest.id);
        setProperty("tbThemeCard", true);
        setCursor(Qt::PointingHandCursor);
        setFixedWidth(182);

        auto* box = new QVBoxLayout(this);
        box->setContentsMargins(8, 8, 8, 8);
        box->setSpacing(5);

        m_preview = new ui::ThemePreviewWidget(darkMode, this, true);
        m_preview->setManifest(manifest);
        m_preview->setAttribute(Qt::WA_TransparentForMouseEvents);
        box->addWidget(m_preview);

        m_nameLabel = new QLabel(displayName, this);
        m_nameLabel->setTextFormat(Qt::PlainText);
        m_nameLabel->setWordWrap(false);
        m_nameLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        QFont nf = m_nameLabel->font();
        nf.setPointSize(9);
        nf.setBold(true);
        m_nameLabel->setFont(nf);
        box->addWidget(m_nameLabel);

        auto* badgeRow = new QHBoxLayout;
        badgeRow->setContentsMargins(0, 0, 0, 0);
        badgeRow->setSpacing(4);
        m_badge = new QLabel(manifest.layout.shell, this);
        m_badge->setFont(ui::monoFont(7, false));
        m_badge->setAttribute(Qt::WA_TransparentForMouseEvents);
        badgeRow->addWidget(m_badge, 0);
        badgeRow->addStretch(1);
        box->addLayout(badgeRow);

        refreshStyle();
    }

    const QString& themeId() const { return m_themeId; }

    void setActive(const bool active)
    {
        if (m_active == active) return;
        m_active = active;
        refreshStyle();
    }

    void setDarkMode(const bool dark)
    {
        if (m_preview) m_preview->setDarkMode(dark);
        refreshStyle();
    }

    void refreshStyle()
    {
        const auto p = ui::activePalette();
        const auto m = ui::activeMetrics();
        const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.primary, 0.08);
        const QColor activeBg = theme::ThemeColorMath::blend(p.surfaceBg, p.primaryTint, 0.45);
        setStyleSheet(QStringLiteral(
            "QFrame[tbThemeCard=\"true\"] { background: %1; border: %2px solid %3; border-radius: %4px; }"
            "QFrame[tbThemeCard=\"true\"]:hover { background: %5; border-color: %6; }")
            .arg(m_active ? activeBg.name() : p.surfaceBg.name())
            .arg(m_active ? 2 : std::max(1, m.borderWidth))
            .arg(m_active ? p.primary.name() : p.border.name())
            .arg(m.radiusMd)
            .arg(hoverBg.name(), p.primary.name()));
        m_nameLabel->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;")
            .arg(m_active ? p.primaryTintText.name() : p.textPrimary.name()));
        m_badge->setStyleSheet(QStringLiteral(
            "background: %1; color: %2; border: none; border-radius: %3px; padding: 1px 4px;")
            .arg(p.wellBg.name(), p.textMuted.name())
            .arg(std::min(m.radiusSm, 4)));
    }

    std::function<void()> onClicked;

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) m_pressed = true;
        QFrame::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const bool fire = m_pressed && event->button() == Qt::LeftButton && rect().contains(event->pos());
        m_pressed = false;
        QFrame::mouseReleaseEvent(event);
        if (fire && onClicked) {
            const auto cb = onClicked;
            const QPointer<ThemeChoiceCard> guard(this);
            cb();
            Q_UNUSED(guard);
        }
    }

private:
    QString m_themeId;
    bool m_active = false;
    bool m_pressed = false;
    ui::ThemePreviewWidget* m_preview = nullptr;
    QLabel* m_nameLabel = nullptr;
    QLabel* m_badge = nullptr;
};
}

ai::Configuration SettingsPage::ApiForm::input() const {
    ai::Configuration config{.baseUrl = url->text(), .model = model->currentText(), .apiKey = key->text()};
    if (effort && effort->count() > 0 && !ai::AiService::reasoningEfforts(config).isEmpty()) {
        config = ai::AiService::withReasoningOption(std::move(config), effort->currentData().toString());
    }
    return config;
}

SettingsPage::SettingsPage(AppSettings& settings, QWidget* parent,
                           const ToolRegistry* tools,
                           NavigationManager* navigation,
                           theme::ThemeManager* themeManager)
    : QWidget(parent),
      m_settings(settings),
      m_tools(tools),
      m_navigation(navigation),
      m_themeManager(themeManager ? themeManager : ui::themeManager())
{
    setObjectName("settingsPage");
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {22, 20, 22, 24}, 14);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    content->setMinimumWidth(0);

    m_title = ui::label({}, 18, ui::Tone::Primary, this);
    layout->addWidget(m_title);

    auto* tabContainer = new QWidget(this);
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

    m_tabs = new QStackedWidget(this);
    m_tabs->addWidget(buildAppearanceTab());
    m_tabs->addWidget(buildApiTab());
    m_tabs->addWidget(buildNavigationTab());
    layout->addWidget(m_tabs, 1);

    connect(m_tabAppearance, &ElaPushButton::clicked, this, [this] { selectTab(0); });
    connect(m_tabApi, &ElaPushButton::clicked, this, [this] { selectTab(1); });
    connect(m_tabNavigation, &ElaPushButton::clicked, this, [this] { selectTab(2); });

    retranslate();
    synchronize();
    selectTab(0);

    connect(m_language, &QComboBox::currentIndexChanged, this, [this] {
        if (!m_settings.setLocale(m_language->currentData().toString())) {
            m_error->setText(tr("Could not load translation."));
            synchronize();
        } else m_error->clear();
    });
    connect(m_theme, &QComboBox::currentIndexChanged, this, [this] {
        m_settings.setThemePreference(m_theme->currentData().toString());
    });
    connect(&settings, &AppSettings::localeChanged, this, &SettingsPage::synchronize);
    connect(&settings, &AppSettings::themePreferenceChanged, this, &SettingsPage::synchronize);
    connect(&settings, &AppSettings::themeChanged, this, &SettingsPage::synchronize);
    connect(&settings, &AppSettings::activeThemeChanged, this, &SettingsPage::synchronizeThemeUi);
    if (m_themeManager) {
        connect(m_themeManager, &theme::ThemeManager::themesChanged, this, &SettingsPage::refreshThemeList);
        connect(m_themeManager, &theme::ThemeManager::activeThemeChanged, this, &SettingsPage::synchronizeThemeUi);
    }

    if (!m_settings.hasVoiceConfiguration()) {
        m_voiceInheritedOrigin = originKey(m_voice.url->text());
    }
    connect(&settings, &AppSettings::aiConfigurationChanged, this, [this] {
        if (m_settings.hasVoiceConfiguration() || m_voiceUrlEdited || m_voiceKeyEdited) return;
        const auto voice = m_settings.voiceConfiguration();
        m_voiceInheritedOrigin = originKey(voice.baseUrl);
        {
            const QSignalBlocker urlBlocker(m_voice.url);
            const QSignalBlocker keyBlocker(m_voice.key);
            m_voice.url->setText(voice.baseUrl);
            m_voice.key->setText(voice.apiKey);
        }
        invalidateModels(Api::Voice);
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

    // Theme package selector & manager card
    auto* themeCard = ui::makeCard(page);
    auto* themeBox = new QVBoxLayout(themeCard);
    themeBox->setContentsMargins(20, 18, 20, 18);
    themeBox->setSpacing(10);

    m_uiThemeHeading = ui::label({}, 13, ui::Tone::Primary, themeCard);
    themeBox->addWidget(m_uiThemeHeading);

    m_themeCardHost = new QWidget(themeCard);
    m_themeCardHost->setObjectName(QStringLiteral("uiThemeCardPicker"));
    m_themeCardLayout = new ElaFlowLayout(m_themeCardHost, 0, 10, 10);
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
    ui::onThemeChanged(this, [this] {
        const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
        for (auto* w : m_themeCards) {
            if (auto* card = dynamic_cast<ThemeChoiceCard*>(w)) {
                card->setDarkMode(isDark);
            }
        }
    });

    m_uiThemeStatus = ui::label({}, 10, ui::Tone::Secondary, themeCard);
    m_uiThemeStatus->setObjectName(QStringLiteral("uiThemeStatus"));
    themeBox->addWidget(m_uiThemeStatus);
    layout->addWidget(themeCard);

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
        synchronizeThemeUi();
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
        bool ok = false;
        const QString newName = QInputDialog::getText(
            this, tr("Clone Theme"), tr("Name for your custom copy:"), QLineEdit::Normal,
            m_themeManager->activeTheme().localizedName(m_settings.locale()) + tr(" Copy"), &ok).trimmed();
        if (!ok || newName.isEmpty()) return;
        QString baseId = m_themeManager->activeThemeId() + QStringLiteral("-custom");
        QString candidateId = baseId;
        for (int n = 2; m_themeManager->findTheme(candidateId).has_value() && n < 100; ++n)
            candidateId = baseId + QString::number(n);
        QString err;
        const auto cloned = m_themeManager->cloneTheme(m_themeManager->activeThemeId(), candidateId, newName, &err);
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
        if (!m_themeManager) return;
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
        if (!m_themeManager) return;
        const QString id = m_themeManager->activeThemeId();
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

QWidget* SettingsPage::buildApiTab()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(16);
    for (const auto api : {Api::Text, Api::Voice}) {
        layout->addWidget(buildApiForm(form(api), api, api == Api::Text ? "ai" : "voice",
            api == Api::Text ? m_settings.aiConfiguration() : m_settings.voiceConfiguration()));
    }
    layout->addStretch(1);
    return page;
}

QWidget* SettingsPage::buildNavigationTab()
{
    auto* page = new QWidget(this);
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(12);

    auto* card = ui::makeCard(page);
    auto* box = new QVBoxLayout(card);
    box->setContentsMargins(20, 18, 20, 18);
    box->setSpacing(12);

    auto* headerRow = new QHBoxLayout;
    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(4);
    m_navHeading = ui::label({}, 13, ui::Tone::Primary, card);
    m_navInfo = ui::label({}, 10, ui::Tone::Secondary, card);
    titleCol->addWidget(m_navHeading);
    titleCol->addWidget(m_navInfo);
    headerRow->addLayout(titleCol, 1);

    auto* headerBtnHost = new QWidget(card);
    auto* headerBtnRow = new ElaFlowLayout(headerBtnHost, 0, 6, 6);
    headerBtnRow->setContentsMargins(0, 0, 0, 0);
    m_navJsonToggleBtn = new ElaPushButton(headerBtnHost);
    m_navJsonToggleBtn->setObjectName(QStringLiteral("navJsonToggleButton"));
    m_navJsonToggleBtn->setCheckable(true);
    m_navResetBtn = new ElaPushButton(headerBtnHost);
    m_navResetBtn->setObjectName(QStringLiteral("navResetButton"));
    headerBtnRow->addWidget(m_navJsonToggleBtn);
    headerBtnRow->addWidget(m_navResetBtn);
    box->addLayout(headerRow);
    box->addWidget(headerBtnHost);

    auto* splitRow = new QHBoxLayout;
    splitRow->setSpacing(12);

    // Left pane: categories
    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(8);
    m_navGroupsTitle = ui::label({}, 10, ui::Tone::Secondary, card);
    m_navGroupList = new QListWidget(card);
    m_navGroupList->setObjectName(QStringLiteral("navGroupList"));
    m_navGroupList->setMinimumSize(0, 220);
    auto* grpBtnHost = new QWidget(card);
    auto* grpBtns = new ElaFlowLayout(grpBtnHost, 0, 6, 6);
    grpBtns->setContentsMargins(0, 0, 0, 0);
    m_navGroupToggle = new ElaPushButton(grpBtnHost); m_navGroupToggle->setObjectName(QStringLiteral("navGroupToggleBtn"));
    m_navGroupUp = new ElaPushButton(grpBtnHost); m_navGroupUp->setObjectName(QStringLiteral("navGroupUpBtn"));
    m_navGroupDown = new ElaPushButton(grpBtnHost); m_navGroupDown->setObjectName(QStringLiteral("navGroupDownBtn"));
    grpBtns->addWidget(m_navGroupToggle);
    grpBtns->addWidget(m_navGroupUp);
    grpBtns->addWidget(m_navGroupDown);
    leftCol->addWidget(m_navGroupsTitle);
    leftCol->addWidget(m_navGroupList, 1);
    leftCol->addWidget(grpBtnHost);

    // Right pane: tools in selected category
    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(8);
    m_navToolsTitle = ui::label({}, 10, ui::Tone::Secondary, card);
    m_navToolList = new QListWidget(card);
    m_navToolList->setObjectName(QStringLiteral("navToolList"));
    m_navToolList->setMinimumSize(0, 220);
    auto* toolBtnHost = new QWidget(card);
    auto* toolBtns = new ElaFlowLayout(toolBtnHost, 0, 6, 6);
    toolBtns->setContentsMargins(0, 0, 0, 0);
    m_navToolToggle = new ElaPushButton(toolBtnHost); m_navToolToggle->setObjectName(QStringLiteral("navToolToggleBtn"));
    m_navToolUp = new ElaPushButton(toolBtnHost); m_navToolUp->setObjectName(QStringLiteral("navToolUpBtn"));
    m_navToolDown = new ElaPushButton(toolBtnHost); m_navToolDown->setObjectName(QStringLiteral("navToolDownBtn"));
    toolBtns->addWidget(m_navToolToggle);
    toolBtns->addWidget(m_navToolUp);
    toolBtns->addWidget(m_navToolDown);
    rightCol->addWidget(m_navToolsTitle);
    rightCol->addWidget(m_navToolList, 1);
    rightCol->addWidget(toolBtnHost);

    splitRow->addLayout(leftCol, 1);
    splitRow->addLayout(rightCol, 1);
    box->addLayout(splitRow);

    m_navJsonPreview = new QPlainTextEdit(card);
    m_navJsonPreview->setObjectName(QStringLiteral("navJsonPreview"));
    m_navJsonPreview->setReadOnly(true);
    m_navJsonPreview->setMaximumHeight(160);
    m_navJsonPreview->hide();
    box->addWidget(m_navJsonPreview);

    layout->addWidget(card);
    layout->addStretch(1);

    connect(m_navGroupList, &QListWidget::currentRowChanged, this, [this] { refreshNavToolsList(); });
    connect(m_navGroupToggle, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navGroupList->currentItem()) return;
        const QString id = m_navGroupList->currentItem()->data(Qt::UserRole).toString();
        const bool curVis = m_navGroupList->currentItem()->data(Qt::UserRole + 1).toBool();
        if (m_navigation->setGroupVisible(id, !curVis)) persistNavigationChange();
    });
    connect(m_navGroupUp, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navGroupList->currentItem()) return;
        const QString id = m_navGroupList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveGroup(id, -1)) persistNavigationChange();
    });
    connect(m_navGroupDown, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navGroupList->currentItem()) return;
        const QString id = m_navGroupList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveGroup(id, 1)) persistNavigationChange();
    });
    connect(m_navToolToggle, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navToolList->currentItem()) return;
        const QString id = m_navToolList->currentItem()->data(Qt::UserRole).toString();
        const bool curVis = m_navToolList->currentItem()->data(Qt::UserRole + 1).toBool();
        if (m_navigation->setItemVisible(id, !curVis)) persistNavigationChange();
    });
    connect(m_navToolUp, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navToolList->currentItem()) return;
        const QString id = m_navToolList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveItem(id, -1)) persistNavigationChange();
    });
    connect(m_navToolDown, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navToolList->currentItem()) return;
        const QString id = m_navToolList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveItem(id, 1)) persistNavigationChange();
    });
    connect(m_navResetBtn, &ElaPushButton::clicked, this, [this] {
        emit navigationResetRequested();
    });
    connect(m_navJsonToggleBtn, &ElaPushButton::clicked, this, [this] {
        const bool show = m_navJsonToggleBtn->isChecked();
        m_navJsonPreview->setVisible(show);
        if (show && m_navigation)
            m_navJsonPreview->setPlainText(QString::fromUtf8(QJsonDocument(m_navigation->toJson()).toJson(QJsonDocument::Indented)));
    });

    const bool hasNav = m_tools && m_navigation;
    for (auto* w : QList<QWidget*>{m_navGroupList, m_navToolList, m_navGroupToggle, m_navGroupUp, m_navGroupDown,
                                   m_navToolToggle, m_navToolUp, m_navToolDown, m_navResetBtn, m_navJsonToggleBtn}) {
        w->setEnabled(hasNav);
    }

    return page;
}

void SettingsPage::selectTab(const int index)
{
    m_currentTab = std::clamp(index, 0, 2);
    m_tabs->setCurrentIndex(m_currentTab);
    const std::array<ElaPushButton*, 3> btns{m_tabAppearance, m_tabApi, m_tabNavigation};
    for (int i = 0; i < 3; ++i) {
        btns[i]->setChecked(i == m_currentTab);
        ui::styleSegmentedButton(btns[i], i == m_currentTab);
    }
}

void SettingsPage::persistNavigationChange()
{
    if (!m_navigation) return;
    m_settings.setNavigationConfigJson(m_navigation->toJson());
    refreshNavigationView();
}

void SettingsPage::refreshNavigationView()
{
    if (!m_tools || !m_navigation || !m_navGroupList) return;
    const QString prevGroup = m_navGroupList->currentItem()
        ? m_navGroupList->currentItem()->data(Qt::UserRole).toString()
        : QString();

    const QSignalBlocker blocker(m_navGroupList);
    m_navGroupList->clear();
    const auto sections = m_navigation->allSections(*m_tools);
    int selectRow = 0;
    for (int i = 0; i < sections.size(); ++i) {
        const auto& sec = sections[i];
        int visCount = 0;
        for (const auto& item : sec.items) if (item.visible) ++visCount;
        const QString title = QCoreApplication::translate("Navigation", sec.group.name.toUtf8().constData());
        const QString prefix = sec.group.visible ? QStringLiteral("[✓] ") : QStringLiteral("[×] ");
        auto* li = new QListWidgetItem(QStringLiteral("%1%2 (%3/%4)")
            .arg(prefix, title).arg(visCount).arg(sec.items.size()));
        li->setData(Qt::UserRole, sec.group.id);
        li->setData(Qt::UserRole + 1, sec.group.visible);
        m_navGroupList->addItem(li);
        if (sec.group.id == prevGroup) selectRow = i;
    }
    if (m_navGroupList->count() > 0) m_navGroupList->setCurrentRow(selectRow);
    refreshNavToolsList();
    if (m_navJsonPreview && m_navJsonPreview->isVisible()) {
        m_navJsonPreview->setPlainText(QString::fromUtf8(QJsonDocument(m_navigation->toJson()).toJson(QJsonDocument::Indented)));
    }
}

void SettingsPage::refreshNavToolsList()
{
    if (!m_tools || !m_navigation || !m_navToolList) return;
    const QString prevTool = m_navToolList->currentItem()
        ? m_navToolList->currentItem()->data(Qt::UserRole).toString()
        : QString();
    const QString groupId = m_navGroupList && m_navGroupList->currentItem()
        ? m_navGroupList->currentItem()->data(Qt::UserRole).toString()
        : QString();

    const QSignalBlocker blocker(m_navToolList);
    m_navToolList->clear();
    if (groupId.isEmpty()) return;

    int selectRow = 0;
    for (const auto& sec : m_navigation->allSections(*m_tools)) {
        if (sec.group.id != groupId) continue;
        for (int i = 0; i < sec.items.size(); ++i) {
            const auto& item = sec.items[i];
            const auto tool = m_tools->findTool(item.toolId);
            if (!tool) continue;
            const QString title = QCoreApplication::translate("Tools", tool->name.toUtf8().constData());
            const QString prefix = item.visible ? QStringLiteral("[✓] ") : QStringLiteral("[×] ");
            auto* li = new QListWidgetItem(prefix + title);
            li->setData(Qt::UserRole, item.toolId);
            li->setData(Qt::UserRole + 1, item.visible);
            m_navToolList->addItem(li);
            if (item.toolId == prevTool) selectRow = i;
        }
        break;
    }
    if (m_navToolList->count() > 0) m_navToolList->setCurrentRow(selectRow);
}

void SettingsPage::refreshThemeList()
{
    if (!m_themeManager || !m_uiThemeCombo) return;
    const QSignalBlocker blocker(m_uiThemeCombo);
    m_uiThemeCombo->clear();

    if (m_themeCardLayout) {
        for (auto* card : m_themeCards) {
            m_themeCardLayout->removeWidget(card);
            card->hide();
            card->deleteLater();
        }
        m_themeCards.clear();
    }

    const QString loc = m_settings.locale();
    const QString activeId = m_themeManager->activeTheme().id;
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
                synchronizeThemeUi();
            };
            m_themeCardLayout->addWidget(card);
            m_themeCards.append(card);
        }
    }
    if (m_themeCardHost) m_themeCardHost->setVisible(!m_themeCards.isEmpty());
    synchronizeThemeUi();
}

void SettingsPage::synchronizeThemeUi()
{
    if (!m_themeManager || !m_uiThemeCombo) return;
    const auto& active = m_themeManager->activeTheme();
    {
        const QSignalBlocker blocker(m_uiThemeCombo);
        const int idx = m_uiThemeCombo->findData(active.id);
        if (idx >= 0) m_uiThemeCombo->setCurrentIndex(idx);
    }
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    for (auto* w : m_themeCards) {
        if (auto* card = dynamic_cast<ThemeChoiceCard*>(w)) {
            card->setActive(card->themeId() == active.id);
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
            m_uiAccentCombo->setEnabled(true);
        }
    }
    const QString desc = active.localizedDescription(m_settings.locale());
    const QString author = active.author.isEmpty() ? tr("Unknown author") : active.author;
    m_uiThemeDesc->setText(desc.isEmpty()
        ? tr("Author: %1 · Version %2 · Shell: %3").arg(author, active.version, active.layout.shell)
        : QStringLiteral("%1\n%2").arg(desc, tr("Author: %1 · Version %2 · Shell: %3").arg(author, active.version, active.layout.shell)));
    m_deleteThemeBtn->setEnabled(!active.builtIn);
}

QWidget* SettingsPage::buildApiForm(ApiForm& apiForm, Api api, const char* prefix, const ai::Configuration& config)
{
    const auto name = [prefix](const char* suffix) { return QString::fromLatin1(prefix) + QString::fromLatin1(suffix); };
    auto* card = new QFrame(this); ui::styleCard(card);
    auto* box = new QVBoxLayout(card);
    box->setContentsMargins(20, 20, 20, 20);
    apiForm.title = ui::label({}, 13, ui::Tone::Primary, card);
    apiForm.info = ui::label({}, 10, ui::Tone::Secondary, card); apiForm.info->setWordWrap(true);
    box->addWidget(apiForm.title); box->addWidget(apiForm.info);
    auto* layout = new QFormLayout;
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    auto field = [card, layout](QLabel*& label, const QString& objectName) {
        label = ui::label({}, 10, ui::Tone::Secondary, card);
        auto* edit = new ElaLineEdit(card); edit->setObjectName(objectName);
        layout->addRow(label, edit); return edit;
    };
    apiForm.url = field(apiForm.urlLabel, name("ApiUrl"));
    apiForm.modelLabel = ui::label({}, 10, ui::Tone::Secondary, card);
    apiForm.model = new ElaComboBox(card); apiForm.model->setObjectName(name("ApiModel")); apiForm.model->setEditable(true);
    apiForm.model->setInsertPolicy(QComboBox::NoInsert);
    apiForm.model->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    apiForm.model->setMinimumContentsLength(16);
    auto* modelRow = new QHBoxLayout;
    apiForm.fetch = new ElaPushButton(card); apiForm.fetch->setObjectName(name("FetchModels"));
    modelRow->addWidget(apiForm.model, 1); modelRow->addWidget(apiForm.fetch);
    layout->addRow(apiForm.modelLabel, modelRow);
    apiForm.key = field(apiForm.keyLabel, name("ApiKey")); apiForm.key->setEchoMode(QLineEdit::Password);
    apiForm.url->setText(config.baseUrl); apiForm.model->setEditText(config.model); apiForm.key->setText(config.apiKey);
    if (api == Api::Text) {
        apiForm.effortLabel = ui::label({}, 10, ui::Tone::Secondary, card);
        apiForm.effort = new ElaComboBox(card); apiForm.effort->setObjectName("aiReasoningEffort");
        layout->addRow(apiForm.effortLabel, apiForm.effort);
        connect(apiForm.url, &QLineEdit::textChanged, this, &SettingsPage::updateReasoningControl);
        connect(apiForm.model, &QComboBox::currentTextChanged, this, &SettingsPage::updateReasoningControl);
    }
    box->addLayout(layout);
    apiForm.save = new ElaPushButton(card); apiForm.save->setObjectName(name("SaveSettings")); ui::primaryButton(apiForm.save);
    apiForm.status = ui::label({}, 10, ui::Tone::Secondary, card); apiForm.status->setObjectName(name("ApiStatus")); apiForm.status->setWordWrap(true);
    box->addWidget(apiForm.save, 0, Qt::AlignLeft); box->addWidget(apiForm.status);
    apiForm.models = new ai::AiService(this);
    connect(apiForm.save, &ElaPushButton::clicked, this, [this, api] { saveApi(api); });
    connect(apiForm.fetch, &ElaPushButton::clicked, this, [this, api] { fetchModels(api); });
    connect(apiForm.url, &QLineEdit::textChanged, this, [this, api] {
        invalidateModels(api);
        if (api == Api::Voice) handleVoiceUrlChanged();
    });
    connect(apiForm.key, &QLineEdit::textChanged, this, [this, api] {
        invalidateModels(api);
        if (api == Api::Voice) handleVoiceKeyChanged();
    });
    connect(apiForm.models, &ai::AiService::modelsListed, this, [this, api](const QStringList& models) { modelsListed(api, models); });
    connect(apiForm.models, &ai::AiService::failed, this, [this, api](const QString& error) {
        if (!form(api).stale) form(api).status->setText(error);
        updateFetchButton(api);
    });
    connect(apiForm.models, &ai::AiService::cancelled, this, [this, api] {
        if (!form(api).stale) form(api).status->setText(tr("Model listing cancelled. You can enter a model ID manually."));
        updateFetchButton(api);
    });
    return card;
}

void SettingsPage::saveApi(const Api api)
{
    const auto& apiForm = form(api);
    const auto config = apiForm.input();
    if (const auto error = ai::AiService::validate(config); !error.isEmpty()) { apiForm.status->setText(error); return; }
    const bool saved = api == Api::Text ? m_settings.setAiConfiguration(config) : m_settings.setVoiceConfiguration(config);
    apiForm.status->setText(saved ? tr("API settings saved. No network request was sent.") : tr("Could not securely save the API settings."));
    if (saved && api == Api::Voice) {
        m_voiceInheritedOrigin.clear();
        retranslate();
    }
}

void SettingsPage::handleVoiceUrlChanged()
{
    m_voiceUrlEdited = true;
    if (m_settings.hasVoiceConfiguration() || m_voiceKeyEdited || m_voice.key->text().isEmpty()) return;
    const QString currentOrigin = originKey(m_voice.url->text());
    if (m_voiceInheritedOrigin.isEmpty() || currentOrigin != m_voiceInheritedOrigin) {
        {
            const QSignalBlocker blocker(m_voice.key);
            m_voice.key->clear();
        }
        m_voice.status->setText(tr("Inherited text API key was cleared because the Voice API host changed. Enter a Voice API key if required."));
    }
}

void SettingsPage::handleVoiceKeyChanged()
{
    m_voiceKeyEdited = true;
}

void SettingsPage::modelsListed(const Api api, const QStringList& listed)
{
    const auto& apiForm = form(api);
    if (apiForm.stale) { updateFetchButton(api); return; }
    auto current = apiForm.model->currentText();
    auto models = listed;
    QString picked;
    if (api == Api::Voice) {
        std::ranges::stable_partition(models, looksLikeVoiceDesign);
        if (!models.isEmpty() && looksLikeVoiceDesign(models.first()) && !models.contains(current)) picked = current = models.first();
    }
    {
        const QSignalBlocker blocker(apiForm.model);
        apiForm.model->clear(); apiForm.model->addItems(models);
        apiForm.model->setCurrentIndex(-1); apiForm.model->setEditText(current);
    }
    if (api == Api::Text)
        apiForm.status->setText(tr("Found %1 models. Choose a model ID and save. The list may also include models that do not support text chat.").arg(models.size()));
    else if (!picked.isEmpty())
        apiForm.status->setText(tr("Found %1 models and selected the voice design model %2. Save to use it.").arg(models.size()).arg(picked));
    else if (!models.isEmpty() && looksLikeVoiceDesign(models.first()))
        apiForm.status->setText(tr("Found %1 models. The entered model is offered by this API; save to use it.").arg(models.size()));
    else
        apiForm.status->setText(tr("Found %1 models, but none looks like a voice design model. Check the address or enter the model ID manually.").arg(models.size()));
    updateFetchButton(api);
}

void SettingsPage::synchronize()
{
    const QSignalBlocker languageBlock(m_language);
    m_language->setCurrentIndex(m_language->findData(m_settings.localePreference()));
    const QSignalBlocker themeBlock(m_theme);
    m_theme->setCurrentIndex(m_theme->findData(m_settings.themePreference()));
    refreshThemeList();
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

    m_text.title->setText(tr("AI API (OpenAI compatible)"));
    m_text.info->setText(tr("Used by the text AI tools. Requests are sent only when you click an AI button. The API key is encrypted for your Windows account."));
    m_voice.title->setText(tr("Voice API (MiMo VoiceDesign)"));
    m_voice.info->setText(m_settings.hasVoiceConfiguration()
        ? tr("Used by Voice Designer. Requests are sent only when you click Generate preview. The API key is encrypted for your Windows account.")
        : tr("Used by Voice Designer. Not saved yet: it currently uses the text API address and key. Fetch models to find the voice design model, then save."));
    for (const auto api : {Api::Text, Api::Voice}) {
        const auto& apiForm = form(api);
        apiForm.urlLabel->setText(tr("API base URL")); apiForm.modelLabel->setText(tr("Model ID")); apiForm.keyLabel->setText(tr("API key"));
        apiForm.model->setToolTip(tr("Use the exact model ID, not the provider's product name."));
        apiForm.save->setText(tr("Save API settings"));
        updateFetchButton(api);
    }
    m_text.url->setPlaceholderText("https://api.example.com/v1");
    m_text.model->lineEdit()->setPlaceholderText(tr("Fetch models or enter the provider's model ID"));
    m_text.effortLabel->setText(tr("Reasoning effort"));
    updateReasoningControl();
    m_voice.url->setPlaceholderText(AppSettings::defaultVoiceBaseUrl());
    m_voice.model->lineEdit()->setPlaceholderText(AppSettings::defaultVoiceModel());

    m_navHeading->setText(tr("Customize Navigation & Tool Order"));
    m_navInfo->setText(tr("Show, hide, or reorder categories and tools. Changes apply immediately to the sidebar and Home page and persist to navigation.json."));
    m_navGroupsTitle->setText(tr("Categories"));
    m_navToolsTitle->setText(tr("Tools in selected category"));
    ui::setButtonText(m_navGroupToggle, tr("Show / Hide"));
    ui::setButtonText(m_navGroupUp, tr("Move up"));
    ui::setButtonText(m_navGroupDown, tr("Move down"));
    ui::setButtonText(m_navToolToggle, tr("Show / Hide"));
    ui::setButtonText(m_navToolUp, tr("Move up"));
    ui::setButtonText(m_navToolDown, tr("Move down"));
    ui::setButtonText(m_navResetBtn, tr("Reset defaults"));
    ui::setButtonText(m_navJsonToggleBtn, tr("Preview JSON"));

    refreshThemeList();
    refreshNavigationView();
}

void SettingsPage::updateReasoningControl() {
    if (!m_text.effort) return;
    const ai::Configuration draft{.baseUrl = m_text.url->text(), .model = m_text.model->currentText()};
    const auto options = ai::AiService::reasoningEfforts(draft);
    const bool supported = !options.isEmpty();
    QString desired;
    if (supported) {
        const auto current = m_text.effort->isEnabled() ? m_text.effort->currentData().toString() : QString();
        const auto saved = m_settings.aiConfiguration();
        const bool sameProvider = saved.baseUrl.trimmed().compare(draft.baseUrl.trimmed(), Qt::CaseInsensitive) == 0 &&
                                  saved.model.trimmed().compare(draft.model.trimmed(), Qt::CaseInsensitive) == 0;
        const auto savedOption = ai::AiService::effectiveReasoningOption(saved);
        if (options.contains(current)) desired = current;
        else if (sameProvider && options.contains(savedOption)) desired = savedOption;
        else desired = options.first();
    }
    {
        const QSignalBlocker blocker(m_text.effort);
        m_text.effort->clear();
        if (supported) {
            for (const auto& option : options) m_text.effort->addItem(ai::AiService::reasoningOptionLabel(option), option);
            m_text.effort->setCurrentIndex(std::max(0, m_text.effort->findData(desired)));
        } else {
            m_text.effort->addItem(tr("Not applicable"), QString());
            m_text.effort->setCurrentIndex(0);
        }
    }
    m_text.effort->setEnabled(supported);
    m_text.effort->setToolTip(supported
        ? tr("More reasoning may improve accuracy and increase token use and waiting time. It does not guarantee a better answer.")
        : tr("Reasoning effort is not verified for this interface and model; no effort parameter will be sent."));
}

void SettingsPage::updateFetchButton(const Api api) {
    const auto& apiForm = form(api);
    apiForm.fetch->setText(apiForm.models->isBusy() ? tr("Cancel") : tr("Fetch models"));
}

void SettingsPage::invalidateModels(const Api api) {
    auto& apiForm = form(api);
    apiForm.stale = true; apiForm.models->cancel();
    {
        const auto current = apiForm.model->currentText();
        const QSignalBlocker blocker(apiForm.model); apiForm.model->clear(); apiForm.model->setEditText(current);
    }
    apiForm.status->clear(); updateFetchButton(api);
}

void SettingsPage::fetchModels(const Api api) {
    auto& apiForm = form(api);
    if (apiForm.models->isBusy()) { apiForm.models->cancel(); return; }
    apiForm.stale = false;
    apiForm.status->setText(tr("Fetching models from the entered address. Only the API key is sent; no text is uploaded."));
    apiForm.models->listModels({.baseUrl = apiForm.url->text(), .model = {}, .apiKey = apiForm.key->text()});
    updateFetchButton(api);
}

void SettingsPage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}
