#pragma once
#include "CarrierTypes.h"
#include <QString>
#include <QIODevice>

namespace carrier {

class ImageCarrier {
public:
    // Analyzes a file to detect image format, boundaries, and whether any payload is attached.
    static CarrierAnalysisResult analyze(const QString& filePath);

    // Detects the exact valid byte boundary of a clean image format.
    static ImageBoundary detectImageBoundary(QIODevice& device);

    // Identifies the compression/archive format of payload bytes from its header.
    static HiddenPayloadType identifyPayload(const QByteArray& header, QString& outName, QString& outExt);

    // Packs a carrier image and payload file into a new combined image file.
    // Existing files are never overwritten.
    static PackResult pack(const PackOptions& options);

    // Extracts the hidden archive payload from carrierPath into destinationPath.
    static bool extractPayload(const QString& carrierPath, const QString& destinationPath, QString& error);

    // Extracts the clean image without appended payload into destinationPath.
    static bool extractCleanImage(const QString& carrierPath, const QString& destinationPath, QString& error);

    // Helper for safe atomic new-file creation (QIODevice::NewOnly).
    static bool safeCopyStream(QIODevice& src, QIODevice& dst, qint64 maxBytes = -1);
};

} // namespace carrier
