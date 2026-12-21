#pragma once

#include <QWidget>
#include <functional>

class AppSettings;
class ElaPushButton;
class NavigationManager;
class QBoxLayout;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class ToolRegistry;

class SettingsNavigationTab : public QWidget {
    Q_OBJECT

public:
    SettingsNavigationTab(AppSettings& settings,
                          const ToolRegistry* tools,
                          NavigationManager* navigation,
                          std::function<bool(const QString&, const QString&)> confirmDestructive,
                          QWidget* parent = nullptr);

    void refreshNavigationView();
    void updateResponsiveLayout(int viewportWidth);
    void retranslate();
    void updateButtonStates();

signals:
    void navigationResetRequested();

private:
    void refreshNavToolsList();
    void persistNavigationChange();

    AppSettings& m_settings;
    const ToolRegistry* m_tools = nullptr;
    NavigationManager* m_navigation = nullptr;
    std::function<bool(const QString&, const QString&)> m_confirmDestructive;

    QBoxLayout* m_navSplitLayout = nullptr;
    QLabel* m_navHeading = nullptr;
    QLabel* m_navInfo = nullptr;
    QLabel* m_navGroupsTitle = nullptr;
    QLabel* m_navToolsTitle = nullptr;
    QListWidget* m_navGroupList = nullptr;
    QListWidget* m_navToolList = nullptr;
    ElaPushButton* m_navGroupToggle = nullptr;
    ElaPushButton* m_navGroupUp = nullptr;
    ElaPushButton* m_navGroupDown = nullptr;
    ElaPushButton* m_navToolToggle = nullptr;
    ElaPushButton* m_navToolUp = nullptr;
    ElaPushButton* m_navToolDown = nullptr;
    ElaPushButton* m_navResetBtn = nullptr;
    ElaPushButton* m_navJsonToggleBtn = nullptr;
    QPlainTextEdit* m_navJsonPreview = nullptr;
};
