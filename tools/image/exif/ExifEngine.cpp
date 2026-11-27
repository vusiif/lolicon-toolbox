#include "ExifEngine.h"

#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <QDir>
#include <QImage>
#include <QImageReader>
#include <QtEndian>
#include <cmath>

namespace exif_tool {

namespace {

struct TiffContext {
    const quint8* data = nullptr;
    int size = 0;
    bool littleEndian = true;

    quint16 readU16(int offset) const {
        if (offset < 0 || offset + 2 > size) return 0;
        if (littleEndian) {
            return static_cast<quint16>(data[offset]) | (static_cast<quint16>(data[offset + 1]) << 8);
        } else {
            return (static_cast<quint16>(data[offset]) << 8) | static_cast<quint16>(data[offset + 1]);
        }
    }

    quint32 readU32(int offset) const {
        if (offset < 0 || offset + 4 > size) return 0;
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

    double readRational(int offset) const {
        quint32 num = readU32(offset);
        quint32 den = readU32(offset + 4);
        if (den == 0) return 0.0;
        return static_cast<double>(num) / static_cast<double>(den);
    }

    QString readAscii(int offset, int length) const {
        if (offset < 0 || offset >= size) return {};
        int maxLen = std::min(length, size - offset);
        int actualLen = 0;
        while (actualLen < maxLen && data[offset + actualLen] != 0) {
            actualLen++;
        }
        return QString::fromUtf8(reinterpret_cast<const char*>(data + offset), actualLen).trimmed();
    }
};

void parseTiffBlock(const quint8* tiffData, int tiffSize, ExifMetadata& meta)
{
    if (!tiffData || tiffSize < 8) return;

    TiffContext ctx;
    ctx.data = tiffData;
    ctx.size = tiffSize;

    if (tiffData[0] == 'I' && tiffData[1] == 'I') {
        ctx.littleEndian = true;
    } else if (tiffData[0] == 'M' && tiffData[1] == 'M') {
        ctx.littleEndian = false;
    } else {
        return;
    }

    quint16 magic = ctx.readU16(2);
    if (magic != 42) return;

    quint32 ifd0Offset = ctx.readU32(4);
    if (ifd0Offset >= static_cast<quint32>(tiffSize)) return;

    quint32 exifIfdOffset = 0;
    quint32 gpsIfdOffset = 0;

    // Helper to extract value from entry
    auto getEntryOffsetOrValue = [&](int entryStart, quint16 type, quint32 count) -> int {
        int typeSize = 1;
        switch (type) {
        case 1: case 2: case 7: typeSize = 1; break;
        case 3: typeSize = 2; break;
        case 4: case 9: typeSize = 4; break;
        case 5: case 10: typeSize = 8; break;
        default: typeSize = 1; break;
        }
        int totalBytes = static_cast<int>(count) * typeSize;
        if (totalBytes <= 4) {
            return entryStart + 8;
        } else {
            return static_cast<int>(ctx.readU32(entryStart + 8));
        }
    };

    // Parse IFD0
    quint16 numEntries0 = ctx.readU16(static_cast<int>(ifd0Offset));
    for (int e = 0; e < numEntries0; ++e) {
        int entryOffset = static_cast<int>(ifd0Offset) + 2 + e * 12;
        if (entryOffset + 12 > tiffSize) break;

        quint16 tag = ctx.readU16(entryOffset);
        quint16 type = ctx.readU16(entryOffset + 2);
        quint32 count = ctx.readU32(entryOffset + 4);
        int valOffset = getEntryOffsetOrValue(entryOffset, type, count);

        switch (tag) {
        case 0x010F: // Make
            meta.camera.make = ctx.readAscii(valOffset, static_cast<int>(count));
            meta.rawTags["Make"] = meta.camera.make;
            break;
        case 0x0110: // Model
            meta.camera.model = ctx.readAscii(valOffset, static_cast<int>(count));
            meta.rawTags["Model"] = meta.camera.model;
            break;
        case 0x0131: // Software
            meta.camera.software = ctx.readAscii(valOffset, static_cast<int>(count));
            meta.rawTags["Software"] = meta.camera.software;
            break;
        case 0x0132: // DateTime
            meta.timestamps.dateTime = ctx.readAscii(valOffset, static_cast<int>(count));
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
    if (exifIfdOffset > 0 && exifIfdOffset < static_cast<quint32>(tiffSize)) {
        quint16 numSub = ctx.readU16(static_cast<int>(exifIfdOffset));
        for (int e = 0; e < numSub; ++e) {
            int entryOffset = static_cast<int>(exifIfdOffset) + 2 + e * 12;
            if (entryOffset + 12 > tiffSize) break;

            quint16 tag = ctx.readU16(entryOffset);
            quint16 type = ctx.readU16(entryOffset + 2);
            quint32 count = ctx.readU32(entryOffset + 4);
            int valOffset = getEntryOffsetOrValue(entryOffset, type, count);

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
                meta.timestamps.dateTimeOriginal = ctx.readAscii(valOffset, static_cast<int>(count));
                meta.rawTags["DateTimeOriginal"] = meta.timestamps.dateTimeOriginal;
                break;
            case 0x9004: // DateTimeDigitized
                meta.timestamps.dateTimeDigitized = ctx.readAscii(valOffset, static_cast<int>(count));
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
                meta.camera.lensModel = ctx.readAscii(valOffset, static_cast<int>(count));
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
    if (gpsIfdOffset > 0 && gpsIfdOffset < static_cast<quint32>(tiffSize)) {
        quint16 numGps = ctx.readU16(static_cast<int>(gpsIfdOffset));

        QChar latRef = 'N';
        QChar lonRef = 'E';
        double latDeg = 0.0, latMin = 0.0, latSec = 0.0;
        double lonDeg = 0.0, lonMin = 0.0, lonSec = 0.0;
        bool hasLat = false, hasLon = false;

        for (int e = 0; e < numGps; ++e) {
            int entryOffset = static_cast<int>(gpsIfdOffset) + 2 + e * 12;
            if (entryOffset + 12 > tiffSize) break;

            quint16 tag = ctx.readU16(entryOffset);
            quint16 type = ctx.readU16(entryOffset + 2);
            quint32 count = ctx.readU32(entryOffset + 4);
            int valOffset = getEntryOffsetOrValue(entryOffset, type, count);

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
                    if (ref == 1) meta.gps.altitude = -std::abs(meta.gps.altitude);
                }
                break;
            }
            case 0x0006: { // GPSAltitude
                if (valOffset + 8 <= tiffSize) {
                    meta.gps.altitude = ctx.readRational(valOffset);
                    meta.gps.hasAltitude = true;
                    meta.rawTags["GPSAltitude"] = QString("%1 m").arg(meta.gps.altitude, 0, 'f', 1);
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

        if (hasLat && hasLon) {
            meta.gps.hasGps = true;
            meta.gps.latitude = latDeg + (latMin / 60.0) + (latSec / 3600.0);
            if (latRef == 'S') meta.gps.latitude = -meta.gps.latitude;

            meta.gps.longitude = lonDeg + (lonMin / 60.0) + (lonSec / 3600.0);
            if (lonRef == 'W') meta.gps.longitude = -meta.gps.longitude;

            meta.rawTags["GPSCoordinates"] = meta.gps.formattedCoordinates();
        }
    }
}

// Losslessly strips metadata segments from JPEG bytes
QPair<QByteArray, QStringList> stripJpeg(const QByteArray& input)
{
    QStringList removed;
    if (input.size() < 4) return {input, removed};

    const quint8* data = reinterpret_cast<const quint8*>(input.constData());
    int size = input.size();

    if (data[0] != 0xFF || data[1] != 0xD8) {
        return {input, removed};
    }

    QByteArray output;
    output.reserve(size);
    output.append(reinterpret_cast<const char*>(data), 2); // SOI

    int pos = 2;
    while (pos < size) {
        if (data[pos] != 0xFF) {
            pos++;
            continue;
        }

        quint8 marker = data[pos + 1];
        if (marker == 0xD8) { // SOI inside?
            pos += 2;
            continue;
        }
        if (marker == 0xD9) { // EOI
            output.append("\xFF\xD9", 2);
            break;
        }
        if (marker == 0x00 || (marker >= 0xD0 && marker <= 0xD7)) {
            // Stray or RST
            output.append(reinterpret_cast<const char*>(data + pos), 2);
            pos += 2;
            continue;
        }

        if (pos + 4 > size) break;
        int segLen = (static_cast<int>(data[pos + 2]) << 8) | static_cast<int>(data[pos + 3]);
        if (pos + 2 + segLen > size) break;

        // Check if segment is metadata to remove:
        // 0xE1 (APP1: EXIF / XMP), 0xE2 (APP2: ICC/FlashPix), 0xED (APP13: Photoshop/IPTC), 0xFE (COM: Comment)
        bool isMetadata = false;
        QString segDesc;
        if (marker == 0xE1) {
            isMetadata = true;
            if (pos + 10 <= size && qstrncmp(reinterpret_cast<const char*>(data + pos + 4), "Exif\0\0", 6) == 0) {
                segDesc = "EXIF (APP1)";
            } else if (pos + 32 <= size && qstrncmp(reinterpret_cast<const char*>(data + pos + 4), "http://ns.adobe.com/xap/1.0/", 28) == 0) {
                segDesc = "XMP (APP1)";
            } else {
                segDesc = "APP1 Metadata";
            }
        } else if (marker == 0xE2) {
            isMetadata = true;
            segDesc = "APP2 (ICC Profile)";
        } else if (marker == 0xED) {
            isMetadata = true;
            segDesc = "APP13 (Photoshop IRB / IPTC)";
        } else if (marker == 0xFE) {
            isMetadata = true;
            segDesc = "COM (Comment)";
        } else if (marker >= 0xE3 && marker <= 0xEC) {
            isMetadata = true;
            segDesc = QString("APP%1").arg(marker - 0xE0);
        }

        if (isMetadata) {
            if (!removed.contains(segDesc)) removed.append(segDesc);
            pos += 2 + segLen;
        } else {
            // Keep segment
            output.append(reinterpret_cast<const char*>(data + pos), 2 + segLen);
            pos += 2 + segLen;

            if (marker == 0xDA) { // SOS (Start of Scan) - rest of data is entropy stream
                while (pos < size) {
                    if (data[pos] == 0xFF && pos + 1 < size && data[pos + 1] == 0xD9) {
                        output.append("\xFF\xD9", 2);
                        pos = size;
                        break;
                    }
                    output.append(static_cast<char>(data[pos]));
                    pos++;
                }
                break;
            }
        }
    }

    return {output, removed};
}

// Losslessly strips ancillary metadata chunks from PNG bytes
QPair<QByteArray, QStringList> stripPng(const QByteArray& input)
{
    QStringList removed;
    if (input.size() < 8) return {input, removed};

    static const char pngSig[8] = {'\x89', 'P', 'N', 'G', '\x0D', '\x0A', '\x1A', '\x0A'};
    if (qstrncmp(input.constData(), pngSig, 8) != 0) return {input, removed};

    QByteArray output;
    output.reserve(input.size());
    output.append(pngSig, 8);

    int pos = 8;
    int size = input.size();

    while (pos + 8 <= size) {
        quint32 len = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(input.constData() + pos));
        QByteArray chunkType = input.mid(pos + 4, 4);
        int totalChunkLen = 12 + static_cast<int>(len);

        if (pos + totalChunkLen > size) break;

        // Ancillary metadata chunk types
        bool isMetadata = (chunkType == "eXIf" || chunkType == "tEXt" ||
                           chunkType == "zTXt" || chunkType == "iTXt" ||
                           chunkType == "tIME");

        if (isMetadata) {
            QString desc = QString::fromLatin1(chunkType) + " Chunk";
            if (!removed.contains(desc)) removed.append(desc);
            pos += totalChunkLen;
        } else {
            output.append(input.constData() + pos, totalChunkLen);
            pos += totalChunkLen;
            if (chunkType == "IEND") break;
        }
    }

    return {output, removed};
}

// Losslessly strips EXIF / XMP chunks from WebP bytes
QPair<QByteArray, QStringList> stripWebp(const QByteArray& input)
{
    QStringList removed;
    if (input.size() < 12) return {input, removed};

    if (qstrncmp(input.constData(), "RIFF", 4) != 0 ||
        qstrncmp(input.constData() + 8, "WEBP", 4) != 0) {
        return {input, removed};
    }

    QByteArray output;
    output.reserve(input.size());
    output.append(input.constData(), 12);

    int pos = 12;
    int size = input.size();

    while (pos + 8 <= size) {
        QByteArray fourcc = input.mid(pos, 4);
        quint32 len = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(input.constData() + pos + 4));
        int pad = (len % 2 == 1) ? 1 : 0;
        int chunkTotal = 8 + static_cast<int>(len) + pad;

        if (pos + chunkTotal > size) break;

        if (fourcc == "EXIF" || fourcc == "XMP ") {
            QString desc = QString::fromLatin1(fourcc).trimmed() + " Chunk";
            if (!removed.contains(desc)) removed.append(desc);
            pos += chunkTotal;
        } else {
            if (fourcc == "VP8X" && len >= 10) {
                // Clear EXIF flag (bit 3) and XMP flag (bit 2) in VP8X flags byte (byte 8)
                QByteArray vp8xData = input.mid(pos, chunkTotal);
                quint8 flags = static_cast<quint8>(vp8xData[8]);
                flags &= ~0x08; // clear EXIF
                flags &= ~0x04; // clear XMP
                vp8xData[8] = static_cast<char>(flags);
                output.append(vp8xData);
            } else {
                output.append(input.constData() + pos, chunkTotal);
            }
            pos += chunkTotal;
        }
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

    // 1. If JPEG: locate APP1 EXIF segment
    if (meta.fileFormat == "JPEG") {
        int pos = 2;
        int size = data.size();
        while (pos + 4 <= size) {
            if (udata[pos] != 0xFF) { pos++; continue; }
            quint8 marker = udata[pos + 1];
            if (marker == 0xD9 || marker == 0xDA) break;
            int segLen = (static_cast<int>(udata[pos + 2]) << 8) | static_cast<int>(udata[pos + 3]);
            if (pos + 2 + segLen > size) break;

            if (marker == 0xE1 && segLen >= 8) {
                // Check for "Exif\0\0"
                if (qstrncmp(data.constData() + pos + 4, "Exif\0\0", 6) == 0) {
                    const quint8* tiffStart = udata + pos + 10;
                    int tiffSize = segLen - 8;
                    parseTiffBlock(tiffStart, tiffSize, meta);
                    meta.isValid = true;
                }
            } else if ((marker == 0xC0 || marker == 0xC2) && segLen >= 7) {
                meta.height = (static_cast<int>(udata[pos + 5]) << 8) | static_cast<int>(udata[pos + 6]);
                meta.width = (static_cast<int>(udata[pos + 7]) << 8) | static_cast<int>(udata[pos + 8]);
            }
            pos += 2 + segLen;
        }
    }
    // 2. If PNG: locate eXIf chunk or IHDR
    else if (meta.fileFormat == "PNG") {
        int pos = 8;
        int size = data.size();
        while (pos + 8 <= size) {
            quint32 len = qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + pos));
            QByteArray chunkType = data.mid(pos + 4, 4);
            int totalChunkLen = 12 + static_cast<int>(len);
            if (pos + totalChunkLen > size) break;

            if (chunkType == "IHDR" && len >= 8) {
                meta.width = static_cast<int>(qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + pos + 8)));
                meta.height = static_cast<int>(qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + pos + 12)));
            } else if (chunkType == "eXIf" && len >= 8) {
                const quint8* tiffStart = udata + pos + 8;
                parseTiffBlock(tiffStart, static_cast<int>(len), meta);
                meta.isValid = true;
            }
            pos += totalChunkLen;
        }
    }
    // 3. If WebP: locate EXIF chunk
    else if (meta.fileFormat == "WebP") {
        int pos = 12;
        int size = data.size();
        while (pos + 8 <= size) {
            QByteArray fourcc = data.mid(pos, 4);
            quint32 len = qFromLittleEndian<quint32>(reinterpret_cast<const uchar*>(data.constData() + pos + 4));
            int pad = (len % 2 == 1) ? 1 : 0;
            int chunkTotal = 8 + static_cast<int>(len) + pad;
            if (pos + chunkTotal > size) break;

            if (fourcc == "EXIF" && len >= 8) {
                const quint8* tiffStart = udata + pos + 8;
                int tiffLen = static_cast<int>(len);
                // Sometimes WebP has "Exif\0\0" header
                if (qstrncmp(reinterpret_cast<const char*>(tiffStart), "Exif\0\0", 6) == 0) {
                    tiffStart += 6;
                    tiffLen -= 6;
                }
                parseTiffBlock(tiffStart, tiffLen, meta);
                meta.isValid = true;
            }
            pos += chunkTotal;
        }
    }
    // 4. If TIFF directly
    else if (meta.fileFormat == "TIFF") {
        parseTiffBlock(udata, data.size(), meta);
        meta.isValid = true;
    }

    // Try QImageReader to fill width/height if missing
    if (meta.width <= 0 || meta.height <= 0) {
        QImageReader reader(filePath.isEmpty() ? QString() : filePath);
        if (!filePath.isEmpty() && reader.canRead()) {
            QSize sz = reader.size();
            meta.width = sz.width();
            meta.height = sz.height();
        }
    }

    meta.isValid = true;
    return meta;
}

QPair<QByteArray, QStringList> ExifEngine::stripData(const QByteArray& inputData, const QString& format)
{
    if (format.compare("JPEG", Qt::CaseInsensitive) == 0 ||
        format.compare("JPG", Qt::CaseInsensitive) == 0 ||
        (inputData.size() >= 2 && reinterpret_cast<const quint8*>(inputData.constData())[0] == 0xFF && reinterpret_cast<const quint8*>(inputData.constData())[1] == 0xD8)) {
        return stripJpeg(inputData);
    }
    if (format.compare("PNG", Qt::CaseInsensitive) == 0 ||
        (inputData.size() >= 8 && qstrncmp(inputData.constData(), "\x89PNG\r\n\x1a\n", 8) == 0)) {
        return stripPng(inputData);
    }
    if (format.compare("WEBP", Qt::CaseInsensitive) == 0 ||
        (inputData.size() >= 12 && qstrncmp(inputData.constData(), "RIFF", 4) == 0 && qstrncmp(inputData.constData() + 8, "WEBP", 4) == 0)) {
        return stripWebp(inputData);
    }

    // Fallback: re-encode via QImage
    QImage img;
    if (img.loadFromData(inputData)) {
        QByteArray out;
        QBuffer buf(&out);
        buf.open(QIODevice::WriteOnly);
        img.save(&buf, format.isEmpty() ? "PNG" : format.toUtf8().constData());
        return {out, {"All Metadata (Re-encoded)"}};
    }
    return {inputData, {}};
}

StripResult ExifEngine::strip(const QString& inputPath, const QString& outputPath)
{
    StripResult res;
    res.outputPath = outputPath;

    QFile file(inputPath);
    if (!file.open(QIODevice::ReadOnly)) {
        res.success = false;
        res.errorMessage = "Failed to open input image file.";
        return res;
    }
    QByteArray inputData = file.readAll();
    file.close();

    res.originalBytes = inputData.size();

    QFileInfo fi(inputPath);
    QString ext = fi.suffix().toUpper();

    auto [strippedBytes, removedList] = stripData(inputData, ext);
    if (strippedBytes.isEmpty()) {
        res.success = false;
        res.errorMessage = "Failed to strip metadata.";
        return res;
    }

    QFile outFile(outputPath);
    if (!outFile.open(QIODevice::WriteOnly)) {
        res.success = false;
        res.errorMessage = "Failed to open output file for writing.";
        return res;
    }

    outFile.write(strippedBytes);
    outFile.close();

    res.success = true;
    res.strippedBytes = strippedBytes.size();
    res.removedSegments = removedList;
    res.isLossless = true;
    return res;
}

QList<StripResult> ExifEngine::batchStrip(const QStringList& filePaths, const QString& outputDir)
{
    QList<StripResult> results;
    for (const QString& path : filePaths) {
        QFileInfo fi(path);
        QString outPath;
        if (outputDir.isEmpty() || !QDir(outputDir).exists()) {
            outPath = fi.dir().filePath(fi.baseName() + "_clean." + fi.suffix());
        } else {
            outPath = QDir(outputDir).filePath(fi.baseName() + "_clean." + fi.suffix());
        }
        results.append(strip(path, outPath));
    }
    return results;
}

} // namespace exif_tool
