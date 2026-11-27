#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QBuffer>
#include <QDir>

#include "VaultCore.h"
#include "VaultTypes.h"

using namespace vault;

class TestVault : public QObject {
    Q_OBJECT

private slots:
    void testPasswordStrength();
    void testGenerateStrongPassword();
    void testEncryptDecryptBytesRoundTrip();
    void testInspectHeader();
    void testWrongPasswordRejection();
    void testHeaderTamperDetection();
    void testPayloadTamperDetection();
    void testFileEncryptionRoundTrip();
    void testRejectsNonPortableFilename();
};

void TestVault::testPasswordStrength() {
    int sWeak = VaultCore::evaluatePasswordStrength("12345");
    QVERIFY(sWeak <= 1);

    int sFair = VaultCore::evaluatePasswordStrength("Password1");
    QVERIFY(sFair >= 1);

    int sGood = VaultCore::evaluatePasswordStrength("ComplexP@ssw0rd");
    QVERIFY(sGood >= 2);

    int sStrong = VaultCore::evaluatePasswordStrength("X9#mK$2vL@qW8!zP14");
    QVERIFY(sStrong >= 3);
}

void TestVault::testGenerateStrongPassword() {
    QString p1 = VaultCore::generateStrongPassword(16);
    QCOMPARE(p1.length(), 16);

    int s = VaultCore::evaluatePasswordStrength(p1);
    QVERIFY(s >= 2);

    QString p2 = VaultCore::generateStrongPassword(24);
    QCOMPARE(p2.length(), 24);
    QVERIFY(p1 != p2);
}

void TestVault::testEncryptDecryptBytesRoundTrip() {
    const QByteArray plain = "Hello, RePix secure cross-platform container AES-256-GCM!";
    const QString password = "TestPassword#2026_Secure";
    const QString filename = "sample_document.pdf";

    QByteArray rpxData = VaultCore::encryptBytes(plain, filename, password);
    QVERIFY(!rpxData.isEmpty());
    QVERIFY(rpxData.startsWith("RPX1"));

    QByteArray outPlain;
    auto decRes = VaultCore::decryptBytes(rpxData, password, outPlain);
    QVERIFY2(decRes.success, qPrintable(decRes.errorMessage));
    QCOMPARE(outPlain, plain);
    QCOMPARE(decRes.originalFilename, filename);
    QCOMPARE(decRes.processedBytes, static_cast<qint64>(plain.size()));
}

void TestVault::testInspectHeader() {
    const QByteArray plain = "Testing inspectHeader function";
    const QString password = "Key123!@#456";
    const QString filename = "my_archive.zip";

    QByteArray rpxData = VaultCore::encryptBytes(plain, filename, password);
    QVERIFY(!rpxData.isEmpty());

    QBuffer buf(&rpxData);
    QVERIFY(buf.open(QIODevice::ReadOnly));
    auto header = VaultCore::inspectHeader(buf);
    QVERIFY2(header.valid, qPrintable(header.errorMessage));
    QCOMPARE(header.version, RPX_VERSION_2);
    QCOMPARE(header.iterations, PBKDF2_ITERATIONS_V2);
    QCOMPARE(header.originalFilename, filename);
    QCOMPARE(header.plainLength, static_cast<qint64>(plain.size()));
    QCOMPARE(header.salt.size(), SALT_SIZE);
    QCOMPARE(header.iv.size(), IV_SIZE);
}

void TestVault::testWrongPasswordRejection() {
    const QByteArray plain = "Confidential classified document content.";
    const QString correctPass = "CorrectPassword#999";
    const QString wrongPass = "IncorrectPassword#000";

    QByteArray rpxData = VaultCore::encryptBytes(plain, "doc.txt", correctPass);
    QVERIFY(!rpxData.isEmpty());

    QByteArray outPlain;
    auto decRes = VaultCore::decryptBytes(rpxData, wrongPass, outPlain);
    QVERIFY(!decRes.success);
    QVERIFY(outPlain.isEmpty());
    QVERIFY(!decRes.errorMessage.isEmpty());
}

void TestVault::testHeaderTamperDetection() {
    const QByteArray plain = "Tamper detection test with AES-256-GCM AAD verification.";
    const QString password = "SuperSecretPassword123!";
    const QString filename = "data.bin";

    QByteArray rpxData = VaultCore::encryptBytes(plain, filename, password);
    QVERIFY(!rpxData.isEmpty());

    // Tamper with a byte inside the header (which is included in AAD)
    // Byte 4 is version
    QByteArray tampered = rpxData;
    tampered[4] = 0x01; // Change version 2 to version 1

    QByteArray outPlain;
    auto decRes = VaultCore::decryptBytes(tampered, password, outPlain);
    QVERIFY(!decRes.success);
    QVERIFY(outPlain.isEmpty());
}

void TestVault::testPayloadTamperDetection() {
    const QByteArray plain = "Testing ciphertext and tag integrity verification.";
    const QString password = "PasswordVerifyIntegrity#888";

    QByteArray rpxData = VaultCore::encryptBytes(plain, "integrity.dat", password);
    QVERIFY(!rpxData.isEmpty());

    // Tamper with the last byte (part of the 16-byte GCM authentication tag)
    QByteArray tamperedTag = rpxData;
    tamperedTag[tamperedTag.size() - 1] ^= 0x55;

    QByteArray outPlain;
    auto decRes = VaultCore::decryptBytes(tamperedTag, password, outPlain);
    QVERIFY(!decRes.success);
    QVERIFY(outPlain.isEmpty());

    // Tamper with the ciphertext payload
    QByteArray tamperedPayload = rpxData;
    int payloadIdx = rpxData.size() - TAG_SIZE - 2;
    if (payloadIdx > 0) {
        tamperedPayload[payloadIdx] ^= 0xAA;
        auto decPayloadRes = VaultCore::decryptBytes(tamperedPayload, password, outPlain);
        QVERIFY(!decPayloadRes.success);
        QVERIFY(outPlain.isEmpty());
    }
}

void TestVault::testFileEncryptionRoundTrip() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    const QString inPath = dir.filePath("plain_test.txt");
    const QString rpxPath = dir.filePath("plain_test.rpx");
    const QString outDir = dir.filePath("extracted");
    QVERIFY(QDir().mkpath(outDir));

    const QByteArray sampleData = "Random binary & text content for file level encryption roundtrip verification! 1234567890 ABCDEFGHIJKLMNOPQRSTUVWXYZ";
    {
        QFile inFile(inPath);
        QVERIFY(inFile.open(QIODevice::WriteOnly));
        inFile.write(sampleData);
        inFile.close();
    }

    const QString password = "VaultFileTestPassword#2026!";
    auto encRes = VaultCore::encryptFile(inPath, rpxPath, password);
    QVERIFY2(encRes.success, qPrintable(encRes.errorMessage));
    QVERIFY(QFile::exists(rpxPath));

    auto decRes = VaultCore::decryptFile(rpxPath, outDir, password);
    QVERIFY2(decRes.success, qPrintable(decRes.errorMessage));

    const QString extractedFile = QDir(outDir).filePath("plain_test.txt");
    QCOMPARE(decRes.outputPath, extractedFile);
    QVERIFY(!VaultCore::encryptFile(inPath, rpxPath, password).success);
    QVERIFY(!VaultCore::decryptFile(rpxPath, outDir, password).success);
    QVERIFY(QFile::exists(extractedFile));

    QFile outFile(extractedFile);
    QVERIFY(outFile.open(QIODevice::ReadOnly));
    QByteArray readData = outFile.readAll();
    outFile.close();

    QCOMPARE(readData, sampleData);
}

void TestVault::testRejectsNonPortableFilename() {
    QVERIFY(VaultCore::encryptBytes("contents", "bad:name.txt", "test-password").isEmpty());
}

QTEST_MAIN(TestVault)
#include "TestVault.moc"
