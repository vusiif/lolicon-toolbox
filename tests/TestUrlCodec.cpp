#include <QTest>
#include "UrlCodec.h"
#include "UrlTypes.h"

using namespace urlcodec;

class TestUrlCodec : public QObject {
    Q_OBJECT

private slots:
    void testStandardEncodeDecode();
    void testRecursiveDoubleUnescape();
    void testGbkPercentDecoding();
    void testQueryParamParsing();
    void testStrictUtf8AndPathPlusAndNonUrlAnalysis();
    void testEdgeCases();
};

void TestUrlCodec::testStandardEncodeDecode() {
    const QString plain = QStringLiteral("Hello World! 你好");
    const QString enc = UrlCodec::encode(plain, true);

    QVERIFY(!enc.contains(' '));
    QVERIFY(enc.contains(QStringLiteral("%20")));
    QVERIFY(enc.contains(QStringLiteral("%E4%BD%A0")));

    const QString dec = UrlCodec::decode(enc);
    QCOMPARE(dec, plain);
}

void TestUrlCodec::testRecursiveDoubleUnescape() {
    // Single level
    int depth = 0;
    QString r1 = UrlCodec::recursiveDecode(QStringLiteral("%20"), 10, &depth);
    QCOMPARE(r1, QStringLiteral(" "));
    QCOMPARE(depth, 1);

    // Double level: %2520 -> %20 -> ' '
    QString r2 = UrlCodec::recursiveDecode(QStringLiteral("%2520"), 10, &depth);
    QCOMPARE(r2, QStringLiteral(" "));
    QCOMPARE(depth, 2);

    // Double encoded Chinese: %25E4%25BD%25A0 -> %E4%BD%A0 -> 你
    QString rChinese = UrlCodec::recursiveDecode(QStringLiteral("%25E4%25BD%25A0"), 10, &depth);
    QCOMPARE(rChinese, QStringLiteral("你"));
    QCOMPARE(depth, 2);

    // Triple level: %252520 -> %2520 -> %20 -> ' '
    QString r3 = UrlCodec::recursiveDecode(QStringLiteral("%252520"), 10, &depth);
    QCOMPARE(r3, QStringLiteral(" "));
    QCOMPARE(depth, 3);
}

void TestUrlCodec::testGbkPercentDecoding() {
    // "你好世界" in GBK: \xC4\xE3 \xBA\xC3 \xCA\xC0 \xBD\xE7
    const QString gbkPct = QStringLiteral("%C4%E3%BA%C3%CA%C0%BD%E7");
    const QString recovered = UrlCodec::decodeWithCharset(gbkPct, "GB18030");
    QCOMPARE(recovered, QStringLiteral("你好世界"));
    const auto supplementary = QString::fromUcs4(U"\U0001f600");
    QCOMPARE(UrlCodec::decodeWithCharset("%94%39%FC%36", "GB18030"), supplementary);
    QCOMPARE(UrlCodec::decodeWithCharset(supplementary + "%20", "UTF-8"), supplementary + " ");
}

void TestUrlCodec::testQueryParamParsing() {
    const QString urlStr = QStringLiteral("https://example.com:8080/search?q=test&lang=zh_CN#top");
    auto res = UrlCodec::analyze(urlStr);

    QVERIFY(res.success);
    QCOMPARE(res.scheme, QStringLiteral("https"));
    QCOMPARE(res.host, QStringLiteral("example.com"));
    QCOMPARE(res.port, 8080);
    QCOMPARE(res.path, QStringLiteral("/search"));
    QCOMPARE(res.fragment, QStringLiteral("top"));

    QCOMPARE(res.queryParams.size(), 2);
    QCOMPARE(res.queryParams[0].key, QStringLiteral("q"));
    QCOMPARE(res.queryParams[0].value, QStringLiteral("test"));
    QCOMPARE(res.queryParams[1].key, QStringLiteral("lang"));
    QCOMPARE(res.queryParams[1].value, QStringLiteral("zh_CN"));
}

void TestUrlCodec::testStrictUtf8AndPathPlusAndNonUrlAnalysis() {
    // Invalid UTF-8 bytes must return empty string rather than U+FFFD replacement characters.
    const QString gbkPct = QStringLiteral("%C4%E3%BA%C3");
    QVERIFY(UrlCodec::decodeWithCharset(gbkPct, QStringLiteral("UTF-8")).isEmpty());
    QCOMPARE(UrlCodec::decodeWithCharset(gbkPct, QStringLiteral("GB18030")), QStringLiteral("你好"));

    // Literal '+' is preserved when plusAsSpace is false (paths/raw text), and converted when true (queries).
    QCOMPARE(UrlCodec::extractPercentBytes(QStringLiteral("/c++%20guide"), false), QByteArray("/c++ guide"));
    QCOMPARE(UrlCodec::extractPercentBytes(QStringLiteral("a+b"), true), QByteArray("a b"));

    const auto pathRes = UrlCodec::analyze(QStringLiteral("https://example.com/c++%20guide?q=1+2"));
    QVERIFY(pathRes.success);
    QCOMPARE(pathRes.path, QStringLiteral("/c++ guide"));
    QVERIFY(pathRes.utf8Decoded.contains(QStringLiteral("/c++ guide")));

    // Pure percent-encoded non-URL strings must not be mangled into fake http:// URLs.
    const auto nonUrl = UrlCodec::analyze(gbkPct);
    QVERIFY(nonUrl.success);
    QVERIFY(nonUrl.scheme.isEmpty());
    QVERIFY(nonUrl.host.isEmpty());
    QVERIFY(nonUrl.utf8Decoded.isEmpty());
    QCOMPARE(nonUrl.gbkDecoded, QStringLiteral("你好"));
}

void TestUrlCodec::testEdgeCases() {
    // Empty
    QCOMPARE(UrlCodec::decode(""), QString());
    QCOMPARE(UrlCodec::encode(""), QString());

    // Incomplete percent token like %2 or %G5
    const QString malformed = QStringLiteral("test%2and%G5here");
    const QString dec = UrlCodec::decode(malformed);
    QVERIFY(!dec.isEmpty());
}

QTEST_MAIN(TestUrlCodec)
#include "TestUrlCodec.moc"
