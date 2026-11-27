#pragma once
#include "ExifTypes.h"
#include <QByteArray>
#include <QString>
#include <QPair>

namespace exif_tool {

class ExifEngine {
public:
    // Parse EXIF, GPS, camera and metadata from image file
    static ExifMetadata parse(const QString& filePath);

    // Parse EXIF from raw image data
    static ExifMetadata parseData(const QByteArray& data, const QString& filePath = QString());

    // Losslessly strip all EXIF, XMP, IPTC, ICC, and privacy metadata
    static StripResult strip(const QString& inputPath, const QString& outputPath);

    // Strip metadata from in-memory byte buffer
    static QPair<QByteArray, QStringList> stripData(const QByteArray& inputData, const QString& format);

    // Batch strip a list of files into a target directory
    static QList<StripResult> batchStrip(const QStringList& filePaths, const QString& outputDir);
};

} // namespace exif_tool
