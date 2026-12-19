#include "SettingsPage.h"
#include "UiTheme.h"
#include "services/AppSettings.h"
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <QFormLayout>
#include "ai/AiService.h"
#include <QVBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QEvent>
#include <QSignalBlocker>
#include <QUrl>
#include <algorithm>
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
}
ai::Configuration SettingsPage::ApiForm::input() const {
    ai::Configuration config{.baseUrl = url->text(), .model = model->currentText(), .apiKey = key->text()};
    if (effort && effort->count() > 0 && !ai::AiService::reasoningEfforts(config).isEmpty()) {
        config = ai::AiService::withReasoningOption(std::move(config), effort->currentData().toString());
    }
    return config;
}
SettingsPage::SettingsPage(AppSettings& settings, QWidget* parent) : QWidget(parent), m_settings(settings)
{
    setObjectName("settingsPage");
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {32, 28, 32, 28}, 20);
    Q_UNUSED(scroll); Q_UNUSED(content);
    m_title = ui::label({}, 18, ui::Tone::Primary, this);
    layout->addWidget(m_title);
    auto row = [this, layout](QLabel*& label, ElaComboBox*& combo, const char* name) {
        auto* card = new QFrame(this);
        ui::styleCard(card);
        auto* box = new QHBoxLayout(card);
        box->setContentsMargins(20, 20, 20, 20);
        label = ui::label({}, 11, ui::Tone::Primary, card);
        combo = new ElaComboBox(card);
        combo->setObjectName(name);
        combo->setMinimumWidth(180);
        box->addWidget(label, 1);
        box->addWidget(combo);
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
    m_error = ui::label({}, 10, ui::Tone::Danger, this);
    layout->addWidget(m_error);
    for (const auto api : {Api::Text, Api::Voice}) {
        layout->addWidget(buildApiForm(form(api), api, api == Api::Text ? "ai" : "voice",
            api == Api::Text ? settings.aiConfiguration() : settings.voiceConfiguration()));
    }
    layout->addStretch();
    retranslate();
    synchronize();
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
    // While the voice API is unsaved it mirrors the text API. Follow that in the voice
    // fields unless the user has already started editing them.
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
        retranslate(); // The "not saved yet" note no longer applies.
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
        // Voice design models first; pick one unless the entered model is offered by this endpoint.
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
}
void SettingsPage::retranslate()
{
    const QSignalBlocker blocker(m_language);
    const QSignalBlocker themeBlocker(m_theme);
    m_title->setText(tr("Settings"));
    m_languageLabel->setText(tr("Display Language"));
    m_language->setItemText(0, tr("Follow system"));
    m_themeLabel->setText(tr("Theme"));
    m_theme->setItemText(0, tr("Follow system"));
    m_theme->setItemText(1, tr("Light"));
    m_theme->setItemText(2, tr("Dark"));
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
