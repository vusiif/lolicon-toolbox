#include "RegexEngine.h"
#include <QTest>

using namespace regex_tool;

class TestRegex : public QObject {
    Q_OBJECT
private slots:
    void testBasicMatch();
    void testCaptureGroups();
    void testReplacement();
    void testPatternOptions();
    void testInvalidRegex();
    void testBlockBuilder();
    void testBetweenDelimiters();
    void testPrefixNumberSuffix();
    void testExplainer();
    void testExplainerLiteralProgress();
    void testExplainerNestedAndEscaped();
    void testMatchCap();
    void testRangeNormalization();
    void testBuiltinTemplates();
};

void TestRegex::testBasicMatch()
{
    QString pattern = "\\d+";
    QString text = "Order 1001 was completed in 42 seconds.";
    RegexResult res = RegexEngine::test(pattern, text);

    QVERIFY(res.isValid);
    QCOMPARE(res.matchCount, 2);
    QCOMPARE(res.matches[0].value, QString("1001"));
    QCOMPARE(res.matches[0].start, 6);
    QCOMPARE(res.matches[0].length, 4);
    QCOMPARE(res.matches[1].value, QString("42"));
}

void TestRegex::testCaptureGroups()
{
    QString pattern = "([a-zA-Z0-9._%+-]+)@([a-zA-Z0-9.-]+\\.[a-zA-Z]{2,})";
    QString text = "Contact us at support@example.com for help.";
    RegexResult res = RegexEngine::test(pattern, text);

    QVERIFY(res.isValid);
    QCOMPARE(res.matchCount, 1);
    QCOMPARE(res.matches[0].groups.size(), 2);
    QCOMPARE(res.matches[0].groups[0], QString("support"));
    QCOMPARE(res.matches[0].groups[1], QString("example.com"));
}

void TestRegex::testReplacement()
{
    QString pattern = "\\d+";
    QString text = "Item 1, Item 2, Item 3";
    QString replacement = "#";
    RegexResult res = RegexEngine::test(pattern, text, replacement);

    QVERIFY(res.isValid);
    QCOMPARE(res.replacedText, QString("Item #, Item #, Item #"));

    // Groups are written $1 on the page (and in its default sample); $$ is a literal $.
    const QString phone = "Office: 010-88888888";
    const QString groups = "\\b(?<area>\\d{3,4})-(?<num>\\d{7,8})\\b";
    QCOMPARE(RegexEngine::test(groups, phone, "[$1] $2").replacedText, QString("Office: [010] 88888888"));
    QCOMPARE(RegexEngine::test(groups, phone, "$$1").replacedText, QString("Office: $1"));
    QCOMPARE(RegexEngine::test(groups, phone, "\\2").replacedText, QString("Office: 88888888"));

    // Zero matches with empty replacement must preserve original text
    const RegexResult noMatch = RegexEngine::test(QStringLiteral("zzz"), QStringLiteral("unchanged text"), QString());
    QVERIFY(noMatch.isValid);
    QCOMPARE(noMatch.matchCount, 0);
    QCOMPARE(noMatch.replacedText, QStringLiteral("unchanged text"));

    // Two-digit capture groups ($10), $0 full match, and $$ escaping
    const QString tenGroupPattern = QStringLiteral("(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)");
    QCOMPARE(RegexEngine::test(tenGroupPattern, QStringLiteral("abcdefghij"), QStringLiteral("$10-$1-$0-$$10")).replacedText,
             QStringLiteral("j-a-abcdefghij-$10"));

    // Bounded replacement matches kMaxMatches cap (5000) without unbounded second scan
    const QString many(6000, u'a');
    const RegexResult capped = RegexEngine::test(QStringLiteral("a"), many, QStringLiteral("b"));
    QCOMPARE(capped.matchCount, 5000);
    QCOMPARE(capped.replacedText.size(), 6000);
    QCOMPARE(capped.replacedText.count(u'b'), 5000);
    QCOMPARE(capped.replacedText.count(u'a'), 1000);
}

void TestRegex::testPatternOptions()
{
    // Case insensitive test
    QString pattern = "hello";
    QString text = "HELLO world";
    RegexResult resSensitive = RegexEngine::test(pattern, text, "", false);
    QCOMPARE(resSensitive.matchCount, 0);

    RegexResult resInsensitive = RegexEngine::test(pattern, text, "", true);
    QCOMPARE(resInsensitive.matchCount, 1);

    // Multiline test
    QString mlPattern = "^second";
    QString mlText = "first line\nsecond line";
    RegexResult resNoMl = RegexEngine::test(mlPattern, mlText, "", false, false);
    QCOMPARE(resNoMl.matchCount, 0);

    RegexResult resMl = RegexEngine::test(mlPattern, mlText, "", false, true);
    QCOMPARE(resMl.matchCount, 1);
}

void TestRegex::testInvalidRegex()
{
    QString pattern = "[a-z"; // unclosed character class
    RegexResult res = RegexEngine::test(pattern, "sample text");
    QVERIFY(!res.isValid);
    QVERIFY(!res.errorString.isEmpty());
    QVERIFY(res.errorOffset >= 0);
}

void TestRegex::testBlockBuilder()
{
    QList<RegexBlock> blocks;

    // Block 1: letters (1 or more)
    RegexBlock b1;
    b1.type = BlockType::Letters;
    b1.quantifier = QuantifierType::OneOrMore;
    blocks.append(b1);

    // Block 2: digits (exactly 4)
    RegexBlock b2;
    b2.type = BlockType::Digits;
    b2.quantifier = QuantifierType::ExactCount;
    b2.minCount = 4;
    blocks.append(b2);

    QString pattern = RegexEngine::buildFromBlocks(blocks, true, true);
    QCOMPARE(pattern, QString("^[a-zA-Z]+\\d{4}$"));

    RegexResult resMatch = RegexEngine::test(pattern, "USER2026");
    QCOMPARE(resMatch.matchCount, 1);

    RegexResult resFail = RegexEngine::test(pattern, "USER202");
    QCOMPARE(resFail.matchCount, 0);
}

void TestRegex::testBetweenDelimiters()
{
    // Excluding delimiters
    QString patternExclude = RegexEngine::buildBetweenDelimiter("【", "】", false);
    QString text = "公告：请查看【核心配置项】以继续。";
    RegexResult resExclude = RegexEngine::test(patternExclude, text);

    QVERIFY(resExclude.isValid);
    QCOMPARE(resExclude.matchCount, 1);
    QCOMPARE(resExclude.matches[0].value, QString("核心配置项"));

    // Including delimiters
    QString patternInclude = RegexEngine::buildBetweenDelimiter("【", "】", true);
    RegexResult resInclude = RegexEngine::test(patternInclude, text);
    QCOMPARE(resInclude.matchCount, 1);
    QCOMPARE(resInclude.matches[0].value, QString("【核心配置项】"));
    QCOMPARE(resInclude.matches[0].groups[0], QString("核心配置项"));
}

void TestRegex::testPrefixNumberSuffix()
{
    QString pattern = RegexEngine::buildPrefixNumberSuffix("LOG-", 4, 6, ".txt");
    QCOMPARE(pattern, QString("LOG\\-\\d{4,6}\\.txt"));

    RegexResult res1 = RegexEngine::test(pattern, "File: LOG-12345.txt");
    QCOMPARE(res1.matchCount, 1);

    RegexResult res2 = RegexEngine::test(pattern, "File: LOG-12.txt");
    QCOMPARE(res2.matchCount, 0);
}

void TestRegex::testExplainer()
{
    QString pattern = "^\\d{3}-[a-zA-Z]+$";
    QList<RegexExplanationItem> items = RegexEngine::explain(pattern);

    QVERIFY(!items.isEmpty());
    bool foundCaret = false;
    bool foundDigit = false;
    bool foundDollar = false;

    for (const auto& item : items) {
        if (item.token == "^") foundCaret = true;
        if (item.token == "\\d") foundDigit = true;
        if (item.token == "$") foundDollar = true;
    }

    QVERIFY(foundCaret);
    QVERIFY(foundDigit);
    QVERIFY(foundDollar);

    QString complexPattern = "(?<orderId>\\d{2,4}?)\\x{4e00}";
    QList<RegexExplanationItem> complexItems = RegexEngine::explain(complexPattern);
    bool foundNamedGroup = false;
    bool foundUnicode = false;
    for (const auto& item : complexItems) {
        if (item.explanation.contains("Named capture group") || item.explanation.contains("命名捕获组")) foundNamedGroup = true;
        if (item.explanation.contains("Unicode")) foundUnicode = true;
    }
    QVERIFY(foundNamedGroup);
    QVERIFY(foundUnicode);
}

void TestRegex::testExplainerLiteralProgress()
{
    for (const QString& pattern : {QStringLiteral("a]"), QStringLiteral("["), QStringLiteral("\\")}) {
        QString parsed;
        for (const auto& item : RegexEngine::explain(pattern)) {
            QVERIFY(!item.token.isEmpty());
            parsed += item.token;
        }
        QCOMPARE(parsed, pattern);
    }
}

void TestRegex::testExplainerNestedAndEscaped()
{
    const QString parenPattern = QStringLiteral("(?<=[(（]).*?(?=[)）])");
    const auto items = RegexEngine::explain(parenPattern);
    QCOMPARE(items.size(), 4);
    QCOMPARE(items[0].token, QStringLiteral("(?<=[(（])"));
    QCOMPARE(items[1].token, QStringLiteral("."));
    QCOMPARE(items[2].token, QStringLiteral("*?"));
    QCOMPARE(items[3].token, QStringLiteral("(?=[)）])"));

    for (const QString& pat : {
             QStringLiteral("(?=a\\)b)"),
             QStringLiteral("[a\\]b]"),
             QStringLiteral("[]a]"),
             QStringLiteral("(?:a(b)c)")
         }) {
        const auto explained = RegexEngine::explain(pat);
        QCOMPARE(explained.size(), 1);
        QCOMPARE(explained[0].token, pat);
    }
}

void TestRegex::testMatchCap()
{
    const QString text(6000, u'a');
    const RegexResult res = RegexEngine::test(QStringLiteral("a"), text);
    QVERIFY(res.isValid);
    QCOMPARE(res.matches.size(), 5000);
    QCOMPARE(res.matchCount, 5000);
}

void TestRegex::testRangeNormalization()
{
    RegexBlock block;
    block.type = BlockType::Digits;
    block.quantifier = QuantifierType::RangeCount;
    block.minCount = 5;
    block.maxCount = 2;
    QCOMPARE(RegexEngine::buildFromBlocks({block}), QStringLiteral("\\d{2,5}"));
    QCOMPARE(RegexEngine::buildPrefixNumberSuffix("ID-", 8, 3, ".log"), QStringLiteral("ID\\-\\d{3,8}\\.log"));
}

void TestRegex::testBuiltinTemplates()
{
    QList<RegexTemplate> templates = RegexEngine::getBuiltinTemplates();
    QVERIFY(!templates.isEmpty());

    for (const RegexTemplate& tmpl : templates) {
        QRegularExpression re(tmpl.pattern);
        QVERIFY2(re.isValid(), qPrintable(QString("Template '%1' has invalid pattern: %2").arg(tmpl.name, tmpl.pattern)));
    }
}

QTEST_MAIN(TestRegex)
#include "TestRegex.moc"
