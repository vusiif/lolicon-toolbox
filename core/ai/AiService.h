#pragma once
#include "AiProvider.h"
namespace ai {
class AiService : public QObject {
    Q_OBJECT
public:
    explicit AiService(QObject* parent = nullptr);
    bool isBusy() const;
    bool wasOutputLimited() const;
    bool wasReasoningRepeated() const;
    bool usedThinkingFallback() const;
    QString receivedText() const;
    static QString languageName(const QString& locale);
    static QJsonArray messages(const QString& systemPrompt, const QJsonObject& payload);
    void analyze(const Configuration&, const Request&);
    void cancel();
    static QString validate(const Configuration&);
    static QStringList reasoningEfforts(const Configuration&);
    void listModels(const Configuration&);
signals:
    void completed(const ai::Reply&);
    void failed(const QString&);
    void cancelled();
    void modelsListed(const QStringList& models);
    void progress(bool thinking, int characters);
    void usageReported(int completionTokens);
private:
    AiProvider* m_provider;
};
}
