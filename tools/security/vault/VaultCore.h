#pragma once

#include "VaultTypes.h"
#include <QIODevice>
#include <QString>
#include <QByteArray>

namespace vault {

class VaultCore {
public:
    // Inspects and parses the RPX container header without decrypting payload
    static RpxHeader inspectHeader(QIODevice& input);
    static RpxHeader inspectFile(const QString& rpxFilePath);

    // Encrypts an arbitrary file into authenticated .rpx container (RPX V2 with Header AAD)
    static VaultResult encryptFile(const QString& sourceFilePath,
                                   const QString& destRpxPath,
                                   const QString& password,
                                   int iterations = PBKDF2_ITERATIONS_V2);

    // Decrypts an .rpx container and verifies integrity (supports both V1 and V2)
    static VaultResult decryptFile(const QString& rpxFilePath,
                                   const QString& outputDirOrFile,
                                   const QString& password);

    // In-memory byte array encryption
    static QByteArray encryptBytes(const QByteArray& plainData,
                                   const QString& originalFilename,
                                   const QString& password,
                                   int iterations = PBKDF2_ITERATIONS_V2);

    // In-memory byte array decryption
    static VaultResult decryptBytes(const QByteArray& rpxBytes,
                                   const QString& password,
                                   QByteArray& outPlainData);

    // Password strength evaluator (0 = Very Weak, 1 = Weak, 2 = Medium, 3 = Strong, 4 = Very Strong)
    static int evaluatePasswordStrength(const QString& password);

    // Secure cryptographic random generators
    static QByteArray generateRandomBytes(int count);
    static QString generateStrongPassword(int length = 16);

private:
    static bool deriveKeyPbkdf2(const QString& password,
                                const QByteArray& salt,
                                int iterations,
                                QByteArray& outKey);
};

} // namespace vault
