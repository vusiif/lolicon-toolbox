#pragma once

#include <QString>
#include <vector>
#include <cstdint>

namespace security {

struct HashEntry {
    QString algorithmName; // e.g. "MD5", "SHA-256"
    QString hashHexLower;
    QString hashHexUpper;
};

struct HashResult {
    bool success = false;
    QString sourceName; // "Text (N bytes)" or file path
    qint64 dataSize = 0;
    double elapsedMs = 0.0;

    QString md5;
    QString sha1;
    QString sha256;
    QString sha512;
    QString sha3_256;
    QString crc32;

    std::vector<HashEntry> allHashes;
};

} // namespace security
