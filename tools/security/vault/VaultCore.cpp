#include "VaultCore.h"

#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QBuffer>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QtEndian>
#include <algorithm>
#include <limits>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#endif

namespace vault {

namespace {

void secureWipeMemory(void* ptr, size_t len)
{
    if (!ptr || len == 0) return;
#ifdef _WIN32
    SecureZeroMemory(ptr, len);
#else
    volatile unsigned char* p = static_cast<volatile unsigned char*>(ptr);
    while (len--) {
        *p++ = 0;
    }
#endif
}

struct ByteArrayWiper {
    QByteArray& buffer;
    explicit ByteArrayWiper(QByteArray& b) : buffer(b) {}
    ~ByteArrayWiper() { wipe(buffer); }
    ByteArrayWiper(const ByteArrayWiper&) = delete;
    ByteArrayWiper& operator=(const ByteArrayWiper&) = delete;

    static void wipe(QByteArray& b) {
        if (!b.isEmpty()) {
            secureWipeMemory(b.data(), static_cast<size_t>(b.size()));
        }
    }
};

bool isBidiControl(const char16_t codeUnit)
{
    return (codeUnit >= 0x202A && codeUnit <= 0x202E)
        || (codeUnit >= 0x2066 && codeUnit <= 0x2069)
        || codeUnit == 0x200E || codeUnit == 0x200F;
}

bool isSafeFilename(const QString& filename)
{
    if (filename.isEmpty() || filename.size() > 255 || filename.endsWith('.') || filename.endsWith(' ')) return false;
    const QString forbidden = QStringLiteral("<>:\"/\\|?*");
    for (const QChar character : filename) {
        const char16_t u = character.unicode();
        if (u < 32 || u == 0x7F || isBidiControl(u) || forbidden.contains(character)) return false;
    }
    static const QRegularExpression reserved(
        QStringLiteral("^(CON|PRN|AUX|NUL|COM[0-9¹²³]|LPT[0-9¹²³]|CONIN\\$|CONOUT\\$)$"),
        QRegularExpression::CaseInsensitiveOption);
    return !reserved.match(filename.section('.', 0, 0).trimmed()).hasMatch();
}

QByteArray serializeHeaderV2(const QByteArray& salt,
                             const QByteArray& iv,
                             int iterations,
                             const QString& filename,
                             int64_t plainLength) {
    const QByteArray nameUtf8 = filename.toUtf8();
    const quint16 nameLen = static_cast<quint16>(nameUtf8.size());

    QByteArray header;
    header.reserve(4 + 1 + 1 + 4 + SALT_SIZE + IV_SIZE + 2 + nameUtf8.size() + 8);

    header.append("RPX1", 4);
    header.append(static_cast<char>(RPX_VERSION_2));
    header.append(static_cast<char>(RPX_ALGORITHM_AES_256_GCM));

    const quint32 itersBe = qToBigEndian(static_cast<quint32>(iterations));
    header.append(reinterpret_cast<const char*>(&itersBe), 4);

    header.append(salt);
    header.append(iv);

    const quint16 nameLenBe = qToBigEndian(nameLen);
    header.append(reinterpret_cast<const char*>(&nameLenBe), 2);
    header.append(nameUtf8);

    const qint64 lenBe = qToBigEndian(static_cast<qint64>(plainLength));
    header.append(reinterpret_cast<const char*>(&lenBe), 8);

    return header;
}

} // namespace

RpxHeader VaultCore::inspectHeader(QIODevice& input) {
    RpxHeader header;
    if (!input.isOpen() && !input.open(QIODevice::ReadOnly)) {
        header.errorMessage = "Failed to open input device.";
        return header;
    }

    const QByteArray magic = input.read(4);
    if (magic != "RPX1") {
        header.errorMessage = "Not a valid RePix .rpx container (Invalid magic header).";
        return header;
    }

    char verByte = 0;
    if (input.read(&verByte, 1) != 1) {
        header.errorMessage = "Truncated file header (Missing version).";
        return header;
    }
    header.version = static_cast<uint8_t>(verByte);
    if (header.version != RPX_VERSION_1 && header.version != RPX_VERSION_2) {
        header.errorMessage = QString("Unsupported RPX container version: %1").arg(header.version);
        return header;
    }

    char algoByte = 0;
    if (input.read(&algoByte, 1) != 1) {
        header.errorMessage = "Truncated file header (Missing algorithm).";
        return header;
    }
    header.algorithm = static_cast<uint8_t>(algoByte);
    if (header.algorithm != RPX_ALGORITHM_AES_256_GCM) {
        header.errorMessage = "Unsupported encryption algorithm.";
        return header;
    }

    if (header.version == RPX_VERSION_2) {
        quint32 itersBe = 0;
        if (input.read(reinterpret_cast<char*>(&itersBe), 4) != 4) {
            header.errorMessage = "Truncated file header (Missing iterations).";
            return header;
        }
        header.iterations = static_cast<int>(qFromBigEndian(itersBe));
        if (header.iterations < MIN_PBKDF2_ITERATIONS || header.iterations > MAX_PBKDF2_ITERATIONS) {
            header.errorMessage = "Invalid PBKDF2 iterations in header.";
            return header;
        }
    } else {
        header.iterations = PBKDF2_ITERATIONS_V1;
    }

    header.salt = input.read(SALT_SIZE);
    if (header.salt.size() != SALT_SIZE) {
        header.errorMessage = "Truncated file header (Missing salt).";
        return header;
    }

    header.iv = input.read(IV_SIZE);
    if (header.iv.size() != IV_SIZE) {
        header.errorMessage = "Truncated file header (Missing IV).";
        return header;
    }

    quint16 nameLenBe = 0;
    if (input.read(reinterpret_cast<char*>(&nameLenBe), 2) != 2) {
        header.errorMessage = "Truncated file header (Missing filename length).";
        return header;
    }
    const quint16 nameLen = qFromBigEndian(nameLenBe);
    if (nameLen > 4096) {
        header.errorMessage = "Filename length exceeds security limit.";
        return header;
    }

    const QByteArray nameBytes = input.read(nameLen);
    if (nameBytes.size() != nameLen) {
        header.errorMessage = "Truncated file header (Missing filename).";
        return header;
    }
    header.originalFilename = QString::fromUtf8(nameBytes);
    if (header.originalFilename.toUtf8() != nameBytes || !isSafeFilename(header.originalFilename)) {
        header.errorMessage = "Invalid original filename in container.";
        return header;
    }

    qint64 plainLenBe = 0;
    if (input.read(reinterpret_cast<char*>(&plainLenBe), 8) != 8) {
        header.errorMessage = "Truncated file header (Missing plain length).";
        return header;
    }
    header.plainLength = qFromBigEndian(plainLenBe);

    if (header.version == RPX_VERSION_2) {
        header.rawHeaderBytes = serializeHeaderV2(header.salt, header.iv, header.iterations,
                                                  header.originalFilename, header.plainLength);
    }

    header.valid = true;
    return header;
}

RpxHeader VaultCore::inspectFile(const QString& rpxFilePath) {
    QFile file(rpxFilePath);
    if (!file.open(QIODevice::ReadOnly)) {
        RpxHeader h;
        h.errorMessage = QString("Cannot open file: %1").arg(rpxFilePath);
        return h;
    }
    return inspectHeader(file);
}

bool VaultCore::deriveKeyPbkdf2(const QString& password,
                                const QByteArray& salt,
                                int iterations,
                                QByteArray& outKey) {
    outKey.resize(32);
#ifdef _WIN32
    BCRYPT_ALG_HANDLE hPrf = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hPrf, BCRYPT_SHA256_ALGORITHM, NULL, BCRYPT_ALG_HANDLE_HMAC_FLAG);
    if (!BCRYPT_SUCCESS(status)) {
        ByteArrayWiper::wipe(outKey);
        outKey.clear();
        return false;
    }

    QByteArray pwdUtf8 = password.toUtf8();
    ByteArrayWiper pwdWiper(pwdUtf8);
    status = BCryptDeriveKeyPBKDF2(hPrf,
                                   reinterpret_cast<PUCHAR>(const_cast<char*>(pwdUtf8.constData())),
                                   static_cast<ULONG>(pwdUtf8.size()),
                                   reinterpret_cast<PUCHAR>(const_cast<char*>(salt.constData())),
                                   static_cast<ULONG>(salt.size()),
                                   static_cast<ULONG>(iterations),
                                   reinterpret_cast<PUCHAR>(outKey.data()),
                                   32,
                                   0);
    BCryptCloseAlgorithmProvider(hPrf, 0);
    if (!BCRYPT_SUCCESS(status)) {
        ByteArrayWiper::wipe(outKey);
        outKey.clear();
        return false;
    }
    return true;
#else
    ByteArrayWiper::wipe(outKey);
    outKey.clear();
    return false;
#endif
}

QByteArray VaultCore::generateRandomBytes(int count) {
    QByteArray bytes(count, 0);
#ifdef _WIN32
    if (!BCRYPT_SUCCESS(BCryptGenRandom(NULL, reinterpret_cast<PUCHAR>(bytes.data()),
                                       static_cast<ULONG>(count), BCRYPT_USE_SYSTEM_PREFERRED_RNG))) return {};
#else
    for (int i = 0; i < count; ++i) {
        bytes[i] = static_cast<char>(QRandomGenerator::system()->generate() & 0xFF);
    }
#endif
    return bytes;
}

QString VaultCore::generateStrongPassword(int length) {
    const QString chars = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnpqrstuvwxyz23456789!@#$%^&*()-_=+";
    QString result;
    result.reserve(length);
    for (int i = 0; i < length; ++i) {
        int idx = QRandomGenerator::system()->bounded(chars.length());
        result.append(chars.at(idx));
    }
    return result;
}

int VaultCore::evaluatePasswordStrength(const QString& password) {
    if (password.isEmpty()) return 0;

    int score = 0;
    if (password.length() >= 8) score++;
    if (password.length() >= 12) score++;

    bool hasLower = false, hasUpper = false, hasDigit = false, hasSpecial = false;
    for (const QChar& ch : password) {
        if (ch.isLower()) hasLower = true;
        else if (ch.isUpper()) hasUpper = true;
        else if (ch.isDigit()) hasDigit = true;
        else hasSpecial = true;
    }

    int varieties = (hasLower ? 1 : 0) + (hasUpper ? 1 : 0) + (hasDigit ? 1 : 0) + (hasSpecial ? 1 : 0);
    if (varieties >= 3) score++;
    if (varieties == 4 && password.length() >= 14) score++;

    return std::clamp(score, 0, 4);
}

QByteArray VaultCore::encryptBytes(const QByteArray& plainData,
                                   const QString& originalFilename,
                                   const QString& password,
                                   int iterations) {
    if (password.isEmpty()) return {};
    if (iterations < MIN_ENCRYPT_PBKDF2_ITERATIONS || iterations > MAX_PBKDF2_ITERATIONS) return {};
    if (!isSafeFilename(originalFilename) || originalFilename.toUtf8().size() > 4096) return {};

    const qint64 plainSize = plainData.size();
    if (plainSize > MAX_VAULT_FILE_BYTES ||
        plainSize > (std::numeric_limits<int>::max)() ||
        static_cast<quint64>(plainSize) > static_cast<quint64>((std::numeric_limits<unsigned long>::max)())) {
        return {};
    }

    const QByteArray salt = generateRandomBytes(SALT_SIZE);
    const QByteArray iv = generateRandomBytes(IV_SIZE);
    if (salt.size() != SALT_SIZE || iv.size() != IV_SIZE) return {};
    const int64_t plainLength = plainSize;

    const QByteArray header = serializeHeaderV2(salt, iv, iterations, originalFilename, plainLength);

    QByteArray key;
    ByteArrayWiper keyWiper(key);
    if (!deriveKeyPbkdf2(password, salt, iterations, key)) {
        return {};
    }

#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAes = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAes, BCRYPT_AES_ALGORITHM, NULL, 0);
    if (!BCRYPT_SUCCESS(status)) return {};

    status = BCryptSetProperty(hAes, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAes, 0);
        return {};
    }

    BCRYPT_KEY_HANDLE hKey = NULL;
    status = BCryptGenerateSymmetricKey(hAes, &hKey, NULL, 0, reinterpret_cast<PUCHAR>(key.data()), 32, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAes, 0);
        return {};
    }

    QByteArray ciphertext(plainData.size(), 0);
    QByteArray tag(TAG_SIZE, 0);
    ULONG outLen = 0;

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
    BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
    authInfo.pbNonce = reinterpret_cast<PUCHAR>(const_cast<char*>(iv.constData()));
    authInfo.cbNonce = IV_SIZE;
    authInfo.pbAuthData = reinterpret_cast<PUCHAR>(const_cast<char*>(header.constData()));
    authInfo.cbAuthData = static_cast<ULONG>(header.size());
    authInfo.pbTag = reinterpret_cast<PUCHAR>(tag.data());
    authInfo.cbTag = TAG_SIZE;

    status = BCryptEncrypt(hKey,
                           reinterpret_cast<PUCHAR>(const_cast<char*>(plainData.constData())),
                           static_cast<ULONG>(plainData.size()),
                           &authInfo,
                           NULL, 0,
                           reinterpret_cast<PUCHAR>(ciphertext.data()),
                           static_cast<ULONG>(ciphertext.size()),
                           &outLen,
                           0);

    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAes, 0);

    if (!BCRYPT_SUCCESS(status)) return {};

    QByteArray result;
    result.reserve(header.size() + ciphertext.size() + tag.size());
    result.append(header);
    result.append(ciphertext);
    result.append(tag);
    return result;
#else
    return {};
#endif
}

VaultResult VaultCore::decryptBytes(const QByteArray& rpxBytes,
                                   const QString& password,
                                   QByteArray& outPlainData) {
    VaultResult res;
    if (password.isEmpty()) {
        res.errorMessage = "Password cannot be empty.";
        return res;
    }
    QBuffer inBuffer;
    inBuffer.setData(rpxBytes);
    inBuffer.open(QIODevice::ReadOnly);
    RpxHeader header = inspectHeader(inBuffer);

    if (!header.valid) {
        res.errorMessage = header.errorMessage;
        return res;
    }

    const qint64 headerSize = inBuffer.pos();
    const qint64 totalSize = rpxBytes.size();
    const qint64 expectedCipherSize = totalSize - headerSize - TAG_SIZE;

    if (expectedCipherSize < 0) {
        res.errorMessage = "RPX container is truncated or missing authentication tag.";
        return res;
    }

    if (header.plainLength < 0 || header.plainLength != expectedCipherSize) {
        res.errorMessage = "RPX container plain length does not match payload size.";
        return res;
    }

    if (expectedCipherSize > MAX_VAULT_FILE_BYTES ||
        expectedCipherSize > (std::numeric_limits<int>::max)() ||
        static_cast<quint64>(expectedCipherSize) > static_cast<quint64>((std::numeric_limits<unsigned long>::max)())) {
        res.errorMessage = "RPX container payload exceeds maximum supported size.";
        return res;
    }

    const char* cipherPtr = rpxBytes.constData() + headerSize;
    const char* tagPtr = rpxBytes.constData() + headerSize + expectedCipherSize;

    QByteArray key;
    ByteArrayWiper keyWiper(key);
    if (!deriveKeyPbkdf2(password, header.salt, header.iterations, key)) {
        res.errorMessage = "Key derivation failed.";
        return res;
    }

#ifdef _WIN32
    BCRYPT_ALG_HANDLE hAes = NULL;
    NTSTATUS status = BCryptOpenAlgorithmProvider(&hAes, BCRYPT_AES_ALGORITHM, NULL, 0);
    if (!BCRYPT_SUCCESS(status)) {
        res.errorMessage = "Failed to initialize cryptographic algorithm.";
        return res;
    }

    status = BCryptSetProperty(hAes, BCRYPT_CHAINING_MODE, (PUCHAR)BCRYPT_CHAIN_MODE_GCM, sizeof(BCRYPT_CHAIN_MODE_GCM), 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAes, 0);
        res.errorMessage = "Failed to set AES-GCM chaining mode.";
        return res;
    }

    BCRYPT_KEY_HANDLE hKey = NULL;
    status = BCryptGenerateSymmetricKey(hAes, &hKey, NULL, 0, reinterpret_cast<PUCHAR>(key.data()), 32, 0);
    if (!BCRYPT_SUCCESS(status)) {
        BCryptCloseAlgorithmProvider(hAes, 0);
        res.errorMessage = "Failed to generate symmetric key.";
        return res;
    }

    outPlainData.resize(static_cast<int>(expectedCipherSize));
    ULONG outLen = 0;

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO authInfo;
    BCRYPT_INIT_AUTH_MODE_INFO(authInfo);
    authInfo.pbNonce = reinterpret_cast<PUCHAR>(const_cast<char*>(header.iv.constData()));
    authInfo.cbNonce = IV_SIZE;
    if (header.version == RPX_VERSION_2 && !header.rawHeaderBytes.isEmpty()) {
        authInfo.pbAuthData = reinterpret_cast<PUCHAR>(const_cast<char*>(header.rawHeaderBytes.constData()));
        authInfo.cbAuthData = static_cast<ULONG>(header.rawHeaderBytes.size());
    } else {
        authInfo.pbAuthData = NULL;
        authInfo.cbAuthData = 0;
    }
    authInfo.pbTag = reinterpret_cast<PUCHAR>(const_cast<char*>(tagPtr));
    authInfo.cbTag = TAG_SIZE;

    status = BCryptDecrypt(hKey,
                           reinterpret_cast<PUCHAR>(const_cast<char*>(cipherPtr)),
                           static_cast<ULONG>(expectedCipherSize),
                           &authInfo,
                           NULL, 0,
                           reinterpret_cast<PUCHAR>(outPlainData.data()),
                           static_cast<ULONG>(outPlainData.size()),
                           &outLen,
                           0);

    BCryptDestroyKey(hKey);
    BCryptCloseAlgorithmProvider(hAes, 0);

    if (!BCRYPT_SUCCESS(status)) {
        ByteArrayWiper::wipe(outPlainData);
        outPlainData.clear();
        res.errorMessage = "Incorrect password or container data has been tampered with.";
        return res;
    }

    res.success = true;
    res.originalFilename = header.originalFilename;
    res.processedBytes = outLen;
    return res;
#else
    res.errorMessage = "Platform not supported.";
    return res;
#endif
}

VaultResult VaultCore::encryptFile(const QString& sourceFilePath,
                                   const QString& destRpxPath,
                                   const QString& password,
                                   int iterations) {
    QElapsedTimer timer;
    timer.start();

    VaultResult res;
    if (password.isEmpty()) {
        res.errorMessage = "Password cannot be empty.";
        return res;
    }

    QFile srcFile(sourceFilePath);
    if (!srcFile.open(QIODevice::ReadOnly)) {
        res.errorMessage = QString("Cannot read source file: %1").arg(sourceFilePath);
        return res;
    }
    if (srcFile.size() < 0 || srcFile.size() > MAX_VAULT_FILE_BYTES) {
        res.errorMessage = QString("Source file exceeds maximum supported size (%1 MB).")
                               .arg(MAX_VAULT_FILE_BYTES / (1024 * 1024));
        return res;
    }

    QFileInfo srcInfo(sourceFilePath);
    const QString origFilename = srcInfo.fileName();
    QByteArray plainData = srcFile.readAll();
    ByteArrayWiper plainWiper(plainData);
    if (srcFile.error() != QFileDevice::NoError) {
        res.errorMessage = QString("Failed to read source file: %1").arg(sourceFilePath);
        return res;
    }
    srcFile.close();

    const QByteArray encryptedRpx = encryptBytes(plainData, origFilename, password, iterations);
    if (encryptedRpx.isEmpty()) {
        res.errorMessage = "Encryption failed inside cryptographic subsystem.";
        return res;
    }

    QFile destFile(destRpxPath);
    if (!destFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        res.errorMessage = QString("Failed to create new destination file: %1").arg(destRpxPath);
        return res;
    }

    if (destFile.write(encryptedRpx) != encryptedRpx.size() || !destFile.flush()) {
        destFile.close();
        destFile.remove();
        res.errorMessage = "Incomplete disk write error.";
        return res;
    }
    destFile.close();

    res.success = true;
    res.originalFilename = origFilename;
    res.outputPath = destRpxPath;
    res.processedBytes = encryptedRpx.size();
    res.elapsedMs = timer.elapsed();
    return res;
}

VaultResult VaultCore::decryptFile(const QString& rpxFilePath,
                                   const QString& outputDirOrFile,
                                   const QString& password) {
    QElapsedTimer timer;
    timer.start();

    VaultResult res;
    if (password.isEmpty()) {
        res.errorMessage = "Password cannot be empty.";
        return res;
    }

    QFile rpxFile(rpxFilePath);
    if (!rpxFile.open(QIODevice::ReadOnly)) {
        res.errorMessage = QString("Cannot open container file: %1").arg(rpxFilePath);
        return res;
    }
    if (rpxFile.size() < 0 || rpxFile.size() > MAX_VAULT_CONTAINER_BYTES) {
        res.errorMessage = QString("Container file exceeds maximum supported size (%1 MB).")
                               .arg(MAX_VAULT_FILE_BYTES / (1024 * 1024));
        return res;
    }

    const QByteArray rpxData = rpxFile.readAll();
    if (rpxFile.error() != QFileDevice::NoError) {
        res.errorMessage = QString("Failed to read container file: %1").arg(rpxFilePath);
        return res;
    }
    rpxFile.close();

    QByteArray plainData;
    ByteArrayWiper plainWiper(plainData);
    const VaultResult decRes = decryptBytes(rpxData, password, plainData);
    if (!decRes.success) {
        return decRes;
    }

    QString finalOutputPath = outputDirOrFile;
    QFileInfo outInfo(outputDirOrFile);
    if (outInfo.isDir() || outputDirOrFile.endsWith('/') || outputDirOrFile.endsWith('\\')) {
        QDir dir(outputDirOrFile);
        finalOutputPath = dir.filePath(decRes.originalFilename);
    }

    QFile outFile(finalOutputPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        res.errorMessage = QString("Failed to create new decrypted output file: %1").arg(finalOutputPath);
        return res;
    }

    if (outFile.write(plainData) != plainData.size() || !outFile.flush()) {
        outFile.close();
        outFile.remove();
        res.errorMessage = "Disk write failure while extracting decrypted payload.";
        return res;
    }
    outFile.close();

    res.success = true;
    res.originalFilename = decRes.originalFilename;
    res.outputPath = finalOutputPath;
    res.processedBytes = plainData.size();
    res.elapsedMs = timer.elapsed();
    return res;
}

} // namespace vault
