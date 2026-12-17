#pragma once
#include <QString>
#include <QList>
#include <QImage>
#include <memory>
#include <atomic>
#include <functional>

namespace pdfextract {

using Cancellation = std::shared_ptr<std::atomic_bool>;
using ProgressCallback = std::function<void(int current, int total, const QString& status)>;

enum class ImageFormat {
    Jpeg,
    Png,
    Tiff,
    RawBitmap,
    Unknown
};

struct ImageEntry {
    int id = 0;
    int pageNumber = 1;            // 1-based page number for display
    int objectIndex = 0;           // Index of the image in the page's resource traversal
    int width = 0;
    int height = 0;
    qint64 byteSize = 0;
    ImageFormat format = ImageFormat::Unknown;
    QString formatName;            // e.g., "JPEG", "PNG", "TIFF"
    QImage thumbnail;              // Low-resolution thumbnail for UI cards
    bool isMask = false;           // Whether the object is an image mask / transparency
    bool selected = true;          // Selection flag for batch export
};

struct ScanResult {
    QString filePath;
    int pageCount = 0;
    QList<ImageEntry> images;
    bool cancelled = false;
    bool truncated = false;
    QString warning;
    QString error;

    [[nodiscard]] bool success() const {
        return error.isEmpty() && !cancelled;
    }
};

struct ExtractionResult {
    int exportedCount = 0;
    int failedCount = 0;
    QString targetDir;
    QStringList exportedPaths;
    bool cancelled = false;
    QString error;

    [[nodiscard]] bool success() const {
        return error.isEmpty() && !cancelled && failedCount == 0;
    }
};

struct ScanOptions {
    int minWidth = 16;             // Minimum width in pixels to ignore tiny decorative icons
    int minHeight = 16;            // Minimum height in pixels
    bool includeMasks = false;     // Whether to include alpha masks as separate images
    int thumbnailMaxDim = 180;     // Max dimension for thumbnail rendering
    int maxPages = 2000;           // Hard page scan limit (clamped to PdfImageExtractor::MaxScanPages)
    int maxImages = 2000;          // Hard image count limit (clamped to PdfImageExtractor::MaxImages)
};

} // namespace pdfextract
