#include "ExifEngine.h"
#include "../common/ImageIoHelpers.h"

#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <QByteArrayView>
#include <QDir>
#include <QImage>
#include <QImageReader>
#include <QtEndian>
#include <cmath>
#include <limits>

namespace exif_tool {

namespace {

struct TiffContext {
    const quint8* data = nullptr;
    qint64 size = 0;
    bool littleEndian = true;

    quint16 readU16(qint64 offset) const {
        if (offset < 0 || offset > size - 2) return 0;
        if (littleEndian) {
            return static_cast<quint16>(data[offset]) | (static_cast<quint16>(data[offset + 1]) << 8);
        } else {
            return (static_cast<quint16>(data[offset]) << 8) | static_cast<quint16>(data[offset + 1]);
        }
    }

    quint32 readU32(qint64 offset) const {
        if (offset < 0 || offset > size - 4) return 0;
        if (littleEndian) {
            return static_cast<quint32>(data[offset]) |
                   (static_cast<quint32>(data[offset + 1]) << 8) |
                   (static_cast<quint32>(data[offset + 2]) << 16) |
                   (static_cast<quint32>(data[offset + 3]) << 24);
        } else {
            return (static_cast<quint32>(data[offset]) << 24) |
                   (static_cast<quint32>(data[offset + 1]) << 16) |
                   (static_cast<quint32>(data[offset + 2]) << 8) |
                   static_cast<quint32>(data[offset + 3]);
        }
    }

    double readRational(qint64 offset) const {
        quint32 num = readU32(offset);
        quint32 den = readU32(offset + 4);
        if (den == 0) return 0.0;
        return static_cast<double>(num) / static_cast<double>(den);
    }

    QString readAscii(qint64 offset, qint64 length) const {
        if (offset < 0 || offset >= size) return {};
        const qint64 maxLen = std::min(length, size - offset);
        qint64 actualLen = 0;
        while (actualLen < maxLen && data[offset + actualLen] != 0) {
            actualLen++;
        }
        return QString::fromUtf8(reinterpret_cast<const char*>(data + offset), actualLen).trimmed();
    }
};

bool parseTiffBlock(const quint8* tiffData, qint64 tiffSize, ExifMetadata& meta)
{
    if (!tiffData || tiffSize < 8) return false;

    TiffContext ctx;
    ctx.data = tiffData;
    ctx.size = tiffSize;

    if (tiffData[0] == 'I' && tiffData[1] == 'I') {
        ctx.littleEndian = true;
    } else if (tiffData[0] == 'M' && tiffData[1] == 'M') {
        ctx.littleEndian = false;
    } else {
        return false;
    }

    quint16 magic = ctx.readU16(2);
    if (magic != 42) return false;

    quint32 ifd0Offset = ctx.readU32(4);
    if (ifd0Offset >= tiffSize) return false;

    quint32 exifIfdOffset = 0;
    quint32 gpsIfdOffset = 0;

    // Helper to extract value from entry
    auto getEntryOffsetOrValue = [&](qint64 entryStart, quint16 type, quint32 count) -> qint64 {
        int typeSize = 1;
        switch (type) {
        case 1: case 2: case 7: typeSize = 1; break;
        case 3: typeSize = 2; break;
        case 4: case 9: typeSize = 4; break;
        case 5: case 10: typeSize = 8; break;
        default: typeSize = 1; break;
        }
        const qint64 totalBytes = static_cast<qint64>(count) * typeSize;
        const qint64 offset = totalBytes <= 4 ? entryStart + 8 : ctx.readU32(entryStart + 8);
        return totalBytes <= tiffSize - offset ? offset : -1;
    };

    // Parse IFD0
    quint16 numEntries0 = ctx.readU16(ifd0Offset);
    for (int e = 0; e < numEntries0; ++e) {
        const qint64 entryOffset = static_cast<qint64>(ifd0Offset) + 2 + e * 12;
        if (entryOffset + 12 > tiffSize) break;

        quint16 tag = ctx.readU16(entryOffset);
        quint16 type = ctx.readU16(entryOffset + 2);
        quint32 count = ctx.readU32(entryOffset + 4);
        const qint64 valOffset = getEntryOffsetOrValue(entryOffset, type, count);
        if (valOffset < 0) continue;

        switch (tag) {
        case 0x010F: // Make
            meta.camera.make = ctx.readAscii(valOffset, count);
            meta.rawTags["Make"] = meta.camera.make;
            break;
        case 0x0110: // Model
            meta.camera.model = ctx.readAscii(valOffset, count);
            meta.rawTags["Model"] = meta.camera.model;
            break;
        case 0x0131: // Software
            meta.camera.software = ctx.readAscii(valOffset, count);
            meta.rawTags["Software"] = meta.camera.software;
            break;
        case 0x0132: // DateTime
            meta.timestamps.dateTime = ctx.readAscii(valOffset, count);
            meta.rawTags["DateTime"] = meta.timestamps.dateTime;
            break;
        case 0x0112: // Orientation
            meta.rawTags["Orientation"] = QString::number(ctx.readU16(valOffset));
            break;
        case 0x8769: // ExifIFDPointer
            exifIfdOffset = ctx.readU32(valOffset);
            break;
        case 0x8825: // GPSInfoIFDPointer
            gpsIfdOffset = ctx.readU32(valOffset);
            break;
        default:
            break;
        }
    }

    // Parse ExifIFD (SubIFD)
    if (exifIfdOffset > 0 && exifIfdOffset < tiffSize) {
        quint16 numSub = ctx.readU16(exifIfdOffset);
        for (int e = 0; e < numSub; ++e) {
            const qint64 entryOffset = static_cast<qint64>(exifIfdOffset) + 2 + e * 12;
            if (entryOffset + 12 > tiffSize) break;

            quint16 tag = ctx.readU16(entryOffset);
            quint16 type = ctx.readU16(entryOffset + 2);
            quint32 count = ctx.readU32(entryOffset + 4);
            const qint64 valOffset = getEntryOffsetOrValue(entryOffset, type, count);
            if (valOffset < 0) continue;

            switch (tag) {
            case 0x829A: { // ExposureTime
                double t = ctx.readRational(valOffset);
                if (t > 0.0 && t < 1.0) {
                    meta.camera.exposureTime = QString("1/%1s").arg(std::round(1.0 / t));
                } else if (t >= 1.0) {
                    meta.camera.exposureTime = QString("%1s").arg(t, 0, 'f', 1);
                }
                meta.rawTags["ExposureTime"] = meta.camera.exposureTime;
                break;
            }
            case 0x829D: { // FNumber
                double fn = ctx.readRational(valOffset);
                if (fn > 0.0) {
                    meta.camera.fNumber = QString("f/%1").arg(fn, 0, 'f', 1);
                }
                meta.rawTags["FNumber"] = meta.camera.fNumber;
                break;
            }
            case 0x8827: { // ISOSpeedRatings
                quint16 iso = ctx.readU16(valOffset);
                meta.camera.iso = QString("ISO %1").arg(iso);
                meta.rawTags["ISO"] = meta.camera.iso;
                break;
            }
            case 0x9003: // DateTimeOriginal
                meta.timestamps.dateTimeOriginal = ctx.readAscii(valOffset, count);
                meta.rawTags["DateTimeOriginal"] = meta.timestamps.dateTimeOriginal;
                break;
            case 0x9004: // DateTimeDigitized
                meta.timestamps.dateTimeDigitized = ctx.readAscii(valOffset, count);
                meta.rawTags["DateTimeDigitized"] = meta.timestamps.dateTimeDigitized;
                break;
            case 0x920A: { // FocalLength
                double fl = ctx.readRational(valOffset);
                if (fl > 0.0) {
                    meta.camera.focalLength = QString("%1 mm").arg(fl, 0, 'f', 1);
                }
                meta.rawTags["FocalLength"] = meta.camera.focalLength;
                break;
            }
            case 0xA434: // LensModel
                meta.camera.lensModel = ctx.readAscii(valOffset, count);
                meta.rawTags["LensModel"] = meta.camera.lensModel;
                break;
            case 0x9209: { // Flash
                quint16 fl = ctx.readU16(valOffset);
                meta.camera.flash = (fl & 0x1) ? "Fired" : "Did not fire";
                meta.rawTags["Flash"] = meta.camera.flash;
                break;
            }
            case 0xA001: { // ColorSpace
                quint16 cs = ctx.readU16(valOffset);
                meta.camera.colorSpace = (cs == 1) ? "sRGB" : (cs == 65535 ? "Uncalibrated / AdobeRGB" : QString::number(cs));
                meta.rawTags["ColorSpace"] = meta.camera.colorSpace;
                break;
            }
            default:
                break;
            }
        }
    }

    // Parse GPSInfoIFD
    if (gpsIfdOffset > 0 && gpsIfdOffset < tiffSize) {
        quint16 numGps = ctx.readU16(gpsIfdOffset);

        QChar latRef = 'N';
        QChar lonRef = 'E';
        double latDeg = 0.0, latMin = 0.0, latSec = 0.0;
        double lonDeg = 0.0, lonMin = 0.0, lonSec = 0.0;
        bool hasLat = false, hasLon = false;
        bool altBelowSeaLevel = false;

        for (int e = 0; e < numGps; ++e) {
            const qint64 entryOffset = static_cast<qint64>(gpsIfdOffset) + 2 + e * 12;
            if (entryOffset + 12 > tiffSize) break;

            quint16 tag = ctx.readU16(entryOffset);
            quint16 type = ctx.readU16(entryOffset + 2);
            quint32 count = ctx.readU32(entryOffset + 4);
            const qint64 valOffset = getEntryOffsetOrValue(entryOffset, type, count);
            if (valOffset < 0) continue;

            switch (tag) {
            case 0x0001: // GPSLatitudeRef
                if (valOffset < tiffSize) {
                    latRef = QChar(ctx.data[valOffset]).toUpper();
                }
                break;
            case 0x0002: // GPSLatitude (3 rationals)
                if (valOffset + 24 <= tiffSize) {
                    latDeg = ctx.readRational(valOffset);
                    latMin = ctx.readRational(valOffset + 8);
                    latSec = ctx.readRational(valOffset + 16);
                    hasLat = true;
                }
                break;
            case 0x0003: // GPSLongitudeRef
                if (valOffset < tiffSize) {
                    lonRef = QChar(ctx.data[valOffset]).toUpper();
                }
                break;
            case 0x0004: // GPSLongitude (3 rationals)
                if (valOffset + 24 <= tiffSize) {
                    lonDeg = ctx.readRational(valOffset);
                    lonMin = ctx.readRational(valOffset + 8);
                    lonSec = ctx.readRational(valOffset + 16);
                    hasLon = true;
                }
                break;
            case 0x0005: { // GPSAltitudeRef
                if (valOffset < tiffSize) {
                    quint8 ref = ctx.data[valOffset];
                    if (ref == 1) altBelowSeaLevel = true;
                }
                break;
            }
            case 0x0006: { // GPSAltitude
                if (valOffset + 8 <= tiffSize) {
                    meta.gps.altitude = ctx.readRational(valOffset);
                    meta.gps.hasAltitude = true;
                }
                break;
            }
            case 0x0007: { // GPSTimeStamp
                if (valOffset + 24 <= tiffSize) {
                    double h = ctx.readRational(valOffset);
                    double m = ctx.readRational(valOffset + 8);
                    double s = ctx.readRational(valOffset + 16);
                    meta.gps.timestamp = QString("%1:%2:%3 UTC")
                        .arg(static_cast<int>(h), 2, 10, QChar('0'))
                        .arg(static_cast<int>(m), 2, 10, QChar('0'))
                        .arg(static_cast<int>(s), 2, 10, QChar('0'));
                    meta.rawTags["GPSTimeStamp"] = meta.gps.timestamp;
                }
                break;
            }
            default:
                break;
            }
        }

        if (meta.gps.hasAltitude) {
            if (altBelowSeaLevel) {
                meta.gps.altitude = -std::abs(meta.gps.altitude);
            }
            meta.rawTags["GPSAltitude"] = QString("%1 m").arg(meta.gps.altitude, 0, 'f', 1);
        }

        if (hasLat && hasLon) {
            meta.gps.hasGps = true;
            meta.gps.latitude = latDeg + (latMin / 60.0) + (latSec / 3600.0);
            if (latRef == 'S') meta.gps.latitude = -meta.gps.latitude;

            meta.gps.longitude = lonDeg + (lonMin / 60.0) + (lonSec / 3600.0);
            if (lonRef == 'W') meta.gps.longitude = -meta.gps.longitude;

            meta.rawTags["GPSCoordinates"] = meta.gps.formattedCoordinates();
        }
    }
    return true;
}

template<class Visitor>
bool visitJpegSegments(QByteArrayView input, Visitor visit)
{
    const quint8* data = reinterpret_cast<const quint8*>(input.constData());
    const qsizetype size = input.size();
    if (size < 4 || data[0] != 0xFF || data[1] != 0xD8) return false;
    qsizetype pos = 2;
    bool inScan = false;
    while (pos < size) {
        if (inScan) {
            const qsizetype scanStart = pos;
            while (pos < size) {
                if (data[pos] != 0xFF) {
                    ++pos;
                    continue;
                }
                const qsizetype markerStart = pos++;
                while (pos < size && data[pos] == 0xFF) ++pos;
                if (pos == size) return false;
                if (data[pos] == 0 || (data[pos] >= 0xD0 && data[pos] <= 0xD7)) {
                    ++pos;
                    continue;
                }
                pos = markerStart;
                break;
            }
            visit(0, input.sliced(scanStart, pos - scanStart), QByteArrayView{});
        }

        if (pos == size || data[pos] != 0xFF) return false;
        const qsizetype segmentStart = pos++;
        while (pos < size && data[pos] == 0xFF) ++pos;
        if (pos == size) return false;
        const quint8 marker = data[pos++];
        if (marker == 0 || marker == 0xD8) return false;
        if (marker == 0xD9 || marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) {
            visit(marker, input.sliced(segmentStart, pos - segmentStart), QByteArrayView{});
            if (marker == 0xD9) return true;
            continue;
        }

        if (size - pos < 2) return false;
        const quint16 segmentLength = qFromBigEndian<quint16>(data + pos);
        if (segmentLength < 2 || segmentLength > size - pos) return false;
        const auto payload = input.sliced(pos + 2, segmentLength - 2);
        pos += segmentLength;
        visit(marker, input.sliced(segmentStart, pos - segmentStart), payload);
        inScan = marker == 0xDA || (inScan && marker == 0xDC);
    }
    return false;
}

// Losslessly strips metadata segments from JPEG bytes
QPair<QByteArray, QStringList> stripJpeg(const QByteArray& input)
{
    QStringList removed;
    QByteArray output = input.left(2); // SOI
    output.reserve(input.size());

    const bool parsed = visitJpegSegments(input, [&](quint8 marker, QByteArrayView segment, QByteArrayView payload) {
        QString description;
        if (marker == 0xE1) {
            if (payload.startsWith(QByteArrayView("Exif\0\0", 6))) {
                description = "EXIF (APP1)";
            } else if (payload.startsWith("http://ns.adobe.com/xap/1.0/")) {
                description = "XMP (APP1)";
            } else {
                description = "APP1 Metadata";
            }
        } else if (marker == 0xE2) {
            description = "APP2 (ICC Profile)";
        } else if (marker == 0xED) {
            description = "APP13 (Photoshop IRB / IPTC)";
        } else if (marker == 0xFE) {
            description = "COM (Comment)";
        } else if ((marker >= 0xE3 && marker <= 0xEC) || marker == 0xEF) {
            description = QString("APP%1").arg(marker - 0xE0);
        }

        if (description.isEmpty()) {
            output.append(segment.data(), segment.size());
        } else if (!removed.contains(description)) {
            removed.append(description);
        }
    });
    if (!parsed) return {};
    return {output, removed};
}

constexpr char PngSignature[] = "\x89PNG\r\n\x1a\n";

struct ImageChunk {
    QByteArrayView type;
    qsizetype payloadSize = 0;
    qsizetype totalSize = 0;
};

ImageChunk readPngChunk(QByteArrayView data, qsizetype pos)
{
    const qsizetype remaining = data.size() - pos;
    if (remaining < 12) return {};
    const quint32 length = qFromBigEndian<quint32>(data.data() + pos);
    if (length > static_cast<quint64>(remaining - 12)) return {};
    return {data.sliced(pos + 4, 4), static_cast<qsizetype>(length), 12 + static_cast<qsizetype>(length)};
}

qsizetype webpEnd(QByteArrayView data)
{
    if (data.size() < 12 || !data.startsWith("RIFF") || data.sliced(8, 4) != "WEBP") return 0;
    const quint32 size = qFromLittleEndian<quint32>(data.data() + 4);
    if (size < 4 || size > static_cast<quint64>(data.size() - 8)) return 0;
    return 8 + static_cast<qsizetype>(size);
}

ImageChunk readWebpChunk(QByteArrayView data, qsizetype pos)
{
    const qsizetype remaining = data.size() - pos;
    if (remaining < 8) return {};
    const quint32 length = qFromLittleEndian<quint32>(data.data() + pos + 4);
    const quint64 paddedLength = static_cast<quint64>(length) + (length & 1);
    if (paddedLength > static_cast<quint64>(remaining - 8)) return {};
    return {data.sliced(pos, 4), static_cast<qsizetype>(length), 8 + static_cast<qsizetype>(paddedLength)};
}

bool isPreservedPngChunk(QByteArrayView type)
{
    return type == "IHDR" || type == "PLTE" || type == "IDAT" || type == "IEND" ||
           type == "sRGB" || type == "gAMA" || type == "cHRM" || type == "tRNS" ||
           type == "bKGD" || type == "pHYs" || type == "sBIT" ||
           type == "acTL" || type == "fcTL" || type == "fdAT";
}

// Losslessly strips metadata and non-critical private chunks from PNG bytes
QPair<QByteArray, QStringList> stripPng(const QByteArray& input)
{
    QStringList removed;
    if (!input.startsWith(PngSignature)) return {};

    QByteArray output = input.left(8);
    output.reserve(input.size());

    for (qsizetype pos = 8; pos < input.size();) {
        const auto chunk = readPngChunk(input, pos);
        if (!chunk.totalSize) return {};
        if (!isPreservedPngChunk(chunk.type)) {
            const QString desc = QString::fromLatin1(chunk.type) + " Chunk";
            if (!removed.contains(desc)) removed.append(desc);
        } else {
            output.append(input.constData() + pos, chunk.totalSize);
            if (chunk.type == "IEND") {
                if (chunk.payloadSize) return {};
                return {output, removed};
            }
        }
        pos += chunk.totalSize;
    }

    return {};
}

// Losslessly strips EXIF / XMP chunks from WebP bytes
QPair<QByteArray, QStringList> stripWebp(const QByteArray& input)
{
    QStringList removed;
    const qsizetype end = webpEnd(input);
    if (!end) return {};

    QByteArray output = input.left(12);
    output.reserve(end);

    for (qsizetype pos = 12; pos < end;) {
        const auto chunk = readWebpChunk(QByteArrayView(input).first(end), pos);
        if (!chunk.totalSize) return {};
        if (chunk.type == "EXIF" || chunk.type == "XMP " || chunk.type == "ICCP") {
            const QString desc = QString::fromLatin1(chunk.type).trimmed() + " Chunk";
            if (!removed.contains(desc)) removed.append(desc);
        } else {
            const qsizetype outputOffset = output.size();
            output.append(input.constData() + pos, chunk.totalSize);
            if (chunk.type == "VP8X" && chunk.payloadSize >= 10) {
                const auto flags = static_cast<quint8>(output[outputOffset + 8]);
                output[outputOffset + 8] = static_cast<char>(flags & ~(0x0C | 0x20)); // EXIF, XMP, and ICCP flags
            }
        }
        pos += chunk.totalSize;
    }

    // Fix RIFF size header
    quint32 newRiffSize = static_cast<quint32>(output.size() - 8);
    qToLittleEndian<quint32>(newRiffSize, reinterpret_cast<uchar*>(output.data() + 4));

    return {output, removed};
}

} // namespace

ExifMetadata ExifEngine::parse(const QString& filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        ExifMetadata meta;
        meta.filePath = filePath;
        meta.isValid = false;
        return meta;
    }
    if (file.size() < 0 || file.size() > MAX_EXIF_FILE_BYTES) {
        ExifMetadata meta;
        meta.filePath = filePath;
        meta.fileSizeBytes = file.size();
        meta.isValid = false;
        return meta;
    }
    QByteArray data = file.readAll();
    file.close();

    ExifMetadata meta = parseData(data, filePath);
    meta.filePath = filePath;
    meta.fileSizeBytes = data.size();
    return meta;
}

ExifMetadata ExifEngine::parseData(const QByteArray& data, const QString& filePath)
{
    ExifMetadata meta;
    meta.filePath = filePath;
    meta.fileSizeBytes = data.size();

    if (data.size() < 16) {
        return meta;
    }

    // Detect format
    const quint8* udata = reinterpret_cast<const quint8*>(data.constData());
    if (udata[0] == 0xFF && udata[1] == 0xD8) {
        meta.fileFormat = "JPEG";
    } else if (qstrncmp(data.constData(), "\x89PNG\r\n\x1a\n", 8) == 0) {
        meta.fileFormat = "PNG";
    } else if (qstrncmp(data.constData(), "RIFF", 4) == 0 && data.size() >= 12 && qstrncmp(data.constData() + 8, "WEBP", 4) == 0) {
        meta.fileFormat = "WebP";
    } else if ((udata[0] == 'I' && udata[1] == 'I' && udata[2] == 42) ||
               (udata[0] == 'M' && udata[1] == 'M' && udata[3] == 42)) {
        meta.fileFormat = "TIFF";
    } else {
        meta.fileFormat = "Unknown";
    }

    const QByteArrayView bytes(data);
    // 1. If JPEG: locate APP1 EXIF segments, including between scans
    if (meta.fileFormat == "JPEG") {
        const bool parsed = visitJpegSegments(bytes, [&](quint8 marker, QByteArrayView, QByteArrayView payload) {
            if (marker == 0xE1 && payload.startsWith(QByteArrayView("Exif\0\0", 6))) {
                parseTiffBlock(reinterpret_cast<const quint8*>(payload.data() + 6), payload.size() - 6, meta);
            } else if ((marker == 0xC0 || marker == 0xC2) && payload.size() >= 5) {
                meta.height = qFromBigEndian<quint16>(payload.data() + 1);
                meta.width = qFromBigEndian<quint16>(payload.data() + 3);
            }
        });
        if (!parsed) return meta;
        meta.isValid = true;
    }
    // 2. If PNG: locate eXIf chunk or IHDR
    else if (meta.fileFormat == "PNG") {
        bool reachedEnd = false;
        bool hasIhdr = false;
        for (qsizetype pos = 8; pos < bytes.size();) {
            const auto chunk = readPngChunk(bytes, pos);
            if (!chunk.totalSize) return meta;
            if (chunk.type == "IHDR") {
                if (chunk.payloadSize < 8) return meta;
                const quint32 w = qFromBigEndian<quint32>(udata + pos + 8);
                const quint32 h = qFromBigEndian<quint32>(udata + pos + 12);
                if (w == 0 || h == 0 ||
                    w > static_cast<quint32>(std::numeric_limits<int>::max()) ||
                    h > static_cast<quint32>(std::numeric_limits<int>::max())) {
                    return meta;
                }
                meta.width = static_cast<int>(w);
                meta.height = static_cast<int>(h);
                hasIhdr = true;
            } else if (chunk.type == "eXIf") {
                parseTiffBlock(udata + pos + 8, chunk.payloadSize, meta);
            } else if (chunk.type == "IEND") {
                reachedEnd = chunk.payloadSize == 0;
                break;
            }
            pos += chunk.totalSize;
        }
        if (!reachedEnd || !hasIhdr) return meta;
        meta.isValid = true;
    }
    // 3. If WebP: locate EXIF chunk
    else if (meta.fileFormat == "WebP") {
        const qsizetype end = webpEnd(bytes);
        if (!end) return meta;
        for (qsizetype pos = 12; pos < end;) {
            const auto chunk = readWebpChunk(bytes.first(end), pos);
            if (!chunk.totalSize) return meta;
            if (chunk.type == "EXIF") {
                auto tiff = bytes.sliced(pos + 8, chunk.payloadSize);
                if (tiff.startsWith(QByteArrayView("Exif\0\0", 6))) {
                    tiff = tiff.sliced(6);
                }
                parseTiffBlock(reinterpret_cast<const quint8*>(tiff.data()), tiff.size(), meta);
            }
            pos += chunk.totalSize;
        }
        meta.isValid = true;
    }
    // 4. If TIFF directly
    else if (meta.fileFormat == "TIFF") {
        meta.isValid = parseTiffBlock(udata, data.size(), meta);
    }

    // Try QImageReader to fill width/height if missing
    if (meta.isValid && (meta.width <= 0 || meta.height <= 0)) {
        QImageReader reader(filePath.isEmpty() ? QString() : filePath);
        if (!filePath.isEmpty() && reader.canRead()) {
            QSize sz = reader.size();
            meta.width = sz.width();
            meta.height = sz.height();
        }
    }

    return meta;
}

QPair<QByteArray, QStringList> ExifEngine::stripData(const QByteArray& inputData, const QString& format)
{
    // Dispatch by magic bytes before extension/format hint so renamed files still strip losslessly
    const auto* udata = reinterpret_cast<const quint8*>(inputData.constData());
    if (inputData.size() >= 2 && udata[0] == 0xFF && udata[1] == 0xD8) {
        return stripJpeg(inputData);
    }
    if (inputData.size() >= 8 && qstrncmp(inputData.constData(), "\x89PNG\r\n\x1a\n", 8) == 0) {
        return stripPng(inputData);
    }
    if (inputData.size() >= 12 && qstrncmp(inputData.constData(), "RIFF", 4) == 0 &&
        qstrncmp(inputData.constData() + 8, "WEBP", 4) == 0) {
        return stripWebp(inputData);
    }

    if (format.compare("JPEG", Qt::CaseInsensitive) == 0 ||
        format.compare("JPG", Qt::CaseInsensitive) == 0) {
        return stripJpeg(inputData);
    }
    if (format.compare("PNG", Qt::CaseInsensitive) == 0) {
        return stripPng(inputData);
    }
    if (format.compare("WEBP", Qt::CaseInsensitive) == 0) {
        return stripWebp(inputData);
    }

    // Fallback: re-encode via QImageReader with pixel limit guard
    QByteArray copy = inputData;
    QBuffer inBuf(&copy);
    if (!inBuf.open(QIODevice::ReadOnly)) {
        return {};
    }
    QImageReader reader(&inBuf);
    reader.setAutoTransform(true);
    const QSize declaredSize = reader.size();
    if (declaredSize.isValid() && declaredSize.width() > 0 && declaredSize.height() > 0 &&
        static_cast<qint64>(declaredSize.width()) * declaredSize.height() > image_common::DefaultMaxInputPixels) {
        return {};
    }
    const QImage img = reader.read();
    if (!img.isNull() &&
        static_cast<qint64>(img.width()) * img.height() <= image_common::DefaultMaxInputPixels) {
        QByteArray out;
        QBuffer outBuf(&out);
        if (outBuf.open(QIODevice::WriteOnly) &&
            img.save(&outBuf, format.isEmpty() ? "PNG" : format.toUtf8().constData())) {
            return {out, {"All Metadata (Re-encoded)"}};
        }
    }
    return {};
}

namespace {
StripResult stripImage(const QString& inputPath, const QString& outputPath, bool chooseUniqueName)
{
    StripResult res;
    res.outputPath = outputPath;

    QFile file(inputPath);
    if (!file.open(QIODevice::ReadOnly)) {
        res.errorMessage = "Failed to open input image file.";
        return res;
    }
    if (file.size() < 0 || file.size() > MAX_EXIF_FILE_BYTES) {
        res.errorMessage = QString("Input image exceeds maximum supported size (%1 MB).")
                               .arg(MAX_EXIF_FILE_BYTES / (1024 * 1024));
        return res;
    }
    const QByteArray inputData = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        res.errorMessage = "Failed to read input image file.";
        return res;
    }
    file.close();
    res.originalBytes = inputData.size();

    const QString ext = QFileInfo(inputPath).suffix();
    const auto [strippedBytes, removedList] = ExifEngine::stripData(inputData, ext);
    if (strippedBytes.isEmpty()) {
        res.errorMessage = "Failed to strip metadata.";
        return res;
    }

    const QFileInfo requested(outputPath);
    const QString suffix = requested.suffix().isEmpty() ? QString{} : "." + requested.suffix();
    QFile outFile;
    for (qsizetype index = 1;; ++index) {
        outFile.setFileName(res.outputPath);
        if (outFile.open(QIODevice::WriteOnly | QIODevice::NewOnly)) break;
        const QFileInfo occupied(res.outputPath);
        if (!occupied.exists() && !occupied.isSymLink()) {
            res.errorMessage = "Failed to open output file for writing.";
            return res;
        }
        if (!chooseUniqueName) {
            res.errorMessage = "Output file already exists.";
            return res;
        }
        const QString name = QStringLiteral("%1_%2%3").arg(requested.completeBaseName()).arg(index + 1).arg(suffix);
        res.outputPath = requested.dir().filePath(name);
    }

    if (outFile.write(strippedBytes) != strippedBytes.size() || !outFile.flush()) {
        outFile.close();
        res.errorMessage = "Failed to write the complete output image.";
        if (!outFile.remove()) {
            res.errorMessage = QStringLiteral("Failed to write complete output. Incomplete file remains at %1.").arg(res.outputPath);
        }
        return res;
    }
    outFile.close();

    res.success = true;
    res.strippedBytes = strippedBytes.size();
    res.removedSegments = removedList;
    res.isLossless = !removedList.contains("All Metadata (Re-encoded)");
    return res;
}
} // namespace

StripResult ExifEngine::strip(const QString& inputPath, const QString& outputPath)
{
    return stripImage(inputPath, outputPath, false);
}

QList<StripResult> ExifEngine::batchStrip(const QStringList& filePaths, const QString& outputDir)
{
    QList<StripResult> results;
    results.reserve(filePaths.size());
    for (const auto& path : filePaths) {
        const QFileInfo source(path);
        const QDir destination = outputDir.isEmpty() ? source.dir() : QDir(outputDir);
        const QString suffix = source.suffix().isEmpty() ? QString{} : "." + source.suffix();
        const QString name = source.completeBaseName() + "_clean" + suffix;
        results.append(stripImage(path, destination.filePath(name), true));
    }
    return results;
}

} // namespace exif_tool
