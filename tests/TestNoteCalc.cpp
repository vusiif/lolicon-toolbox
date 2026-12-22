#include <QElapsedTimer>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "NoteCalcEngine.h"
#include "NoteCalcRates.h"
#include "NoteCalcStore.h"
#include "NoteCalcUnits.h"
#include "TestHttpServer.h"

using namespace notecalc;

class TestNoteCalc : public QObject {
    Q_OBJECT

private slots:
    void basicArithmeticAndFullwidth();
    void floatingPointGlitchProtection();
    void percentBusinessAndMathModes();
    void variablesContextAndBlockSummary();
    void mixedNaturalLanguageDisambiguation();
    void unitsAndAffineTemperature();
    void currenciesAndRateOverrides();
    void datesAndWorkdays();
    void functionsAndErrors();
    void customUserFunctions();
    void markdownTableFormulas();
    void liveRatesParsingCacheAndFetcher();
    void storeRoundTripAndCorruptionRecovery();
    void exportsMarkdownAndPlainText();
    void performance500LinesUnder15Ms();
};

void TestNoteCalc::basicArithmeticAndFullwidth() {
    EvalOptions opts;
    opts.thousandsSeparator = true;

    const QString doc = QStringLiteral(
        "2 + 3 * 4\n"
        "(2 + 3) * 4\n"
        "2^3^2\n"
        "2 ** 10\n"
        "17 mod 5\n"
        "1.5e6 + 500_000\n"
        "1,200.50 + 799.50\n"
        "（１００＋２００）×３÷９\n"
        "（100＋200）×3÷9\n"
        "-2^2\n"
        "(-2)^2\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc, opts);
    QCOMPARE(res.lines[0].formatted, QStringLiteral("14"));
    QCOMPARE(res.lines[1].formatted, QStringLiteral("20"));
    QCOMPARE(res.lines[2].formatted, QStringLiteral("512"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("1,024"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("2"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("2,000,000"));
    QCOMPARE(res.lines[6].formatted, QStringLiteral("2,000"));
    QCOMPARE(res.lines[7].formatted, QStringLiteral("100"));
    QCOMPARE(res.lines[8].formatted, QStringLiteral("100"));
    QCOMPARE(res.lines[9].formatted, QStringLiteral("-4"));
    QCOMPARE(res.lines[10].formatted, QStringLiteral("4"));
}

void TestNoteCalc::floatingPointGlitchProtection() {
    EvalOptions opts;
    opts.precision = -1;
    const auto res = NoteCalcEngine::evaluateDocument(QStringLiteral("0.1 + 0.2\n0.3 - 0.1\n19.99 * 100\n"), opts);
    QCOMPARE(res.lines[0].formatted, QStringLiteral("0.3"));
    QCOMPARE(res.lines[1].formatted, QStringLiteral("0.2"));
    QCOMPARE(res.lines[2].formatted, QStringLiteral("1,999"));

    EvalOptions fixed2;
    fixed2.precision = 2;
    fixed2.thousandsSeparator = true;
    const auto res2 = NoteCalcEngine::evaluateDocument(QStringLiteral("1234.5\n"), fixed2);
    QCOMPARE(res2.lines[0].formatted, QStringLiteral("1,234.50"));
}

void TestNoteCalc::percentBusinessAndMathModes() {
    const QString doc = QStringLiteral(
        "100 + 20%\n"
        "500 - 15%\n"
        "20% of 500\n"
        "80 as % of 200\n"
        "10% + 25%\n"
        "$200 - 10%\n"
        "500 m as % of 2 km\n");

    EvalOptions biz;
    biz.percentMode = PercentMode::Business;
    const auto rBiz = NoteCalcEngine::evaluateDocument(doc, biz);
    QCOMPARE(rBiz.lines[0].formatted, QStringLiteral("120"));
    QCOMPARE(rBiz.lines[1].formatted, QStringLiteral("425"));
    QCOMPARE(rBiz.lines[2].formatted, QStringLiteral("100"));
    QCOMPARE(rBiz.lines[3].formatted, QStringLiteral("40%"));
    QCOMPARE(rBiz.lines[4].formatted, QStringLiteral("35%"));
    QCOMPARE(rBiz.lines[5].formatted, QStringLiteral("180 USD"));
    QCOMPARE(rBiz.lines[6].formatted, QStringLiteral("25%"));

    EvalOptions math;
    math.percentMode = PercentMode::Math;
    const auto rMath = NoteCalcEngine::evaluateDocument(doc, math);
    QCOMPARE(rMath.lines[0].formatted, QStringLiteral("100.2"));
    QCOMPARE(rMath.lines[1].formatted, QStringLiteral("499.85"));
    QCOMPARE(rMath.lines[2].formatted, QStringLiteral("100"));
    QCOMPARE(rMath.lines[3].formatted, QStringLiteral("40%"));
    QCOMPARE(rMath.lines[4].formatted, QStringLiteral("35%"));
}

void TestNoteCalc::variablesContextAndBlockSummary() {
    const QString doc = QStringLiteral(
        "# 月度开销\n"
        "房租 = 3500\n"
        "餐饮 = 1800\n"
        "月开销 = 房租 + 餐饮\n"
        "prev * 12\n"
        "@2 + @3\n"
        "\n"
        "# 清单\n"
        "100\n"
        "200\n"
        "300\n"
        "合计\n"
        "平均\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc);
    QVERIFY(res.lines[0].isCommentOrHeading);
    QCOMPARE(res.lines[1].formatted, QStringLiteral("3,500"));
    QCOMPARE(res.lines[2].formatted, QStringLiteral("1,800"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("5,300"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("63,600"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("5,300"));
    QVERIFY(!res.lines[6].hasResult);
    QCOMPARE(res.lines[11].formatted, QStringLiteral("600"));
    QCOMPARE(res.lines[12].formatted, QStringLiteral("200"));
}

void TestNoteCalc::mixedNaturalLanguageDisambiguation() {
    const QString doc = QStringLiteral(
        "// 这是注释\n"
        "普通说明文字不算报错\n"
        "午饭 35 + 奶茶 18\n"
        "咖啡: 28 + 蛋糕 32\n"
        "餐饮 = 100\n"
        "餐饮 + 50\n"
        "100元转美元\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc);
    QVERIFY(res.lines[0].isCommentOrHeading);
    QVERIFY(!res.lines[1].hasResult && !res.lines[1].isError);
    QCOMPARE(res.lines[2].formatted, QStringLiteral("53"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("60"));
    QCOMPARE(res.lines[3].labelPrefix, QStringLiteral("咖啡"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("100"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("150"));
    QVERIFY(res.lines[6].hasResult && res.lines[6].value.kind == ValueKind::Currency);
    QCOMPARE(res.lines[6].value.unitId, QStringLiteral("USD"));
}

void TestNoteCalc::unitsAndAffineTemperature() {
    EvalOptions opts;
    opts.precision = 4;
    opts.thousandsSeparator = false;

    const QString doc = QStringLiteral(
        "5 km + 300 m\n"
        "5 km + 300 m -> mi\n"
        "36.5 C to F\n"
        "0 C -> K\n"
        "212 F -> C\n"
        "1 GiB -> MiB\n"
        "1 GB -> MB\n"
        "100 km/h -> m/s\n"
        "12 in -> cm\n"
        "25.4 cm in in\n"
        "5 km + 3 kg\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc, opts);
    QCOMPARE(res.lines[0].formatted, QStringLiteral("5.3000 km"));
    QCOMPARE(res.lines[1].formatted, QStringLiteral("3.2933 mi"));
    QCOMPARE(res.lines[2].formatted, QStringLiteral("97.7000 °F"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("273.1500 K"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("100.0000 °C"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("1024.0000 MiB"));
    QCOMPARE(res.lines[6].formatted, QStringLiteral("1000.0000 MB"));
    QCOMPARE(res.lines[7].formatted, QStringLiteral("27.7778 m/s"));
    QCOMPARE(res.lines[8].formatted, QStringLiteral("30.4800 cm"));
    QCOMPARE(res.lines[9].formatted, QStringLiteral("10.0000 in"));
    QVERIFY(res.lines[10].isError);
    QVERIFY(res.lines[10].formatted.contains(QStringLiteral("Incompatible")));
}

void TestNoteCalc::currenciesAndRateOverrides() {
    const QString doc = QStringLiteral(
        "1 USD = 7.25 CNY\n"
        "100 USD -> CNY\n"
        "@rate USD 7.50 CNY\n"
        "$200 to CNY\n"
        "$100 + 750 CNY\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc);
    QVERIFY(res.lines[0].isRateDefinition && res.lines[0].hasResult);
    QCOMPARE(res.lines[1].formatted, QStringLiteral("725 CNY"));
    QVERIFY(res.lines[2].isRateDefinition && res.lines[2].hasResult);
    QCOMPARE(res.lines[3].formatted, QStringLiteral("1,500 CNY"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("200 USD"));
    // Verify summary keeps currency unit and ignores trailing percentage ratio lines
    const auto withPct = NoteCalcEngine::evaluateDocument(QStringLiteral("100 CNY\n200 CNY\n50%\n"));
    QCOMPARE(withPct.summary.numericCount, 2);
    QCOMPARE(withPct.summary.formattedSum, QStringLiteral("300 CNY"));
    QCOMPARE(withPct.summary.formattedAvg, QStringLiteral("150 CNY"));
}

void TestNoteCalc::datesAndWorkdays() {
    EvalOptions opts;
    opts.referenceDate = QDate(2026, 12, 22);

    const QString doc = QStringLiteral(
        "today + 10 days\n"
        "2026-12-22 + 3 weeks\n"
        "2024-01-31 + 1 month\n"
        "2027-01-01 - today\n"
        "workdays(2026-01-05, 2026-01-09)\n"
        "workdays(2026-01-05, 2026-01-09, 1)\n"
        "2026-01-05 + 5 workdays\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc, opts);
    QCOMPARE(res.lines[0].formatted, QStringLiteral("2027-01-01"));
    QCOMPARE(res.lines[1].formatted, QStringLiteral("2027-01-12"));
    QCOMPARE(res.lines[2].formatted, QStringLiteral("2024-02-29"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("10 days"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("4"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("5"));
    QCOMPARE(res.lines[6].formatted, QStringLiteral("2026-01-12"));
}

void TestNoteCalc::functionsAndErrors() {
    const QString doc = QStringLiteral(
        "sqrt(144)\n"
        "max(1,200)\n"
        "min(10, 3, 7)\n"
        "median(10, 2, 8, 4)\n"
        "round(3.14159, 2)\n"
        "1 / 0\n"
        "10 mod 0\n"
        "sqrt(-4)\n"
        "ln(0)\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc);
    QCOMPARE(res.lines[0].formatted, QStringLiteral("12"));
    QCOMPARE(res.lines[1].formatted, QStringLiteral("200"));
    QCOMPARE(res.lines[2].formatted, QStringLiteral("3"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("6"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("3.14"));
    QVERIFY(res.lines[5].isError);
    QVERIFY(res.lines[6].isError);
    QVERIFY(res.lines[7].isError);
    QVERIFY(res.lines[8].isError);
}

void TestNoteCalc::customUserFunctions() {
    const QString doc = QStringLiteral(
        "fn afterTax(x) = x * 0.87\n"
        "fn split(total, n) = total / n\n"
        "fn 税后(x) = x - 13%\n"
        "fn nested(a) = afterTax(a) + 100\n"
        "fn badRec(x) = badRec(x)\n"
        "afterTax(10000)\n"
        "afterTax($1,000)\n"
        "split(1200 CNY, 4)\n"
        "税后(2000 CNY)\n"
        "nested(1000)\n"
        "afterTax(1, 2)\n"
        "badRec(1)\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc);
    QVERIFY(res.lines[0].isFunctionDefinition && res.lines[0].hasResult);
    QCOMPARE(res.lines[0].formatted, QStringLiteral("fn afterTax(x)"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("8,700"));
    QCOMPARE(res.lines[6].formatted, QStringLiteral("870 USD"));
    QCOMPARE(res.lines[7].formatted, QStringLiteral("300 CNY"));
    QCOMPARE(res.lines[8].formatted, QStringLiteral("1,740 CNY"));
    QCOMPARE(res.lines[9].formatted, QStringLiteral("970"));
    QVERIFY(res.lines[10].isError); // wrong arity
    QVERIFY(res.lines[11].isError); // recursion guard
    QVERIFY(res.lines[11].formatted.contains(QStringLiteral("Recursion")));
}

void TestNoteCalc::markdownTableFormulas() {
    const QString doc = QStringLiteral(
        "| Item | Qty | Price | Subtotal |\n"
        "| :--- | ---: | ---: | ---: |\n"
        "| Cloud VM | 3 | 120 USD | = col2 * col3 |\n"
        "| Storage | 2 | 45 USD | = col2 * col3 |\n"
        "| Total | | | = colsum |\n"
        "| Average | | | = colavg |\n"
        "\n"
        "| Rent | 3500 CNY |\n"
        "| Food | 1500 CNY |\n"
        "| Sum | = colsum |\n");

    const auto res = NoteCalcEngine::evaluateDocument(doc);
    QVERIFY(res.lines[0].isTableRow && !res.lines[0].hasResult);
    QVERIFY(res.lines[1].isTableRow && !res.lines[1].hasResult);
    QCOMPARE(res.lines[2].formatted, QStringLiteral("360 USD"));
    QCOMPARE(res.lines[3].formatted, QStringLiteral("90 USD"));
    QCOMPARE(res.lines[4].formatted, QStringLiteral("450 USD"));
    QCOMPARE(res.lines[5].formatted, QStringLiteral("225 USD"));
    QCOMPARE(res.lines[7].formatted, QStringLiteral("3,500 CNY"));
    QCOMPARE(res.lines[8].formatted, QStringLiteral("1,500 CNY"));
    QCOMPARE(res.lines[9].formatted, QStringLiteral("5,000 CNY"));
}

void TestNoteCalc::liveRatesParsingCacheAndFetcher() {
    // 1. Parse open.er-api format including non-builtin ISO currencies (ISK, QAR, CLP)
    const QByteArray openErJson = R"({
        "result": "success",
        "base_code": "USD",
        "rates": {"USD": 1, "CNY": 7.31, "EUR": 0.91, "JPY": 155.0, "ISK": 138.0, "QAR": 3.64, "CLP": 950.0}
    })";
    ExchangeRateCache parsed;
    QString err;
    QVERIFY2(NoteCalcRates::parseOpenErApiJson(openErJson, &parsed, &err), qPrintable(err));
    QVERIFY(parsed.isLive);
    QCOMPARE(parsed.unitsPerUsd.value(QStringLiteral("ISK")), 138.0);
    QCOMPARE(parsed.unitsPerUsd.value(QStringLiteral("CNY")), 7.31);

    // 2. Engine evaluates exotic live currency and still honors inline page overrides
    EvalOptions liveOpts;
    liveOpts.baseCurrencyUnitsPerUsd = parsed.unitsPerUsd;
    const auto liveRes = NoteCalcEngine::evaluateDocument(
        QStringLiteral("100 USD -> ISK\n13,800 ISK -> USD\n1 USD = 7.50 CNY\n100 USD -> CNY\n"),
        liveOpts);
    QCOMPARE(liveRes.lines[0].formatted, QStringLiteral("13,800 ISK"));
    QCOMPARE(liveRes.lines[1].formatted, QStringLiteral("100 USD"));
    QCOMPARE(liveRes.lines[3].formatted, QStringLiteral("750 CNY"));

    // 3. Cache round-trip
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString cachePath = dir.filePath(QStringLiteral("note_calc_rates.json"));
    QVERIFY(NoteCalcRates::saveCacheToFile(cachePath, parsed));
    const ExchangeRateCache reloaded = NoteCalcRates::loadCacheFromFile(cachePath);
    QVERIFY(reloaded.isLive);
    QCOMPARE(reloaded.unitsPerUsd.value(QStringLiteral("ISK")), 138.0);

    // 4. Loopback HTTP fetcher test: primary fails (500) -> fallback succeeds (Frankfurter JSON)
    TestHttpServer primarySrv;
    primarySrv.status = 500;
    primarySrv.response = R"({"error":"down"})";

    TestHttpServer fallbackSrv;
    fallbackSrv.status = 200;
    fallbackSrv.response = R"({"base":"USD","date":"2026-12-22","rates":{"CNY":7.28,"EUR":0.93,"JPY":150.0,"GBP":0.78,"ISK":140.0}})";

    ExchangeRateFetcher fetcher;
    QSignalSpy spy(&fetcher, &ExchangeRateFetcher::finished);
    fetcher.fetchLatest(QUrl(primarySrv.url()), QUrl(fallbackSrv.url()), 5000);
    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 5000);
    QCOMPARE(spy.at(0).at(0).toBool(), true);
    const auto fetched = spy.at(0).at(1).value<ExchangeRateCache>();
    QCOMPARE(fetched.unitsPerUsd.value(QStringLiteral("ISK")), 140.0);
    QCOMPARE(primarySrv.requests, 1);
    QCOMPARE(fallbackSrv.requests, 1);

    // 5. Security guard: non-HTTPS non-loopback endpoint must be blocked
    QVERIFY(!NoteCalcRates::isAllowedEndpointUrl(QUrl(QStringLiteral("http://example.com/rates"))));
    QVERIFY(NoteCalcRates::isAllowedEndpointUrl(QUrl(QStringLiteral("https://open.er-api.com/v6/latest/USD"))));
}

void TestNoteCalc::storeRoundTripAndCorruptionRecovery() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("note_calc_pads.json"));

    NotebookState state = NoteCalcStore::defaultState(QStringLiteral("zh_CN"));
    QCOMPARE(state.pads.size(), 5);
    state.options.percentMode = PercentMode::Math;
    state.options.precision = 2;
    state.options.thousandsSeparator = false;
    state.pads[0].title = QStringLiteral("测试账本");
    state.pads[0].content = QStringLiteral("100 + 20%\n");

    QString saveErr;
    QVERIFY2(NoteCalcStore::saveToFile(path, state, &saveErr), qPrintable(saveErr));

    bool recovered = false;
    const NotebookState loaded = NoteCalcStore::loadFromFile(path, QStringLiteral("zh_CN"), &recovered);
    QVERIFY(!recovered);
    QCOMPARE(loaded.options.percentMode, PercentMode::Math);
    QCOMPARE(loaded.options.precision, 2);
    QCOMPARE(loaded.options.thousandsSeparator, false);
    QCOMPARE(loaded.pads.size(), 5);
    QCOMPARE(loaded.pads[0].title, QStringLiteral("测试账本"));
    QCOMPARE(loaded.pads[0].content, QStringLiteral("100 + 20%\n"));

    // Corrupt file should gracefully recover to default templates
    QFile corrupt(path);
    QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate));
    corrupt.write("{ broken json");
    corrupt.close();

    const NotebookState fallback = NoteCalcStore::loadFromFile(path, QStringLiteral("en"), &recovered);
    QVERIFY(recovered);
    QCOMPARE(fallback.pads.size(), 5);
}

void TestNoteCalc::exportsMarkdownAndPlainText() {
    const QString content = QStringLiteral("# Budget\na = 100\na + 20%\n");
    const auto res = NoteCalcEngine::evaluateDocument(content);

    const QString mdComments = NoteCalcStore::exportAsMarkdownComments(content, res);
    QVERIFY(mdComments.contains(QStringLiteral("a = 100  // => 100")));
    QVERIFY(mdComments.contains(QStringLiteral("a + 20%  // => 120")));

    const QString mdTable = NoteCalcStore::exportAsMarkdownTable(content, res);
    QVERIFY(mdTable.contains(QStringLiteral("| a + 20% | 120 |")));

    const QString plain = NoteCalcStore::exportAsPlainText(content, res);
    QVERIFY(plain.contains(QStringLiteral("a + 20%  =  120")));
}

void TestNoteCalc::performance500LinesUnder15Ms() {
    QStringList lines;
    lines.reserve(500);
    lines.push_back(QStringLiteral("base = 1000"));
    for (int i = 1; i < 500; ++i) {
        if (i % 5 == 0) {
            lines.push_back(QStringLiteral("item_%1 = base * %2 + 20%").arg(i).arg((i % 7) + 1));
        } else if (i % 5 == 1) {
            lines.push_back(QStringLiteral("%1 km + %2 m -> mi").arg(i % 20 + 1).arg((i * 13) % 900));
        } else if (i % 5 == 2) {
            lines.push_back(QStringLiteral("午饭 %1 + 奶茶 %2").arg(20 + (i % 30)).arg(10 + (i % 15)));
        } else if (i % 5 == 3) {
            lines.push_back(QStringLiteral("$%1 -> CNY").arg(10 + (i % 200)));
        } else {
            lines.push_back(QStringLiteral("today + %1 days").arg(i % 90));
        }
    }
    const QString doc = lines.join(QLatin1Char('\n'));

    // Warm up regexes & tables once
    const auto warmup = NoteCalcEngine::evaluateDocument(doc);
    QCOMPARE(warmup.lines.size(), 500);

    QElapsedTimer timer;
    timer.start();
    const auto res = NoteCalcEngine::evaluateDocument(doc);
    const qint64 elapsedMs = timer.elapsed();
    QCOMPARE(res.lines.size(), 500);
    QVERIFY2(elapsedMs < 15, qPrintable(QStringLiteral("500-line eval took %1 ms (limit 15 ms)").arg(elapsedMs)));
}

QTEST_MAIN(TestNoteCalc)
#include "TestNoteCalc.moc"
