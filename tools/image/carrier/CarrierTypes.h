#pragma once
#include <QString>
#include <QByteArray>

namespace carrier {

enum class CarrierImageFormat {
    Unknown,
    Jpeg,
    Png,
    Gif,
    Webp
};

enum class HiddenPayloadType {
    None,
    Zip,
    Rar,
    SevenZip,
    RawBinary
};

struct ImageBoundary {
    CarrierImageFormat format = CarrierImageFormat::Unknown;
    QString formatName;
    qint64 imageBytes = 0;       // Valid image data size before trailer
    bool valid = false;
    QString error;
};

struct CarrierAnalysisResult {
    QString filePath;
    qint64 totalFileSize = 0;
    ImageBoundary boundary;
    HiddenPayloadType payloadType = HiddenPayloadType::None;
    QString payloadTypeName;     // "ZIP", "RAR", "7-Zip", "Binary"
    QString suggestedExtension;  // ".zip", ".rar", ".7z", ".bin"
    qint64 payloadOffset = 0;
    qint64 payloadBytes = 0;
    bool hasHiddenPayload = false;
    QString error;

    [[nodiscard]] bool success() const {
        return error.isEmpty() && boundary.valid;
    }
};

struct PackOptions {
    QString imagePath;
    QString payloadPath;
    QString outputPath;
};

struct PackResult {
    bool success = false;
    QString outputPath;
    qint64 totalBytes = 0;
    QString error;
};

struct UnpackResult {
    bool success = false;
    QString extractedPayloadPath;
    qint64 payloadBytes = 0;
    QString cleanImagePath;
    qint64 cleanImageBytes = 0;
    QString error;
};

} // namespace carrier
