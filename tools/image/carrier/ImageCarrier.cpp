#include "ImageCarrier.h"
#include <QFile>
#include <QFileInfo>
#include <QDataStream>
#include <algorithm>

namespace carrier {
namespace {

constexpr qint64 ChunkSize = 64 * 1024;

ImageBoundary parsePng(QIODevice& device) {
    ImageBoundary b;
    b.format = CarrierImageFormat::Png;
    b.formatName = QStringLiteral("PNG");

    device.seek(0);
    const QByteArray header = device.read(8);
    if (header != QByteArray("\x89PNG\r\n\x1a\n", 8)) {
        b.error = QStringLiteral("Invalid PNG header signature.");
        return b;
    }

    const qint64 totalSize = device.size();
    qint64 offset = 8;
    while (!device.atEnd()) {
        const QByteArray lengthBytes = device.read(4);
        if (lengthBytes.size() < 4) break;

        const quint32 length = (static_cast<quint8>(lengthBytes[0]) << 24) |
                               (static_cast<quint8>(lengthBytes[1]) << 16) |
                               (static_cast<quint8>(lengthBytes[2]) << 8) |
                               static_cast<quint8>(lengthBytes[3]);

        const QByteArray typeBytes = device.read(4);
        if (typeBytes.size() < 4) break;

        const qint64 chunkEnd = offset + 4 + 4 + static_cast<qint64>(length) + 4; // length + type + data + crc
        if (chunkEnd > totalSize) {
            b.error = QStringLiteral("Incomplete PNG: truncated chunk.");
            return b;
        }
        offset = chunkEnd;
        if (typeBytes == "IEND") {
            if (length != 0) {
                b.error = QStringLiteral("Invalid PNG IEND chunk length.");
                return b;
            }
            b.valid = true;
            b.imageBytes = offset;
            return b;
        }

        if (!device.seek(offset)) {
            break;
        }
    }

    b.error = QStringLiteral("Incomplete PNG: IEND chunk was not found.");
    return b;
}

ImageBoundary parseJpeg(QIODevice& device) {
    ImageBoundary b;
    b.format = CarrierImageFormat::Jpeg;
    b.formatName = QStringLiteral("JPEG");

    device.seek(0);
    const QByteArray header = device.read(2);
    if (header.size() < 2 || static_cast<quint8>(header[0]) != 0xFF || static_cast<quint8>(header[1]) != 0xD8) {
        b.error = QStringLiteral("Invalid JPEG SOI marker.");
        return b;
    }

    qint64 pos = 2;
    const qint64 totalSize = device.size();

    while (pos < totalSize) {
        if (!device.seek(pos)) break;
        char ch = 0;
        if (!device.getChar(&ch)) break;
        pos++;

        if (static_cast<quint8>(ch) != 0xFF) {
            // Out of sync, continue scanning for next marker prefix
            continue;
        }

        // Skip consecutive 0xFF fill/padding bytes before marker code
        quint8 m1 = 0xFF;
        while (m1 == 0xFF) {
            if (!device.getChar(&ch)) {
                pos = totalSize;
                break;
            }
            pos++;
            m1 = static_cast<quint8>(ch);
        }
        if (m1 == 0xFF) break;

        if (m1 == 0xD9) { // EOI marker
            b.valid = true;
            b.imageBytes = pos;
            return b;
        }

        if (m1 == 0x00 || m1 == 0x01 || (m1 >= 0xD0 && m1 <= 0xD7)) {
            // Escaped 0xFF, TEM (0x01), or Restart markers without length
            continue;
        }

        if (m1 == 0xDA) { // SOS (Start of Scan) - Entropy coded data follows
            const QByteArray lenBytes = device.read(2);
            if (lenBytes.size() < 2) break;
            const quint16 headerLen = (static_cast<quint8>(lenBytes[0]) << 8) | static_cast<quint8>(lenBytes[1]);
            if (headerLen < 2) {
                b.error = QStringLiteral("Corrupted JPEG SOS segment length.");
                return b;
            }
            if (headerLen > totalSize - pos) break;
            pos += headerLen;

            // Chunked scan through entropy data until next marker that is not 0x00 or RST (0xD0..0xD7)
            if (!device.seek(pos)) break;
            QByteArray buffer;
            buffer.resize(static_cast<qsizetype>(std::min<qint64>(ChunkSize, totalSize - pos)));
            bool inFillFf = false;
            qint64 ffStartPos = -1;
            bool foundNextMarker = false;

            while (pos < totalSize && !foundNextMarker) {
                const qint64 toRead = std::min<qint64>(buffer.size(), totalSize - pos);
                const qint64 n = device.read(buffer.data(), toRead);
                if (n <= 0) break;

                const auto* data = reinterpret_cast<const quint8*>(buffer.constData());
                for (qint64 i = 0; i < n; ++i) {
                    const quint8 byte = data[i];
                    const qint64 bytePos = pos + i;

                    if (!inFillFf) {
                        if (byte == 0xFF) {
                            inFillFf = true;
                            ffStartPos = bytePos;
                        }
                        continue;
                    }

                    if (byte == 0xFF) {
                        // Consecutive 0xFF fill/padding bytes before marker
                        continue;
                    }

                    inFillFf = false;
                    if (byte == 0x00 || (byte >= 0xD0 && byte <= 0xD7)) {
                        // Stuffed 0xFF or RST0..RST7 marker inside entropy stream
                        continue;
                    }

                    if (byte == 0xD9) { // EOI
                        b.valid = true;
                        b.imageBytes = bytePos + 1;
                        return b;
                    }

                    // Found a non-restart marker (including TEM 0x01 or another segment)
                    pos = ffStartPos;
                    foundNextMarker = true;
                    break;
                }

                if (!foundNextMarker) {
                    pos += n;
                }
            }
            if (!foundNextMarker) break;
            continue;
        }

        // Variable length marker
        const QByteArray lenBytes = device.read(2);
        if (lenBytes.size() < 2) break;
        const quint16 markerLen = (static_cast<quint8>(lenBytes[0]) << 8) | static_cast<quint8>(lenBytes[1]);
        if (markerLen < 2) {
            b.error = QStringLiteral("Corrupted JPEG segment length.");
            return b;
        }
        if (markerLen > totalSize - pos) break;
        pos += markerLen;
    }

    b.error = QStringLiteral("Incomplete JPEG: EOI marker was not found.");
    return b;
}

ImageBoundary parseGif(QIODevice& device) {
    ImageBoundary b;
    b.format = CarrierImageFormat::Gif;
    b.formatName = QStringLiteral("GIF");

    device.seek(0);
    const QByteArray header = device.read(6);
    if (header != "GIF87a" && header != "GIF89a") {
        b.error = QStringLiteral("Invalid GIF header.");
        return b;
    }

    const qint64 size = device.size();
    const auto skip = [&](qint64 count) {
        return count <= size - device.pos() && device.skip(count) == count;
    };
    const auto skipColorTable = [&](quint8 packed) {
        return !(packed & 0x80) || skip(3 * (2 << (packed & 0x07)));
    };
    const auto skipSubBlocks = [&] {
        char length;
        while (device.getChar(&length)) {
            if (length == 0) return true;
            if (!skip(static_cast<quint8>(length))) return false;
        }
        return false;
    };

    const QByteArray screenDescriptor = device.read(7);
    if (screenDescriptor.size() != 7 || !skipColorTable(static_cast<quint8>(screenDescriptor[4]))) {
        b.error = QStringLiteral("Incomplete GIF logical screen descriptor or color table.");
        return b;
    }

    char block;
    while (device.getChar(&block)) {
        if (block == '\x3B') { // Trailer at a block boundary
            b.valid = true;
            b.imageBytes = device.pos();
            return b;
        }
        if (block == '\x21') { // Extension label followed by data sub-blocks
            if (!skip(1) || !skipSubBlocks()) break;
        } else if (block == '\x2C') { // Image descriptor, color table, LZW code size and data
            const QByteArray imageDescriptor = device.read(9);
            if (imageDescriptor.size() != 9 || !skipColorTable(static_cast<quint8>(imageDescriptor[8])) ||
                !skip(1) || !skipSubBlocks()) break;
        } else {
            b.error = QStringLiteral("Invalid GIF block type.");
            return b;
        }
    }

    b.error = QStringLiteral("Incomplete GIF: trailer was not found.");
    return b;
}

ImageBoundary parseWebp(QIODevice& device) {
    ImageBoundary b;
    b.format = CarrierImageFormat::Webp;
    b.formatName = QStringLiteral("WebP");

    device.seek(0);
    const QByteArray header = device.read(12);
    if (header.size() < 12 || !header.startsWith("RIFF") || header.mid(8, 4) != "WEBP") {
        b.error = QStringLiteral("Invalid WebP/RIFF header.");
        return b;
    }

    const quint32 riffSize = static_cast<quint8>(header[4]) |
                             (static_cast<quint8>(header[5]) << 8) |
                             (static_cast<quint8>(header[6]) << 16) |
                             (static_cast<quint8>(header[7]) << 24);

    qint64 total = 8 + static_cast<qint64>(riffSize);
    if (total % 2 != 0) total++; // RIFF chunks are padded to word boundaries

    if (riffSize < 4 || total < 12 || total > device.size()) {
        b.error = QStringLiteral("Incomplete or invalid WebP RIFF container size.");
        return b;
    }

    b.valid = true;
    b.imageBytes = total;
    return b;
}

} // namespace

ImageBoundary ImageCarrier::detectImageBoundary(QIODevice& device) {
    if (!device.isOpen()) {
        device.open(QIODevice::ReadOnly);
    }
    device.seek(0);
    const QByteArray magic = device.peek(12);
    if (magic.size() < 4) {
        return {.error = QStringLiteral("File is too small to be an image.")};
    }

    if (magic.startsWith("\x89PNG\r\n\x1a\n")) {
        return parsePng(device);
    }
    if (static_cast<quint8>(magic[0]) == 0xFF && static_cast<quint8>(magic[1]) == 0xD8) {
        return parseJpeg(device);
    }
    if (magic.startsWith("GIF87a") || magic.startsWith("GIF89a")) {
        return parseGif(device);
    }
    if (magic.startsWith("RIFF") && magic.mid(8, 4) == "WEBP") {
        return parseWebp(device);
    }

    return {.error = QStringLiteral("Unsupported image format. Only JPEG, PNG, GIF, and WebP are supported.")};
}

HiddenPayloadType ImageCarrier::identifyPayload(const QByteArray& header, QString& outName, QString& outExt) {
    if (header.size() >= 4 && (header.startsWith("PK\x03\x04") || header.startsWith("PK\x05\x06"))) {
        outName = QStringLiteral("ZIP Archive");
        outExt = QStringLiteral(".zip");
        return HiddenPayloadType::Zip;
    }
    if (header.size() >= 6 && header.startsWith("Rar!\x1a\x07")) {
        outName = QStringLiteral("RAR Archive");
        outExt = QStringLiteral(".rar");
        return HiddenPayloadType::Rar;
    }
    if (header.size() >= 6 && header.startsWith("7z\xbc\xaf\x27\x1c")) {
        outName = QStringLiteral("7-Zip Archive");
        outExt = QStringLiteral(".7z");
        return HiddenPayloadType::SevenZip;
    }
    if (!header.isEmpty()) {
        outName = QStringLiteral("Binary Data");
        outExt = QStringLiteral(".bin");
        return HiddenPayloadType::RawBinary;
    }

    outName = QStringLiteral("None");
    outExt = QString();
    return HiddenPayloadType::None;
}

CarrierAnalysisResult ImageCarrier::analyze(const QString& filePath) {
    CarrierAnalysisResult result;
    result.filePath = filePath;

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Could not open file: %1").arg(file.errorString());
        return result;
    }

    result.totalFileSize = file.size();
    result.boundary = detectImageBoundary(file);

    if (!result.boundary.valid) {
        result.error = result.boundary.error;
        return result;
    }

    if (result.totalFileSize > result.boundary.imageBytes) {
        result.hasHiddenPayload = true;
        result.payloadOffset = result.boundary.imageBytes;
        result.payloadBytes = result.totalFileSize - result.payloadOffset;

        file.seek(result.payloadOffset);
        const QByteArray payloadHeader = file.read(16);
        result.payloadType = identifyPayload(payloadHeader, result.payloadTypeName, result.suggestedExtension);
    } else {
        result.hasHiddenPayload = false;
        result.payloadTypeName = QStringLiteral("None");
    }

    return result;
}

bool ImageCarrier::safeCopyStream(QIODevice& src, QIODevice& dst, qint64 maxBytes) {
    qint64 remaining = maxBytes < 0 ? std::numeric_limits<qint64>::max() : maxBytes;
    QByteArray buffer;
    buffer.resize(ChunkSize);

    while (remaining > 0 && !src.atEnd()) {
        const qint64 toRead = std::min<qint64>(buffer.size(), remaining);
        const qint64 bytesRead = src.read(buffer.data(), toRead);
        if (bytesRead <= 0) break;

        const qint64 bytesWritten = dst.write(buffer.constData(), bytesRead);
        if (bytesWritten != bytesRead) return false;

        if (maxBytes >= 0) remaining -= bytesRead;
    }
    return true;
}

PackResult ImageCarrier::pack(const PackOptions& options) {
    PackResult result;
    result.outputPath = options.outputPath;

    if (options.imagePath.isEmpty() || !QFile::exists(options.imagePath)) {
        result.error = QStringLiteral("Carrier image file does not exist.");
        return result;
    }
    if (options.payloadPath.isEmpty() || !QFile::exists(options.payloadPath)) {
        result.error = QStringLiteral("Payload archive file does not exist.");
        return result;
    }
    if (options.outputPath.isEmpty() || QFile::exists(options.outputPath)) {
        result.error = QStringLiteral("Output path must not exist. Existing files are never overwritten.");
        return result;
    }

    QFile imgFile(options.imagePath);
    if (!imgFile.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Failed to open carrier image: %1").arg(imgFile.errorString());
        return result;
    }

    // Verify carrier image validity and get clean boundary
    const auto boundary = detectImageBoundary(imgFile);
    if (!boundary.valid) {
        result.error = QStringLiteral("Invalid carrier image: %1").arg(boundary.error);
        return result;
    }

    QFile payloadFile(options.payloadPath);
    if (!payloadFile.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Failed to open payload file: %1").arg(payloadFile.errorString());
        return result;
    }

    QFile outFile(options.outputPath);
    if (!outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        result.error = QStringLiteral("Failed to create output file: %1").arg(outFile.errorString());
        return result;
    }

    // 1. Copy clean carrier image data
    imgFile.seek(0);
    if (!safeCopyStream(imgFile, outFile, boundary.imageBytes)) {
        outFile.close();
        outFile.remove();
        result.error = QStringLiteral("Failed to write image data.");
        return result;
    }

    // 2. Append payload data
    payloadFile.seek(0);
    if (!safeCopyStream(payloadFile, outFile, -1)) {
        outFile.close();
        outFile.remove();
        result.error = QStringLiteral("Failed to append payload data.");
        return result;
    }

    result.success = true;
    result.totalBytes = outFile.size();
    return result;
}

bool ImageCarrier::extractPayload(const QString& carrierPath, const QString& destinationPath, QString& error) {
    if (QFile::exists(destinationPath)) {
        error = QStringLiteral("Destination file already exists. Choose a new destination.");
        return false;
    }

    const auto analysis = analyze(carrierPath);
    if (!analysis.success() || !analysis.hasHiddenPayload) {
        error = QStringLiteral("No hidden payload found in this file.");
        return false;
    }

    QFile src(carrierPath);
    if (!src.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open source file: %1").arg(src.errorString());
        return false;
    }

    QFile dst(destinationPath);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        error = QStringLiteral("Could not create destination file: %1").arg(dst.errorString());
        return false;
    }

    src.seek(analysis.payloadOffset);
    if (!safeCopyStream(src, dst, analysis.payloadBytes)) {
        dst.close();
        dst.remove();
        error = QStringLiteral("Failed to write payload data completely.");
        return false;
    }

    return true;
}

bool ImageCarrier::extractCleanImage(const QString& carrierPath, const QString& destinationPath, QString& error) {
    if (QFile::exists(destinationPath)) {
        error = QStringLiteral("Destination file already exists. Choose a new destination.");
        return false;
    }

    const auto analysis = analyze(carrierPath);
    if (!analysis.success()) {
        error = analysis.error;
        return false;
    }

    QFile src(carrierPath);
    if (!src.open(QIODevice::ReadOnly)) {
        error = QStringLiteral("Could not open source file: %1").arg(src.errorString());
        return false;
    }

    QFile dst(destinationPath);
    if (!dst.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        error = QStringLiteral("Could not create destination file: %1").arg(dst.errorString());
        return false;
    }

    src.seek(0);
    if (!safeCopyStream(src, dst, analysis.boundary.imageBytes)) {
        dst.close();
        dst.remove();
        error = QStringLiteral("Failed to write clean image data completely.");
        return false;
    }

    return true;
}

} // namespace carrier
