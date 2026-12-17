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
    void testRejectsEmptyPassword();
    void testRejectsInvalidIterations();
    void testRejectsPlainLengthMismatch();
    void testRejectsOversizedPlainLength();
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
    QVERIFY(VaultCore::encryptBytes("contents", "bad:name.txt", "test-password", MIN_ENCRYPT_PBKDF2_ITERATIONS).isEmpty());
    // Reject Unicode Bidi override / isolate / mark characters (Trojan Source / extension spoofing).
    for (const char16_t bidi : {u'\u202A', u'\u202E', u'\u2066', u'\u2069', u'\u200E', u'\u200F'}) {
        const QString spoofed = QStringLiteral("invoice_") + QChar(bidi) + QStringLiteral("fdp.exe");
        QVERIFY(VaultCore::encryptBytes("contents", spoofed, "test-password", MIN_ENCRYPT_PBKDF2_ITERATIONS).isEmpty());
    }
    // Enforce 255 UTF-16 code unit filename cap.
    QVERIFY(VaultCore::encryptBytes("contents", QString(256, QChar('a')), "test-password", MIN_ENCRYPT_PBKDF2_ITERATIONS).isEmpty());
    const QString maxName = QString(255, QChar('a'));
    const QByteArray encrypted = VaultCore::encryptBytes("contents", maxName, "test-password", MIN_ENCRYPT_PBKDF2_ITERATIONS);
    QVERIFY(!encrypted.isEmpty());
    QByteArray out;
    const auto dec = VaultCore::decryptBytes(encrypted, "test-password", out);
    QVERIFY2(dec.success, qPrintable(dec.errorMessage));
    QCOMPARE(dec.originalFilename, maxName);
}

void TestVault::testRejectsEmptyPassword() {
    const QByteArray plain = "Empty password guard";
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", QString(), MIN_ENCRYPT_PBKDF2_ITERATIONS).isEmpty());

    const QByteArray rpx = VaultCore::encryptBytes(plain, "ok.txt", "valid-password", MIN_ENCRYPT_PBKDF2_ITERATIONS);
    QVERIFY(!rpx.isEmpty());
    QByteArray out;
    const auto dec = VaultCore::decryptBytes(rpx, QString(), out);
    QVERIFY(!dec.success);
    QVERIFY(out.isEmpty());
    QVERIFY(!dec.errorMessage.isEmpty());
}

void TestVault::testRejectsInvalidIterations() {
    const QByteArray plain = "Iteration validation test";
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", "password", 999).isEmpty());
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", "password", 0).isEmpty());
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", "password", -100).isEmpty());
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", "password", MIN_PBKDF2_ITERATIONS).isEmpty());
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", "password", MIN_ENCRYPT_PBKDF2_ITERATIONS - 1).isEmpty());
    QVERIFY(VaultCore::encryptBytes(plain, "ok.txt", "password", MAX_PBKDF2_ITERATIONS + 1).isEmpty());

    const QByteArray valid = VaultCore::encryptBytes(plain, "ok.txt", "password", MIN_ENCRYPT_PBKDF2_ITERATIONS);
    QVERIFY(!valid.isEmpty());
    QByteArray out;
    QVERIFY(VaultCore::decryptBytes(valid, "password", out).success);
    QCOMPARE(out, plain);

    // Legacy RPX v2 container created with MIN_PBKDF2_ITERATIONS (1000) must still decrypt.
    const QByteArray legacyRpx = QByteArray::fromHex(
        "525058310201000003e80102030405060708090a0b0c0d0e0f102122232425262728292a2b2c"
        "000a6c65676163792e74787400000000000000174aeac68922ea0050e6918007b6b94bcaec08"
        "f649e56c756138f43f9ce86606d121dfad31677ea0");
    QBuffer legacyBuf;
    legacyBuf.setData(legacyRpx);
    QVERIFY(legacyBuf.open(QIODevice::ReadOnly));
    const auto legacyHeader = VaultCore::inspectHeader(legacyBuf);
    QVERIFY2(legacyHeader.valid, qPrintable(legacyHeader.errorMessage));
    QCOMPARE(legacyHeader.iterations, MIN_PBKDF2_ITERATIONS);
    QCOMPARE(legacyHeader.originalFilename, QStringLiteral("legacy.txt"));

    QByteArray legacyPlain;
    const auto legacyDec = VaultCore::decryptBytes(legacyRpx, QStringLiteral("legacy-pass"), legacyPlain);
    QVERIFY2(legacyDec.success, qPrintable(legacyDec.errorMessage));
    QCOMPARE(legacyPlain, QByteArray("Legacy RPX v2 container"));
    QCOMPARE(legacyDec.originalFilename, QStringLiteral("legacy.txt"));
}

void TestVault::testRejectsPlainLengthMismatch() {
    const QByteArray plain = "Length integrity test";
    const QString password = "StrongPassword#123";
    QByteArray rpxData = VaultCore::encryptBytes(plain, "doc.txt", password);
    QVERIFY(!rpxData.isEmpty());

    QBuffer buf(&rpxData);
    QVERIFY(buf.open(QIODevice::ReadOnly));
    QVERIFY(VaultCore::inspectHeader(buf).valid);
    const qint64 headerSize = buf.pos();
    buf.close();

    QByteArray mismatched = rpxData;
    const qint64 bogusLen = qToBigEndian(static_cast<qint64>(plain.size() + 1));
    mismatched.replace(headerSize - 8, 8, reinterpret_cast<const char*>(&bogusLen), 8);

    QByteArray out;
    const auto mismatchRes = VaultCore::decryptBytes(mismatched, password, out);
    QVERIFY(!mismatchRes.success);
    QVERIFY(out.isEmpty());

    QByteArray negative = rpxData;
    const qint64 negLen = qToBigEndian(static_cast<qint64>(-1));
    negative.replace(headerSize - 8, 8, reinterpret_cast<const char*>(&negLen), 8);

    const auto negRes = VaultCore::decryptBytes(negative, password, out);
    QVERIFY(!negRes.success);
    QVERIFY(out.isEmpty());
}

void TestVault::testRejectsOversizedPlainLength() {
    const QByteArray plain = "Oversize check";
    const QString password = "StrongPassword#123";
    QByteArray rpxData = VaultCore::encryptBytes(plain, "doc.txt", password);
    QVERIFY(!rpxData.isEmpty());

    QBuffer buf(&rpxData);
    QVERIFY(buf.open(QIODevice::ReadOnly));
    QVERIFY(VaultCore::inspectHeader(buf).valid);
    const qint64 headerSize = buf.pos();
    buf.close();

    QByteArray oversized = rpxData;
    const qint64 hugeLen = qToBigEndian(MAX_VAULT_FILE_BYTES + 1);
    oversized.replace(headerSize - 8, 8, reinterpret_cast<const char*>(&hugeLen), 8);

    QByteArray out;
    const auto res = VaultCore::decryptBytes(oversized, password, out);
    QVERIFY(!res.success);
    QVERIFY(out.isEmpty());
}

QTEST_MAIN(TestVault)
#include "TestVault.moc"
