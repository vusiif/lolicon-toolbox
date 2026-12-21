#include "MainWindow.h"
#include "services/AppSettings.h"
#include "theme/ThemeManager.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"
#include "CommandPalette.h"
#include "LazyToolPage.h"
#include "HomePage.h"
#include "SettingsPage.h"
#include "ShellChrome.h"
#include "UiTheme.h"
#include <ElaAppBar.h>
#include <ElaCentralStackedWidget.h>
#include <ElaTheme.h>
#include <ElaToolButton.h>
#include <ElaNavigationBar.h>
#ifdef Q_OS_WIN
#include <ElaWinShadowHelper.h>
#endif
#include <QCloseEvent>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QResizeEvent>
#include <QShortcut>
#include <QShowEvent>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>
#include <algorithm>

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
    m_workbenchSidebarVisible = m_settings.workbenchSidebarVisible();
    m_railDrawerUserExpanded = m_settings.railDrawerExpanded();

    setObjectName("toolboxWindow");
    setWindowTitle("Toolbox");
    setWindowIcon(ui::appIcon());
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
    m_sidebarToggle = bar ? bar->findChild<ElaToolButton*>(QStringLiteral("sidebarToggle")) : nullptr;
    auto* box = bar ? qobject_cast<QHBoxLayout*>(bar->layout()) : nullptr;
    auto* last = box && box->count() > 0 ? box->itemAt(box->count() - 1) : nullptr;
    auto* right = last ? qobject_cast<QHBoxLayout*>(last->layout()) : nullptr;
    if (auto* first = right && right->count() > 1 ? right->itemAt(0) : nullptr; first && first->layout()) right->insertLayout(1, right->takeAt(0)->layout());
    else qWarning("Toolbox: ElaAppBar layout changed; keeping the default title bar button order.");

    if (bar) {
        connect(bar, &ElaAppBar::navigationButtonClicked, this, [this] {
            if (m_activeShell == QLatin1String("rail-drawer") && m_railDrawer) {
                const bool next = !m_railDrawer->isDrawerExpanded();
                m_railDrawer->setDrawerExpanded(next);
                if (width() >= 900) {
                    m_railDrawerUserExpanded = next;
                    m_settings.setRailDrawerExpanded(next);
                }
            } else if (m_activeShell == QLatin1String("workbench") && m_workbenchSidebar) {
                m_workbenchSidebarVisible = !m_workbenchSidebarVisible;
                m_workbenchSidebar->setVisible(m_workbenchSidebarVisible);
                m_settings.setWorkbenchSidebarVisible(m_workbenchSidebarVisible);
            }
            updateSidebarToggleState();
        });
    }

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
    connect(m_homePage, &HomePage::toolSelected, this, &MainWindow::navigateToPageId);
    connect(m_homePage, &HomePage::openThemeStudioRequested, this, [this] {
        navigateToPageId(QStringLiteral("utility.theme_studio"));
    });
    connect(m_homePage, &HomePage::commandPaletteRequested, this, &MainWindow::openCommandPalette);

    const QString firstPageKey = populateNavigationGroups();

    m_settingsPage = new SettingsPage(settings, this, &m_tools, &m_navigation, m_themeManager);
    QString key;
    addFooterNode(tr("Settings"), m_settingsPage, key, 0, ElaIconType::Gear);
    m_pageKeys.insert("settings", key);

    // Top chrome container holds ShellTopBar and TopNavBar (swapped cleanly by active shell).
    m_topChromeHost = new QWidget(this);
    m_topChromeHost->setObjectName(QStringLiteral("shellTopChromeHost"));
    m_topChromeHost->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    auto* topChromeLayout = new QVBoxLayout(m_topChromeHost);
    topChromeLayout->setContentsMargins(0, 0, 0, 0);
    topChromeLayout->setSpacing(0);

    m_shellTopBar = new ShellTopBar(m_topChromeHost);
    m_shellTopBar->setToolCount(m_toolNames.size());
    m_shellTopBar->hide();
    topChromeLayout->addWidget(m_shellTopBar);

    m_topNavBar = new TopNavBar(m_tools, m_navigation, m_topChromeHost);
    m_topNavBar->hide();
    topChromeLayout->addWidget(m_topNavBar);

    m_topChromeHost->hide();
    setCentralCustomWidget(m_topChromeHost);

    connect(m_shellTopBar, &ShellTopBar::homeRequested, this, [this] { navigateToPageId(QStringLiteral("home")); });
    connect(m_shellTopBar, &ShellTopBar::commandPaletteRequested, this, &MainWindow::openCommandPalette);
    connect(m_shellTopBar, &ShellTopBar::accentSelected, this, [this](const QString& accentId) {
        if (!m_themeManager) return;
        m_settings.setActiveAccentId(accentId);
        m_themeManager->setActiveAccent(accentId);
    });
    connect(m_topNavBar, &TopNavBar::pageSelected, this, &MainWindow::navigateToPageId);
    connect(m_topNavBar, &TopNavBar::commandPaletteRequested, this, &MainWindow::openCommandPalette);

    // Left custom shells (locked width, stretch factor 0) + bottom ShellStatusBar.
    m_railDrawer = new RailDrawerBar(m_tools, m_navigation, this);
    m_railDrawer->hide();
    m_workbenchSidebar = new WorkbenchSidebar(m_tools, m_navigation, this);
    m_workbenchSidebar->hide();
    m_shellStatusBar = new ShellStatusBar(this);
    m_shellStatusBar->hide();

    if (auto* navCentral = findChild<QWidget*>(QStringLiteral("ElaWindowNavigationCentralWidget"))) {
        if (auto* hbox = qobject_cast<QHBoxLayout*>(navCentral->layout())) {
            hbox->insertWidget(0, m_workbenchSidebar, 0);
            hbox->insertWidget(0, m_railDrawer, 0);
            if (auto* elaNav = findChild<ElaNavigationBar*>()) {
                hbox->setStretchFactor(elaNav, 0);
            }
            if (hbox->count() > 0) {
                if (auto* centralStack = qobject_cast<ElaCentralStackedWidget*>(hbox->itemAt(hbox->count() - 1)->widget())) {
                    centralStack->setMinimumWidth(0);
                    if (auto* inner = centralStack->getContainerStackedWidget()) {
                        inner->setMinimumWidth(0);
                    }
                    hbox->setStretchFactor(centralStack, 1);
                    if (auto* centralLayout = qobject_cast<QVBoxLayout*>(centralStack->layout())) {
                        centralLayout->setStretchFactor(m_topChromeHost, 0);
                        centralLayout->setStretchFactor(centralStack->getContainerStackedWidget(), 1);
                        centralLayout->addWidget(m_shellStatusBar, 0);
                    }
                }
            }
        }
    }
    connect(m_railDrawer, &RailDrawerBar::pageSelected, this, &MainWindow::navigateToPageId);
    connect(m_railDrawer, &RailDrawerBar::drawerToggled, this, [this](const bool expanded) {
        if (width() >= 900) {
            m_railDrawerUserExpanded = expanded;
            m_settings.setRailDrawerExpanded(expanded);
        }
        updateSidebarToggleState();
    });
    connect(m_workbenchSidebar, &WorkbenchSidebar::pageSelected, this, &MainWindow::navigateToPageId);
    connect(m_shellStatusBar, &ShellStatusBar::commandPaletteRequested, this, &MainWindow::openCommandPalette);

    connect(m_settingsPage, &SettingsPage::navigationResetRequested, this, [this] {
        m_navigation = m_defaultNavigation;
        m_settings.clearNavigationConfig();
    });
    connect(m_settingsPage, &SettingsPage::openThemeStudioRequested, this, [this] {
        navigateToPageId(QStringLiteral("utility.theme_studio"));
    });
    connect(m_settingsPage, &SettingsPage::openProgressGalleryRequested, this, [this] {
        navigateToPageId(QStringLiteral("casual.progress_gallery"));
    });
    connect(&m_settings, &AppSettings::navigationConfigChanged, this, &MainWindow::rebuildNavigationTree);
    if (m_themeManager) {
        connect(m_themeManager, &theme::ThemeManager::activeThemeChanged, this, &MainWindow::applyActiveThemeLayout);
    }
    ui::onThemeChanged(this, [this] { setWindowIcon(ui::appIcon()); });

    connect(this, &ElaWindow::navigationNodeClicked, this, [this](ElaNavigationType::NavigationNodeType, const QString& nodeKey) {
        if (m_rebuildingNav) return;
        if (const auto id = m_pageKeys.key(nodeKey); !id.isEmpty()) {
            m_settings.setLastPage(id);
            if (id != "home" && id != "settings") m_settings.recordRecentTool(id);
            syncChromeCurrentPage(id);
        }
    });

    m_commandPalette = new CommandPalette(m_tools, m_navigation, this);
    connect(m_commandPalette, &CommandPalette::pageActivated, this, &MainWindow::navigateToPageId);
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
        const QString initialId = m_pageKeys.key(savedKey);
        m_settings.setLastPage(initialId);
        syncChromeCurrentPage(initialId);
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
                m_toolGroupIds.insert(tool->id, group.id);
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

    // Park on the persistent Home page and suppress Ela's auto-redirect while tearing down
    // groups so removing the active page never instantiates unopened LazyToolPage widgets.
    const QString homeKey = m_pageKeys.value(QStringLiteral("home"));
    const QString settingsKey = m_pageKeys.value(QStringLiteral("settings"));
    if (!homeKey.isEmpty()) {
        navigation(homeKey);
    }

    // Remove existing tool groups cleanly; Ela detaches LazyToolPages without deleting them.
    setProperty("tbSuppressNavRemoveRedirect", true);
    const auto oldGroupKeys = m_groupKeys.values();
    for (const auto& gKey : oldGroupKeys) {
        if (!gKey.isEmpty()) removeNavigationNode(gKey);
    }
    setProperty("tbSuppressNavRemoveRedirect", false);
    for (auto* page : m_toolPages) {
        if (page) page->hide();
    }
    m_groupKeys.clear();
    m_groupNames.clear();
    m_toolNames.clear();
    m_toolGroupIds.clear();
    m_pageKeys.clear();
    if (!homeKey.isEmpty()) m_pageKeys.insert(QStringLiteral("home"), homeKey);
    if (!settingsKey.isEmpty()) m_pageKeys.insert(QStringLiteral("settings"), settingsKey);

    populateNavigationGroups();
    if (m_homePage) m_homePage->reloadNavigation(m_tools, m_navigation);
    if (m_railDrawer) m_railDrawer->reloadNavigation(m_tools, m_navigation);
    if (m_workbenchSidebar) m_workbenchSidebar->reloadNavigation(m_tools, m_navigation);
    if (m_topNavBar) m_topNavBar->reloadNavigation(m_tools, m_navigation);
    if (m_shellTopBar) m_shellTopBar->setToolCount(m_toolNames.size());
    if (m_settingsPage) m_settingsPage->refreshNavigationView();

    QString targetKey = pageKey(currentId);
    if (targetKey.isEmpty()) targetKey = pageKey(QStringLiteral("home"));
    if (!targetKey.isEmpty()) {
        navigation(targetKey);
        syncChromeCurrentPage(m_pageKeys.key(targetKey));
    }

    m_rebuildingNav = false;
}

void MainWindow::navigateToPageId(const QString& pageId)
{
    const auto targetKey = pageKey(pageId);
    if (targetKey.isEmpty()) return;
    navigation(targetKey);
    m_settings.setLastPage(pageId);
    if (pageId != QLatin1String("home") && pageId != QLatin1String("settings")) {
        m_settings.recordRecentTool(pageId);
    }
    syncChromeCurrentPage(pageId);
}

void MainWindow::syncChromeCurrentPage(const QString& pageId)
{
    if (m_railDrawer) m_railDrawer->setCurrentPage(pageId);
    if (m_workbenchSidebar) m_workbenchSidebar->setCurrentPage(pageId);
    if (m_topNavBar) m_topNavBar->setCurrentPage(pageId);

    QString groupTitle;
    QString pageTitle;
    if (pageId == QLatin1String("home") || pageId.isEmpty()) {
        pageTitle = tr("Home");
    } else if (pageId == QLatin1String("settings")) {
        pageTitle = tr("Settings");
    } else {
        const QString gid = m_toolGroupIds.value(pageId);
        if (const QString gname = m_groupNames.value(gid); !gname.isEmpty()) {
            groupTitle = QCoreApplication::translate("Navigation", gname.toUtf8().constData());
        }
        if (const QString tname = m_toolNames.value(pageId); !tname.isEmpty()) {
            pageTitle = QCoreApplication::translate("Tools", tname.toUtf8().constData());
        }
    }
    if (m_shellTopBar) {
        m_shellTopBar->setBreadcrumb(pageId, groupTitle, pageTitle);
    }
    if (m_shellStatusBar) {
        const QString themeName = m_themeManager
            ? m_themeManager->activeTheme().localizedName(m_settings.locale())
            : QStringLiteral("Classic");
        m_shellStatusBar->setContext(pageId, pageTitle, m_toolNames.size(), themeName);
    }
}

void MainWindow::applyActiveThemeLayout()
{
    setWindowIcon(ui::appIcon());
    if (!m_themeManager) return;

    const auto& active = m_themeManager->activeTheme();
    const QString shell = active.layout.shell;
    m_activeShell = shell;

    const bool isWorkbench = (shell == QLatin1String("workbench"));
    const bool isTopNav = (shell == QLatin1String("top-nav"));
    const bool isRailDrawer = (shell == QLatin1String("rail-drawer"));
    const bool isInset = (shell == QLatin1String("inset-canvas"));
    const bool usesElaNav = !isWorkbench && !isTopNav && !isRailDrawer;
    m_activeInsetRadius = qMax(0, active.metrics.radiusLg);

    if (usesElaNav && active.layout.sidebarWidth >= 180 && active.layout.sidebarWidth <= 320) {
        setNavigationBarWidth(active.layout.sidebarWidth);
    }

    setIsNavigationBarEnable(usesElaNav);
    if (m_railDrawer) m_railDrawer->setVisible(isRailDrawer);
    if (m_workbenchSidebar) m_workbenchSidebar->setVisible(isWorkbench && m_workbenchSidebarVisible);
    if (m_shellStatusBar) m_shellStatusBar->setVisible(isWorkbench);
    if (m_sidebarToggle) m_sidebarToggle->setVisible(!isTopNav);

    updateResponsiveShellLayout();

    if (m_shellTopBar) {
        m_shellTopBar->setToolCount(m_toolNames.size());
        m_shellTopBar->setShellMode(shell, active, m_themeManager->activeAccentId());
    }
    if (m_topNavBar) {
        m_topNavBar->setVisible(isTopNav);
    }
    if (m_topChromeHost) {
        const bool showTopHost = isTopNav || (shell != QLatin1String("classic"));
        m_topChromeHost->setVisible(showTopHost);
    }

    if (m_homePage && m_lastAppliedHomeLayout != active.layout.homeLayout) {
        m_lastAppliedHomeLayout = active.layout.homeLayout;
        m_homePage->setLayoutMode(active.layout.homeLayout);
    }

    updateSidebarToggleState();
    syncChromeCurrentPage(m_pageKeys.key(getCurrentNavigationPageKey()));
}

void MainWindow::updateResponsiveShellLayout()
{
    const bool isWorkbench = (m_activeShell == QLatin1String("workbench"));
    const bool isTopNav = (m_activeShell == QLatin1String("top-nav"));
    const bool isRailDrawer = (m_activeShell == QLatin1String("rail-drawer"));
    const bool isInset = (m_activeShell == QLatin1String("inset-canvas"));
    const bool usesElaNav = !isWorkbench && !isTopNav && !isRailDrawer;

    if (isRailDrawer && m_railDrawer) {
        const bool shouldExpand = (width() >= 900) ? m_railDrawerUserExpanded : false;
        if (m_railDrawer->isDrawerExpanded() != shouldExpand) {
            m_railDrawer->setDrawerExpanded(shouldExpand);
        }
    }

    if (auto* navCentral = findChild<QWidget*>(QStringLiteral("ElaWindowNavigationCentralWidget"))) {
        if (auto* hbox = qobject_cast<QHBoxLayout*>(navCentral->layout())) {
            if (isInset) {
                if (width() < 760) {
                    hbox->setContentsMargins(4, 4, 4, 4);
                    hbox->setSpacing(6);
                } else {
                    hbox->setContentsMargins(12, 8, 12, 12);
                    hbox->setSpacing(10);
                }
            } else if (isRailDrawer || isWorkbench || isTopNav) {
                hbox->setContentsMargins(0, 0, 0, 0);
                hbox->setSpacing(0);
            } else {
                hbox->setContentsMargins(5, 0, 0, 0);
                hbox->setSpacing(5);
            }
            if (hbox->count() > 0) {
                if (auto* centralStack = qobject_cast<ElaCentralStackedWidget*>(hbox->itemAt(hbox->count() - 1)->widget())) {
                    centralStack->setMinimumWidth(0);
                    if (auto* inner = centralStack->getContainerStackedWidget()) {
                        inner->setMinimumWidth(0);
                    }
                    hbox->setStretchFactor(centralStack, 1);
                    centralStack->setProperty("tbInsetCanvas", isInset);
                    centralStack->setProperty("tbInsetRadius", m_activeInsetRadius);
                    centralStack->setIsHasRadius(usesElaNav);
                    centralStack->update();
                }
            }
        }
    }
    updateSidebarToggleState();
}

void MainWindow::updateSidebarToggleState()
{
    if (!m_sidebarToggle) return;
    bool expanded = false;
    if (m_activeShell == QLatin1String("rail-drawer") && m_railDrawer) {
        expanded = m_railDrawer->isDrawerExpanded();
    } else if (m_activeShell == QLatin1String("workbench")) {
        expanded = m_workbenchSidebarVisible;
    } else if (const auto* nav = findChild<ElaNavigationBar*>()) {
        expanded = (nav->getDisplayMode() == ElaNavigationType::Maximal);
    }
    const QString label = expanded ? tr("Collapse navigation sidebar") : tr("Expand navigation sidebar");
    m_sidebarToggle->setToolTip(label);
    m_sidebarToggle->setAccessibleName(label);
}

void MainWindow::openCommandPalette()
{
    if (!m_commandPalette) return;
    if (m_commandPalette->isVisible()) {
        m_commandPalette->closePalette(true);
        return;
    }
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
    if (m_railDrawer) m_railDrawer->retranslate();
    if (m_workbenchSidebar) m_workbenchSidebar->retranslate();
    if (m_topNavBar) m_topNavBar->retranslate();
    if (m_shellTopBar) m_shellTopBar->retranslate();
    if (m_shellStatusBar) m_shellStatusBar->retranslate();
    updateSidebarToggleState();
    syncChromeCurrentPage(m_pageKeys.key(getCurrentNavigationPageKey()));
}

void MainWindow::showEvent(QShowEvent* event)
{
    ElaWindow::showEvent(event);
#ifdef Q_OS_WIN
    if (const auto hwnd = effectiveWinId())
        ElaWinShadowHelper::getInstance()->setWindowThemeMode(hwnd, eTheme->getThemeMode() == ElaThemeType::Light);
#endif
}

void MainWindow::resizeEvent(QResizeEvent* event)
{
    ElaWindow::resizeEvent(event);
    updateResponsiveShellLayout();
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
    m_settings.setWorkbenchSidebarVisible(m_workbenchSidebarVisible);
    m_settings.setRailDrawerExpanded(m_railDrawerUserExpanded);
    m_settings.sync();
    ElaWindow::closeEvent(event);
}
