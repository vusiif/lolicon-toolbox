#include <QTest>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonArray>
#include <QFile>
#include <QStringConverter>
#include <memory>
#include "TestHttpServer.h"
#include "MojibakeAi.h"
#include "services/AppSettings.h"

namespace {
std::shared_ptr<mojibake::LossyRecovery> fixture(const int count, const bool atomic = false) {
    auto local = std::make_shared<mojibake::LossyRecovery>();
    local->success = true;
    local->replacement = mojibake::Utf8Replacement::PerByte;
    for (int i = 0; i < count; ++i) {
        // ASCII survives; each unknown was a two-byte GBK character whose two
        // bytes became replacement characters. Each boundary is independent.
        for (const bool known : {true, false}) {
            const auto begin = local->source.size(), textBegin = local->text.size();
            local->source += known ? QString("A") : QString(2, QChar(0xfffd));
            local->bytes += known ? QByteArray("A") : QByteArray::fromHex("d6d0");
            local->text += known ? QChar('A') : QChar(mojibake::LossyGbkRecovery::UnknownMark);
            local->evidence += known ? 'E' : 'U';
            local->spans.append({begin, local->source.size(), textBegin, local->text.size()});
        }
    }
    if (atomic) {
        local->spans = {{0, local->source.size(), 0, local->text.size()}};
        local->bytes.clear(); // no trustworthy finer mapping available
    }
    local->count();
    return local;
}
QByteArray limitResponse() {
    return R"({"choices":[{"finish_reason":"length","message":{"content":""}}]})";
}
QJsonObject refinementPrompt(const QByteArray& body) {
    const auto messages = QJsonDocument::fromJson(body).object().value("messages").toArray();
    return QJsonDocument::fromJson(messages.last().toObject().value("content").toString().toUtf8()).object();
}
QByteArray fillResponse(const QByteArray& body) {
    const auto request = refinementPrompt(body);
    QJsonObject fills;
    for (const auto& value : request.value("units").toArray()) {
        const auto unit = value.toObject();
        fills.insert(unit.value("id").toString(), QString(unit.value("length").toInt(), QChar(0x4e2d)));
    }
    return TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
        {"status", "recovered"}, {"confidence", "medium"}, {"fills", fills}}).toJson(QJsonDocument::Compact)));
}
class TestAiRefinement : public QObject {
    Q_OBJECT
private slots:
    void boundedPlanning();
    void decoderBoundaries();
    void corpusPlanning();
    void crossingByteSuggestionsAreRejected();
    void readableContextReview();
    void outputLimitSplitsWithoutLosingText();
    void cappedCompleteFillsAreKept();
    void estimatesDoNotControlRequests();
    void repeatedReasoningStopsQueue();
    void splitBudgetIsFinite();
    void otherFailuresDoNotSplit();
    void oversizedAtomicSpanIsNotSent();
    void cancellationAndResume();
    void reviewKeepsTopUnchangedAlternative();
    void reviewMaximalSubpartOffsetDrift();
    void cancelDuringReviewAndImmediateRestart();
    void failChunkDuringReview();
    void protocolParsingAndRequestBuilders();
    void wholeSectionProtocolAndDriftRecovery();
    void wholeSectionSplitsOnOutputLimit();
    void residualPolishImprovesAndGuardsRegression();
    void sectionsAreVoted();
    void voteSurvivesFailuresAndResumes();
};
void TestAiRefinement::boundedPlanning() {
    const auto local = fixture(150);
    const auto chunks = MojibakeAi::refinementChunks(*local);
    QVERIFY(chunks.size() > 3);
    QCOMPARE(MojibakeAi::chunkCount(*local), static_cast<int>(chunks.size()));
    qsizetype sourceAt = 0, textAt = 0;
    for (const auto& chunk : chunks) {
        QCOMPARE(chunk.damagedBegin, sourceAt); QCOMPARE(chunk.textBegin, textAt);
        sourceAt = chunk.damagedEnd; textAt = chunk.textEnd;
        const auto units = mojibake::LossyGbkRecovery::repairUnits(*local, chunk.textBegin, chunk.textEnd, MojibakeAi::UnitCharacters);
        QVERIFY(units.size() <= MojibakeAi::MaxUnitsPerRequest);
        int characters = 0;
        for (const auto& unit : units) characters += unit.maxLength;
        QVERIFY(characters <= MojibakeAi::MaxUncertainCharacters);
    }
    QCOMPARE(sourceAt, local->source.size()); QCOMPARE(textAt, local->text.size());
}
void TestAiRefinement::decoderBoundaries() {
    for (const auto replacement : {mojibake::Utf8Replacement::PerByte, mojibake::Utf8Replacement::MaximalSubpart}) {
        for (const auto& raw : {QByteArray::fromHex("e4b8b0ae"), QByteArray::fromHex("d6e4b8d0")}) {
            mojibake::LossyRecovery local;
            local.bytes = raw; local.replacement = replacement;
            QStringDecoder gbk("GBK"); local.text = gbk(raw);
            local.evidence = QByteArray(local.text.size(), 'U');
            local.source = mojibake::LossyGbkRecovery::lossyUtf8(raw, replacement);
            const auto pieces = mojibake::LossyGbkRecovery::independentSpans(local, 1);
            QVERIFY(!pieces.isEmpty());
            qsizetype atText = 0, atSource = 0;
            for (const auto& piece : pieces) {
                QCOMPARE(piece.textBegin, atText); QCOMPARE(piece.damagedBegin, atSource);
                const auto bytes = raw.mid(2 * piece.textBegin, 2 * (piece.textEnd - piece.textBegin));
                QCOMPARE(mojibake::LossyGbkRecovery::lossyUtf8(bytes, replacement), local.source.mid(piece.damagedBegin, piece.damagedEnd - piece.damagedBegin));
                atText = piece.textEnd; atSource = piece.damagedEnd;
            }
            QCOMPARE(atText, local.text.size()); QCOMPARE(atSource, local.source.size());
            if (raw == QByteArray::fromHex("e4b8b0ae") || replacement == mojibake::Utf8Replacement::MaximalSubpart)
                QCOMPARE(pieces.size(), 1); // cannot cut a surviving sequence or a maximal-subpart replacement
            else QCOMPARE(pieces.size(), 2);
        }
    }
}
void TestAiRefinement::corpusPlanning() {
    QFile file(QString::fromUtf8(TEST_DATA_DIR) + QString::fromUtf8("/corpus/国史作业/ground_truth.txt"));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QString truth = QString::fromUtf8(file.readAll());
    if (truth.startsWith(QChar(0xfeff))) truth.remove(0, 1);
    QStringEncoder gbk("GBK");
    const QByteArray bytes = gbk(truth);
    const auto local = mojibake::LossyGbkRecovery::recover(mojibake::LossyGbkRecovery::lossyUtf8(bytes, mojibake::Utf8Replacement::PerByte));
    QVERIFY(local.success);
    const auto all = mojibake::LossyGbkRecovery::repairUnits(local, 0, local.text.size(), MojibakeAi::UnitCharacters);
    const auto chunks = MojibakeAi::refinementChunks(local);
    qsizetype at = 0, sourceAt = 0, unitAt = 0;
    for (const auto& chunk : chunks) {
        QCOMPARE(chunk.textBegin, at); QCOMPARE(chunk.damagedBegin, sourceAt);
        at = chunk.textEnd; sourceAt = chunk.damagedEnd;
        const auto units = mojibake::LossyGbkRecovery::repairUnits(local, chunk.textBegin, chunk.textEnd, MojibakeAi::UnitCharacters);
        QVERIFY(units.size() <= MojibakeAi::MaxUnitsPerRequest);
        int characters = 0;
        for (const auto& unit : units) {
            QVERIFY(unitAt < all.size());
            QCOMPARE(unit.textBegin, all[unitAt].textBegin); QCOMPARE(unit.textEnd, all[unitAt].textEnd);
            characters += unit.maxLength; ++unitAt;
        }
        QVERIFY(characters <= MojibakeAi::MaxUncertainCharacters);
    }
    QCOMPARE(unitAt, all.size()); QCOMPARE(at, local.text.size()); QCOMPARE(sourceAt, local.source.size());
}
void TestAiRefinement::outputLimitSplitsWithoutLosingText() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    server.onRequest = [&](const QByteArray& body) { server.response = server.requests == 1 ? limitResponse() : fillResponse(body); };
    const auto local = fixture(4);
    QCOMPARE(MojibakeAi::chunkCount(*local), 1);
    MojibakeAi ai(&settings); ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 3); QCOMPARE(ai.progressMaximum(), 2); QCOMPARE(ai.progress(), 2);
    QCOMPARE(ai.text(), QString::fromUtf8("A中A中A中A中"));
    QVERIFY(ai.status().contains("all 2"));
    QVERIFY(ai.explanation().join(' ').contains("additional requests"));
}
void TestAiRefinement::crossingByteSuggestionsAreRejected() {
    auto local = std::make_shared<mojibake::LossyRecovery>();
    local->success = true; local->replacement = mojibake::Utf8Replacement::PerByte;
    local->bytes = QByteArray::fromHex("d6d0d6d0");
    local->source = QString(4, QChar(0xfffd)); local->text = QString(2, QChar(0x25a1));
    local->evidence = "UU"; local->spans = {{0, 4, 0, 2}}; local->count();
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    server.onRequest = [&](const QByteArray& body) {
        if (server.requests == 1) { server.response = limitResponse(); return; }
        const auto messages = QJsonDocument::fromJson(body).object().value("messages").toArray();
        const auto request = QJsonDocument::fromJson(messages.last().toObject().value("content").toString().toUtf8()).object();
        QStringDecoder gbk("GBK");
        const QString value = gbk(request.value("before").toString().isEmpty() ? QByteArray::fromHex("e4b8") : QByteArray::fromHex("b0ae"));
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"status", "recovered"}, {"confidence", "medium"}, {"fills", QJsonObject{{"1", value}}}}).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings); ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 3);
    QVERIFY(ai.text().contains(QChar(0x25a1))); // both hints together would create a new surviving UTF-8 character
    QVERIFY(ai.status().contains("1 of 2"));
}
void TestAiRefinement::readableContextReview() {
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    QList<QJsonObject> requests;
    server.onRequest = [&](const QByteArray& body) {
        requests.append(refinementPrompt(body));
        if (server.requests == 1) {
            server.response = fillResponse(body);
            return;
        }
        const QJsonObject alternatives{{"1", QJsonArray{"too long", QStringLiteral("么"), QStringLiteral("文")}},
                                       {"2", QJsonArray{QStringLiteral("么")}}};
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"replacements", alternatives}}).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings);
    QVERIFY(!ai.canReview());
    ai.refine(fixture(2));
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(server.requests, 1);
    QCOMPARE(ai.text(), QStringLiteral("A中A中"));
    QVERIFY(ai.canReview());
    QVERIFY(!requests.first().contains("neighbor_context"));
    ai.review({}, {});
    QCOMPARE(server.requests, 1);
    ai.review("Readable opening", "Readable ending");
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(server.requests, 2);
    const auto request = requests.last();
    QCOMPARE(request.value("task").toString(), "lossy_gbk_review");
    QCOMPARE(request.value("draft").toString(), QStringLiteral("A⟦1:中⟧A⟦2:中⟧"));
    const QJsonObject neighbors{{"before", "Readable opening"}, {"after", "Readable ending"}};
    QCOMPARE(request.value("neighbor_context").toObject(), neighbors);
    QCOMPARE(ai.text(), QStringLiteral("A文A中"));
    QCOMPARE(ai.evidence(), QByteArray("EGEG"));
    QVERIFY(ai.status().contains("1 of 1"));
}
void TestAiRefinement::cappedCompleteFillsAreKept() {
    for (const bool streaming : {false, true}) {
        QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
        TestHttpServer server;
        QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
        const QString content = QString::fromUtf8(R"({"status":"uncertain","confidence":"low","fills":{"1":"中","2":null}})");
        if (streaming) {
            server.contentType = "text/event-stream";
            server.response = "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
                {"delta", QJsonObject{{"content", content}}}, {"finish_reason", "length"}}}}}).toJson(QJsonDocument::Compact) + "\n\ndata: [DONE]\n\n";
        } else {
            server.response = QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
                {"message", QJsonObject{{"content", content}}}, {"finish_reason", "length"}}}}}).toJson(QJsonDocument::Compact);
        }
        MojibakeAi ai(&settings); ai.refine(fixture(4));
        QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 3000);
        QCOMPARE(server.requests, 1); QCOMPARE(ai.progress(), 1);
        QCOMPARE(ai.text(), QString::fromUtf8("A中A□A□A□"));
        QVERIFY(ai.explanation().join(' ').contains("complete JSON"));
    }
}
void TestAiRefinement::estimatesDoNotControlRequests() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    QVERIFY(settings.setLocale("en"));
    TestHttpServer server;
    const ai::Configuration config{.baseUrl = server.url(), .model = "test"};
    QVERIFY(settings.setAiConfiguration(config));
    const auto local = fixture(4);
    MojibakeAi ai(&settings);
    QVERIFY(ai.consumptionEstimate(*local).contains("unknown"));
    settings.recordAiOutputUsage(config, 24000); settings.recordAiOutputUsage(config, 40000);
    QVERIFY(ai.consumptionEstimate(*local).contains("24000–40000"));
    server.onRequest = [&](const QByteArray& body) {
        auto response = QJsonDocument::fromJson(fillResponse(body)).object();
        response.insert("usage", QJsonObject{{"completion_tokens", 50000}});
        server.response = QJsonDocument(response).toJson(QJsonDocument::Compact);
    };
    ai.refine(local); QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 3000);
    QCOMPARE(server.requests, 1); QCOMPARE(ai.text(), QString::fromUtf8("A中A中A中A中"));
    QVERIFY(!QJsonDocument::fromJson(server.lastBody).object().contains("max_tokens"));
    QCOMPARE(settings.aiOutputUsage(config).last(), 50000);
    QVERIFY(ai.consumptionEstimate(*local).contains("24000–50000"));
}
void TestAiRefinement::repeatedReasoningStopsQueue() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    const QString repeated = QString("Repeatedly reconsider the same unresolved candidate without making any new decision.\n").repeated(300);
    const auto loop = "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
        {"delta", QJsonObject{{"reasoning_content", repeated}}}}}}}).toJson(QJsonDocument::Compact) + "\n\n";
    server.onRequest = [&](const QByteArray& body) {
        const int chunk = refinementPrompt(body).value("chunk").toInt();
        server.chunks.clear(); server.hold = false;
        // The parallel HTTP connections can reach the server in a different order.
        if (chunk == 1) {
            server.contentType = "application/json"; server.response = fillResponse(body);
        } else if (chunk == 2) {
            server.contentType = "text/event-stream"; server.response.clear();
            for (int n = 0; n < 30; ++n) { server.chunks << ": waiting\n\n"; server.response += server.chunks.last(); }
            server.chunks << loop; server.response += loop;
        } else {
            server.contentType = "text/event-stream"; server.response.clear();
            for (int n = 0; n < 100; ++n) { server.chunks << ": waiting\n\n"; server.response += server.chunks.last(); }
            const auto answer = QJsonDocument::fromJson(fillResponse(body)).object()["choices"].toArray().first().toObject()["message"].toObject()["content"].toString();
            const auto tail = "data: " + QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{
                {"delta", QJsonObject{{"content", answer}}}, {"finish_reason", "stop"}}}}}).toJson(QJsonDocument::Compact) + "\n\ndata: [DONE]\n\n";
            server.chunks << tail; server.response += tail;
        }
    };
    const auto local = fixture(40);
    QVERIFY(MojibakeAi::chunkCount(*local) > MojibakeAi::Parallel + 1);
    MojibakeAi ai(&settings); ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QVERIFY(server.requests <= MojibakeAi::Parallel + 1);
    QVERIFY(ai.text().startsWith(QString::fromUtf8("A中"))); // verified work survives the later loop
    QVERIFY(ai.text().count(QChar(0x4e2d)) > MojibakeAi::MaxUnitsPerRequest); // active healthy replies were drained too
    QVERIFY(ai.status().contains("repeatedly"));
    QVERIFY(ai.receivedText().contains("Repeatedly reconsider"));
    const auto requests = server.requests; QTest::qWait(100); QCOMPARE(server.requests, requests);
    ai.reset(); QVERIFY(ai.receivedText().isEmpty());
}
void TestAiRefinement::splitBudgetIsFinite() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server; server.response = limitResponse();
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    const auto local = fixture(12);
    const int initial = MojibakeAi::chunkCount(*local);
    MojibakeAi ai(&settings); ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QVERIFY(server.requests <= initial + 2 * MojibakeAi::MaxAutomaticSplits);
    QCOMPARE(ai.text(), local->text);
    const int finishedRequests = server.requests;
    QTest::qWait(50); QCOMPARE(server.requests, finishedRequests);
}
void TestAiRefinement::otherFailuresDoNotSplit() {
    for (const int status : {401, 429, 500, 200}) {
        QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
        TestHttpServer server; server.status = status; server.response = "invalid JSON";
        QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
        const auto local = fixture(4);
        MojibakeAi ai(&settings); ai.refine(local);
        QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 3000);
        QCOMPARE(server.requests, 1); QCOMPARE(ai.progressMaximum(), 1); QCOMPARE(ai.text(), local->text);
    }
}
void TestAiRefinement::oversizedAtomicSpanIsNotSent() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    const auto local = fixture(100, true);
    MojibakeAi ai(&settings); ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 1000);
    QCOMPARE(server.requests, 0); QCOMPARE(ai.text(), local->text);
    QVERIFY(ai.explanation().join(' ').contains("without sending"));
}
void TestAiRefinement::cancellationAndResume() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    server.onRequest = [&](const QByteArray& body) {
        if (server.requests == 1) server.response = limitResponse();
        else { server.hold = true; server.response = fillResponse(body); }
    };
    const auto local = fixture(4);
    MojibakeAi ai(&settings); ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(server.requests >= 2, 3000);
    ai.cancel(); QVERIFY(!ai.busy()); QCOMPARE(ai.text(), local->text);
    server.hold = false;
    server.onRequest = [&](const QByteArray& body) { server.response = fillResponse(body); };
    ai.refine(local); // also covers resume before the old cancelled callback arrives
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(ai.text(), QString::fromUtf8("A中A中A中A中"));
}
void TestAiRefinement::reviewKeepsTopUnchangedAlternative() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    int phase = 0;
    server.onRequest = [&](const QByteArray& body) {
        if (phase == 0) { server.response = fillResponse(body); return; }
        const QJsonObject alternatives = phase == 1
            ? QJsonObject{{"1", QJsonArray{QStringLiteral("中"), QStringLiteral("文")}},
                          {"2", QJsonArray{QStringLiteral("国"), QStringLiteral("人")}}}
            : QJsonObject{{"1", QJsonArray{QStringLiteral("中"), QStringLiteral("文")}},
                          {"2", QJsonArray{QStringLiteral("国"), QStringLiteral("人")}}};
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{{"replacements", alternatives}}).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings);
    ai.refine(fixture(2));
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(ai.text(), QStringLiteral("A中A中"));
    phase = 1;
    ai.review("Opening", "Closing");
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(ai.text(), QStringLiteral("A中A国"));
    phase = 2;
    ai.review("Opening2", "Closing2");
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(ai.text(), QStringLiteral("A中A国"));
    QVERIFY(ai.status().contains("0 of 1"));
}
void TestAiRefinement::reviewMaximalSubpartOffsetDrift() {
    auto local = std::make_shared<mojibake::LossyRecovery>();
    local->success = true;
    local->replacement = mojibake::Utf8Replacement::MaximalSubpart;
    local->source = QString(2, QChar(0xfffd)) + QChar('A') + QString(2, QChar(0xfffd));
    local->bytes = QByteArray::fromHex("e4b8e4b8") + QByteArray("A") + QByteArray::fromHex("e4b8e4b8");
    local->text = QString(2, QChar(mojibake::LossyGbkRecovery::UnknownMark)) + QChar('A') + QString(2, QChar(mojibake::LossyGbkRecovery::UnknownMark));
    local->evidence = "UUEUU";
    local->spans = {{0, 2, 0, 2}, {2, 3, 2, 3}, {3, 5, 3, 5}};
    local->count();

    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    QList<QJsonObject> requests;
    server.onRequest = [&](const QByteArray& body) {
        const auto req = refinementPrompt(body);
        requests.append(req);
        if (server.requests == 1) {
            server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
                {"status", "recovered"}, {"confidence", "medium"},
                {"fills", QJsonObject{{"1", QStringLiteral("中")}, {"2", QStringLiteral("文")}}}}).toJson(QJsonDocument::Compact)));
            return;
        }
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"replacements", QJsonObject{{"2", QJsonArray{QStringLiteral("国")}}}}}).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings);
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(ai.text(), QStringLiteral("中A文"));
    QVERIFY(ai.canReview());
    ai.review("Opening", "Closing");
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(requests.last().value("draft").toString(), QStringLiteral("⟦1:中⟧A⟦2:文⟧"));
    QCOMPARE(ai.text(), QStringLiteral("中A国"));
}
void TestAiRefinement::cancelDuringReviewAndImmediateRestart() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    server.onRequest = [&](const QByteArray& body) {
        if (server.requests == 1) { server.response = fillResponse(body); return; }
        if (server.requests == 2) { server.hold = true; return; }
        server.hold = false;
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"replacements", QJsonObject{{"1", QJsonArray{QStringLiteral("文")}}}}}).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings);
    ai.refine(fixture(2));
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    ai.review("Before1", "After1");
    QTRY_COMPARE_WITH_TIMEOUT(server.requests, 2, 3000);
    ai.cancel();
    QVERIFY(!ai.busy());
    QVERIFY(ai.canReview());
    server.hold = false;
    ai.review("Before2", "After2");
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QCOMPARE(server.requests, 3);
    QCOMPARE(ai.text(), QStringLiteral("A文A中"));
}
void TestAiRefinement::failChunkDuringReview() {
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test"}));
    const auto local = fixture(10);
    const int chunks = MojibakeAi::chunkCount(*local);
    QVERIFY(chunks >= 2);
    server.onRequest = [&](const QByteArray& body) {
        server.status = 200;
        const auto req = refinementPrompt(body);
        if (req.value("task").toString() != "lossy_gbk_review") { server.response = fillResponse(body); return; }
        if (req.value("chunk").toInt() == 1) {
            server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
                {"replacements", QJsonObject{{"1", QJsonArray{QStringLiteral("文")}}}}}).toJson(QJsonDocument::Compact)));
            return;
        }
        server.status = 500;
        server.response = "error";
    };
    MojibakeAi ai(&settings);
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    ai.review("Before", "After");
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 5000);
    QVERIFY(ai.text().startsWith(QStringLiteral("A文")));
    QVERIFY(ai.status().contains("stopped"));
    QVERIFY(ai.canReview());
}
void TestAiRefinement::protocolParsingAndRequestBuilders() {
    const auto suggestionJson = QJsonDocument::fromJson(R"({"status":"uncertain","confidence":"unknown","recovered_text":null,"reason":"Missing bytes","selected_candidate":null,"guessed_spans":[]})").object();
    QVERIFY(MojibakeAi::parseSuggestion(suggestionJson, 1));
    auto badConfidence = suggestionJson; badConfidence.insert("confidence", "certain");
    QVERIFY(!MojibakeAi::parseSuggestion(badConfidence, 1));
    auto badCandidate = suggestionJson; badCandidate.insert("selected_candidate", 1.5);
    QVERIFY(!MojibakeAi::parseSuggestion(badCandidate, 2));
    auto outOfRange = suggestionJson; outOfRange.insert("selected_candidate", 2);
    QVERIFY(!MojibakeAi::parseSuggestion(outOfRange, 1));

    const auto fillsJson = QJsonDocument::fromJson(R"({"status":"recovered","confidence":"low","reason":"r","fills":{"1":"继承","2":null,"3":"发"}})").object();
    const auto fills = MojibakeAi::parseFills(fillsJson);
    QVERIFY(fills); QCOMPARE(fills->size(), 2); QCOMPARE(fills->value("1").toString(), QString("继承"));
    auto badNullFill = fillsJson; auto fillsObj = badNullFill.value("fills").toObject(); fillsObj.insert("2", 7); badNullFill.insert("fills", fillsObj);
    QVERIFY(!MojibakeAi::parseFills(badNullFill));

    const auto reviewJson = QJsonDocument::fromJson(R"({"replacements":{"1":["文"]}})").object();
    QVERIFY(MojibakeAi::parseReplacements(reviewJson));
    QVERIFY(!MojibakeAi::parseReplacements(QJsonObject{{"replacements", QJsonArray{}}}));

    const auto unitsReq = MojibakeAi::buildUnitsRequest({{"task", "lossy_gbk_units"}}, "zh_CN");
    QVERIFY(unitsReq.boundedThinking && unitsReq.allowOutputLimited);
    QVERIFY(unitsReq.systemPrompt.contains("Simplified Chinese"));
    QVERIFY(unitsReq.acceptsReply(fillsJson, true));
    QVERIFY(!unitsReq.acceptsReply(QJsonObject{{"status", "recovered"}, {"confidence", "low"}, {"reason", "r"}, {"fills", QJsonObject{}}}, true));

    const auto reviewReq = MojibakeAi::buildReviewRequest({{"task", "lossy_gbk_review"}}, "en");
    QVERIFY(reviewReq.boundedThinking && reviewReq.allowOutputLimited);
    QVERIFY(reviewReq.systemPrompt.contains("Review a Chinese text"));
    QVERIFY(reviewReq.acceptsReply(reviewJson, true));
    QVERIFY(!reviewReq.acceptsReply(QJsonObject{{"replacements", QJsonObject{}}}, true));

    const auto secJson = QJsonDocument::fromJson(R"({"status":"recovered","recovered_text":"测试段落","confidence":"high","reason":"ok"})").object();
    QCOMPARE(MojibakeAi::parseSectionText(secJson).value_or(QString{}), QStringLiteral("测试段落"));
    QVERIFY(!MojibakeAi::parseSectionText(QJsonObject{{"recovered_text", "   "}}));
    const auto secReq = MojibakeAi::buildSectionRequest({{"task", "lossy_gbk_section"}}, "zh_CN");
    QVERIFY(secReq.boundedThinking && !secReq.allowOutputLimited);
    QVERIFY(secReq.acceptsReply(secJson, false));
    QVERIFY(!secReq.acceptsReply(secJson, true));
}
void TestAiRefinement::wholeSectionProtocolAndDriftRecovery() {
    const QString truth = QStringLiteral(
        "经过几年不懈的努力，扫盲运动取得了显著的成效。据统计，全国的文盲率大幅下降。\n"
        "警察到达现场的时候，房间里的灯还开着。死者倒在书桌旁边，手里握着一支钢笔。");
    QStringEncoder gbk("GBK", QStringConverter::Flag::Stateless);
    const QByteArray gbkBytes = gbk(truth);
    const QString damaged = mojibake::LossyGbkRecovery::lossyUtf8(gbkBytes, mojibake::Utf8Replacement::PerByte);
    const auto local = std::make_shared<mojibake::LossyRecovery>(mojibake::LossyGbkRecovery::recover(damaged));
    QVERIFY(local->success);
    QCOMPARE(MojibakeAi::chunkCount(*local, MojibakeAi::RefinementMode::WholeSection), 1);

    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-flash"}));
    QJsonObject captured;
    server.onRequest = [&](const QByteArray& body) {
        captured = refinementPrompt(body);
        // Simulate a free-form Flash reply that inserted extra words in paragraph 1 (>2 chars drift).
        QString drifted = truth;
        drifted.insert(10, QStringLiteral("在全社会共同推动之下"));
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"status", "recovered"}, {"confidence", "high"}, {"reason", "Context."}, {"recovered_text", drifted}
        }).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings);
    ai.setRefinementMode(MojibakeAi::RefinementMode::WholeSection);
    QCOMPARE(ai.cachedChunkCount(local), 1);
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 1);
    QCOMPARE(captured.value("task").toString(), QStringLiteral("lossy_gbk_section"));
    QCOMPARE(captured.value("damaged").toString(), damaged);
    QCOMPARE(captured.value("paragraphs").toInt(), 2);
    QVERIFY(mojibake::LossyGbkRecovery::consistent(ai.text(), damaged, mojibake::Utf8Replacement::PerByte));
    QCOMPARE(ai.text().size(), truth.size());
    int matches = 0;
    for (qsizetype i = 0; i < truth.size(); ++i) matches += (ai.text()[i] == truth[i]);
    QVERIFY2(matches * 100 >= truth.size() * 90, qPrintable(QString("matches %1/%2").arg(matches).arg(truth.size())));
    QCOMPARE(ai.text().section(u'\n', 1, 1), truth.section(u'\n', 1, 1));
    QVERIFY(ai.canReview());
}
void TestAiRefinement::wholeSectionSplitsOnOutputLimit() {
    const QString p1 = QStringLiteral("经过几年不懈的努力，扫盲运动取得了显著的成效。");
    const QString p2 = QStringLiteral("警察到达现场的时候，房间里的灯还开着。");
    const QString truth = p1 + u'\n' + p2;
    QStringEncoder gbk("GBK", QStringConverter::Flag::Stateless);
    const QByteArray gbkBytes = gbk(truth);
    const QString damaged = mojibake::LossyGbkRecovery::lossyUtf8(gbkBytes, mojibake::Utf8Replacement::PerByte);
    const auto local = std::make_shared<mojibake::LossyRecovery>(mojibake::LossyGbkRecovery::recover(damaged));
    QVERIFY(local->success);

    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-flash"}));
    server.onRequest = [&](const QByteArray& body) {
        if (server.requests == 1) { server.response = limitResponse(); return; }
        const auto req = refinementPrompt(body);
        const QString chunkDmg = req.value("damaged").toString();
        const QString replyText = chunkDmg.contains(QStringLiteral("\n")) ? p1 : p2;
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"status", "recovered"}, {"confidence", "medium"}, {"reason", "Split."}, {"recovered_text", replyText}
        }).toJson(QJsonDocument::Compact)));
    };
    MojibakeAi ai(&settings);
    ai.setRefinementMode(MojibakeAi::RefinementMode::WholeSection);
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 3);
    QCOMPARE(ai.text(), truth);
}
void TestAiRefinement::residualPolishImprovesAndGuardsRegression() {
    const QString truth = QStringLiteral("警察到达现场的时候，房间里的灯还开着。死者倒在书桌旁边，手里握着一支钢笔。");
    QStringEncoder gbk("GBK", QStringConverter::Flag::Stateless);
    const QByteArray gbkBytes = gbk(truth);
    const QString damaged = mojibake::LossyGbkRecovery::lossyUtf8(gbkBytes, mojibake::Utf8Replacement::PerByte);
    const auto local = std::make_shared<mojibake::LossyRecovery>(mojibake::LossyGbkRecovery::recover(damaged));
    QVERIFY(local->success);

    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-flash"}));
    int phase = 0;
    QJsonObject lastPolishReq;
    server.onRequest = [&](const QByteArray& body) {
        const auto req = refinementPrompt(body);
        if (req.value("task").toString() == "lossy_gbk_polish") lastPolishReq = req;
        QString replyText;
        if (phase == 0) {
            // Pass 1: partially right, leaves some □ and wrong partial guess -> has residual.
            replyText = QStringLiteral("警察到达现场的时候，□□里的灯还开着。死者倒在书桌旁边，手里握着一支铅笔。");
        } else if (phase == 1) {
            // Pass 2 regression attempt: completely unrelated text -> high rejected/unknown, must be blocked by monotonic guard!
            replyText = QStringLiteral("今天天气非常晴朗，我们一起去公园划船吃冰淇淋玩得特别开心呢。");
        } else {
            // Pass 2 improvement: exact truth -> accepted and clears all residuals.
            replyText = truth;
        }
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"status", "recovered"}, {"confidence", "medium"}, {"reason", "Test."}, {"recovered_text", replyText}
        }).toJson(QJsonDocument::Compact)));
    };

    MojibakeAi ai(&settings);
    ai.setRefinementMode(MojibakeAi::RefinementMode::WholeSection);
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QVERIFY(ai.canPolish());
    QCOMPARE(ai.polishCount(), 1);
    const QString pass1Text = ai.text();
    QVERIFY(pass1Text != truth);

    // Phase 1: regressive Pass 2 reply must be rejected by monotonic guard.
    phase = 1;
    ai.polish();
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(lastPolishReq.value("task").toString(), QStringLiteral("lossy_gbk_polish"));
    QVERIFY(lastPolishReq.value("unknown").toInt() + lastPolishReq.value("rejected").toInt() > 0);
    QCOMPARE(ai.text(), pass1Text);
    QVERIFY(ai.status().contains("kept"));
    QVERIFY(ai.canPolish());

    // Phase 2: clean Pass 2 reply improves the section and clears residuals.
    phase = 2;
    ai.polish();
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(ai.text(), truth);
    QVERIFY(!ai.canPolish());
    QCOMPARE(ai.polishCount(), 0);
}
namespace {
const QString VoteTruth = QStringLiteral("警察到达现场的时候，房间里的灯还开着。死者倒在书桌旁边，手里握着一支钢笔。");
std::shared_ptr<const mojibake::LossyRecovery> voteFixture() {
    QStringEncoder gbk("GBK", QStringConverter::Flag::Stateless);
    const QByteArray bytes = gbk(VoteTruth);
    return std::make_shared<const mojibake::LossyRecovery>(mojibake::LossyGbkRecovery::recover(
        mojibake::LossyGbkRecovery::lossyUtf8(bytes, mojibake::Utf8Replacement::PerByte)));
}
QByteArray sectionReply(const QString& text) {
    return TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
        {"status", "recovered"}, {"confidence", "medium"}, {"reason", "Test."}, {"recovered_text", text}}).toJson(QJsonDocument::Compact)));
}
}
void TestAiRefinement::sectionsAreVoted() {
    const auto local = voteFixture();
    QVERIFY(local->success);
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-flash"}));
    // Every reply leaves out another third of the lost characters.
    server.onRequest = [&](const QByteArray&) {
        QString text = VoteTruth;
        for (qsizetype i = 0, lost = 0; i < text.size(); ++i)
            if (static_cast<mojibake::CharEvidence>(local->evidence[i]) == mojibake::CharEvidence::Unknown && lost++ % 3 == server.requests % 3)
                text[i] = QChar(mojibake::LossyGbkRecovery::UnknownMark);
        server.response = sectionReply(text);
    };
    MojibakeAi ai(&settings);
    QCOMPARE(ai.attempts(), 1);
    ai.setAttempts(3);
    QCOMPARE(ai.attempts(), 1);  // spans and chunks are never voted
    ai.setRefinementMode(MojibakeAi::RefinementMode::WholeSection);
    QCOMPARE(ai.attempts(), 3);
    ai.refine(local);
    QCOMPARE(ai.progressMaximum(), 3);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 3);
    QCOMPARE(ai.text(), VoteTruth);
    QCOMPARE(ai.progress(), 3);
    QVERIFY(ai.explanation().join('\n').contains("Vote: 1 sections combine 3"));
    QVERIFY(ai.status().contains("all 1 chunks"));
    // One attempt again: the old result is dropped and one request is enough.
    ai.setAttempts(1);
    QVERIFY(!ai.hasResult());
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 4);
}
void TestAiRefinement::voteSurvivesFailuresAndResumes() {
    const auto local = voteFixture();
    QTemporaryDir dir; AppSettings settings(dir.filePath("settings.ini"));
    TestHttpServer server;
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-flash"}));
    MojibakeAi ai(&settings);
    ai.setRefinementMode(MojibakeAi::RefinementMode::WholeSection);
    ai.setAttempts(3);
    // One empty reply and one that hands the damaged text back: the good one stands alone.
    server.onRequest = [&](const QByteArray&) {
        server.response = sectionReply(server.requests == 1 ? QString() : server.requests == 2 ? local->source : VoteTruth);
    };
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 3);
    QCOMPARE(ai.text(), VoteTruth);
    QVERIFY(!ai.explanation().join('\n').contains("Vote:"));
    // Nothing but the damaged text back: a failure, not a repair.
    ai.reset();
    server.onRequest = [&](const QByteArray&) { server.response = sectionReply(local->source); };
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests, 6);
    QCOMPARE(ai.text(), local->text);
    QVERIFY(ai.explanation().join('\n').contains("damaged text instead of a repair"));
    // Truncated replies split the section once all of its attempts are back.
    ai.reset();
    server.onRequest = [&](const QByteArray&) { server.response = limitResponse(); };
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QVERIFY(server.requests > 9);
    QCOMPARE(ai.text(), local->text);
    // Cancelling keeps the verified replies; continuing asks only for the missing ones.
    ai.reset();
    const int before = server.requests;
    server.onRequest = [&](const QByteArray&) {
        server.hold = server.requests > before + 2;
        server.response = sectionReply(VoteTruth);
    };
    ai.refine(local);
    QTRY_COMPARE_WITH_TIMEOUT(ai.progress(), 2, 10000);
    ai.cancel();
    QVERIFY(!ai.busy());
    server.hold = false;
    server.onRequest = [&](const QByteArray&) { server.response = sectionReply(VoteTruth); };
    const int sent = server.requests;
    ai.refine(local);
    QTRY_VERIFY_WITH_TIMEOUT(!ai.busy(), 10000);
    QCOMPARE(server.requests - sent, 1);
    QCOMPARE(ai.text(), VoteTruth);
    QVERIFY(ai.explanation().join('\n').contains("combine 3"));
}
}
QTEST_GUILESS_MAIN(TestAiRefinement)
#include "TestAiRefinement.moc"
