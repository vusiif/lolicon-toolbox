#pragma once
#include <QObject>
#include <QJsonObject>
#include <QStringList>
#include <functional>
namespace ai {
// thinking: allow extended reasoning. Requests marked boundedThinking use a capped
// attempt on MiMo endpoints. Otherwise MiMo and DeepSeek disable thinking, while
// GLM Flash uses the selected effort (always enabled).
// Not stored; only the measurement tools set it.
struct Configuration { QString baseUrl; QString model; QString apiKey; bool thinking = false; QString reasoningEffort = "low"; };
struct Request {
    QString systemPrompt;
    QJsonObject payload;
    bool boundedThinking = false;
    bool allowOutputLimited = false;
    std::function<bool(const QJsonObject&, bool outputLimited)> acceptsReply;
};
struct Reply {
    QJsonObject json;
    bool outputLimited = false; // complete structured answer preserved at the output cap
};
class AiProvider : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual bool isBusy() const = 0;
    // Output-cap classification of the last response; never inferred from text.
    virtual bool wasOutputLimited() const { return false; }
    virtual bool wasReasoningRepeated() const { return false; }
    virtual bool usedThinkingFallback() const { return false; }
    virtual QString receivedText() const { return {}; }
    virtual void request(const Configuration&, const Request&) = 0;
    virtual void cancel() = 0;
    virtual void listModels(const Configuration&) = 0;
signals:
    void completed(const ai::Reply& reply);
    void failed(const QString& message);
    void cancelled();
    void modelsListed(const QStringList& models);
    void progress(bool thinking, int characters);
    void usageReported(int completionTokens);
};
}
Q_DECLARE_METATYPE(ai::Reply)
