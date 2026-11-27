#pragma once

#include "HashTypes.h"
#include <QByteArray>
#include <QString>
#include <functional>

namespace security {

class HashCalculator {
public:
    // Calculate all supported hashes for text
    static HashResult calculateText(const QString& text);

    // Calculate all supported hashes for byte array
    static HashResult calculateBytes(const QByteArray& data);

    // Calculate all supported hashes for file with streaming progress
    static HashResult calculateFile(const QString& filePath,
                                   std::function<void(qint64 processed, qint64 total)> progressCb = nullptr);

    // Standard IEEE 802.3 CRC32 calculation
    static uint32_t calculateCrc32(const char* data, size_t length);
    static uint32_t calculateCrc32(const QByteArray& data);

    // Compare expected hash against all hashes in result, return matched algorithm name or empty
    static QString verifyMatch(const HashResult& result, const QString& expectedHash);
};

} // namespace security
