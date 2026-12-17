#include "DelimiterEngine.h"
#include <QTest>

using namespace delimiter_tool;

class TestDelimiter : public QObject {
    Q_OBJECT
private slots:
    void testBalancedCodeBrackets();
    void testUnclosedBrackets();
    void testExtraCloser();
    void testMismatchedCloser();
    void testStringQuotesAndEscapes();
    void testEnglishContractions();
    void testChinesePunctuation();
    void testAutoClose();
    void testStats();
    void testOptionsToggle();
    void testAngleBrackets();
    void testSingleQuoteFollowedByLetter();
    void testAutoCloseMismatchedInner();
};

void TestDelimiter::testBalancedCodeBrackets()
{
    QString code = "int main() {\n    int arr[10] = {1, 2, 3};\n    if (arr[0] < 5) { return 0; }\n}";
    DelimiterCheckResult res = DelimiterEngine::analyze(code);

    QVERIFY(res.isBalanced);
    QVERIFY(res.issues.isEmpty());
}

void TestDelimiter::testUnclosedBrackets()
{
    QString code = "void test() {\n    int a = (1 + 2;\n}";
    DelimiterCheckResult res = DelimiterEngine::analyze(code);

    QVERIFY(!res.isBalanced);
    QVERIFY(!res.issues.isEmpty());

    bool foundUnclosedParen = false;
    for (const auto& issue : res.issues) {
        if (issue.type == DelimiterIssueType::Unclosed && issue.foundChar == "(") {
            foundUnclosedParen = true;
            QCOMPARE(issue.line, 2);
        }
    }
    QVERIFY(foundUnclosedParen);
}

void TestDelimiter::testExtraCloser()
{
    QString code = "int a = 10; }\nreturn a;";
    DelimiterCheckResult res = DelimiterEngine::analyze(code);

    QVERIFY(!res.isBalanced);
    QVERIFY(!res.issues.isEmpty());
    QCOMPARE(res.issues[0].type, DelimiterIssueType::ExtraCloser);
    QCOMPARE(res.issues[0].foundChar, QString("}"));
    QCOMPARE(res.issues[0].line, 1);
}

void TestDelimiter::testMismatchedCloser()
{
    QString code = "int a = (10 + 20];";
    DelimiterCheckResult res = DelimiterEngine::analyze(code);

    QVERIFY(!res.isBalanced);
    QVERIFY(!res.issues.isEmpty());
    QCOMPARE(res.issues[0].type, DelimiterIssueType::Mismatched);
    QCOMPARE(res.issues[0].foundChar, QString("]"));
    QCOMPARE(res.issues[0].expectedChar, QString(")"));
}

void TestDelimiter::testStringQuotesAndEscapes()
{
    QString code = "const char* s = \"Hello (world) [bracket] \\\"still in string\\\"\";";
    DelimiterCheckResult res = DelimiterEngine::analyze(code);

    QVERIFY(res.isBalanced);
    QVERIFY(res.issues.isEmpty());
}

void TestDelimiter::testEnglishContractions()
{
    QString text = "Don't stop, it's totally fine and we'll be okay.";
    DelimiterCheckResult res = DelimiterEngine::analyze(text);

    QVERIFY(res.isBalanced);
    QVERIFY(res.issues.isEmpty());
}

void TestDelimiter::testChinesePunctuation()
{
    QString text = "推荐阅读《C++ Primer》（第5版）：“好书”与「经典」。";
    DelimiterCheckResult res = DelimiterEngine::analyze(text);

    QVERIFY(res.isBalanced);
    QVERIFY(res.issues.isEmpty());

    QString broken = "这里遗漏了书名号闭合《深入浅出设计模式，继续阅读。";
    DelimiterCheckResult resBroken = DelimiterEngine::analyze(broken);
    QVERIFY(!resBroken.isBalanced);
    QCOMPARE(resBroken.issues[0].foundChar, QString("《"));
}

void TestDelimiter::testAutoClose()
{
    QString incomplete = "const data = { items: [ (1 + 2";
    QString closed = DelimiterEngine::autoClose(incomplete);
    QCOMPARE(closed, QString("const data = { items: [ (1 + 2)]}"));

    // Verify the auto-closed text is balanced
    DelimiterCheckResult res = DelimiterEngine::analyze(closed);
    QVERIFY(res.isBalanced);
}

void TestDelimiter::testStats()
{
    QString text = "{ () () [] }";
    DelimiterCheckResult res = DelimiterEngine::analyze(text);

    QVERIFY(res.isBalanced);
    bool foundParen = false;
    bool foundBrace = false;
    for (const auto& stat : res.stats) {
        if (stat.opener == "(") {
            foundParen = true;
            QCOMPARE(stat.openCount, 2);
            QCOMPARE(stat.closeCount, 2);
            QCOMPARE(stat.balance, 0);
        }
        if (stat.opener == "{") {
            foundBrace = true;
            QCOMPARE(stat.openCount, 1);
            QCOMPARE(stat.closeCount, 1);
            QCOMPARE(stat.balance, 0);
        }
    }
    QVERIFY(foundParen);
    QVERIFY(foundBrace);
}

void TestDelimiter::testOptionsToggle()
{
    QString text = "“测试中文引号未闭合";
    DelimiterCheckOptions opts;
    opts.checkChinese = false;
    DelimiterCheckResult res = DelimiterEngine::analyze(text, opts);

    // With checkChinese disabled, it should report balanced
    QVERIFY(res.isBalanced);
}

void TestDelimiter::testAngleBrackets()
{
    QString cppType = "std::vector<std::pair<int, int> vec;"; // missing one '>'
    DelimiterCheckOptions opts;
    opts.checkAngleBrackets = true;
    DelimiterCheckResult res = DelimiterEngine::analyze(cppType, opts);

    QVERIFY(!res.isBalanced);
    QVERIFY(!res.issues.isEmpty());
    QCOMPARE(res.issues.first().type, DelimiterIssueType::Unclosed);
    QCOMPARE(res.issues.first().foundChar, QString("<"));
}

void TestDelimiter::testSingleQuoteFollowedByLetter()
{
    for (const QString& sample : {QStringLiteral("'a'b"), QStringLiteral("'foo's")}) {
        const DelimiterCheckResult res = DelimiterEngine::analyze(sample);
        QVERIFY2(res.isBalanced, qPrintable(sample));
        QVERIFY(res.issues.isEmpty());
        QCOMPARE(DelimiterEngine::autoClose(sample), sample);
    }
}

void TestDelimiter::testAutoCloseMismatchedInner()
{
    const QString fixed = DelimiterEngine::autoClose(QStringLiteral("([)"));
    QCOMPARE(fixed, QStringLiteral("([])"));
    QVERIFY(DelimiterEngine::analyze(fixed).isBalanced);

    const QString nested = DelimiterEngine::autoClose(QStringLiteral("{([)"));
    QCOMPARE(nested, QStringLiteral("{([])}"));
    QVERIFY(DelimiterEngine::analyze(nested).isBalanced);
}

QTEST_MAIN(TestDelimiter)
#include "TestDelimiter.moc"
