#pragma once
#include "ai/AiProvider.h"
#include "ai/ReasoningGuard.h"
#include <QNetworkAccessManager>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <optional>
class QJsonArray;
class QNetworkReply;
namespace ai {
class OpenAICompatibleProvider : public AiProvider {
    Q_OBJECT
public:
    static constexpr int GlmMaxOutput = 131072; // documented model ceiling, not a cost budget
    static constexpr int MiMoRepairMaxOutput = 2048;
    static QStringList reasoningEfforts(const Configuration&);
    explicit OpenAICompatibleProvider(QObject* parent = nullptr, int timeoutMs = 90000);
    ~OpenAICompatibleProvider() override;
    bool isBusy() const override { return !m_reply.isNull(); }
    bool wasOutputLimited() const override { return m_outputLimited; }
    bool wasReasoningRepeated() const override { return m_reasoningRepeated; }
    bool usedThinkingFallback() const override { return m_usedThinkingFallback; }
    QString receivedText() const override;
    void request(const Configuration&, const Request&) override;
    void cancel() override;
    void listModels(const Configuration&) override;
    static QString validate(const Configuration&);
    static QUrl endpoint(const QString& baseUrl);
    static QUrl modelsEndpoint(const QString& baseUrl);
    static std::optional<QStringList> parseModels(const QByteArray&);
    static std::optional<Reply> parse(const QByteArray&, bool allowOutputLimited = false);
    static QByteArray requestBody(const Configuration&, const QJsonArray& messages, bool boundedThinking = false);
    static QJsonArray messages(const QString& systemPrompt, const QJsonObject& payload);
private:
    void read();
    void readEvents(const QByteArray& bytes);
    void send(const Configuration&, const QByteArray& body, bool models);
    struct Retry { Configuration configuration; QByteArray body; };
    std::optional<Retry> m_mimoRetry;
    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QTimer m_timeout;
    QByteArray m_body;
    QString m_abortReason;
    bool m_cancelled = false;
    int m_timeoutMs;
    bool m_listingModels = false, m_allowOutputLimited = false;
    std::function<bool(const QJsonObject&, bool)> m_acceptsReply;
    QByteArray m_eventBuffer;
    QString m_streamText, m_finishReason;
    int m_reasoningCharacters = 0;
    bool m_streaming = false, m_streamDone = false;
    bool m_outputLimited = false;
    int m_completionTokens = -1;
    ReasoningGuard m_reasoningGuard;
    QString m_previousReasoning;
    bool m_reasoningRepeated = false, m_thinkingDeadlineHit = false;
    bool m_usedThinkingFallback = false;
};
}
