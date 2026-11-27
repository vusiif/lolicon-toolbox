#include "HashCalculator.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <array>

namespace security {

namespace {

// Precomputed CRC32 table
constexpr auto makeCrc32Table() {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t c = i;
        for (int k = 0; k < 8; ++k) {
            c = (c & 1) ? (0xEDB88320L ^ (c >> 1)) : (c >> 1);
        }
        table[i] = c;
    }
    return table;
}

constexpr auto crc32Table = makeCrc32Table();

uint32_t updateCrc32(uint32_t crc, const char* buf, size_t len) {
    uint32_t c = crc ^ 0xFFFFFFFFL;
    const auto* p = reinterpret_cast<const uint8_t*>(buf);
    for (size_t i = 0; i < len; ++i) {
        c = crc32Table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    }
    return c ^ 0xFFFFFFFFL;
}

} // namespace

uint32_t HashCalculator::calculateCrc32(const char* data, size_t length) {
    return updateCrc32(0, data, length);
}

uint32_t HashCalculator::calculateCrc32(const QByteArray& data) {
    return calculateCrc32(data.constData(), data.size());
}

HashResult HashCalculator::calculateBytes(const QByteArray& data) {
    QElapsedTimer timer;
    timer.start();

    HashResult res;
    res.dataSize = data.size();

    QCryptographicHash hMd5(QCryptographicHash::Md5);
    QCryptographicHash hSha1(QCryptographicHash::Sha1);
    QCryptographicHash hSha256(QCryptographicHash::Sha256);
    QCryptographicHash hSha512(QCryptographicHash::Sha512);
    QCryptographicHash hSha3_256(QCryptographicHash::Sha3_256);

    hMd5.addData(data);
    hSha1.addData(data);
    hSha256.addData(data);
    hSha512.addData(data);
    hSha3_256.addData(data);

    const uint32_t crc = calculateCrc32(data);

    res.md5 = QString::fromLatin1(hMd5.result().toHex());
    res.sha1 = QString::fromLatin1(hSha1.result().toHex());
    res.sha256 = QString::fromLatin1(hSha256.result().toHex());
    res.sha512 = QString::fromLatin1(hSha512.result().toHex());
    res.sha3_256 = QString::fromLatin1(hSha3_256.result().toHex());
    res.crc32 = QString("%1").arg(crc, 8, 16, QChar('0'));

    res.allHashes = {
        {"MD5", res.md5, res.md5.toUpper()},
        {"SHA-1", res.sha1, res.sha1.toUpper()},
        {"SHA-256", res.sha256, res.sha256.toUpper()},
        {"SHA-512", res.sha512, res.sha512.toUpper()},
        {"SHA3-256", res.sha3_256, res.sha3_256.toUpper()},
        {"CRC32", res.crc32, res.crc32.toUpper()}
    };

    res.elapsedMs = timer.nsecsElapsed() / 1e6;
    res.success = true;
    return res;
}

HashResult HashCalculator::calculateText(const QString& text) {
    HashResult res = calculateBytes(text.toUtf8());
    res.sourceName = QString("Text (%1 UTF-8 bytes)").arg(res.dataSize);
    return res;
}

HashResult HashCalculator::calculateFile(const QString& filePath,
                                       std::function<void(qint64 processed, qint64 total)> progressCb) {
    QElapsedTimer timer;
    timer.start();

    HashResult res;
    res.sourceName = filePath;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        res.success = false;
        return res;
    }

    const qint64 fileSize = file.size();
    res.dataSize = fileSize;

    QCryptographicHash hMd5(QCryptographicHash::Md5);
    QCryptographicHash hSha1(QCryptographicHash::Sha1);
    QCryptographicHash hSha256(QCryptographicHash::Sha256);
    QCryptographicHash hSha512(QCryptographicHash::Sha512);
    QCryptographicHash hSha3_256(QCryptographicHash::Sha3_256);

    uint32_t crc = 0;
    constexpr qint64 bufferSize = 64 * 1024;
    QByteArray buffer(bufferSize, Qt::Uninitialized);

    qint64 totalRead = 0;
    while (true) {
        const qint64 bytesRead = file.read(buffer.data(), bufferSize);
        if (bytesRead < 0) return res;
        if (bytesRead == 0) break;

        hMd5.addData(buffer.constData(), bytesRead);
        hSha1.addData(buffer.constData(), bytesRead);
        hSha256.addData(buffer.constData(), bytesRead);
        hSha512.addData(buffer.constData(), bytesRead);
        hSha3_256.addData(buffer.constData(), bytesRead);

        crc = updateCrc32(crc, buffer.constData(), bytesRead);

        totalRead += bytesRead;
        if (progressCb) {
            progressCb(totalRead, fileSize);
        }
    }

    file.close();

    res.md5 = QString::fromLatin1(hMd5.result().toHex());
    res.sha1 = QString::fromLatin1(hSha1.result().toHex());
    res.sha256 = QString::fromLatin1(hSha256.result().toHex());
    res.sha512 = QString::fromLatin1(hSha512.result().toHex());
    res.sha3_256 = QString::fromLatin1(hSha3_256.result().toHex());
    res.crc32 = QString("%1").arg(crc, 8, 16, QChar('0'));

    res.allHashes = {
        {"MD5", res.md5, res.md5.toUpper()},
        {"SHA-1", res.sha1, res.sha1.toUpper()},
        {"SHA-256", res.sha256, res.sha256.toUpper()},
        {"SHA-512", res.sha512, res.sha512.toUpper()},
        {"SHA3-256", res.sha3_256, res.sha3_256.toUpper()},
        {"CRC32", res.crc32, res.crc32.toUpper()}
    };

    res.elapsedMs = timer.nsecsElapsed() / 1e6;
    res.success = true;
    return res;
}

QString HashCalculator::verifyMatch(const HashResult& result, const QString& expectedHash) {
    QString clean = expectedHash.trimmed();
    clean.remove(' ');
    clean.remove(':');
    clean.remove('-');

    if (clean.isEmpty()) return QString();

    for (const auto& entry : result.allHashes) {
        if (clean.compare(entry.hashHexLower, Qt::CaseInsensitive) == 0) {
            return entry.algorithmName;
        }
    }
    return QString();
}

} // namespace security
