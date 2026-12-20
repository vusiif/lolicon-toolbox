#pragma once
#include "ai/ReasoningGuard.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <functional>
#include <optional>
class QNetworkReply;
namespace ai {
// thinking: allow extended reasoning. Requests marked boundedThinking use a capped
// attempt on MiMo endpoints. Otherwise MiMo and DeepSeek disable thinking, while
// GLM Flash uses the selected effort (always enabled).
// Not stored; only the measurement tools set it.
struct Configuration { QString baseUrl; QString model; QString apiKey; bool thinking = false; QString reasoningEffort = "low"; };
struct Request {
    QString systemPrompt;
    QJsonObject payload;
    QString imageDataUri; // optional data:image/jpeg;base64,... or data:image/png;base64,...
    bool boundedThinking = false;
    bool allowOutputLimited = false;
    std::function<bool(const QJsonObject&, bool outputLimited)> acceptsReply;
};
struct Reply {
    QJsonObject json;
    bool outputLimited = false; // complete structured answer preserved at the output cap
};
struct Suggestion {
    QString text, reason, confidence, status;
    QStringList guesses;
    int selectedCandidate = -1;
};

QString validateBaseUrl(const QString& baseUrl);
QString validateApiKey(const QString& apiKey, bool allowEmpty);
QString validateModel(const QString& model, bool allowWhitespace, const QString& invalidMessage);
QUrl chatCompletionsEndpoint(const QString& baseUrl);
std::optional<Suggestion> parseSuggestion(const QJsonObject& json, int candidateCount);

class AiService : public QObject {
    Q_OBJECT
public:
    static constexpr int GlmMaxOutput = 131072; // documented model ceiling, not a cost budget
    static constexpr int MiMoRepairMaxOutput = 2048;
    explicit AiService(QObject* parent = nullptr, int timeoutMs = 90000);
    ~AiService() override;
    bool isBusy() const { return !m_reply.isNull(); }
    // Output-cap classification of the last response; never inferred from text.
    bool wasOutputLimited() const { return m_outputLimited; }
    bool wasReasoningRepeated() const { return m_reasoningRepeated; }
    bool usedThinkingFallback() const { return m_usedThinkingFallback; }
    QString receivedText() const;
    static QString languageName(const QString& locale);
    static QString validate(const Configuration&);
    static QStringList reasoningEfforts(const Configuration&);
    static QString effectiveReasoningOption(const Configuration&);
    static Configuration withReasoningOption(Configuration, const QString& option);
    static QString reasoningOptionLabel(const QString& option);
    static QUrl endpoint(const QString& baseUrl);
    static QUrl modelsEndpoint(const QString& baseUrl);
    static std::optional<QStringList> parseModels(const QByteArray&);
    static std::optional<Reply> parse(const QByteArray&, bool allowOutputLimited = false);
    static QByteArray requestBody(const Configuration&, const QJsonArray& messages, bool boundedThinking = false);
    static QJsonArray messages(const QString& systemPrompt, const QJsonObject& payload);
    static QJsonArray messages(const QString& systemPrompt, const QJsonObject& payload, const QString& imageDataUri);
    void analyze(const Configuration& config, const Request& req) { request(config, req); }
    void request(const Configuration&, const Request&);
    void cancel();
    void listModels(const Configuration&);
signals:
    void completed(const ai::Reply& reply);
    void failed(const QString& message);
    void cancelled();
    void modelsListed(const QStringList& models);
    void progress(bool thinking, int characters);
    void usageReported(int completionTokens);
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
    bool m_listingModels = false, m_allowOutputLimited = false, m_hasImage = false;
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
Q_DECLARE_METATYPE(ai::Reply)
