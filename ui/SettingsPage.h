#pragma once
#include <QWidget>
#include "ai/AiService.h"
class AppSettings;
class ElaComboBox;
class ElaFlowLayout;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QStackedWidget;
class ElaLineEdit;
class ElaPushButton;
class NavigationManager;
class ToolRegistry;
namespace ai { class AiService; }
namespace theme { class ThemeManager; }
class SettingsPage : public QWidget
{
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
protected:
    void changeEvent(QEvent* event) override;
private:
    // One card per API: text AI tools and the Voice Designer audio API are configured separately.
    struct ApiForm {
        ElaLineEdit *url = nullptr, *key = nullptr;
        ElaComboBox* model = nullptr;
        ElaComboBox* effort = nullptr;
        QLabel* effortLabel = nullptr;
        ElaPushButton *save = nullptr, *fetch = nullptr;
        ai::AiService* models = nullptr;
        bool stale = false;
        QLabel *title = nullptr, *info = nullptr, *urlLabel = nullptr, *modelLabel = nullptr, *keyLabel = nullptr, *status = nullptr;
        ai::Configuration input() const;
    };
    enum class Api { Text, Voice };
    QWidget* buildAppearanceTab();
    QWidget* buildApiTab();
    QWidget* buildNavigationTab();
    QWidget* buildApiForm(ApiForm& form, Api api, const char* prefix, const ai::Configuration& config);
    ApiForm& form(const Api api) { return api == Api::Text ? m_text : m_voice; }
    void selectTab(int index);
    void retranslate();
    void synchronize();
    void synchronizeThemeUi();
    void refreshNavToolsList();
    void persistNavigationChange();
    void fetchModels(Api api);
    void modelsListed(Api api, const QStringList& listed);
    void invalidateModels(Api api);
    void updateFetchButton(Api api);
    void saveApi(Api api);
    void updateReasoningControl();
    void handleVoiceUrlChanged();
    void handleVoiceKeyChanged();

    AppSettings& m_settings;
    const ToolRegistry* m_tools = nullptr;
    NavigationManager* m_navigation = nullptr;
    theme::ThemeManager* m_themeManager = nullptr;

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

    // API tab
    ApiForm m_text, m_voice;
    bool m_voiceUrlEdited = false;
    bool m_voiceKeyEdited = false;
    QString m_voiceInheritedOrigin;

    // Navigation tab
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
