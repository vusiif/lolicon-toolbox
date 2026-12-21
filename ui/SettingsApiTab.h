#pragma once

#include "ai/AiService.h"

#include <QWidget>

class AppSettings;
class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class QLabel;

class SettingsApiTab : public QWidget {
    Q_OBJECT

public:
    explicit SettingsApiTab(AppSettings& settings, QWidget* parent = nullptr);

    void retranslate();

private:
    struct ApiForm {
        ElaLineEdit* url = nullptr;
        ElaLineEdit* key = nullptr;
        ElaComboBox* model = nullptr;
        ElaComboBox* effort = nullptr;
        QLabel* effortLabel = nullptr;
        ElaPushButton* save = nullptr;
        ElaPushButton* fetch = nullptr;
        ai::AiService* models = nullptr;
        bool stale = false;
        QLabel* title = nullptr;
        QLabel* info = nullptr;
        QLabel* urlLabel = nullptr;
        QLabel* modelLabel = nullptr;
        QLabel* keyLabel = nullptr;
        QLabel* status = nullptr;
        ai::Configuration input() const;
    };
    enum class Api { Text, Voice };

    QWidget* buildApiForm(ApiForm& apiForm, Api api, const char* prefix, const ai::Configuration& config);
    ApiForm& form(Api api) { return api == Api::Text ? m_text : m_voice; }
    void fetchModels(Api api);
    void modelsListed(Api api, const QStringList& listed);
    void invalidateModels(Api api);
    void updateFetchButton(Api api);
    void saveApi(Api api);
    void updateReasoningControl();
    void handleVoiceUrlChanged();
    void handleVoiceKeyChanged();

    AppSettings& m_settings;
    ApiForm m_text;
    ApiForm m_voice;
    QString m_voiceSavedUrl;
    bool m_voiceKeyEdited = false;
};
