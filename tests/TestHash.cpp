#include <QTest>
#include <QTemporaryFile>
#include "HashCalculator.h"
#include "HashTypes.h"

using namespace security;

class TestHash : public QObject {
    Q_OBJECT

private slots:
    void testKnownTextHashes();
    void testEmptyInput();
    void testVerifyMatch();
    void testFileHashing();
};

void TestHash::testKnownTextHashes() {
    const QString text = QStringLiteral("Hello World!");
    const auto res = HashCalculator::calculateText(text);

    QVERIFY(res.success);
    QCOMPARE(res.md5, QStringLiteral("ed076287532e86365e841e92bfc50d8c"));
    QCOMPARE(res.sha1, QStringLiteral("2ef7bde608ce5404e97d5f042f95f89f1c232871"));
    QCOMPARE(res.sha256, QStringLiteral("7f83b1657ff1fc53b92dc18148a1d65dfc2d4b1fa3d677284addd200126d9069"));
    QCOMPARE(res.crc32, QStringLiteral("1c291ca3"));
    QCOMPARE(res.allHashes.size(), 6);
}

void TestHash::testEmptyInput() {
    const auto res = HashCalculator::calculateText("");
    QVERIFY(res.success);
    QCOMPARE(res.dataSize, 0);
    QCOMPARE(res.md5, QStringLiteral("d41d8cd98f00b204e9800998ecf8427e"));
    QCOMPARE(res.sha1, QStringLiteral("da39a3ee5e6b4b0d3255bfef95601890afd80709"));
    QCOMPARE(res.crc32, QStringLiteral("00000000"));
}

void TestHash::testVerifyMatch() {
    const auto res = HashCalculator::calculateText("Hello World!");

    // Case-insensitive & formatting-tolerant match
    QCOMPARE(HashCalculator::verifyMatch(res, "ED:07:62:87:53:2e:86:36:5e:84:1e:92:bf:c5:0d:8c"), QStringLiteral("MD5"));
    QCOMPARE(HashCalculator::verifyMatch(res, "7f83b1657ff1fc53b92dc18148a1d65dfc2d4b1fa3d677284addd200126d9069"), QStringLiteral("SHA-256"));
    QCOMPARE(HashCalculator::verifyMatch(res, "1C291CA3"), QStringLiteral("CRC32"));

    // Mismatch
    QCOMPARE(HashCalculator::verifyMatch(res, "00112233445566778899aabbccddeeff"), QString());
}

void TestHash::testFileHashing() {
    QTemporaryFile tempFile;
    QVERIFY(tempFile.open());
    const QByteArray content = "The quick brown fox jumps over the lazy dog";
    tempFile.write(content);
    tempFile.close();

    const auto fileRes = HashCalculator::calculateFile(tempFile.fileName());
    const auto textRes = HashCalculator::calculateBytes(content);

    QVERIFY(fileRes.success);
    QCOMPARE(fileRes.md5, textRes.md5);
    QCOMPARE(fileRes.sha1, textRes.sha1);
    QCOMPARE(fileRes.sha256, textRes.sha256);
    QCOMPARE(fileRes.crc32, textRes.crc32);
}

QTEST_MAIN(TestHash)
#include "TestHash.moc"
