#pragma once

#include <QString>
#include <QByteArray>
#include <cstdint>

namespace vault {

inline const QByteArray RPX_MAGIC = QByteArray::fromRawData("RPX1", 4);

constexpr uint8_t RPX_VERSION_1 = 1;
constexpr uint8_t RPX_VERSION_2 = 2;
constexpr uint8_t RPX_CURRENT_VERSION = RPX_VERSION_2;
constexpr uint8_t RPX_ALGORITHM_AES_256_GCM = 1;

constexpr int SALT_SIZE = 16;
constexpr int IV_SIZE = 12;
constexpr int TAG_SIZE = 16;
constexpr int PBKDF2_ITERATIONS_V1 = 15000;
constexpr int PBKDF2_ITERATIONS_V2 = 600000;
constexpr int MIN_PBKDF2_ITERATIONS = 1000;
constexpr int MIN_ENCRYPT_PBKDF2_ITERATIONS = 100000;
constexpr int MAX_PBKDF2_ITERATIONS = 10000000;
constexpr qint64 MAX_VAULT_FILE_BYTES = 256LL * 1024 * 1024;
constexpr qint64 MAX_VAULT_CONTAINER_BYTES = MAX_VAULT_FILE_BYTES + 8192 + TAG_SIZE;

struct RpxHeader {
    uint8_t version = RPX_CURRENT_VERSION;
    uint8_t algorithm = RPX_ALGORITHM_AES_256_GCM;
    int iterations = PBKDF2_ITERATIONS_V2;
    QByteArray salt; // 16 bytes
    QByteArray iv;   // 12 bytes
    QString originalFilename;
    int64_t plainLength = 0;
    QByteArray rawHeaderBytes; // Used as AAD in V2
    bool valid = false;
    QString errorMessage;
};

struct VaultResult {
    bool success = false;
    QString originalFilename;
    QString outputPath;
    int64_t processedBytes = 0;
    int64_t elapsedMs = 0;
    QString errorMessage;
};

} // namespace vault
