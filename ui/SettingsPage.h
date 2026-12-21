#pragma once

#include <QList>
#include <QString>
#include <QWidget>

class AppSettings;
class ElaComboBox;
class ElaFlowLayout;
class ElaPushButton;
class ElaScrollArea;
class NavigationManager;
class QLabel;
class QStackedWidget;
class SettingsApiTab;
class SettingsNavigationTab;
class ToolRegistry;

namespace theme {
class ThemeManager;
}
namespace ui {
class FunProgressBar;
}

class SettingsPage : public QWidget {
    Q_OBJECT

public:
    explicit SettingsPage(AppSettings& settings, QWidget* parent = nullptr,
                          const ToolRegistry* tools = nullptr,
                          NavigationManager* navigation = nullptr,
                          theme::ThemeManager* themeManager = nullptr);
    void refreshNavigationView();
    void refreshThemeList();

signals:
    void navigationResetRequested();
    void openThemeStudioRequested();
    void openProgressGalleryRequested();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QWidget* buildAppearanceTab();
    void selectTab(int index);
    void applyTabStyles();
    void retranslate();
    void synchronize();
    void synchronizeThemeUi();
    void populateProgressStyleCombo();
    void updateThemeCardSizing();
    bool confirmDestructive(const QString& title, const QString& text) const;

    AppSettings& m_settings;
    theme::ThemeManager* m_themeManager = nullptr;

    ElaScrollArea* m_scroll = nullptr;
    QLabel* m_title = nullptr;
    ElaPushButton* m_tabAppearance = nullptr;
    ElaPushButton* m_tabApi = nullptr;
    ElaPushButton* m_tabNavigation = nullptr;
    QStackedWidget* m_tabs = nullptr;
    int m_currentTab = 0;

    // Appearance & Theme tab
    QLabel* m_languageLabel = nullptr;
    QLabel* m_themeLabel = nullptr;
    QLabel* m_error = nullptr;
    ElaComboBox* m_language = nullptr;
    ElaComboBox* m_theme = nullptr;
    QLabel* m_uiThemeHeading = nullptr;
    QWidget* m_themeCardHost = nullptr;
    ElaFlowLayout* m_themeCardLayout = nullptr;
    QList<QWidget*> m_themeCards;
    QString m_lastThemeListLocale;
    bool m_themeCardsBuilt = false;
    QLabel* m_uiThemeLabel = nullptr;
    QLabel* m_uiAccentLabel = nullptr;
    QLabel* m_uiThemeDesc = nullptr;
    QLabel* m_uiThemeStatus = nullptr;
    ElaComboBox* m_uiThemeCombo = nullptr;
    ElaComboBox* m_uiAccentCombo = nullptr;
    ElaPushButton* m_importThemeBtn = nullptr;
    ElaPushButton* m_cloneThemeBtn = nullptr;
    ElaPushButton* m_exportThemeBtn = nullptr;
    ElaPushButton* m_deleteThemeBtn = nullptr;
    ElaPushButton* m_openStudioBtn = nullptr;

    QLabel* m_progressHeading = nullptr;
    QLabel* m_progressStyleLabel = nullptr;
    QLabel* m_progressDesc = nullptr;
    ElaComboBox* m_progressStyleCombo = nullptr;
    ElaPushButton* m_openProgressGalleryBtn = nullptr;
    ui::FunProgressBar* m_progressPreview = nullptr;

    SettingsApiTab* m_apiTab = nullptr;
    SettingsNavigationTab* m_navTab = nullptr;
};
