#pragma once
#include <QString>
#include <QStringList>
#include <QMap>
#include <cmath>

namespace exif_tool {

constexpr qint64 MAX_EXIF_FILE_BYTES = 128LL * 1024 * 1024;

struct ExifGpsInfo {
    bool hasGps = false;
    double latitude = 0.0;
    double longitude = 0.0;
    double altitude = 0.0;
    bool hasAltitude = false;
    QString timestamp;

    QString formattedCoordinates() const {
        if (!hasGps) return {};
        const QString latRef = latitude >= 0 ? "N" : "S";
        const QString lonRef = longitude >= 0 ? "E" : "W";
        return QString("%1° %2, %3° %4")
            .arg(std::abs(latitude), 0, 'f', 5)
            .arg(latRef)
            .arg(std::abs(longitude), 0, 'f', 5)
            .arg(lonRef);
    }

    QString mapsUrl() const {
        if (!hasGps) return {};
        return QString("https://www.google.com/maps?q=%1,%2")
            .arg(latitude, 0, 'f', 6)
            .arg(longitude, 0, 'f', 6);
    }

    QString openStreetMapUrl() const {
        if (!hasGps) return {};
        return QString("https://www.openstreetmap.org/?mlat=%1&mlon=%2#map=16/%1/%2")
            .arg(latitude, 0, 'f', 6)
            .arg(longitude, 0, 'f', 6);
    }
};

struct ExifCameraInfo {
    QString make;
    QString model;
    QString lensModel;
    QString software;
    QString exposureTime;
    QString fNumber;
    QString iso;
    QString focalLength;
    QString flash;
    QString colorSpace;

    QString deviceDescription() const {
        QString cleanMake = make.trimmed();
        QString cleanModel = model.trimmed();
        if (cleanMake.isEmpty() && cleanModel.isEmpty()) return {};
        if (cleanMake.isEmpty()) return cleanModel;
        if (cleanModel.isEmpty()) return cleanMake;
        if (cleanModel.contains(cleanMake, Qt::CaseInsensitive)) {
            return cleanModel;
        }
        return QString("%1 %2").arg(cleanMake, cleanModel);
    }
};

struct ExifTimestampInfo {
    QString dateTimeOriginal;
    QString dateTimeDigitized;
    QString dateTime;
};

struct ExifMetadata {
    bool isValid = false;
    QString filePath;
    QString fileFormat;
    qint64 fileSizeBytes = 0;
    int width = 0;
    int height = 0;

    ExifCameraInfo camera;
    ExifGpsInfo gps;
    ExifTimestampInfo timestamps;
    QMap<QString, QString> rawTags;

    bool isClean() const {
        return !gps.hasGps &&
               camera.make.isEmpty() &&
               camera.model.isEmpty() &&
               camera.lensModel.isEmpty() &&
               camera.software.isEmpty() &&
               timestamps.dateTimeOriginal.isEmpty() &&
               timestamps.dateTimeDigitized.isEmpty() &&
               timestamps.dateTime.isEmpty();
    }
};

struct StripResult {
    bool success = false;
    QString outputPath;
    qint64 originalBytes = 0;
    qint64 strippedBytes = 0;
    QStringList removedSegments;
    bool isLossless = true;
    QString errorMessage;
};

} // namespace exif_tool
