#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QElapsedTimer>
#include "ByteEncodingAnalyzer.h"
#include "RecoveryOperation.h"
using namespace mojibake;
namespace {
class TestFileRecovery : public QObject {
    Q_OBJECT
private slots:
    void unicodeBytes();
    void byteAnalysis();
    void damagedAndBinary();
    void saveSafety();
    void mixedLineEncodings();
    void performance();
};
void TestFileRecovery::unicodeBytes() {
    const QString leadingBom = QString(QChar(0xfeff)) + "A";
    for (auto e : {Encoding::Utf8, Encoding::Utf16LE, Encoding::Utf16BE, Encoding::Utf32LE, Encoding::Utf32BE}) {
        const auto content = EncodingConverter::encode(leadingBom, e); QVERIFY(content);
        QCOMPARE(*EncodingConverter::decode(*content, e), leadingBom);
        const auto fileBytes = ByteEncodingAnalyzer::bom(e) + *content;
        const auto result = ByteEncodingAnalyzer::analyze(fileBytes);
        QVERIFY(!result.candidates.isEmpty()); QCOMPARE(result.candidates.first().text, leadingBom);
        QCOMPARE(*RecoveryOperation::output(result.candidates.first().text, e, true, Newlines::Preserve), fileBytes);
    }
    const QString text = "你好";
    for (const auto& [encoding, hex] : {std::pair{Encoding::Utf16LE, "604f7d59"}, std::pair{Encoding::Utf16BE, "4f60597d"},
                                       std::pair{Encoding::Utf32LE, "604f00007d590000"}, std::pair{Encoding::Utf32BE, "00004f600000597d"}}) {
        const auto bytes = EncodingConverter::encode(text, encoding); QVERIFY(bytes);
        QCOMPARE(*bytes, QByteArray::fromHex(hex));
        QCOMPARE(*EncodingConverter::decode(*bytes, encoding), text);
        const auto result = ByteEncodingAnalyzer::analyze(ByteEncodingAnalyzer::bom(encoding) + *bytes);
        QCOMPARE(result.bomEncoding, std::optional(encoding));
        QVERIFY(!result.candidates.isEmpty()); QCOMPARE(result.candidates.first().text, text);
        QCOMPARE(result.candidates.first().encoding, encoding);
    }
    QVERIFY(!EncodingConverter::decode(QByteArray::fromHex("00d8"), Encoding::Utf16LE));
    QVERIFY(!EncodingConverter::decode(QByteArray::fromHex("41"), Encoding::Utf16LE));
    QVERIFY(!EncodingConverter::decode(QByteArray::fromHex("00d80000"), Encoding::Utf32LE));
    QVERIFY(!EncodingConverter::decode(QByteArray::fromHex("00001100"), Encoding::Utf32LE));
    QVERIFY(!EncodingConverter::decode(QByteArray::fromHex("000000"), Encoding::Utf32BE));
    QCOMPARE(*EncodingConverter::decode(*EncodingConverter::encode("😀", Encoding::Utf16LE), Encoding::Utf16LE), QString("😀"));
}
void TestFileRecovery::byteAnalysis() {
    for (auto e : EncodingConverter::supported()) {
        const auto bytes = EncodingConverter::encode("text\r\nline\rnext\n", e); QVERIFY(bytes);
        const auto result = ByteEncodingAnalyzer::analyze(*bytes, e);
        QVERIFY(!result.candidates.isEmpty()); QCOMPARE(result.candidates.first().text, QString("text\r\nline\rnext\n"));
    }
    const auto utf8 = ByteEncodingAnalyzer::analyze(QString("正常中文 😀").toUtf8());
    QCOMPARE(utf8.candidates.first().text, QString("正常中文 😀")); QCOMPARE(utf8.candidates.first().encoding, Encoding::Utf8);
    const auto ascii = ByteEncodingAnalyzer::analyze("plain ASCII");
    QVERIFY(ascii.candidates.first().aliases.size() > 1);
    const auto gbk = ByteEncodingAnalyzer::analyze(*EncodingConverter::encode("你好世界", Encoding::Gbk), Encoding::Gbk);
    QCOMPARE(gbk.candidates.first().text, QString("你好世界"));
    const auto savedMojibake = ByteEncodingAnalyzer::analyze(QString("浣犲ソ").toUtf8());
    QCOMPARE(savedMojibake.candidates.first().text, QString("你好"));
    QCOMPARE(savedMojibake.candidates.first().encoding, Encoding::Utf8);
    QVERIFY(!savedMojibake.candidates.first().repairPath.isEmpty());
    // UTF-8 read as Latin-1 and saved again: bytes 0x80-0x9f became C1 controls,
    // which a UTF-8 reading must accept as text to repair rather than skip.
    const QString chinese = "继承和发扬中华优秀传统文化，坚定文化自信。";
    const auto latin1 = *EncodingConverter::decode(chinese.toUtf8(), Encoding::Latin1);
    QVERIFY(std::ranges::any_of(latin1, [](const QChar c) { return c.unicode() >= 0x80 && c.unicode() < 0xa0; }));
    const auto savedLatin1 = ByteEncodingAnalyzer::analyze(latin1.toUtf8());
    QVERIFY(!savedLatin1.candidates.isEmpty());
    QCOMPARE(savedLatin1.candidates.first().text, chinese);
    QCOMPARE(savedLatin1.candidates.first().encoding, Encoding::Utf8);
    const auto noBom = ByteEncodingAnalyzer::analyze(*EncodingConverter::encode("Hello\n世界", Encoding::Utf16LE));
    QVERIFY(!noBom.candidates.isEmpty());
    QCOMPARE(noBom.candidates.first().text, QString("Hello\n世界"));
    const auto empty = ByteEncodingAnalyzer::analyze(""); QVERIFY(!empty.candidates.isEmpty()); QVERIFY(empty.candidates.first().text.isEmpty());
}
void TestFileRecovery::damagedAndBinary() {
    QVERIFY(ByteEncodingAnalyzer::analyze(QByteArray::fromHex("efbbbfe4bd")).invalidBom);
    QVERIFY(ByteEncodingAnalyzer::analyze(QByteArray::fromHex("fffe000041")).invalidBom);
    QVERIFY(ByteEncodingAnalyzer::analyze(QByteArray::fromHex("89504e470d0a1a0a000000")).probablyBinary);
    QVERIFY(ByteEncodingAnalyzer::analyze(QByteArray(64, '\0')).probablyBinary);
    QVERIFY(ByteEncodingAnalyzer::analyze("MZ is also valid text.").candidates.size() > 0);
    QCOMPARE(ByteEncodingAnalyzer::analyze(QString("正常文本�").toUtf8()).candidates.first().text, QString("正常文本�"));
    const auto cancel = std::make_shared<std::atomic_bool>(true);
    QVERIFY(ByteEncodingAnalyzer::analyze("text", {}, cancel).cancelled);
    QVERIFY(ByteEncodingAnalyzer::analyze(QByteArray(ByteEncodingAnalyzer::MaxFileBytes + 1, 'a')).tooLarge);
    QVERIFY(ByteEncodingAnalyzer::analyze(QByteArray::fromHex("fffe604f"), Encoding::Utf8).invalidBom);
}
void TestFileRecovery::saveSafety() {
    const QTemporaryDir dir; const auto source = dir.filePath("source.txt"), destination = dir.filePath("copy.txt");
    const QByteArray original = QString("你好\r\nNBSP \rthird\n").toUtf8();
    { QFile f(source); QVERIFY(f.open(QIODevice::WriteOnly)); QCOMPARE(f.write(original), original.size()); }
    const auto snapshot = ByteEncodingAnalyzer::load(source);
    QVERIFY(!snapshot.candidates.isEmpty());
    QCOMPARE(snapshot.candidates.first().text.toUtf8(), original);
    QVERIFY(RecoveryOperation::saveCopy(snapshot, 0, destination, Encoding::Utf16LE, true, Newlines::Preserve).success);
    { QFile f(destination); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), ByteEncodingAnalyzer::bom(Encoding::Utf16LE) + *EncodingConverter::encode(QString::fromUtf8(original), Encoding::Utf16LE)); }
    QVERIFY(!RecoveryOperation::saveCopy(snapshot, 0, destination, Encoding::Utf8, false, Newlines::LF).success);
    QVERIFY(!RecoveryOperation::saveCopy(snapshot, 0, source, Encoding::Utf8, false, Newlines::LF).success);
    { QFile f(source); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), original); }
    const auto impossible = dir.filePath("cannot-latin1.txt");
    QVERIFY(!RecoveryOperation::saveCopy(snapshot, 0, impossible, Encoding::Latin1, false, Newlines::Preserve).success);
    QVERIFY(!QFile::exists(impossible));
    QCOMPARE(*RecoveryOperation::output("a\r\nb\rc\n", Encoding::Utf8, false, Newlines::LF), QByteArray("a\nb\nc\n"));
    QCOMPARE(*RecoveryOperation::output("a\r\nb\rc\n", Encoding::Utf8, false, Newlines::CRLF), QByteArray("a\r\nb\r\nc\r\n"));
    { QFile f(source); QVERIFY(f.open(QIODevice::Append)); f.write("changed"); }
    const auto stale = dir.filePath("stale.txt");
    QVERIFY(!RecoveryOperation::saveCopy(snapshot, 0, stale, Encoding::Utf8, false, Newlines::Preserve).success);
    QVERIFY(!QFile::exists(stale));
}
void TestFileRecovery::mixedLineEncodings() {
    // Half UTF-8 + half GBK source/log file (CRLF & LF preserved).
    const QString line1 = QString::fromUtf8("// 这是 UTF-8 编写的模块头注释，用于检验混合编码识别。\r\n");
    const QString line2 = QString::fromUtf8("int compute(int x) { return x * 2; }\r\n");
    const QString line3 = QString::fromUtf8("// 这是旧工具以 GBK 写入的补充说明文字。\n");
    const auto gbkLine3 = EncodingConverter::encode(line3, Encoding::Gbk);
    QVERIFY(gbkLine3);
    const QByteArray mixedUtf8Gbk = line1.toUtf8() + line2.toUtf8() + *gbkLine3;
    const auto res1 = ByteEncodingAnalyzer::analyze(mixedUtf8Gbk);
    QVERIFY(!res1.probablyBinary);
    QVERIFY(!res1.candidates.isEmpty());
    QCOMPARE(res1.candidates.first().text, line1 + line2 + line3);
    QVERIFY(res1.candidates.first().mixedEncodings);
    QVERIFY(!res1.candidates.first().reversible);
    QVERIFY(res1.candidates.first().mixedEncodingList.contains(Encoding::Utf8));
    QVERIFY(res1.candidates.first().mixedEncodingList.contains(Encoding::Gbk));

    // Half UTF-8 + half Shift-JIS log file.
    const QString jpLine = QString::fromUtf8("日本語のログ出力テストです。\n");
    const auto sjisLine = EncodingConverter::encode(jpLine, Encoding::ShiftJis);
    QVERIFY(sjisLine);
    const QByteArray mixedUtf8Sjis = line1.toUtf8() + *sjisLine;
    const auto res2 = ByteEncodingAnalyzer::analyze(mixedUtf8Sjis);
    QVERIFY(!res2.candidates.isEmpty());
    QCOMPARE(res2.candidates.first().text, line1 + jpLine);
    QVERIFY(res2.candidates.first().mixedEncodings);
    QVERIFY(res2.candidates.first().mixedEncodingList.contains(Encoding::Utf8));
    QVERIFY(res2.candidates.first().mixedEncodingList.contains(Encoding::ShiftJis));

    // Mid-line UTF-8 <-> GBK transition (both u+g and g+u, CRLF).
    const QString midUtf8 = QString::fromUtf8("前半句采用标准编码存储，");
    const QString midGbk = QString::fromUtf8("后半句被旧工具以国标字节拼接。\r\n");
    const auto midGbkBytes = EncodingConverter::encode(midGbk, Encoding::Gbk);
    QVERIFY(midGbkBytes);
    const QString gFirst = QString::fromUtf8("先国标编码，");
    const QString uSecond = QString::fromUtf8("后标准编码。\r\n");
    const auto gFirstBytes = EncodingConverter::encode(gFirst, Encoding::Gbk);
    QVERIFY(gFirstBytes);
    const QByteArray midMixed = line1.toUtf8() + midUtf8.toUtf8() + *midGbkBytes + *gFirstBytes + uSecond.toUtf8() + *gbkLine3;
    const auto resMid = ByteEncodingAnalyzer::analyze(midMixed);
    QVERIFY2(!resMid.candidates.isEmpty(), "Mid-line mixed UTF-8 + GBK should not be refused as binary");
    QCOMPARE(resMid.candidates.first().text, line1 + midUtf8 + midGbk + gFirst + uSecond + line3);
    QVERIFY(resMid.candidates.first().mixedEncodings);

    // Pure single-encoding file must NOT trigger mixed decoding.
    const QString singleGbkText = QString::fromUtf8("第一行中文内容。\n第二行中文内容。\n");
    const auto singleGbk = ByteEncodingAnalyzer::analyze(*EncodingConverter::encode(singleGbkText, Encoding::Gbk));
    QVERIFY(!singleGbk.candidates.isEmpty());
    QCOMPARE(singleGbk.candidates.first().text, singleGbkText);
    QVERIFY(!singleGbk.candidates.first().mixedEncodings);
    QVERIFY(singleGbk.candidates.first().reversible);
}
void TestFileRecovery::performance() {
    for (int size : {1024, 100 * 1024, 1024 * 1024, 10 * 1024 * 1024}) {
        QElapsedTimer timer; timer.start();
        const auto result = ByteEncodingAnalyzer::analyze(QByteArray(size, 'a'));
        QVERIFY(!result.candidates.isEmpty()); QCOMPARE(result.candidates.first().text.size(), size);
        QVERIFY(result.candidates.size() <= 5);
        qInfo() << "file bytes" << size << "ms" << timer.elapsed();
    }
}
}  // namespace
QTEST_GUILESS_MAIN(TestFileRecovery)
#include "TestFileRecovery.moc"
