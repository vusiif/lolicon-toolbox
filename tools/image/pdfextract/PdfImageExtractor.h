#pragma once
#include "PdfExtractorTypes.h"
#include <QString>
#include <QByteArray>
#include <QImage>

namespace pdfextract {

class PdfImageExtractor {
public:
    static constexpr int MaxScanPages = 2000;
    static constexpr int MaxImages = 2000;

    // Fast sanity check on whether the file exists and has a PDF signature.
    static bool isPdfFile(const QString& path);

    // Scans the PDF, parses page structures, and collects image metadata and thumbnails.
    static ScanResult scan(const QString& path,
                           const ScanOptions& options = {},
                           const Cancellation& cancel = {},
                           const ProgressCallback& progress = {});

    // Extracts a single full-resolution image as a QImage.
    static QImage extractFullImage(const QString& path,
                                   int pageNumber,
                                   int objectIndex,
                                   const Cancellation& cancel = {});

    // Preserves a standalone JPEG stream where possible, otherwise encodes a PNG.
    static QByteArray extractImageBytes(const QString& path,
                                        int pageNumber,
                                        int objectIndex,
                                        QString& outExtension,
                                        const Cancellation& cancel = {});

    // Batch exports all selected entries to targetDir. Existing files are never overwritten.
    static ExtractionResult exportImages(const QString& path,
                                         const QList<ImageEntry>& entries,
                                         const QString& targetDir,
                                         const Cancellation& cancel = {},
                                         const ProgressCallback& progress = {});

    // Safely saves byte payload to a non-existing file. Returns false if file exists or write fails.
    static bool saveNewFile(const QString& destinationPath, const QByteArray& data, QString& error);
};

} // namespace pdfextract
