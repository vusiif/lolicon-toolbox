#include <QTest>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QPainter>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include "CharacterArtAi.h"
#include "TestHttpServer.h"
#include "services/AppSettings.h"

using namespace characterart;

namespace {
QJsonObject extractUserPayload(const QByteArray& body) {
    const auto req = QJsonDocument::fromJson(body).object();
    const auto messages = req.value("messages").toArray();
    if (messages.size() < 2) return {};
    const QString content = messages[1].toObject().value("content").toString();
    return QJsonDocument::fromJson(content.toUtf8()).object();
}

ReadableGrid makeShadedTestGrid() {
    ReadableGrid grid;
    grid.columns = 12;
    grid.rows = 3;
    grid.usedThreshold = 0.85;
    grid.mask.fill(false, 36);
    grid.ink.fill(0.0, 36);

    auto addSpan = [&](const int row, const int start, const int len, const double inkVal) {
        Span s;
        s.row = row;
        s.colStart = start;
        s.length = len;
        for (int k = 0; k < len; ++k) {
            grid.mask[row * grid.columns + start + k] = true;
            grid.ink[row * grid.columns + start + k] = inkVal;
            s.targetInk.append(inkVal);
        }
        grid.foregroundCells += len;
        grid.spans.append(s);
    };

    // Row 0: very light foreground (target ink 0.05) -> heavy chars will have huge MAE.
    addSpan(0, 2, 8, 0.05);
    // Row 1: mid foreground (target ink 0.50) -> test small length drift repair.
    addSpan(1, 2, 8, 0.50);
    // Row 2: dark foreground (target ink 0.95) -> test missing-span offline fallback.
    addSpan(2, 2, 8, 0.95);
    return grid;
}

class TestCharacterArtAi : public QObject {
    Q_OBJECT
private slots:
    void chunkingAndProtocol() {
        const auto font = loadFont();
        QVERIFY(font.valid());
        const auto lex = std::make_shared<DensityLexicon>(buildDensityLexicon(font));
        QVERIFY(lex->valid());

        QImage circle(180, 180, QImage::Format_RGB32);
        circle.fill(Qt::white);
        {
            QPainter p(&circle);
            p.setBrush(Qt::black);
            p.setPen(Qt::NoPen);
            p.drawEllipse(20, 20, 140, 140);
        }
        LayoutOptions lo;
        lo.columns = 32;
        const auto grid = buildReadableGrid(circle, lo, font.fullCell());
        QVERIFY(grid.valid());

        const auto chunks = CharacterArtAi::planChunks(grid);
        QVERIFY(!chunks.isEmpty());
        int coveredSpans = 0;
        int coveredCells = 0;
        for (const auto& c : chunks) {
            QCOMPARE(c.firstSpan, coveredSpans);
            QVERIFY(c.spanCount > 0 && c.spanCount <= CharacterArtAi::MaxChunkSpans);
            coveredSpans += c.spanCount;
            coveredCells += c.cellCount;
        }
        QCOMPARE(coveredSpans, grid.spans.size());
        QCOMPARE(coveredCells, grid.foregroundCells);

        const QString prof = CharacterArtAi::densityProfileString(grid.spans.first());
        QCOMPARE(prof.size(), grid.spans.first().length);
        for (const QChar ch : prof) QVERIFY(ch >= '1' && ch <= '5');

        const auto hints = CharacterArtAi::spanWordHints(grid.spans[grid.spans.size() / 2], *lex, 4);
        QVERIFY(!hints.isEmpty());

        QVERIFY(!CharacterArtAi::parseSpanMap(QJsonObject{}).has_value());
        QVERIFY(!CharacterArtAi::parseSpanMap(QJsonObject{{"spans", QJsonArray{}}}).has_value());
        const auto parsed = CharacterArtAi::parseSpanMap(QJsonObject{
            {"spans", QJsonArray{QJsonObject{{"id", 0}, {"text", QStringLiteral("春风十里")}}}}
        });
        QVERIFY(parsed.has_value());
        QCOMPARE(parsed->value(0), QStringLiteral("春风十里"));
    }

    void twoPassDraftPolishAndMonotonicGuard() {
        const auto font = loadFont();
        QVERIFY(font.valid());
        const auto lex = std::make_shared<DensityLexicon>(buildDensityLexicon(font));
        QVERIFY(lex->valid());

        QTemporaryDir dir;
        TestHttpServer server;
        AppSettings settings(dir.filePath("art-ai.ini"));
        QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "mock-model", .apiKey = "test-key"}));

        const ReadableGrid grid = makeShadedTestGrid();
        CharacterArtAi ai(&settings);
        QVERIFY(ai.configured());

        // Pass 1 mock:
        // - span 0 (target light 0.05): intentionally return very dense chars so MAE is high -> polish candidate!
        // - span 1 (length 8): return 6 chars (small drift) -> local repair pads to 8.
        // - span 2: omitted -> local offline fallback fills cleanly.
        server.onRequest = [&server](const QByteArray& body) {
            const auto payload = extractUserPayload(body);
            const QString task = payload.value("task").toString();
            if (task == "character_art_draft") {
                QJsonArray out;
                out.append(QJsonObject{{"id", 0}, {"text", QStringLiteral("繁墨霜露藏影梦醒")}});
                out.append(QJsonObject{{"id", 1}, {"text", QStringLiteral("秋风吹过山谷")}});
                server.response = TestHttpServer::wrap(QString::fromUtf8(
                    QJsonDocument(QJsonObject{{"spans", out}}).toJson(QJsonDocument::Compact)));
            } else if (task == "character_art_polish") {
                QJsonArray out;
                // Rewrite span 0 with very light strokes matching target ink 0.05.
                out.append(QJsonObject{{"id", 0}, {"text", QStringLiteral("一二八人十上下口")}});
                server.response = TestHttpServer::wrap(QString::fromUtf8(
                    QJsonDocument(QJsonObject{{"spans", out}}).toJson(QJsonDocument::Compact)));
            }
        };

        QSignalSpy doneSpy(&ai, &CharacterArtAi::completed);
        QSignalSpy failSpy(&ai, &CharacterArtAi::failed);
        ai.startDraft(grid, font, lex, AiArtOptions{.theme = QStringLiteral("秋夜山居"), .style = "prose"});
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 5000);
        QCOMPARE(failSpy.count(), 0);

        const auto draftRes = doneSpy.takeFirst().at(0).value<AiArtResult>();
        QVERIFY(draftRes.success());
        QCOMPARE(draftRes.totalSpans, 3);
        QCOMPARE(draftRes.aiSpans, 2);
        QCOMPARE(draftRes.adjustedSpans, 1);
        QCOMPARE(draftRes.fallbackSpans, 1);
        QVERIFY(ai.canPolish());
        QVERIFY(draftRes.polishCandidateCount >= 1);

        // Verify exact full-width TXT grid rows.
        const auto lines = draftRes.art.text.split('\n');
        QCOMPARE(lines.size(), grid.rows);
        for (const auto& line : lines) QCOMPARE(line.size(), grid.columns);

        // Run Pass 2 polish and confirm monotonic improvement.
        ai.startPolish();
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 5000);
        QCOMPARE(failSpy.count(), 0);

        const auto polishedRes = doneSpy.takeFirst().at(0).value<AiArtResult>();
        QVERIFY(polishedRes.success());
        QVERIFY(polishedRes.polishDone);
        QVERIFY(polishedRes.polishedSpans >= 1);
        QVERIFY(polishedRes.meanAbsError < draftRes.meanAbsError);
        QVERIFY(!ai.canPolish());
        // Row 0 span should now start with the lighter polished characters.
        QCOMPARE(polishedRes.art.cells[2], QStringLiteral("一"));

        // Verify full-width on-demand rendering succeeds on AI output.
        FontAsset fullFont = font;
        fullFont.cell = font.fullCell();
        fullFont.tiles.clear();
        QVERIFY(!render(polishedRes.art, fullFont).isNull());

        // Separate run: verify monotonic guard rejects worse Pass 2 rewrites and wrong lengths.
        CharacterArtAi guardAi(&settings);
        server.onRequest = [&server](const QByteArray& body) {
            const auto payload = extractUserPayload(body);
            const QString task = payload.value("task").toString();
            QJsonArray out;
            if (task == "character_art_draft") {
                out.append(QJsonObject{{"id", 0}, {"text", QStringLiteral("山水风云花木月光")}});
                out.append(QJsonObject{{"id", 1}, {"text", QStringLiteral("春雨润物细无声色")}});
                out.append(QJsonObject{{"id", 2}, {"text", QStringLiteral("繁墨霜露藏影梦醒")}});
            } else {
                // Deliberately propose even denser chars on light span 0 (worse MAE) -> must be rejected!
                out.append(QJsonObject{{"id", 0}, {"text", QStringLiteral("繁墨霜露藏影梦醒")}});
            }
            server.response = TestHttpServer::wrap(QString::fromUtf8(
                QJsonDocument(QJsonObject{{"spans", out}}).toJson(QJsonDocument::Compact)));
        };
        QSignalSpy guardDone(&guardAi, &CharacterArtAi::completed);
        guardAi.startDraft(grid, font, lex, AiArtOptions{.theme = QStringLiteral("山水"), .style = "poem"});
        QTRY_COMPARE_WITH_TIMEOUT(guardDone.count(), 1, 5000);
        const auto beforeGuard = guardDone.takeFirst().at(0).value<AiArtResult>();
        QVERIFY(guardAi.canPolish());
        guardAi.startPolish();
        QTRY_COMPARE_WITH_TIMEOUT(guardDone.count(), 1, 5000);
        const auto afterGuard = guardDone.takeFirst().at(0).value<AiArtResult>();
        QCOMPARE(afterGuard.polishedSpans, 0);
        QCOMPARE(afterGuard.art.text, beforeGuard.art.text);
    }

    void validationFailureAndCancel() {
        const auto font = loadFont();
        QVERIFY(font.valid());
        const auto lex = std::make_shared<DensityLexicon>(buildDensityLexicon(font));
        QVERIFY(lex->valid());
        const ReadableGrid grid = makeShadedTestGrid();

        QTemporaryDir dir;
        AppSettings unconfigured(dir.filePath("empty.ini"));
        CharacterArtAi aiUnconf(&unconfigured);
        QVERIFY(!aiUnconf.configured());
        QSignalSpy failSpy(&aiUnconf, &CharacterArtAi::failed);
        aiUnconf.startDraft(grid, font, lex, AiArtOptions{.theme = QStringLiteral("秋夜")});
        QCOMPARE(failSpy.count(), 1);

        TestHttpServer server;
        AppSettings settings(dir.filePath("configured.ini"));
        QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "mock-model", .apiKey = "test-key"}));
        CharacterArtAi ai(&settings);

        // Empty theme rejected.
        QSignalSpy fail2(&ai, &CharacterArtAi::failed);
        ai.startDraft(grid, font, lex, AiArtOptions{.theme = QStringLiteral("   ")});
        QCOMPARE(fail2.count(), 1);

        // Malformed JSON response rejected cleanly.
        server.onRequest = [&server](const QByteArray&) {
            server.response = TestHttpServer::wrap(QStringLiteral("{\"wrong\": true}"));
        };
        ai.startDraft(grid, font, lex, AiArtOptions{.theme = QStringLiteral("海边")});
        QTRY_COMPARE_WITH_TIMEOUT(fail2.count(), 2, 5000);
        QVERIFY(!ai.isBusy());

        // Held request cancelled cleanly.
        server.hold = true;
        server.onRequest = {};
        QSignalSpy cancelSpy(&ai, &CharacterArtAi::cancelled);
        ai.startDraft(grid, font, lex, AiArtOptions{.theme = QStringLiteral("星空")});
        QVERIFY(ai.isBusy());
        QTRY_VERIFY_WITH_TIMEOUT(server.requests >= 2, 3000);
        ai.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(cancelSpy.count(), 1, 3000);
        QVERIFY(!ai.isBusy());
    }

    void visionThumbnailAndThemeRecognition() {
        // Large 1200x800 transparent PNG source -> white-composited, scaled <= 512px, JPEG <= 128 KiB.
        QImage big(1200, 800, QImage::Format_ARGB32);
        big.fill(Qt::transparent);
        {
            QPainter p(&big);
            p.setBrush(QColor(30, 80, 140));
            p.setPen(Qt::NoPen);
            p.drawEllipse(200, 100, 800, 600);
        }
        QString err;
        const QString dataUri = CharacterArtAi::encodeVisionThumbnail(big, &err);
        QVERIFY2(!dataUri.isEmpty(), qPrintable(err));
        QVERIFY(dataUri.startsWith(QLatin1String("data:image/jpeg;base64,")));
        const QByteArray rawJpeg = QByteArray::fromBase64(dataUri.mid(23).toLatin1());
        QVERIFY(rawJpeg.size() > 0 && rawJpeg.size() <= CharacterArtAi::MaxVisionJpegBytes);
        const QImage decoded = QImage::fromData(rawJpeg, "JPEG");
        QVERIFY(!decoded.isNull());
        QVERIFY(decoded.width() <= CharacterArtAi::MaxVisionDimension);
        QVERIFY(decoded.height() <= CharacterArtAi::MaxVisionDimension);

        // End-to-end loopback vision theme recognition.
        QTemporaryDir dir;
        TestHttpServer server;
        AppSettings settings(dir.filePath("vision.ini"));
        QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "vision-mock", .apiKey = "test-key"}));

        bool sawImageUrl = false;
        server.onRequest = [&server, &sawImageUrl](const QByteArray& body) {
            const auto req = QJsonDocument::fromJson(body).object();
            const auto parts = req.value("messages").toArray()[1].toObject().value("content").toArray();
            for (const auto& part : parts) {
                if (part.toObject().value("type").toString() == "image_url" &&
                    part.toObject().value("image_url").toObject().value("url").toString().startsWith("data:image/jpeg;base64,")) {
                    sawImageUrl = true;
                }
            }
            server.response = TestHttpServer::wrap(QStringLiteral(
                R"({"theme":"深海蓝月与静谧圆影，夜潮、微光、星影","style":"poem","summary":"白底之上的深蓝色圆月剪影"})"));
        };

        CharacterArtAi ai(&settings);
        QSignalSpy themeSpy(&ai, &CharacterArtAi::themeRecognized);
        QSignalSpy failSpy(&ai, &CharacterArtAi::failed);
        ai.recognizeTheme(big);
        QTRY_COMPARE_WITH_TIMEOUT(themeSpy.count(), 1, 5000);
        QCOMPARE(failSpy.count(), 0);
        QVERIFY(sawImageUrl);
        const auto suggestion = themeSpy.takeFirst().at(0).value<AiThemeSuggestion>();
        QVERIFY(suggestion.valid());
        QCOMPARE(suggestion.style, QString("poem"));
        QVERIFY(suggestion.theme.contains(QStringLiteral("深海蓝月")));

        // Non-multimodal model returning HTTP 400 fails cleanly with clear guidance.
        server.status = 400;
        server.onRequest = {};
        server.response = QByteArrayLiteral(R"({"error":"vision unsupported"})");
        ai.recognizeTheme(big);
        QTRY_COMPARE_WITH_TIMEOUT(failSpy.count(), 1, 5000);
        QVERIFY(!ai.isBusy());
        QVERIFY(failSpy.first().first().toString().contains("vision", Qt::CaseInsensitive));
    }

    void relaxedSpanParsingAndChunkDegradation() {
        // String IDs, content alias, object maps, and string arrays must all parse cleanly.
        const auto strId = CharacterArtAi::parseSpanMap(QJsonObject{
            {"spans", QJsonArray{QJsonObject{{"id", "2"}, {"content", QStringLiteral("春风十里")}}}}
        });
        QVERIFY(strId.has_value());
        QCOMPARE(strId->value(2), QStringLiteral("春风十里"));

        const auto objMap = CharacterArtAi::parseSpanMap(QJsonObject{
            {"spans", QJsonObject{{"0", QStringLiteral("山川")}, {"1", QStringLiteral("湖海")}}}
        });
        QVERIFY(objMap.has_value());
        QCOMPARE(objMap->value(0), QStringLiteral("山川"));
        QCOMPARE(objMap->value(1), QStringLiteral("湖海"));

        const auto topMap = CharacterArtAi::parseSpanMap(QJsonObject{{"3", QStringLiteral("明月")}});
        QVERIFY(topMap.has_value());
        QCOMPARE(topMap->value(3), QStringLiteral("明月"));

        const auto strArr = CharacterArtAi::parseSpanMap(
            QJsonObject{{"spans", QJsonArray{QStringLiteral("松风"), QStringLiteral("竹影")}}},
            QList<int>{5, 6});
        QVERIFY(strArr.has_value());
        QCOMPARE(strArr->value(5), QStringLiteral("松风"));
        QCOMPARE(strArr->value(6), QStringLiteral("竹影"));

        // Multi-chunk degradation: chunk 1 succeeds, chunk 2 fails -> chunk 1 AI prose preserved, chunk 2 uses offline fallback.
        const auto font = loadFont();
        QVERIFY(font.valid());
        const auto lex = std::make_shared<DensityLexicon>(buildDensityLexicon(font));
        QVERIFY(lex->valid());

        // Build a 10-row grid (> MaxChunkRows=8) so planChunks splits it into 2 chunks.
        ReadableGrid twoChunkGrid;
        twoChunkGrid.columns = 12;
        twoChunkGrid.rows = 10;
        twoChunkGrid.usedThreshold = 0.85;
        twoChunkGrid.mask.fill(false, 120);
        twoChunkGrid.ink.fill(0.0, 120);
        for (int r = 0; r < 10; ++r) {
            Span s;
            s.row = r;
            s.colStart = 2;
            s.length = 6;
            for (int k = 0; k < 6; ++k) {
                twoChunkGrid.mask[r * 12 + 2 + k] = true;
                twoChunkGrid.ink[r * 12 + 2 + k] = 0.5;
                s.targetInk.append(0.5);
            }
            twoChunkGrid.foregroundCells += 6;
            twoChunkGrid.spans.append(s);
        }
        QCOMPARE(CharacterArtAi::planChunks(twoChunkGrid).size(), 2);

        QTemporaryDir dir;
        TestHttpServer server;
        AppSettings settings(dir.filePath("degrade.ini"));
        QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "mock-model", .apiKey = "test-key"}));

        server.onRequest = [&server](const QByteArray& body) {
            const auto payload = extractUserPayload(body);
            const int chunkNo = payload.value("chunk").toInt();
            if (chunkNo == 1) {
                server.status = 200;
                QJsonArray out;
                for (const auto& sv : payload.value("spans").toArray()) {
                    out.append(QJsonObject{{"id", QString::number(sv.toObject().value("id").toInt())},
                                           {"text", QStringLiteral("春风吹过山谷")}});
                }
                server.response = TestHttpServer::wrap(QStringLiteral("好的，结果如下：\n```json\n") +
                    QString::fromUtf8(QJsonDocument(QJsonObject{{"spans", out}}).toJson(QJsonDocument::Compact)) +
                    QStringLiteral("\n```"));
            } else {
                // Chunk 2 returns unparseable garbage -> must degrade gracefully without discarding chunk 1!
                server.status = 200;
                server.response = TestHttpServer::wrap(QStringLiteral("抱歉我忘了输出结构化格式"));
            }
        };

        CharacterArtAi ai(&settings);
        QSignalSpy doneSpy(&ai, &CharacterArtAi::completed);
        QSignalSpy failSpy(&ai, &CharacterArtAi::failed);
        ai.startDraft(twoChunkGrid, font, lex, AiArtOptions{.theme = QStringLiteral("山谷春风")});
        QTRY_COMPARE_WITH_TIMEOUT(doneSpy.count(), 1, 5000);
        QCOMPARE(failSpy.count(), 0);
        const auto res = doneSpy.takeFirst().at(0).value<AiArtResult>();
        QVERIFY(res.success());
        QCOMPARE(res.aiSpans, 8);
        QCOMPARE(res.fallbackSpans, 2);
        QCOMPARE(res.art.cells[2], QStringLiteral("春")); // chunk 1 preserved!
    }
};
} // namespace

QTEST_MAIN(TestCharacterArtAi)
#include "TestCharacterArtAi.moc"
