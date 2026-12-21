#include "SettingsApiTab.h"

#include "UiTheme.h"
#include "services/AppSettings.h"

#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>

#include <QFormLayout>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

namespace {
// Provider model IDs vary ("mimo-v2.5-tts-voicedesign", "...-voice-design"); match the concept, not one ID.
bool looksLikeVoiceDesign(const QString& id)
{
    auto folded = id.toLower();
    folded.remove('-');
    folded.remove('_');
    return folded.contains("voicedesign");
}
}  // namespace

ai::Configuration SettingsApiTab::ApiForm::input() const
{
    ai::Configuration config{.baseUrl = url->text(), .model = model->currentText(), .apiKey = key->text()};
    if (effort && effort->count() > 0 && !ai::AiService::reasoningEfforts(config).isEmpty()) {
        config = ai::AiService::withReasoningOption(std::move(config), effort->currentData().toString());
    }
    return config;
}

SettingsApiTab::SettingsApiTab(AppSettings& settings, QWidget* parent)
    : QWidget(parent), m_settings(settings)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(16);
    for (const auto api : {Api::Text, Api::Voice}) {
        const auto cfg = api == Api::Text ? m_settings.aiConfiguration() : m_settings.voiceConfiguration();
        if (api == Api::Voice) {
            m_voiceSavedUrl = m_settings.hasVoiceConfiguration() ? cfg.baseUrl.trimmed() : QString();
        }
        layout->addWidget(buildApiForm(form(api), api, api == Api::Text ? "ai" : "voice", cfg));
    }
    layout->addStretch(1);
}

QWidget* SettingsApiTab::buildApiForm(ApiForm& apiForm, const Api api, const char* prefix,
                                      const ai::Configuration& config)
{
    const auto name = [prefix](const char* suffix) {
        return QString::fromLatin1(prefix) + QString::fromLatin1(suffix);
    };
    auto* card = new QFrame(this);
    ui::styleCard(card);
    auto* box = new QVBoxLayout(card);
    box->setContentsMargins(18, 18, 18, 18);
    apiForm.title = ui::label({}, 13, ui::Tone::Primary, card);
    apiForm.info = ui::label({}, 10, ui::Tone::Secondary, card);
    apiForm.info->setWordWrap(true);
    box->addWidget(apiForm.title);
    box->addWidget(apiForm.info);

    auto* layout = new QFormLayout;
    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    layout->setRowWrapPolicy(QFormLayout::WrapLongRows);

    auto field = [card, layout](QLabel*& label, const QString& objectName) {
        label = ui::label({}, 10, ui::Tone::Secondary, card);
        auto* edit = new ElaLineEdit(card);
        edit->setObjectName(objectName);
        edit->setMinimumWidth(140);
        layout->addRow(label, edit);
        return edit;
    };
    apiForm.url = field(apiForm.urlLabel, name("ApiUrl"));

    apiForm.modelLabel = ui::label({}, 10, ui::Tone::Secondary, card);
    auto* modelHost = new QWidget(card);
    auto* modelRow = new ElaFlowLayout(modelHost, 0, 8, 6);
    modelRow->setContentsMargins(0, 0, 0, 0);
    apiForm.model = new ElaComboBox(modelHost);
    apiForm.model->setObjectName(name("ApiModel"));
    apiForm.model->setEditable(true);
    apiForm.model->setInsertPolicy(QComboBox::NoInsert);
    apiForm.model->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    apiForm.model->setMinimumContentsLength(16);
    apiForm.model->setMinimumWidth(180);
    apiForm.fetch = new ElaPushButton(modelHost);
    apiForm.fetch->setObjectName(name("FetchModels"));
    modelRow->addWidget(apiForm.model);
    modelRow->addWidget(apiForm.fetch);
    layout->addRow(apiForm.modelLabel, modelHost);

    apiForm.key = field(apiForm.keyLabel, name("ApiKey"));
    apiForm.key->setEchoMode(QLineEdit::Password);
    apiForm.url->setText(config.baseUrl);
    apiForm.model->setEditText(config.model);
    apiForm.key->setText(api == Api::Voice && !m_settings.hasVoiceConfiguration() ? QString() : config.apiKey);

    if (api == Api::Text) {
        apiForm.effortLabel = ui::label({}, 10, ui::Tone::Secondary, card);
        apiForm.effort = new ElaComboBox(card);
        apiForm.effort->setObjectName("aiReasoningEffort");
        layout->addRow(apiForm.effortLabel, apiForm.effort);
        connect(apiForm.url, &QLineEdit::textChanged, this, &SettingsApiTab::updateReasoningControl);
        connect(apiForm.model, &QComboBox::currentTextChanged, this, &SettingsApiTab::updateReasoningControl);
    }
    box->addLayout(layout);

    apiForm.save = new ElaPushButton(card);
    apiForm.save->setObjectName(name("SaveSettings"));
    ui::primaryButton(apiForm.save);
    apiForm.status = ui::label({}, 10, ui::Tone::Secondary, card);
    apiForm.status->setObjectName(name("ApiStatus"));
    apiForm.status->setWordWrap(true);
    box->addWidget(apiForm.save, 0, Qt::AlignLeft);
    box->addWidget(apiForm.status);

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
    connect(apiForm.models, &ai::AiService::modelsListed, this, [this, api](const QStringList& models) {
        modelsListed(api, models);
    });
    connect(apiForm.models, &ai::AiService::failed, this, [this, api](const QString& error) {
        if (!form(api).stale) {
            form(api).status->setText(error);
            ui::setTone(form(api).status, ui::Tone::Danger);
        }
        updateFetchButton(api);
    });
    connect(apiForm.models, &ai::AiService::cancelled, this, [this, api] {
        if (!form(api).stale) {
            form(api).status->setText(tr("Model listing cancelled. You can enter a model ID manually."));
            ui::setTone(form(api).status, ui::Tone::Secondary);
        }
        updateFetchButton(api);
    });
    return card;
}

void SettingsApiTab::saveApi(const Api api)
{
    const auto& apiForm = form(api);
    const auto config = apiForm.input();
    if (const auto error = ai::AiService::validate(config); !error.isEmpty()) {
        apiForm.status->setText(error);
        ui::setTone(apiForm.status, ui::Tone::Danger);
        return;
    }
    const bool saved = api == Api::Text
        ? m_settings.setAiConfiguration(config)
        : m_settings.setVoiceConfiguration(config);
    apiForm.status->setText(saved
        ? tr("API settings saved. No network request was sent.")
        : tr("Could not securely save the API settings."));
    ui::setTone(apiForm.status, saved ? ui::Tone::Success : ui::Tone::Danger);
    if (saved && api == Api::Voice) {
        m_voiceSavedUrl = config.baseUrl.trimmed();
        m_voiceKeyEdited = false;
        m_voice.info->setText(tr("Used by Voice Designer. Requests are sent only when you click Generate preview. The API key is encrypted for your Windows account."));
    }
}

void SettingsApiTab::handleVoiceUrlChanged()
{
    if (m_voice.key->text().isEmpty()) return;
    const QString currentUrl = m_voice.url->text().trimmed();
    // Clear any unsaved or mismatched key whenever the Voice API URL changes (including path changes).
    if (!m_voiceKeyEdited || currentUrl != m_voiceSavedUrl) {
        const QSignalBlocker blocker(m_voice.key);
        m_voice.key->clear();
        m_voiceKeyEdited = false;
        m_voice.status->setText(tr("Voice API key was cleared because the Voice API URL changed. Enter a Voice API key if required."));
        ui::setTone(m_voice.status, ui::Tone::Secondary);
    }
}

void SettingsApiTab::handleVoiceKeyChanged()
{
    m_voiceKeyEdited = true;
}

void SettingsApiTab::modelsListed(const Api api, const QStringList& listed)
{
    const auto& apiForm = form(api);
    if (apiForm.stale) {
        updateFetchButton(api);
        return;
    }
    auto current = apiForm.model->currentText();
    auto models = listed;
    QString picked;
    if (api == Api::Voice) {
        std::ranges::stable_partition(models, looksLikeVoiceDesign);
        if (!models.isEmpty() && looksLikeVoiceDesign(models.first()) && !models.contains(current)) {
            picked = current = models.first();
        }
    }
    {
        const QSignalBlocker blocker(apiForm.model);
        apiForm.model->clear();
        apiForm.model->addItems(models);
        apiForm.model->setCurrentIndex(-1);
        apiForm.model->setEditText(current);
    }
    if (api == Api::Text) {
        apiForm.status->setText(tr("Found %1 models. Choose a model ID and save. The list may also include models that do not support text chat.").arg(models.size()));
        ui::setTone(apiForm.status, ui::Tone::Success);
    } else if (!picked.isEmpty()) {
        apiForm.status->setText(tr("Found %1 models and selected the voice design model %2. Save to use it.").arg(models.size()).arg(picked));
        ui::setTone(apiForm.status, ui::Tone::Success);
    } else if (!models.isEmpty() && looksLikeVoiceDesign(models.first())) {
        apiForm.status->setText(tr("Found %1 models. The entered model is offered by this API; save to use it.").arg(models.size()));
        ui::setTone(apiForm.status, ui::Tone::Success);
    } else {
        apiForm.status->setText(tr("Found %1 models, but none looks like a voice design model. Check the address or enter the model ID manually.").arg(models.size()));
        ui::setTone(apiForm.status, ui::Tone::Secondary);
    }
    updateFetchButton(api);
}

void SettingsApiTab::retranslate()
{
    m_text.title->setText(tr("AI API (OpenAI compatible)"));
    m_text.info->setText(tr("Used by the text AI tools. Requests are sent only when you click an AI button. The API key is encrypted for your Windows account."));
    m_voice.title->setText(tr("Voice API (MiMo VoiceDesign)"));
    m_voice.info->setText(m_settings.hasVoiceConfiguration()
        ? tr("Used by Voice Designer. Requests are sent only when you click Generate preview. The API key is encrypted for your Windows account.")
        : tr("Used by Voice Designer. Configure an independent Voice API URL and API key. Text AI keys are never inherited automatically."));
    for (const auto api : {Api::Text, Api::Voice}) {
        const auto& apiForm = form(api);
        apiForm.urlLabel->setText(tr("API base URL"));
        apiForm.modelLabel->setText(tr("Model ID"));
        apiForm.keyLabel->setText(tr("API key"));
        apiForm.model->setToolTip(tr("Use the exact model ID, not the provider's product name."));
        ui::setButtonText(apiForm.save, tr("Save API settings"));
        updateFetchButton(api);
    }
    m_text.url->setPlaceholderText("https://api.example.com/v1");
    if (auto* le = m_text.model->lineEdit()) {
        le->setPlaceholderText(tr("Fetch models or enter the provider's model ID"));
    }
    m_text.effortLabel->setText(tr("Reasoning effort"));
    updateReasoningControl();
    m_voice.url->setPlaceholderText(AppSettings::defaultVoiceBaseUrl());
    if (auto* le = m_voice.model->lineEdit()) {
        le->setPlaceholderText(AppSettings::defaultVoiceModel());
    }
}

void SettingsApiTab::updateReasoningControl()
{
    if (!m_text.effort) return;
    const ai::Configuration draft{.baseUrl = m_text.url->text(), .model = m_text.model->currentText()};
    const auto options = ai::AiService::reasoningEfforts(draft);
    const bool supported = !options.isEmpty();
    QString desired;
    if (supported) {
        const auto current = m_text.effort->isEnabled() ? m_text.effort->currentData().toString() : QString();
        const auto saved = m_settings.aiConfiguration();
        const bool sameProvider = saved.baseUrl.trimmed().compare(draft.baseUrl.trimmed(), Qt::CaseInsensitive) == 0
            && saved.model.trimmed().compare(draft.model.trimmed(), Qt::CaseInsensitive) == 0;
        const auto savedOption = ai::AiService::effectiveReasoningOption(saved);
        if (options.contains(current)) desired = current;
        else if (sameProvider && options.contains(savedOption)) desired = savedOption;
        else desired = options.first();
    }
    {
        const QSignalBlocker blocker(m_text.effort);
        m_text.effort->clear();
        if (supported) {
            for (const auto& option : options) {
                m_text.effort->addItem(ai::AiService::reasoningOptionLabel(option), option);
            }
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

void SettingsApiTab::updateFetchButton(const Api api)
{
    const auto& apiForm = form(api);
    ui::setButtonText(apiForm.fetch, apiForm.models->isBusy() ? tr("Cancel") : tr("Fetch models"));
}

void SettingsApiTab::invalidateModels(const Api api)
{
    auto& apiForm = form(api);
    apiForm.stale = true;
    apiForm.models->cancel();
    {
        const auto current = apiForm.model->currentText();
        const QSignalBlocker blocker(apiForm.model);
        apiForm.model->clear();
        apiForm.model->setEditText(current);
    }
    apiForm.status->clear();
    updateFetchButton(api);
}

void SettingsApiTab::fetchModels(const Api api)
{
    auto& apiForm = form(api);
    if (apiForm.models->isBusy()) {
        apiForm.models->cancel();
        return;
    }
    apiForm.stale = false;
    apiForm.status->setText(tr("Fetching models from the entered address. Only the API key is sent; no text is uploaded."));
    ui::setTone(apiForm.status, ui::Tone::Secondary);
    apiForm.models->listModels({.baseUrl = apiForm.url->text(), .model = {}, .apiKey = apiForm.key->text()});
    updateFetchButton(api);
}
