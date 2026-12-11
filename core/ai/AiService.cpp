#include "AiService.h"
#include "providers/OpenAICompatibleProvider.h"

#include <QJsonArray>
namespace ai {
AiService::AiService(QObject* parent) : QObject(parent), m_provider(new OpenAICompatibleProvider(this)) {
    connect(m_provider, &AiProvider::completed, this, &AiService::completed);
    connect(m_provider, &AiProvider::failed, this, &AiService::failed);
    connect(m_provider, &AiProvider::cancelled, this, &AiService::cancelled);
    connect(m_provider, &AiProvider::modelsListed, this, &AiService::modelsListed);
    connect(m_provider, &AiProvider::progress, this, &AiService::progress);
    connect(m_provider, &AiProvider::usageReported, this, &AiService::usageReported);
}
bool AiService::isBusy() const { return m_provider->isBusy(); }
bool AiService::wasOutputLimited() const { return m_provider->wasOutputLimited(); }
bool AiService::wasReasoningRepeated() const { return m_provider->wasReasoningRepeated(); }
bool AiService::usedThinkingFallback() const { return m_provider->usedThinkingFallback(); }
QString AiService::receivedText() const { return m_provider->receivedText(); }
void AiService::cancel() { m_provider->cancel(); }
QString AiService::validate(const Configuration& c) { return OpenAICompatibleProvider::validate(c); }
QStringList AiService::reasoningEfforts(const Configuration& c) { return OpenAICompatibleProvider::reasoningEfforts(c); }
QString AiService::languageName(const QString& locale) {
    if (locale == "zh_CN") return QStringLiteral("Simplified Chinese");
    if (locale == "zh_TW") return QStringLiteral("Traditional Chinese");
    return QStringLiteral("English");
}
QJsonArray AiService::messages(const QString& systemPrompt, const QJsonObject& payload) {
    return OpenAICompatibleProvider::messages(systemPrompt, payload);
}
void AiService::listModels(const Configuration& c) { if (!isBusy()) m_provider->listModels(c); }
void AiService::analyze(const Configuration& c, const Request& request) {
    if (isBusy()) return;
    m_provider->request(c, request);
}
}
