#include "CaseConverter.h"
#include <QTest>

using namespace case_converter;

class TestCaseConverter : public QObject {
    Q_OBJECT
private slots:
    void testUppercase();
    void testLowercase();
    void testToggleCase();
    void testTitleCase();
    void testSentenceCase();
    void testCamelCase();
    void testPascalCase();
    void testSnakeCase();
    void testKebabCase();
    void testConstantCase();
    void testDotCase();
    void testMultiLineCodeStyle();
    void testAnalyzeStats();
    void testNonBmpAndSurrogatePairs();
    void testEdgeCases();
};

void TestCaseConverter::testUppercase()
{
    QCOMPARE(CaseConverter::toUppercase("hello world"), QString("HELLO WORLD"));
    QCOMPARE(CaseConverter::toUppercase("Hello World 123!"), QString("HELLO WORLD 123!"));
    QCOMPARE(CaseConverter::toUppercase("ALREADY UPPER"), QString("ALREADY UPPER"));
    QCOMPARE(CaseConverter::toUppercase(""), QString(""));
}

void TestCaseConverter::testLowercase()
{
    QCOMPARE(CaseConverter::toLowercase("HELLO WORLD"), QString("hello world"));
    QCOMPARE(CaseConverter::toLowercase("Hello World 123!"), QString("hello world 123!"));
    QCOMPARE(CaseConverter::toLowercase("already lower"), QString("already lower"));
    QCOMPARE(CaseConverter::toLowercase(""), QString(""));
}

void TestCaseConverter::testToggleCase()
{
    QCOMPARE(CaseConverter::toToggleCase("Hello World"), QString("hELLO wORLD"));
    QCOMPARE(CaseConverter::toToggleCase("UPPER lower"), QString("upper LOWER"));
    QCOMPARE(CaseConverter::toToggleCase("123 !?"), QString("123 !?"));

    QString mixed = "Qt6 + C++20 Project";
    QString toggled = CaseConverter::toToggleCase(mixed);
    QCOMPARE(toggled, QString("qT6 + c++20 pROJECT"));
    QCOMPARE(CaseConverter::toToggleCase(toggled), mixed);
}

void TestCaseConverter::testTitleCase()
{
    QCOMPARE(CaseConverter::toTitleCase("hello world"), QString("Hello World"));
    QCOMPARE(CaseConverter::toTitleCase("HELLO WORLD"), QString("Hello World"));
    QCOMPARE(CaseConverter::toTitleCase("hELLO wORLD"), QString("Hello World"));
    QCOMPARE(CaseConverter::toTitleCase("one, two, three!"), QString("One, Two, Three!"));
}

void TestCaseConverter::testSentenceCase()
{
    QCOMPARE(CaseConverter::toSentenceCase("hello world. this is a test! are you ready? yes."),
             QString("Hello world. This is a test! Are you ready? Yes."));
    QCOMPARE(CaseConverter::toSentenceCase("UPPERCASE SENTENCE. ANOTHER ONE."),
             QString("Uppercase sentence. Another one."));
    QCOMPARE(CaseConverter::toSentenceCase("line one\nline two"),
             QString("Line one\nLine two"));
}

void TestCaseConverter::testCamelCase()
{
    QCOMPARE(CaseConverter::toCamelCase("hello world"), QString("helloWorld"));
    QCOMPARE(CaseConverter::toCamelCase("user_profile_id"), QString("userProfileId"));
    QCOMPARE(CaseConverter::toCamelCase("XMLParser"), QString("xmlParser"));
    QCOMPARE(CaseConverter::toCamelCase("get-user-data"), QString("getUserData"));
}

void TestCaseConverter::testPascalCase()
{
    QCOMPARE(CaseConverter::toPascalCase("hello world"), QString("HelloWorld"));
    QCOMPARE(CaseConverter::toPascalCase("user_profile_id"), QString("UserProfileId"));
    QCOMPARE(CaseConverter::toPascalCase("get-user-data"), QString("GetUserData"));
    QCOMPARE(CaseConverter::toPascalCase("myVariableName"), QString("MyVariableName"));
}

void TestCaseConverter::testSnakeCase()
{
    QCOMPARE(CaseConverter::toSnakeCase("hello world"), QString("hello_world"));
    QCOMPARE(CaseConverter::toSnakeCase("myVariableName"), QString("my_variable_name"));
    QCOMPARE(CaseConverter::toSnakeCase("get-user-data"), QString("get_user_data"));
    QCOMPARE(CaseConverter::toSnakeCase("XMLParser"), QString("xml_parser"));
}

void TestCaseConverter::testKebabCase()
{
    QCOMPARE(CaseConverter::toKebabCase("hello world"), QString("hello-world"));
    QCOMPARE(CaseConverter::toKebabCase("myVariableName"), QString("my-variable-name"));
    QCOMPARE(CaseConverter::toKebabCase("user_profile_id"), QString("user-profile-id"));
    QCOMPARE(CaseConverter::toKebabCase("XMLParser"), QString("xml-parser"));
}

void TestCaseConverter::testConstantCase()
{
    QCOMPARE(CaseConverter::toConstantCase("hello world"), QString("HELLO_WORLD"));
    QCOMPARE(CaseConverter::toConstantCase("myVariableName"), QString("MY_VARIABLE_NAME"));
    QCOMPARE(CaseConverter::toConstantCase("user_profile_id"), QString("USER_PROFILE_ID"));
    QCOMPARE(CaseConverter::toConstantCase("get-user-data"), QString("GET_USER_DATA"));
}

void TestCaseConverter::testDotCase()
{
    QCOMPARE(CaseConverter::toDotCase("hello world"), QString("hello.world"));
    QCOMPARE(CaseConverter::toDotCase("user_profile_id"), QString("user.profile.id"));
    QCOMPARE(CaseConverter::toDotCase("myVariableName"), QString("my.variable.name"));
}

void TestCaseConverter::testMultiLineCodeStyle()
{
    QString multi = "user_name\norder_id\nproduct_code";
    QCOMPARE(CaseConverter::toCamelCase(multi), QString("userName\norderId\nproductCode"));
    QCOMPARE(CaseConverter::toPascalCase(multi), QString("UserName\nOrderId\nProductCode"));
    QCOMPARE(CaseConverter::toConstantCase(multi), QString("USER_NAME\nORDER_ID\nPRODUCT_CODE"));
}

void TestCaseConverter::testAnalyzeStats()
{
    QString text = "Hello World 123!\nSecond line.";
    CaseStats stats = CaseConverter::analyze(text);
    QCOMPARE(stats.charCount, 29);
    QCOMPARE(stats.charWithoutSpaces, 25);
    QCOMPARE(stats.wordCount, 5); // "Hello", "World", "123", "Second", "line"
    QCOMPARE(stats.uppercaseCount, 3); // 'H', 'W', 'S'
    QCOMPARE(stats.lowercaseCount, 17); // "ello", "orld", "econd", "line"
    QCOMPARE(stats.digitCount, 3); // '1', '2', '3'
    QCOMPARE(stats.lineCount, 2);
}

void TestCaseConverter::testNonBmpAndSurrogatePairs()
{
    const QString emoji = QString::fromUcs4(U"\U0001F600");

    const QString titleOut = CaseConverter::toTitleCase(emoji + QStringLiteral("hello ") + emoji + QStringLiteral("world"));
    QVERIFY(titleOut.isValidUtf16());
    QCOMPARE(titleOut, emoji + QStringLiteral("Hello ") + emoji + QStringLiteral("World"));

    const QString camelOut = CaseConverter::toCamelCase(QStringLiteral("hello ") + emoji + QStringLiteral("world"));
    QVERIFY(camelOut.isValidUtf16());
    QCOMPARE(camelOut, QStringLiteral("hello") + emoji + QStringLiteral("world"));

    const QString pascalOut = CaseConverter::toPascalCase(emoji + QStringLiteral("hello world"));
    QVERIFY(pascalOut.isValidUtf16());
    QCOMPARE(pascalOut, emoji + QStringLiteral("helloWorld"));

    // Multi-character uppercase expansion (ß -> SS) must not truncate.
    QCOMPARE(CaseConverter::toPascalCase(QStringLiteral("\u00dfeta")), QStringLiteral("SSeta"));
    QCOMPARE(CaseConverter::toCamelCase(QStringLiteral("hello \u00dfeta")), QStringLiteral("helloSSeta"));
    QCOMPARE(CaseConverter::toTitleCase(QStringLiteral("\u00dfeta")), QStringLiteral("SSeta"));
}

void TestCaseConverter::testEdgeCases()
{
    QCOMPARE(CaseConverter::convert("", CaseMode::Uppercase), QString(""));
    QCOMPARE(CaseConverter::convert("", CaseMode::ToggleCase), QString(""));
    QCOMPARE(CaseConverter::convert("123---___", CaseMode::CamelCase), QString("123"));
    QCOMPARE(CaseConverter::convert("中文测试 Test", CaseMode::Uppercase), QString("中文测试 TEST"));
    QCOMPARE(CaseConverter::convert("中文测试 Test", CaseMode::ToggleCase), QString("中文测试 tEST"));
}

QTEST_MAIN(TestCaseConverter)
#include "TestCaseConverter.moc"
