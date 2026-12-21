#pragma once
#include "navigation/NavigationManager.h"
#include <ElaWindow.h>
#include <QMap>
class AppSettings;
class CommandPalette;
class ElaToolButton;
class ToolRegistry;
class HomePage;
class LazyToolPage;
class RailDrawerBar;
class SettingsPage;
class ShellStatusBar;
class ShellTopBar;
class TopNavBar;
class WorkbenchSidebar;
namespace theme { class ThemeManager; }
class MainWindow : public ElaWindow
{
    Q_OBJECT
public:
    MainWindow(AppSettings& settings, const ToolRegistry& tools, const NavigationManager& navigation,
               QWidget* parent = nullptr, theme::ThemeManager* themeManager = nullptr);
    QString pageKey(const QString& id) const;
    QString groupKey(const QString& id) const;
    void openCommandPalette();
protected:
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
private:
    QString populateNavigationGroups();
    void rebuildNavigationTree();
    void applyActiveThemeLayout();
    void updateResponsiveShellLayout();
    void updateSidebarToggleState();
    void syncChromeCurrentPage(const QString& pageId);
    void navigateToPageId(const QString& pageId);
    void retranslate();
    AppSettings& m_settings;
    const ToolRegistry& m_tools;
    NavigationManager m_defaultNavigation;
    NavigationManager m_navigation;
    theme::ThemeManager* m_themeManager = nullptr;
    QMap<QString, QString> m_pageKeys;
    QMap<QString, QString> m_groupKeys;
    QMap<QString, QString> m_groupNames;
    QMap<QString, QString> m_toolNames;
    QMap<QString, QString> m_toolGroupIds;
    QMap<QString, LazyToolPage*> m_toolPages;
    HomePage* m_homePage = nullptr;
    SettingsPage* m_settingsPage = nullptr;
    CommandPalette* m_commandPalette = nullptr;
    ElaToolButton* m_sidebarToggle = nullptr;
    RailDrawerBar* m_railDrawer = nullptr;
    WorkbenchSidebar* m_workbenchSidebar = nullptr;
    QWidget* m_topChromeHost = nullptr;
    ShellTopBar* m_shellTopBar = nullptr;
    TopNavBar* m_topNavBar = nullptr;
    ShellStatusBar* m_shellStatusBar = nullptr;
    QString m_activeShell = QStringLiteral("classic");
    QString m_lastAppliedHomeLayout;
    int m_activeInsetRadius = 0;
    bool m_rebuildingNav = false;
    bool m_workbenchSidebarVisible = true;
    bool m_railDrawerUserExpanded = true;
};
