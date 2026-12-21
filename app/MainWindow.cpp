#include "MainWindow.h"
#include "services/AppSettings.h"
#include "theme/ThemeManager.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"
#include "CommandPalette.h"
#include "LazyToolPage.h"
#include "HomePage.h"
#include "SettingsPage.h"
#include "UiTheme.h"
#include <ElaTheme.h>
#include <ElaNavigationBar.h>
#ifdef Q_OS_WIN
#include <ElaWinShadowHelper.h>
#endif
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QShortcut>
#include <QShowEvent>
#include <QStyle>

MainWindow::MainWindow(AppSettings& settings, const ToolRegistry& tools, const NavigationManager& navigationConfig,
                       QWidget* parent, theme::ThemeManager* themeManager)
    : ElaWindow(parent),
      m_settings(settings),
      m_tools(tools),
      m_defaultNavigation(navigationConfig),
      m_navigation(navigationConfig),
      m_themeManager(themeManager ? themeManager : ui::themeManager())
{
    if (m_settings.hasNavigationConfig()) {
        m_navigation.applyJson(m_settings.navigationConfigJson());
    }

    setObjectName("toolboxWindow");
    setWindowTitle("Toolbox");
    setWindowIcon(style()->standardIcon(QStyle::SP_ComputerIcon));
    resize(1000, 700);
    setMinimumSize(640, 480);
    setUserInfoCardVisible(false);
    setIsAllowPageOpenInNewWindow(false);
    setNavigationBarWidth(220);
    // Populate/expand groups in full mode; Compact expansion opens popup menus.
    setNavigationBarDisplayMode(ElaNavigationType::Maximal);
    setStackSwitchMode(ElaWindowType::None);
    setThemeChangeTime(180);
    setWindowButtonFlags(ElaAppBarType::NavigationButtonHint | ElaAppBarType::ThemeChangeButtonHint
        | ElaAppBarType::StayTopButtonHint | ElaAppBarType::MinimizeButtonHint
        | ElaAppBarType::MaximizeButtonHint | ElaAppBarType::CloseButtonHint);
    // Adapt the two utility positions; Ela retains drag, resize and window controls.
    auto* bar = findChild<ElaAppBar*>();
    auto* box = bar ? qobject_cast<QHBoxLayout*>(bar->layout()) : nullptr;
    auto* last = box && box->count() > 0 ? box->itemAt(box->count() - 1) : nullptr;
    auto* right = last ? qobject_cast<QHBoxLayout*>(last->layout()) : nullptr;
    if (auto* first = right && right->count() > 1 ? right->itemAt(0) : nullptr; first && first->layout()) right->insertLayout(1, right->takeAt(0)->layout());
    else qWarning("Toolbox: ElaAppBar layout changed; keeping the default title bar button order.");

    connect(eTheme, &ElaTheme::themeModeChanged, &settings, [&settings](const ElaThemeType::ThemeMode mode) {
        if (mode != settings.themeMode()) settings.setThemeMode(mode);
    });
    connect(&settings, &AppSettings::themeChanged, this, [](const ElaThemeType::ThemeMode mode) {
        if (eTheme->getThemeMode() != mode) eTheme->setThemeMode(mode);
    });
#ifdef Q_OS_WIN
    connect(eTheme, &ElaTheme::themeModeChanged, this, [this](const ElaThemeType::ThemeMode mode) {
        if (testAttribute(Qt::WA_WState_Created) && internalWinId()) {
            if (const auto hwnd = effectiveWinId())
                ElaWinShadowHelper::getInstance()->setWindowThemeMode(hwnd, mode == ElaThemeType::Light);
        }
    });
#endif

    m_homePage = new HomePage(settings, tools, m_navigation, this);
    if (addPageNode(tr("Home"), m_homePage, ElaIconType::House) == ElaNavigationType::Success)
        m_pageKeys.insert("home", m_homePage->property("ElaPageKey").toString());
    connect(m_homePage, &HomePage::toolSelected, this, [this](const QString& toolId) {
        const auto key = pageKey(toolId);
        if (key.isEmpty()) return;
        navigation(key);
        m_settings.setLastPage(toolId);
        m_settings.recordRecentTool(toolId);
    });

    const QString firstPageKey = populateNavigationGroups();

    m_settingsPage = new SettingsPage(settings, this, &m_tools, &m_navigation, m_themeManager);
    QString key;
    addFooterNode(tr("Settings"), m_settingsPage, key, 0, ElaIconType::Gear);
    m_pageKeys.insert("settings", key);

    connect(m_settingsPage, &SettingsPage::navigationResetRequested, this, [this] {
        m_navigation = m_defaultNavigation;
        m_settings.clearNavigationConfig();
    });
    connect(&m_settings, &AppSettings::navigationConfigChanged, this, &MainWindow::rebuildNavigationTree);
    if (m_themeManager) {
        connect(m_themeManager, &theme::ThemeManager::activeThemeChanged, this, &MainWindow::applyActiveThemeLayout);
    }

    connect(this, &ElaWindow::navigationNodeClicked, this, [this](ElaNavigationType::NavigationNodeType, const QString& nodeKey) {
        if (m_rebuildingNav) return;
        if (const auto id = m_pageKeys.key(nodeKey); !id.isEmpty()) {
            m_settings.setLastPage(id);
            if (id != "home" && id != "settings") m_settings.recordRecentTool(id);
        }
    });

    m_commandPalette = new CommandPalette(m_tools, m_navigation, this);
    connect(m_commandPalette, &CommandPalette::pageActivated, this, [this](const QString& pageId) {
        const auto targetKey = pageKey(pageId);
        if (targetKey.isEmpty()) return;
        navigation(targetKey);
        m_settings.setLastPage(pageId);
        if (pageId != "home" && pageId != "settings") m_settings.recordRecentTool(pageId);
    });
    connect(m_commandPalette, &CommandPalette::toggleThemeRequested, this, [this] {
        const auto next = eTheme->getThemeMode() == ElaThemeType::Dark ? ElaThemeType::Light : ElaThemeType::Dark;
        m_settings.setThemeMode(next);
    });
    auto* cmdShortcut = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), this);
    cmdShortcut->setContext(Qt::WindowShortcut);
    connect(cmdShortcut, &QShortcut::activated, this, &MainWindow::openCommandPalette);

    applyActiveThemeLayout();

    if (const auto savedGeometry = settings.windowGeometry(); !savedGeometry.isEmpty()) restoreGeometry(savedGeometry);
    auto savedKey = pageKey(settings.lastPage());
    if (savedKey.isEmpty()) savedKey = pageKey("home");
    if (savedKey.isEmpty()) savedKey = firstPageKey.isEmpty() ? pageKey("settings") : firstPageKey;
    if (!savedKey.isEmpty()) {
        navigation(savedKey);
        m_settings.setLastPage(m_pageKeys.key(savedKey));
    }
    setNavigationBarDisplayMode(settings.navigationExpanded() ? ElaNavigationType::Maximal : ElaNavigationType::Compact);
}

QString MainWindow::populateNavigationGroups()
{
    QString firstPageKey;
    for (const auto& [group, items] : m_navigation.sections(m_tools)) {
        QString groupKey;
        if (const auto title = QCoreApplication::translate("Navigation", group.name.toUtf8().constData());
            addExpanderNode(title, groupKey, group.icon) != ElaNavigationType::Success) continue;
        m_groupKeys.insert(group.id, groupKey);
        m_groupNames.insert(group.id, group.name);
        for (const auto& item : items) {
            const auto tool = m_tools.findTool(item.toolId);
            if (!tool) continue;
            LazyToolPage* page = m_toolPages.value(tool->id, nullptr);
            const bool created = !page;
            if (!page) {
                page = new LazyToolPage(*tool, this);
                page->setObjectName(tool->id);
            }
            if (const auto toolTitle = QCoreApplication::translate("Tools", tool->name.toUtf8().constData());
                addPageNode(toolTitle, page, groupKey, tool->icon) == ElaNavigationType::Success) {
                m_toolPages.insert(tool->id, page);
                const auto key = page->property("ElaPageKey").toString();
                m_pageKeys.insert(tool->id, key);
                m_toolNames.insert(tool->id, tool->name);
                if (firstPageKey.isEmpty()) firstPageKey = key;
            } else if (created) {
                delete page;
            }
        }
        expandNavigationNode(groupKey);
    }
    return firstPageKey;
}

void MainWindow::rebuildNavigationTree()
{
    if (m_rebuildingNav) return;
    m_rebuildingNav = true;

    const QString currentId = m_pageKeys.key(getCurrentNavigationPageKey());
    if (m_settings.hasNavigationConfig()) {
        m_navigation = m_defaultNavigation;
        m_navigation.applyJson(m_settings.navigationConfigJson());
    } else {
        m_navigation = m_defaultNavigation;
    }

    // Remove existing tool groups cleanly; Ela detaches LazyToolPages without deleting them.
    const auto oldGroupKeys = m_groupKeys.values();
    for (const auto& gKey : oldGroupKeys) {
        if (!gKey.isEmpty()) removeNavigationNode(gKey);
    }
    for (auto* page : m_toolPages) {
        if (page) page->hide();
    }
    m_groupKeys.clear();
    m_groupNames.clear();
    m_toolNames.clear();
    const QString homeKey = m_pageKeys.value(QStringLiteral("home"));
    const QString settingsKey = m_pageKeys.value(QStringLiteral("settings"));
    m_pageKeys.clear();
    if (!homeKey.isEmpty()) m_pageKeys.insert(QStringLiteral("home"), homeKey);
    if (!settingsKey.isEmpty()) m_pageKeys.insert(QStringLiteral("settings"), settingsKey);

    populateNavigationGroups();
    if (m_homePage) m_homePage->reloadNavigation(m_tools, m_navigation);
    if (m_settingsPage) m_settingsPage->refreshNavigationView();

    QString targetKey = pageKey(currentId);
    if (targetKey.isEmpty()) targetKey = pageKey(QStringLiteral("home"));
    if (!targetKey.isEmpty()) navigation(targetKey);

    m_rebuildingNav = false;
}

void MainWindow::applyActiveThemeLayout()
{
    if (!m_themeManager) return;
    const auto& active = m_themeManager->activeTheme();
    if (active.layout.sidebarWidth >= 180 && active.layout.sidebarWidth <= 320) {
        setNavigationBarWidth(active.layout.sidebarWidth);
    }
}

void MainWindow::openCommandPalette()
{
    if (!m_commandPalette) return;
    m_commandPalette->openWithRecent(m_settings.recentTools());
}

QString MainWindow::pageKey(const QString& id) const { return m_pageKeys.value(id); }
QString MainWindow::groupKey(const QString& id) const { return m_groupKeys.value(id); }

void MainWindow::retranslate()
{
    if (const auto homeKey = pageKey("home"); !homeKey.isEmpty()) setNavigationNodeTitle(homeKey, tr("Home"));
    setNavigationNodeTitle(pageKey("settings"), tr("Settings"));
    for (auto it = m_groupNames.cbegin(); it != m_groupNames.cend(); ++it)
        setNavigationNodeTitle(groupKey(it.key()), QCoreApplication::translate("Navigation", it.value().toUtf8().constData()));
    for (auto it = m_toolNames.cbegin(); it != m_toolNames.cend(); ++it)
        setNavigationNodeTitle(pageKey(it.key()), QCoreApplication::translate("Tools", it.value().toUtf8().constData()));
}

void MainWindow::showEvent(QShowEvent* event)
{
    ElaWindow::showEvent(event);
#ifdef Q_OS_WIN
    if (const auto hwnd = effectiveWinId())
        ElaWinShadowHelper::getInstance()->setWindowThemeMode(hwnd, eTheme->getThemeMode() == ElaThemeType::Light);
#endif
}

void MainWindow::changeEvent(QEvent* event)
{
    ElaWindow::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    m_settings.setWindowGeometry(saveGeometry());
    if (const auto* nav = findChild<ElaNavigationBar*>()) m_settings.setNavigationExpanded(nav->getDisplayMode() == ElaNavigationType::Maximal);
    m_settings.sync();
    ElaWindow::closeEvent(event);
}
