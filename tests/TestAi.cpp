#include <QSignalSpy>
#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include "TestHttpServer.h"
#include "ai/AiService.h"
#include "services/AppSettings.h"
using namespace ai;
namespace {
QJsonObject context() {
    return {{"input", "sample"}, {"items", QJsonArray{QJsonObject{{"text", "local candidate"}, {"verified", false}}}}};
}
ai::Request genericRequest(const QString& prompt = QStringLiteral("Return JSON."),
                           const QJsonObject& payload = context(),
                           const bool boundedThinking = false,
                           const bool allowOutputLimited = false,
                           std::function<bool(const QJsonObject&, bool)> acceptsReply = {}) {
    return {
        .systemPrompt = prompt,
        .payload = payload,
        .boundedThinking = boundedThinking,
        .allowOutputLimited = allowOutputLimited,
        .acceptsReply = std::move(acceptsReply)
    };
}
class TestAi : public QObject {
    Q_OBJECT
private slots:
    void configuration();
    void parsing();
    void modelListing();
    void streaming();
    void networkSuccess();
    void networkFailures();
    void cancellationAndTimeout();
    void requestSizeAndPayloadLimits();
    void outputLimitClassification();
    void repeatedReasoningAndInactivity();
    void boundedThinkingFallback();
    void cappedReplyPredicateFallback();
    void multimodalImageRequest();
    void earlyAbortAndJsonRescue();
};
void TestAi::configuration() {
    QVERIFY(AiService::validate({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = ""}).isEmpty());
    QVERIFY(AiService::validate({.baseUrl = "https://example.com/v1", .model = QString(256, 'm'), .apiKey = QString(8192, 'k')}).isEmpty());
    QVERIFY(!AiService::validate({.baseUrl = "https://example.com/v1", .model = QString(257, 'm'), .apiKey = "k"}).isEmpty());
    QVERIFY(!AiService::validate({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = QString(8193, 'k')}).isEmpty());
    QVERIFY(!AiService::validate({.baseUrl = "https://example.com/v1", .model = QStringLiteral("model") + QChar('\0'), .apiKey = "k"}).isEmpty());
    QVERIFY(!AiService::validate({.baseUrl = "https://example.com/v1", .model = "model\n", .apiKey = "k"}).isEmpty());
    QVERIFY(!AiService::validate({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = QStringLiteral("key") + QChar('\0')}).isEmpty());
    QVERIFY(!AiService::validate({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = "key\t"}).isEmpty());
    for (const auto& url : {"http://example.com/v1", "https://user:password@example.com/v1", "https://example.com/v1?key=secret", "https://example.com/v1#fragment"})
        QVERIFY(!AiService::validate({.baseUrl = url, .model = "model", .apiKey = "fake-key"}).isEmpty());
    QCOMPARE(AiService::endpoint("https://example.com/v1/"), QUrl("https://example.com/v1/chat/completions"));
    QCOMPARE(AiService::endpoint("https://example.com/v1/chat/completions"), QUrl("https://example.com/v1/chat/completions"));
    QVERIFY(!AiService::endpoint("https://exa mple.com/v1").isValid());
    QVERIFY(!AiService::modelsEndpoint("https://exa mple.com/v1").isValid());
    QTemporaryDir dir;
    const auto path = dir.filePath("settings.ini");
    const QString fakeKey = "test-only-not-a-real-key";
    { AppSettings settings(path); QVERIFY(settings.setAiConfiguration({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = fakeKey, .thinking = true, .reasoningEffort = "high"})); }
    AppSettings restored(path);
    QCOMPARE(restored.aiConfiguration().apiKey, fakeKey);
    QVERIFY(restored.aiConfiguration().thinking);
    QCOMPARE(restored.aiConfiguration().reasoningEffort, QString("high"));
    auto usageConfig = restored.aiConfiguration();
    QVERIFY(restored.aiOutputUsage(usageConfig).isEmpty());
    for (int n = 0; n < 24; ++n) restored.recordAiOutputUsage(usageConfig, n);
    QCOMPARE(restored.aiOutputUsage(usageConfig).size(), 20);
    QCOMPARE(restored.aiOutputUsage(usageConfig).first(), 4);
    restored.sync();
    QCOMPARE(AppSettings(path).aiOutputUsage(usageConfig).last(), 23);
    usageConfig.reasoningEffort = "low"; QVERIFY(restored.aiOutputUsage(usageConfig).isEmpty());
    usageConfig.thinking = false; usageConfig.reasoningEffort = "high"; QVERIFY(restored.aiOutputUsage(usageConfig).isEmpty());
    QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly));
    QVERIFY(!file.readAll().contains(fakeKey.toUtf8()));
    file.close();
    QVERIFY(restored.setAiConfiguration({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = ""}));
    QCOMPARE(AppSettings(path).aiConfiguration().apiKey, QString());
    // An unsaved voice API borrows the text address and key, never the text model.
    QVERIFY(restored.setAiConfiguration({.baseUrl = "https://text.example.com/v1", .model = "text-model", .apiKey = fakeKey}));
    QVERIFY(!restored.hasVoiceConfiguration());
    auto voice = restored.voiceConfiguration();
    QCOMPARE(voice.baseUrl, QString("https://text.example.com/v1")); QCOMPARE(voice.apiKey, fakeKey);
    QCOMPARE(voice.model, AppSettings::defaultVoiceModel());
    const QString voiceKey = "test-only-voice-key";
    QSignalSpy voiceChanged(&restored, &AppSettings::voiceConfigurationChanged), textChanged(&restored, &AppSettings::aiConfigurationChanged);
    QVERIFY(restored.setVoiceConfiguration({.baseUrl = " https://voice.example.com/v1 ", .model = " voice-model ", .apiKey = voiceKey}));
    QCOMPARE(voiceChanged.size(), 1); QCOMPARE(textChanged.size(), 0);
    { AppSettings reopened(path);
      QVERIFY(reopened.hasVoiceConfiguration());
      voice = reopened.voiceConfiguration();
      QCOMPARE(voice.baseUrl, QString("https://voice.example.com/v1")); QCOMPARE(voice.model, QString("voice-model"));
      QCOMPARE(voice.apiKey, voiceKey); QCOMPARE(reopened.aiConfiguration().apiKey, fakeKey); // Keys stay separate.
      QVERIFY(reopened.setAiConfiguration({.baseUrl = "https://other.example.com/v1", .model = "m", .apiKey = ""}));
      QCOMPARE(reopened.voiceConfiguration().baseUrl, QString("https://voice.example.com/v1")); }
    QVERIFY(file.open(QIODevice::ReadOnly)); const auto stored = file.readAll(); file.close();
    QVERIFY(!stored.contains(voiceKey.toUtf8()) && !stored.contains(fakeKey.toUtf8()));
    // Pinned tool list is capped at MaxPinnedTools.
    for (int i = 0; i < AppSettings::MaxPinnedTools + 5; ++i) restored.setToolPinned(QString("tool.%1").arg(i), true);
    QCOMPARE(restored.pinnedTools().size(), AppSettings::MaxPinnedTools);
    QVERIFY(!restored.isToolPinned(QString("tool.%1").arg(AppSettings::MaxPinnedTools)));
    restored.setToolPinned("tool.0", false);
    restored.setToolPinned(QString("tool.%1").arg(AppSettings::MaxPinnedTools), true);
    QCOMPARE(restored.pinnedTools().size(), AppSettings::MaxPinnedTools);
    QVERIFY(restored.isToolPinned(QString("tool.%1").arg(AppSettings::MaxPinnedTools)));
}
void TestAi::parsing() {
    const auto parsed = AiService::parse(TestHttpServer::success());
    QVERIFY(parsed);
    QCOMPARE(parsed->json.value("recovered_text").toString(), QString("AI suggestion"));
    QVERIFY(!parsed->outputLimited);
    QVERIFY(!AiService::parse("not json"));
    QVERIFY(!AiService::parse(TestHttpServer::wrap("plain prose")));
    QVERIFY(!AiService::parse(TestHttpServer::wrap("[]")));
    const QString content = R"({"status":"uncertain","value":42})";
    const auto fencedLf = AiService::parse(TestHttpServer::wrap("```json\n" + content + "\n```"));
    QVERIFY(fencedLf); QCOMPARE(fencedLf->json.value("value").toInt(), 42);
    const auto fencedCrLf = AiService::parse(TestHttpServer::wrap("```json\r\n" + content + "\r\n```"));
    QVERIFY(fencedCrLf); QCOMPARE(fencedCrLf->json.value("value").toInt(), 42);
    const auto plainFenceCrLf = AiService::parse(TestHttpServer::wrap("```\r\n" + content + "\r\n```"));
    QVERIFY(plainFenceCrLf); QCOMPARE(plainFenceCrLf->json.value("status").toString(), QString("uncertain"));
    auto capped = QJsonDocument::fromJson(TestHttpServer::wrap(content)).object();
    auto choices = capped.value("choices").toArray();
    auto choice = choices.first().toObject(); choice.insert("finish_reason", "length");
    choices[0] = choice; capped.insert("choices", choices);
    const auto cappedRaw = QJsonDocument(capped).toJson();
    QVERIFY(!AiService::parse(cappedRaw, false));
    const auto allowed = AiService::parse(cappedRaw, true);
    QVERIFY(allowed); QVERIFY(allowed->outputLimited); QCOMPARE(allowed->json.value("value").toInt(), 42);
    choice.insert("finish_reason", "content_filter"); choices[0] = choice; capped.insert("choices", choices);
    QVERIFY(!AiService::parse(QJsonDocument(capped).toJson(), true));
}
void TestAi::networkSuccess() {
    TestHttpServer server; server.response = TestHttpServer::success(); QVERIFY(server.isListening());
    AiService service;
    QSignalSpy complete(&service, &AiService::completed), failed(&service, &AiService::failed);
    QCOMPARE(server.requests, 0);
    QCOMPARE(AiService::languageName("zh_CN"), QStringLiteral("Simplified Chinese"));
    QCOMPARE(AiService::languageName("zh_TW"), QStringLiteral("Traditional Chinese"));
    QCOMPARE(AiService::languageName("en"), QStringLiteral("English"));
    service.analyze({.baseUrl = server.url(), .model = "model", .apiKey = "test-only-key"},
                    genericRequest("System prompt in " + AiService::languageName("zh_CN")));
    QTRY_COMPARE_WITH_TIMEOUT(complete.count(), 1, 3000);
    QCOMPARE(failed.count(), 0); QVERIFY(!service.isBusy()); QCOMPARE(server.requests, 1);
    QVERIFY(server.lastHeaders.startsWith("POST /v1/chat/completions "));
    QVERIFY(server.lastHeaders.contains("Bearer test-only-key"));
    const auto request = QJsonDocument::fromJson(server.lastBody).object();
    QCOMPARE(request.value("model").toString(), QString("model"));
    QVERIFY(!server.lastBody.contains("test-only-key"));
    QVERIFY(request.value("messages").toArray().first().toObject().value("content").toString().contains("Simplified Chinese"));
    const auto payload = QJsonDocument::fromJson(request.value("messages").toArray().last().toObject().value("content").toString().toUtf8()).object();
    QCOMPARE(payload, context());
}
void TestAi::requestSizeAndPayloadLimits() {
    TestHttpServer server; server.response = TestHttpServer::success();
    AiService service; QSignalSpy complete(&service, &AiService::completed), failed(&service, &AiService::failed);
    service.analyze({.baseUrl = server.url(), .model = "model", .apiKey = "test-only-key"},
                    genericRequest("System", {{"blob", QString(129 * 1024, 'x')}}));
    QCOMPARE(failed.count(), 1); QCOMPARE(complete.count(), 0); QCOMPARE(server.requests, 0);
    service.analyze({.baseUrl = server.url(), .model = "model", .apiKey = "test-only-key"},
                    genericRequest("System", context(), false, false, [](const QJsonObject& json, bool) {
                        return json.contains("required_field");
                    }));
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 3000);
    QCOMPARE(complete.count(), 0); QCOMPARE(server.requests, 1);
}
void TestAi::modelListing() {
    const QByteArray response = R"({"data":[{"id":"z-model"},{"id":"a-model"},{"id":"z-model"},{"id":""},{"id":3}]})";
    const auto parsed = AiService::parseModels(response);
    QVERIFY(parsed); QCOMPARE(*parsed, QStringList({"a-model", "z-model"}));
    QVERIFY(!AiService::parseModels("not json"));
    QVERIFY(!AiService::parseModels(R"({"error":{"message":"no access"}})"));
    QCOMPARE(AiService::modelsEndpoint("https://example.com/v1/chat/completions/"), QUrl("https://example.com/v1/models"));
    QCOMPARE(AiService::modelsEndpoint("https://example.com/v1/models"), QUrl("https://example.com/v1/models"));
    TestHttpServer server; server.response = response;
    AiService service; QSignalSpy listed(&service, &AiService::modelsListed), failed(&service, &AiService::failed);
    service.listModels({.baseUrl = server.url(), .model = "", .apiKey = "test-only-key"});
    QTRY_COMPARE_WITH_TIMEOUT(listed.count(), 1, 3000);
    QCOMPARE(failed.count(), 0); QVERIFY(server.lastHeaders.startsWith("GET /v1/models "));
    QVERIFY(server.lastHeaders.contains("Bearer test-only-key")); QVERIFY(server.lastBody.isEmpty());
    QCOMPARE(listed.first().first().toStringList(), *parsed);
    server.status = 404;
    service.listModels({.baseUrl = server.url(), .model = "", .apiKey = ""});
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 3000);
    QVERIFY(failed.first().first().toString().contains("manually"));
}
void TestAi::networkFailures() {
    for (int status : {400, 401, 429, 500, 302, 200}) {
        TestHttpServer redirected;
        TestHttpServer server; server.status = status; server.response = "test-only-key";
        if (status == 302) server.extraHeaders = "Location: " + redirected.url().toUtf8() + "\r\n";
        AiService provider;
        QSignalSpy failed(&provider, &AiService::failed), complete(&provider, &AiService::completed);
        provider.request({.baseUrl = server.url(), .model = "model", .apiKey = "test-only-key"}, genericRequest());
        QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 3000);
        QVERIFY(!failed.first().first().toString().contains("test-only-key"));
        QCOMPARE(complete.count(), 0); QVERIFY(!provider.isBusy());
        QCOMPARE(redirected.requests, 0);
    }
    TestHttpServer server; server.response = QByteArray(1024 * 1024 + 1, 'x');
    AiService provider; QSignalSpy failed(&provider, &AiService::failed);
    provider.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 3000);
    QVERIFY(failed.first().first().toString().contains("limit"));
}
void TestAi::streaming() {
    const QJsonArray messages{QJsonObject{{"role", "system"}, {"content", "test"}}, QJsonObject{{"role", "user"}, {"content", "data"}}};
    const auto mimo = QJsonDocument::fromJson(AiService::requestBody({.baseUrl = "https://token-plan-cn.xiaomimimo.com/v1", .model = "mimo-v2.6-flash", .apiKey = ""}, messages)).object();
    QVERIFY(mimo.value("stream").toBool());
    QCOMPARE(mimo.value("thinking").toObject().value("type").toString(), QString("disabled"));
    QCOMPARE(mimo.value("response_format").toObject().value("type").toString(), QString("json_object"));
    QVERIFY(!QJsonDocument::fromJson(AiService::requestBody({.baseUrl = "https://example.com/v1", .model = "model", .apiKey = ""}, messages)).object().contains("thinking"));
    // DeepSeek thinks by default and then needs minutes for a repair chunk.
    const auto deepseek = QJsonDocument::fromJson(AiService::requestBody({.baseUrl = "https://api.deepseek.com", .model = "deepseek-flash", .apiKey = ""}, messages)).object();
    QCOMPARE(deepseek.value("thinking").toObject().value("type").toString(), QString("disabled"));
    QCOMPARE(deepseek.value("response_format").toObject().value("type").toString(), QString("json_object"));
    // Asked for, the model's own default (thinking) is left alone, with explicit effort if set.
    const auto deepseekThinking = QJsonDocument::fromJson(AiService::requestBody({.baseUrl = "https://api.deepseek.com", .model = "deepseek-flash", .apiKey = "", .thinking = true}, messages)).object();
    QVERIFY(!deepseekThinking.contains("thinking"));
    QVERIFY(!deepseekThinking.contains("response_format"));
    QCOMPARE(deepseekThinking.value("reasoning_effort").toString(), QString("low"));
    // Provider-adaptive reasoning controls and round-trip helpers.
    const Configuration dsBase{.baseUrl = "https://api.deepseek.com", .model = "deepseek-flash"};
    QCOMPARE(AiService::reasoningEfforts(dsBase), QStringList({"off", "low", "high", "max"}));
    QCOMPARE(AiService::effectiveReasoningOption(dsBase), QString("off"));
    const auto dsHigh = AiService::withReasoningOption(dsBase, "high");
    QVERIFY(dsHigh.thinking); QCOMPARE(dsHigh.reasoningEffort, QString("high"));
    QCOMPARE(AiService::effectiveReasoningOption(dsHigh), QString("high"));
    const auto dsHighBody = QJsonDocument::fromJson(AiService::requestBody(dsHigh, messages)).object();
    QVERIFY(!dsHighBody.contains("thinking"));
    QCOMPARE(dsHighBody.value("reasoning_effort").toString(), QString("high"));
    const auto dsOff = AiService::withReasoningOption(dsHigh, "off");
    QVERIFY(!dsOff.thinking); QCOMPARE(AiService::effectiveReasoningOption(dsOff), QString("off"));
    QCOMPARE(QJsonDocument::fromJson(AiService::requestBody(dsOff, messages)).object().value("thinking").toObject().value("type").toString(), QString("disabled"));
    const Configuration mimoBase{.baseUrl = "https://api.xiaomimimo.com/v1", .model = "mimo-v2.6-flash"};
    QCOMPARE(AiService::reasoningEfforts(mimoBase), QStringList({"off", "on"}));
    QCOMPARE(AiService::effectiveReasoningOption(mimoBase), QString("off"));
    const auto mimoOn = AiService::withReasoningOption(mimoBase, "on");
    QVERIFY(mimoOn.thinking); QCOMPARE(AiService::effectiveReasoningOption(mimoOn), QString("on"));
    const auto mimoOnBody = QJsonDocument::fromJson(AiService::requestBody(mimoOn, messages, true)).object();
    QCOMPARE(mimoOnBody.value("thinking").toObject().value("type").toString(), QString("enabled"));
    QCOMPARE(mimoOnBody.value("max_completion_tokens").toInt(), AiService::MiMoRepairMaxOutput);
    QVERIFY(AiService::reasoningEfforts({.baseUrl = "https://example.com/v1", .model = "model"}).isEmpty());
    const auto content = QJsonDocument::fromJson(TestHttpServer::success(QString::fromUtf8("你好 😀"))).object().value("choices").toArray().first().toObject().value("message").toObject().value("content").toString();
    auto event = [](const QJsonObject& delta, const QJsonValue& finish = QJsonValue(QJsonValue::Null)) {
        return "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"delta", delta}, {"finish_reason", finish}}}}}).toJson(QJsonDocument::Compact) + "\r\n\r\n";
    };
    TestHttpServer server; server.contentType = "TEXT/EVENT-STREAM; charset=utf-8";
    server.keepOpen = true; server.omitContentLength = true;
    server.response = ": keepalive\r\n\r\n" + event({{"reasoning_content", "private reasoning"}});
    for (int i = 0; i < content.size(); i += 17) server.response += event({{"content", content.mid(i, 17)}});
    server.response += event({}, "stop") + "data: [DONE]\r\n\r\n";
    for (int i = 0; i < server.response.size(); i += 41) server.chunks << server.response.mid(i, 41);
    AiService provider; QSignalSpy complete(&provider, &AiService::completed), progress(&provider, &AiService::progress), failed(&provider, &AiService::failed);
    provider.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_VERIFY_WITH_TIMEOUT(complete.count() || failed.count(), 5000);
    if (!failed.isEmpty()) qInfo() << "stream failure" << failed.first().first().toString();
    QCOMPARE(complete.count(), 1);
    QCOMPARE(failed.count(), 0); QVERIFY(progress.count() > 1); QVERIFY(!provider.isBusy());
    QCOMPARE(qvariant_cast<Reply>(complete.first().first()).json.value("recovered_text").toString(), QString::fromUtf8("你好 😀"));
    QVERIFY(progress.first().first().toBool()); QVERIFY(!progress.last().first().toBool());
    // A reasoning model streams far more than 1 MiB of events for a short answer:
    // the limit applies to what the events carry, not to their JSON wrapping.
    server.keepOpen = false; server.omitContentLength = false; server.chunks.clear();
    server.response.clear();
    for (int i = 0; i < 20000; ++i) server.response += event({{"reasoning_content", "think "}});
    server.response += event({{"content", content}}, "stop") + "data: [DONE]\r\n\r\n";
    QVERIFY(server.response.size() > 1024 * 1024);
    provider.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_VERIFY_WITH_TIMEOUT(complete.count() == 2 || failed.count(), 5000);
    if (!failed.isEmpty()) qInfo() << "long stream failure" << failed.first().first().toString();
    QCOMPARE(complete.count(), 2); QCOMPARE(failed.count(), 0);
    QCOMPARE(qvariant_cast<Reply>(complete.last().first()).json.value("recovered_text").toString(), QString::fromUtf8("你好 😀"));
    // Content itself is still limited.
    server.response = event({{"content", QString(600 * 1024, u'a')}}, "stop") + "data: [DONE]\r\n\r\n";
    provider.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
    QVERIFY(failed.last().first().toString().contains("1 MiB"));
    server.response = event({{"content", "incomplete"}});
    provider.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 3000);
    QCOMPARE(complete.count(), 2);
}
void TestAi::cancellationAndTimeout() {
    TestHttpServer server; server.hold = true;
    AiService provider;
    QSignalSpy cancelled(&provider, &AiService::cancelled), complete(&provider, &AiService::completed);
    provider.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(server.requests, 1, 3000);
    provider.cancel(); QTRY_COMPARE(cancelled.count(), 1); QCOMPARE(complete.count(), 0);
    AiService timed(nullptr, 100); QSignalSpy failed(&timed, &AiService::failed);
    timed.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 3000);
    QVERIFY(!timed.isBusy());
    { AiService closing; closing.request({.baseUrl = server.url(), .model = "model", .apiKey = ""}, genericRequest()); }
}
void TestAi::repeatedReasoningAndInactivity() {
    ReasoningGuard guard;
    for (int i = 0; i < 5000; ++i)
        QVERIFY(!guard.append(QString("Candidate %1: check the surviving byte and move to the next distinct slot.\n").arg(i)));
    QVERIFY(guard.tail().size() <= ReasoningGuard::Window);
    // Near-loop 1: repeated clauses without newlines (MiMo-style vacillation inside one long paragraph).
    guard.reset();
    bool clauseTripped = false;
    for (int i = 0; i < 400 && !clauseTripped; ++i) {
        const QString step = (i % 2 == 0)
            ? QStringLiteral("等等，这里再核对一下残存字节到底对应哪一个汉字才更合理。")
            : QStringLiteral("不对，再回过头检查一遍上下文和刚才那个候选字是否冲突。");
        clauseTripped = guard.append(step);
    }
    QVERIFY(clauseTripped);
    // Near-loop 2: periodic multi-line block cycle where individual lines are short (<48 chars).
    guard.reset();
    bool blockTripped = false;
    const QString cycle = QStringLiteral("Check span A:\noption 1? no.\noption 2? maybe.\nTry span B:\nstill unsure.\nBack to A.\n");
    for (int i = 0; i < 300 && !blockTripped; ++i) blockTripped = guard.append(cycle);
    QVERIFY(blockTripped);
    guard.reset();
    const QString repeated = QString("Repeatedly reconsider the same unresolved candidate without making any new decision.\n").repeated(300);
    auto event = [](const QJsonObject& delta, const QString& finish = {}) {
        return "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"delta", delta}, {"finish_reason", finish}}}}}).toJson(QJsonDocument::Compact) + "\n\n";
    };
    TestHttpServer server; server.contentType = "text/event-stream";
    server.response = event({{"reasoning_content", repeated}});
    AiService provider;
    QSignalSpy failed(&provider, &AiService::failed), complete(&provider, &AiService::completed);
    provider.request({.baseUrl = server.url(), .model = "test"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 3000);
    QVERIFY(provider.wasReasoningRepeated()); QVERIFY(!provider.wasOutputLimited()); QCOMPARE(complete.count(), 0);
    QVERIFY(provider.receivedText().contains("Repeatedly reconsider"));
    provider.request({.baseUrl = "invalid", .model = "test"}, genericRequest());
    QVERIFY(!provider.wasReasoningRepeated()); QVERIFY(provider.receivedText().isEmpty());
    const auto answer = QJsonDocument::fromJson(TestHttpServer::success()).object()["choices"].toArray().first().toObject()["message"].toObject()["content"].toString();
    server.response = event({{"reasoning_content", repeated}, {"content", answer}}, "stop") + "data: [DONE]\n\n";
    provider.request({.baseUrl = server.url(), .model = "test"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(complete.count(), 1, 3000); QVERIFY(!provider.wasReasoningRepeated());
    // A progressing stream outlives the inactivity interval without being cut.
    server.response.clear();
    for (int i = 0; i < 30; ++i) {
        const auto part = event({{"reasoning_content", QString("Step %1\n").arg(i)}});
        server.chunks << part; server.response += part;
    }
    const auto tail = event({{"content", QJsonDocument::fromJson(TestHttpServer::success()).object()["choices"].toArray().first().toObject()["message"].toObject()["content"].toString()}}, "stop") + "data: [DONE]\n\n";
    server.chunks << tail; server.response += tail;
    AiService active(nullptr, 200);
    QSignalSpy activeDone(&active, &AiService::completed), activeFailed(&active, &AiService::failed);
    active.request({.baseUrl = server.url(), .model = "test"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(activeDone.count(), 1, 3000);
    QCOMPARE(activeFailed.count(), 0); QVERIFY(!active.wasReasoningRepeated());
}
void TestAi::outputLimitClassification() {
    const auto messages = AiService::messages("test", {{"k", "data"}});
    const auto glm = QJsonDocument::fromJson(AiService::requestBody(
        {.baseUrl = "https://open.bigmodel.cn/api/paas/v4/", .model = "glm-5.3-flash"}, messages)).object();
    QCOMPARE(glm.value("max_tokens").toInt(), 131072);
    QCOMPARE(glm.value("messages").toArray(), messages); // estimates never become prompt budgets
    const auto high = QJsonDocument::fromJson(AiService::requestBody(
        {.baseUrl = "https://open.bigmodel.cn/api/paas/v4/", .model = "glm-5.3-flash", .reasoningEffort = "high"}, messages)).object();
    QCOMPARE(high.value("reasoning_effort").toString(), QString("high"));
    QCOMPARE(glm.value("reasoning_effort").toString(), QString("low"));
    QCOMPARE(glm.value("thinking").toObject().value("type").toString(), QString("enabled"));
    QCOMPARE(glm.value("response_format").toObject().value("type").toString(), QString("json_object"));
    const auto custom = QJsonDocument::fromJson(AiService::requestBody(
        {.baseUrl = "https://example.com/v1", .model = "glm-5.3-flash"}, messages)).object();
    QVERIFY(!custom.contains("reasoning_effort") && !custom.contains("max_tokens") && !custom.contains("response_format"));
    QCOMPARE(custom.value("messages").toArray(), messages);
    TestHttpServer server;
    auto truncated = QJsonDocument::fromJson(TestHttpServer::success()).object();
    auto choices = truncated.value("choices").toArray();
    auto choice = choices.first().toObject(); choice.insert("finish_reason", "length");
    choices[0] = choice; truncated.insert("choices", choices);
    server.response = QJsonDocument(truncated).toJson();
    AiService provider;
    QSignalSpy failed(&provider, &AiService::failed), complete(&provider, &AiService::completed);
    provider.request({.baseUrl = server.url(), .model = "test"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 3000);
    QVERIFY(provider.wasOutputLimited()); QCOMPARE(complete.count(), 0);
    QVERIFY(failed.first().first().toString().contains("output limit"));
    provider.request({.baseUrl = "not a url", .model = "test"}, genericRequest());
    QCOMPARE(failed.count(), 2); QVERIFY(!provider.wasOutputLimited());
    // The same classification must work for SSE, even when content is empty.
    server.contentType = "text/event-stream";
    server.response = "data: {\"choices\":[{\"delta\":{\"reasoning_content\":\"thinking\"},\"finish_reason\":\"length\"}]}\n\ndata: [DONE]\n\n";
    provider.request({.baseUrl = server.url(), .model = "test"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 3, 3000);
    QVERIFY(provider.wasOutputLimited()); QCOMPARE(complete.count(), 0);
    // A complete JSON object survives a cap when allowOutputLimited && acceptsReply accept it; truncated JSON never does.
    const QString partialJson = R"({"items":{"1":"中"}})";
    auto envelope = QJsonDocument::fromJson(TestHttpServer::wrap(partialJson)).object();
    auto cappedChoices = envelope.value("choices").toArray();
    auto capped = cappedChoices.first().toObject(); capped.insert("finish_reason", "length");
    cappedChoices[0] = capped; envelope.insert("choices", cappedChoices);
    const auto raw = QJsonDocument(envelope).toJson();
    const auto acceptsItems = [](const QJsonObject& json, const bool) { return !json.value("items").toObject().isEmpty(); };
    server.contentType = "application/json"; server.response = raw;
    provider.request({.baseUrl = server.url(), .model = "test"}, genericRequest("Prompt", context(), false, true, acceptsItems));
    QTRY_COMPARE_WITH_TIMEOUT(complete.count(), 1, 3000);
    QCOMPARE(failed.count(), 3); QVERIFY(complete.first().first().value<ai::Reply>().outputLimited);
    QCOMPARE(complete.first().first().value<ai::Reply>().json.value("items").toObject().value("1").toString(), QString("中"));
    auto broken = QJsonDocument::fromJson(TestHttpServer::wrap(partialJson.chopped(1))).object();
    broken.insert("choices", QJsonArray{QJsonObject{{"finish_reason", "length"}, {"message", QJsonObject{{"content", partialJson.chopped(1)}}}}});
    server.response = QJsonDocument(broken).toJson();
    provider.request({.baseUrl = server.url(), .model = "test"}, genericRequest("Prompt", context(), false, true, acceptsItems));
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 4, 3000); QCOMPARE(complete.count(), 1);
}
void TestAi::boundedThinkingFallback() {
    const auto capped = [](const QString& content) {
        return QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
            {"finish_reason", "length"}, {"message", QJsonObject{{"content", content}, {"reasoning_content", "A long analysis"}}}}}}}).toJson();
    };
    const auto payloadJson = QStringLiteral(R"({"items":{"1":"中"}})");
    const auto acceptsNonEmpty = [](const QJsonObject& json, const bool) { return !json.value("items").toObject().isEmpty(); };
    const auto event = [](const QString& reasoning) {
        return "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
            {"delta", QJsonObject{{"reasoning_content", reasoning}}}}}}}).toJson(QJsonDocument::Compact) + "\n\n";
    };
    for (const auto& failure : {"cap", "repeat", "deadline", "second cap", "authorization", "complete cap"}) {
        TestHttpServer server;
        QList<QJsonObject> requests;
        server.onRequest = [&](const QByteArray& body) {
            requests.append(QJsonDocument::fromJson(body).object());
            server.status = 200; server.contentType = "application/json";
            server.keepOpen = server.omitContentLength = false;
            server.chunks.clear();
            if (server.requests == 1 && QByteArray(failure) == "authorization") {
                server.status = 401; server.response = "{}"; return;
            }
            if (server.requests == 1 && QByteArray(failure) == "repeat") {
                server.contentType = "text/event-stream";
                server.response = event(QStringLiteral("Rechecking the same candidate endlessly without producing an answer.\n").repeated(240));
                return;
            }
            if (server.requests == 1 && QByteArray(failure) == "deadline") {
                server.contentType = "text/event-stream";
                server.keepOpen = server.omitContentLength = true;
                for (int i = 0; i < 50; ++i) server.chunks << event(QString("Still analyzing candidate %1.").arg(i));
                return;
            }
            if (server.requests == 1 && QByteArray(failure) == "complete cap") {
                server.response = capped(payloadJson);
                return;
            }
            server.response = server.requests == 1 || QByteArray(failure) == "second cap" ? capped(QStringLiteral(""))
                : TestHttpServer::wrap(payloadJson);
        };
        AiService provider(nullptr, 250);
        QSignalSpy failed(&provider, &AiService::failed), complete(&provider, &AiService::completed);
        const Configuration configuration{.baseUrl = server.url(), .model = "mimo-v2.6-flash", .thinking = true};
        provider.request(configuration, genericRequest("Prompt", context(), true, true, acceptsNonEmpty));
        QTRY_COMPARE_WITH_TIMEOUT(failed.count() + complete.count(), 1, 5000);
        QCOMPARE(requests.first().value("max_completion_tokens").toInt(), AiService::MiMoRepairMaxOutput);
        QCOMPARE(requests.first().value("thinking").toObject().value("type").toString(), "enabled");
        if (QByteArray(failure) == "authorization") {
            QCOMPARE(failed.count(), 1); QCOMPARE(requests.size(), 1);
            QVERIFY(!provider.usedThinkingFallback());
            continue;
        }
        if (QByteArray(failure) == "complete cap") {
            QCOMPARE(requests.size(), 1); QCOMPARE(complete.count(), 1);
            QVERIFY(complete.first().first().value<ai::Reply>().outputLimited);
            QVERIFY(!provider.usedThinkingFallback());
            continue;
        }
        QCOMPARE(requests.size(), 2);
        QVERIFY(provider.usedThinkingFallback());
        QCOMPARE(requests.last().value("thinking").toObject().value("type").toString(), "disabled");
        QCOMPARE(requests.first().value("messages"), requests.last().value("messages"));
        if (QByteArray(failure) == "second cap") {
            QCOMPARE(failed.count(), 1); QVERIFY(provider.wasOutputLimited());
            continue;
        }
        QCOMPARE(complete.count(), 1);
        QCOMPARE(complete.first().first().value<ai::Reply>().json.value("items").toObject().value("1").toString(), QStringLiteral("中"));
    }
}
void TestAi::cappedReplyPredicateFallback() {
    TestHttpServer server;
    QList<QJsonObject> requests;
    const QString acceptedJson = QStringLiteral(R"({"items":{"1":["文"]}})");
    server.onRequest = [&](const QByteArray& body) {
        requests.append(QJsonDocument::fromJson(body).object());
        if (server.requests == 1) {
            server.response = QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
                {"finish_reason", "length"}, {"message", QJsonObject{{"content", QStringLiteral(R"({"items":{}})")}, {"reasoning_content", "long reasoning"}}}}}}}).toJson();
            return;
        }
        server.response = TestHttpServer::wrap(acceptedJson);
    };
    AiService provider;
    QSignalSpy failed(&provider, &AiService::failed), complete(&provider, &AiService::completed);
    const auto predicate = [](const QJsonObject& json, const bool limited) {
        const auto items = json.value("items");
        return items.isObject() && (!limited || !items.toObject().isEmpty());
    };
    provider.request({.baseUrl = server.url(), .model = "mimo-v2.6-flash", .thinking = true},
                     genericRequest("System instructions", {{"step", 1}}, true, true, predicate));
    QTRY_COMPARE_WITH_TIMEOUT(complete.count(), 1, 5000);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(requests.size(), 2);
    QVERIFY(provider.usedThinkingFallback());
    QCOMPARE(requests.first().value("thinking").toObject().value("type").toString(), QString("enabled"));
    QCOMPARE(requests.last().value("thinking").toObject().value("type").toString(), QString("disabled"));
    QCOMPARE(requests.first().value("messages").toArray().first().toObject().value("content").toString(), QString("System instructions"));
    QCOMPARE(complete.first().first().value<ai::Reply>().json.value("items").toObject().value("1").toArray().first().toString(), QStringLiteral("文"));
}
void TestAi::multimodalImageRequest() {
    const QString sampleUri = QStringLiteral("data:image/jpeg;base64,/9j/4AAQSkZJRgABAQAAAQABAAD/");
    const auto msgs = AiService::messages(QStringLiteral("Describe."), QJsonObject{{"task", "vision"}}, sampleUri);
    QCOMPARE(msgs.size(), 2);
    const auto userParts = msgs[1].toObject().value("content").toArray();
    QCOMPARE(userParts.size(), 2);
    QCOMPARE(userParts[0].toObject().value("type").toString(), QString("text"));
    QCOMPARE(userParts[1].toObject().value("type").toString(), QString("image_url"));
    QCOMPARE(userParts[1].toObject().value("image_url").toObject().value("url").toString(), sampleUri);

    TestHttpServer server;
    AiService provider;
    QSignalSpy complete(&provider, &AiService::completed), failed(&provider, &AiService::failed);

    // Invalid image URI must be rejected locally without hitting the server.
    Request badUriReq;
    badUriReq.systemPrompt = "Describe.";
    badUriReq.payload = QJsonObject{{"task", "vision"}};
    badUriReq.imageDataUri = QStringLiteral("http://evil.example/a.jpg");
    provider.request({.baseUrl = server.url(), .model = "vision-model"}, badUriReq);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(server.requests, 0);

    // Valid multimodal request succeeds over loopback.
    server.response = TestHttpServer::wrap(QStringLiteral(R"({"theme":"秋夜孤猫"})"));
    Request okReq;
    okReq.systemPrompt = "Describe.";
    okReq.payload = QJsonObject{{"task", "vision"}};
    okReq.imageDataUri = sampleUri;
    provider.request({.baseUrl = server.url(), .model = "vision-model"}, okReq);
    QTRY_COMPARE_WITH_TIMEOUT(complete.count(), 1, 5000);
    QCOMPARE(server.requests, 1);
    const auto sent = QJsonDocument::fromJson(server.lastBody).object();
    QVERIFY(sent.value("messages").toArray()[1].toObject().value("content").isArray());

    // HTTP 400 on a multimodal request must mention vision support clearly.
    server.status = 400;
    server.response = QByteArrayLiteral(R"({"error":"image_url unsupported"})");
    provider.request({.baseUrl = server.url(), .model = "text-only-model"}, okReq);
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 2, 5000);
    QVERIFY(failed.last().first().toString().contains("vision", Qt::CaseInsensitive));
}
void TestAi::earlyAbortAndJsonRescue() {
    // 1. Rescue valid JSON surrounded by preamble/postscript, uppercase ```JSON fence, or <think> tags.
    const auto rescuedFence = AiService::parse(TestHttpServer::wrap(
        QStringLiteral("好的，以下是结果：\n```JSON\n{\"status\":\"recovered\",\"text\":\"hello {world}\"}\n```\n希望有帮助！")));
    QVERIFY(rescuedFence);
    QCOMPARE(rescuedFence->json.value("text").toString(), QString("hello {world}"));

    const auto rescuedThink = AiService::parse(TestHttpServer::wrap(
        QStringLiteral("<think>先分析一下这段内容</think>\n当然，结果如下：{\"value\": 99} 完毕")));
    QVERIFY(rescuedThink);
    QCOMPARE(rescuedThink->json.value("value").toInt(), 99);

    // Truncated JSON object must still be rejected.
    QVERIFY(!AiService::parse(TestHttpServer::wrap(QStringLiteral("好的：{\"status\":\"recovered\""))));

    // 2. Streaming plain-text non-JSON reply aborts early around ~200 chars instead of waiting for completion.
    auto event = [](const QJsonObject& delta, const QJsonValue& finish = QJsonValue(QJsonValue::Null)) {
        return "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"delta", delta}, {"finish_reason", finish}}}}}).toJson(QJsonDocument::Compact) + "\r\n\r\n";
    };
    TestHttpServer server;
    server.contentType = "text/event-stream; charset=utf-8";
    server.keepOpen = true;
    server.omitContentLength = true;
    for (int i = 0; i < 40; ++i) {
        server.chunks << event({{"content", QStringLiteral("这是一段完全没有大括号的普通散文回复内容，")}});
    }
    server.chunks << event({}, "stop") << "data: [DONE]\r\n\r\n";

    AiService provider;
    QSignalSpy complete(&provider, &AiService::completed), failed(&provider, &AiService::failed);
    provider.request({.baseUrl = server.url(), .model = "model"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 5000);
    QCOMPARE(complete.count(), 0);
    QVERIFY(failed.first().first().toString().contains("early", Qt::CaseInsensitive));

    // 3. Long <think>...</think> inside content must NOT falsely trigger early abort before JSON arrives.
    TestHttpServer thinkServer;
    thinkServer.contentType = "text/event-stream; charset=utf-8";
    thinkServer.keepOpen = true;
    thinkServer.omitContentLength = true;
    thinkServer.chunks << event({{"content", QStringLiteral("<think>")}});
    for (int i = 0; i < 15; ++i) {
        thinkServer.chunks << event({{"content", QStringLiteral("这里是很长的内部思考过程，暂时还没有出现右标签。")}});
    }
    thinkServer.chunks << event({{"content", QStringLiteral("</think>{\"recovered_text\":\"ok\"}")}})
                       << event({}, "stop") << "data: [DONE]\r\n\r\n";
    provider.request({.baseUrl = thinkServer.url(), .model = "model"}, genericRequest());
    QTRY_COMPARE_WITH_TIMEOUT(complete.count(), 1, 5000);
    QCOMPARE(complete.first().first().value<ai::Reply>().json.value("recovered_text").toString(), QString("ok"));
}
}  // namespace
QTEST_MAIN(TestAi)
#include "TestAi.moc"
