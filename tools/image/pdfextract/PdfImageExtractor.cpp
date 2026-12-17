#include "PdfImageExtractor.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QBuffer>
#include <QSet>
#include <algorithm>
#include <cstring>
#include <limits>

// MuPDF C headers
extern "C" {
#include <mupdf/fitz.h>
#include <mupdf/pdf.h>
}

namespace pdfextract {
namespace {

constexpr int MaxImageDimension = 16384;
constexpr qint64 MaxImageBytes = 128LL * 1024 * 1024;

struct ContextGuard {
    fz_context* ctx = nullptr;
    ContextGuard() {
        ctx = fz_new_context(nullptr, nullptr, FZ_STORE_DEFAULT);
        if (ctx) {
            fz_register_document_handlers(ctx);
        }
    }
    ~ContextGuard() {
        if (ctx) {
            fz_drop_context(ctx);
        }
    }
    [[nodiscard]] fz_context* get() const { return ctx; }
    operator fz_context*() const { return ctx; }
};

QList<pdf_obj*> pageImages(fz_context* ctx, pdf_page* page, const Cancellation& cancel) {
    struct Frame {
        pdf_obj* objects;
        int index;
        int count;
    };
    QList<pdf_obj*> images;
    QList<Frame> frames;
    QSet<pdf_obj*> visitedForms;
    const auto pushResources = [&](pdf_obj* resources) {
        pdf_obj* objects = pdf_dict_get(ctx, resources, PDF_NAME(XObject));
        if (pdf_is_dict(ctx, objects)) frames.append(Frame{objects, 0, pdf_dict_len(ctx, objects)});
    };

    fz_var(images);
    fz_try(ctx) {
        pushResources(pdf_page_resources(ctx, page));
        while (!frames.isEmpty() && !(cancel && cancel->load())) {
            auto& frame = frames.last();
            if (frame.index == frame.count) {
                frames.removeLast();
                continue;
            }

            pdf_obj* obj = pdf_dict_get_val(ctx, frame.objects, frame.index++);
            if (!pdf_is_dict(ctx, obj)) continue;
            pdf_obj* type = pdf_dict_get(ctx, obj, PDF_NAME(Subtype));
            if (pdf_name_eq(ctx, type, PDF_NAME(Image))) {
                images.append(obj);
            } else if (pdf_name_eq(ctx, type, PDF_NAME(Form))) {
                pdf_obj* form = pdf_resolve_indirect_chain(ctx, obj);
                if (form && !visitedForms.contains(form)) {
                    visitedForms.insert(form);
                    pushResources(pdf_dict_get(ctx, form, PDF_NAME(Resources)));
                }
            }
        }
    }
    fz_catch(ctx) {
        // Preserve entries already collected from this page.
    }
    return images;
}

QImage pixmapToQImage(fz_context* ctx, fz_pixmap* pix) {
    if (!ctx || !pix || pix->w <= 0 || pix->h <= 0 ||
        pix->w > MaxImageDimension || pix->h > MaxImageDimension || !pix->samples) {
        return {};
    }

    fz_pixmap* rgbPix = nullptr;
    bool freeRgbPix = false;
    fz_var(rgbPix);
    fz_var(freeRgbPix);

    // Convert CMYK or other non-RGB colorspaces to standard RGB
    if (pix->colorspace && pix->colorspace != fz_device_rgb(ctx) && pix->colorspace != fz_device_gray(ctx)) {
        fz_try(ctx) {
            rgbPix = fz_convert_pixmap(ctx, pix, fz_device_rgb(ctx), nullptr, nullptr, fz_default_color_params, 1);
            freeRgbPix = true;
        }
        fz_catch(ctx) {
            rgbPix = nullptr;
            freeRgbPix = false;
        }
    } else {
        rgbPix = pix;
    }

    if (!rgbPix) {
        return {};
    }

    QImage result;
    const int w = rgbPix->w;
    const int h = rgbPix->h;
    const int n = rgbPix->n;
    const int stride = rgbPix->stride;
    const unsigned char* samples = rgbPix->samples;

    if (w > 0 && h > 0 && w <= MaxImageDimension && h <= MaxImageDimension &&
        stride > 0 && samples && static_cast<qint64>(h) * stride <= MaxImageBytes) {
        if (n == 4 && rgbPix->alpha) {
            const QImage view(samples, w, h, stride, QImage::Format_RGBA8888_Premultiplied);
            if (!view.isNull()) result = view.copy();
        } else if (n == 3) {
            const QImage view(samples, w, h, stride, QImage::Format_RGB888);
            if (!view.isNull()) result = view.copy();
        } else if (n == 1) {
            const QImage view(samples, w, h, stride, QImage::Format_Grayscale8);
            if (!view.isNull()) result = view.copy();
        } else if (n == 2 && rgbPix->alpha) {
            // Gray + Alpha (MuPDF pixmaps use premultiplied alpha)
            QImage tmp(w, h, QImage::Format_ARGB32_Premultiplied);
            if (!tmp.isNull()) {
                for (int y = 0; y < h; ++y) {
                    const unsigned char* src = samples + static_cast<qsizetype>(y) * stride;
                    auto* dst = reinterpret_cast<QRgb*>(tmp.scanLine(y));
                    for (int x = 0; x < w; ++x) {
                        const unsigned char g = src[x * 2];
                        const unsigned char a = src[x * 2 + 1];
                        dst[x] = qRgba(g, g, g, a);
                    }
                }
                result = tmp;
            }
        }
    }

    if (freeRgbPix && rgbPix) {
        fz_drop_pixmap(ctx, rgbPix);
    }

    if (result.isNull()) {
        return {};
    }
    return result;
}

QImage loadImage(fz_context* ctx, pdf_document* doc, pdf_obj* obj,
                 int* targetWidth = nullptr, int* targetHeight = nullptr) {
    if (targetWidth && targetHeight) {
        if (*targetWidth <= 0 || *targetHeight <= 0 ||
            *targetWidth > MaxImageDimension || *targetHeight > MaxImageDimension) {
            return {};
        }
    }

    fz_image* image = nullptr;
    fz_pixmap* pixmap = nullptr;
    fz_var(image);
    fz_var(pixmap);

    fz_try(ctx) {
        image = pdf_load_image(ctx, doc, obj);
        if (image) {
            if (!targetWidth && !targetHeight) {
                const int w = image->w;
                const int h = image->h;
                const int channels = std::max(1, static_cast<int>(image->n));
                if (w <= 0 || h <= 0 || w > MaxImageDimension || h > MaxImageDimension ||
                    static_cast<qint64>(w) * h > MaxImageBytes / channels) {
                    fz_drop_image(ctx, image);
                    image = nullptr;
                }
            }
            if (image) {
                pixmap = fz_get_pixmap_from_image(ctx, image, nullptr, nullptr, targetWidth, targetHeight);
            }
        }
    }
    fz_catch(ctx) {
        fz_drop_image(ctx, image);
        return {};
    }

    if (!pixmap) {
        fz_drop_image(ctx, image);
        return {};
    }

    const QImage result = pixmapToQImage(ctx, pixmap);
    fz_drop_pixmap(ctx, pixmap);
    fz_drop_image(ctx, image);
    return result;
}

QByteArray loadDirectJpeg(fz_context* ctx, pdf_obj* obj) {
    fz_buffer* buffer = nullptr;
    bool validDims = false;
    fz_var(buffer);
    fz_var(validDims);

    fz_try(ctx) {
        const int w = pdf_to_int(ctx, pdf_dict_get(ctx, obj, PDF_NAME(Width)));
        const int h = pdf_to_int(ctx, pdf_dict_get(ctx, obj, PDF_NAME(Height)));
        validDims = (w > 0 && h > 0 && w <= MaxImageDimension && h <= MaxImageDimension);
        if (validDims) {
            pdf_obj* filter = pdf_dict_get(ctx, obj, PDF_NAME(Filter));
            if (pdf_is_array(ctx, filter) && pdf_array_len(ctx, filter) == 1) {
                filter = pdf_array_get(ctx, filter, 0);
            }
            if (pdf_name_eq(ctx, filter, PDF_NAME(DCTDecode))) {
                buffer = pdf_load_raw_stream(ctx, obj);
            }
        }
    }
    fz_catch(ctx) {
        return {};
    }
    if (!validDims || !buffer) return {};

    QByteArray result;
    unsigned char* data = nullptr;
    const size_t size = fz_buffer_storage(ctx, buffer, &data);
    if (data && size >= 3 && size <= static_cast<size_t>(MaxImageBytes) &&
        size <= static_cast<size_t>(std::numeric_limits<qsizetype>::max()) &&
        data[0] == 0xFF && data[1] == 0xD8 && data[2] == 0xFF) {
        result = QByteArray(reinterpret_cast<const char*>(data), static_cast<qsizetype>(size));
    }
    fz_drop_buffer(ctx, buffer);
    return result;
}

QByteArray extractObjectBytes(fz_context* ctx, pdf_document* doc, pdf_obj* obj, QString& outExtension) {
    outExtension = QStringLiteral("png");
    QByteArray bytes = loadDirectJpeg(ctx, obj);
    if (!bytes.isEmpty()) {
        outExtension = QStringLiteral("jpg");
        return bytes;
    }

    const QImage image = loadImage(ctx, doc, obj);
    QBuffer buffer(&bytes);
    if (image.isNull() || !buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, "PNG")) {
        return QByteArray{};
    }
    return bytes;
}

template <typename Result, typename Read>
Result readPageImage(const QString& path, int pageNumber, int objectIndex,
                     const Cancellation& cancel, Read read) {
    if (pageNumber < 1 || objectIndex < 0 || (cancel && cancel->load())) return {};

    ContextGuard guard;
    fz_context* ctx = guard.get();
    if (!ctx) return {};

    const QByteArray pathUtf8 = path.toUtf8();
    pdf_document* doc = nullptr;
    pdf_page* page = nullptr;
    fz_var(doc);
    fz_var(page);
    fz_try(ctx) {
        doc = pdf_open_document(ctx, pathUtf8.constData());
        page = pdf_load_page(ctx, doc, pageNumber - 1);
    }
    fz_catch(ctx) {
        pdf_drop_document(ctx, doc);
        return {};
    }

    Result result;
    if (page) {
        const auto images = pageImages(ctx, page, cancel);
        if (objectIndex < images.size() && !(cancel && cancel->load())) {
            result = read(ctx, doc, images[objectIndex]);
        }
    }
    pdf_drop_page(ctx, page);
    pdf_drop_document(ctx, doc);
    return result;
}

ImageFormat detectFormat(fz_context* ctx, pdf_obj* imageObj, QString& formatName) {
    pdf_obj* filter = pdf_dict_get(ctx, imageObj, PDF_NAME(Filter));
    formatName = QStringLiteral("PNG");

    if (!filter) {
        return ImageFormat::RawBitmap;
    }

    if (pdf_is_name(ctx, filter)) {
        const char* name = pdf_to_name(ctx, filter);
        if (std::strcmp(name, "DCTDecode") == 0) {
            formatName = QStringLiteral("JPEG");
            return ImageFormat::Jpeg;
        }
        if (std::strcmp(name, "JPXDecode") == 0) {
            formatName = QStringLiteral("JPEG2000");
            return ImageFormat::Jpeg;
        }
        if (std::strcmp(name, "CCITTFaxDecode") == 0 || std::strcmp(name, "JBIG2Decode") == 0) {
            formatName = QStringLiteral("TIFF");
            return ImageFormat::Tiff;
        }
        if (std::strcmp(name, "FlateDecode") == 0 || std::strcmp(name, "LZWDecode") == 0) {
            formatName = QStringLiteral("PNG");
            return ImageFormat::Png;
        }
    } else if (pdf_is_array(ctx, filter)) {
        const int len = pdf_array_len(ctx, filter);
        for (int i = 0; i < len; ++i) {
            pdf_obj* item = pdf_array_get(ctx, filter, i);
            if (pdf_is_name(ctx, item)) {
                const char* name = pdf_to_name(ctx, item);
                if (std::strcmp(name, "DCTDecode") == 0) {
                    formatName = QStringLiteral("JPEG");
                    return ImageFormat::Jpeg;
                }
            }
        }
    }

    return ImageFormat::Unknown;
}

bool loadImageMetadata(fz_context* ctx, pdf_obj* obj, ImageEntry& entry) {
    fz_try(ctx) {
        entry.isMask = pdf_to_bool(ctx, pdf_dict_get(ctx, obj, PDF_NAME(ImageMask)));
        entry.width = pdf_to_int(ctx, pdf_dict_get(ctx, obj, PDF_NAME(Width)));
        entry.height = pdf_to_int(ctx, pdf_dict_get(ctx, obj, PDF_NAME(Height)));
        entry.format = detectFormat(ctx, obj, entry.formatName);
    }
    fz_catch(ctx) {
        return false;
    }

    if (entry.width <= 0 || entry.height <= 0 ||
        entry.width > MaxImageDimension || entry.height > MaxImageDimension) {
        return false;
    }
    const auto pixels = static_cast<qint64>(entry.width) * entry.height;
    const int bytesPerPixel = entry.format == ImageFormat::Jpeg ? 1 : 3;
    if (pixels > MaxImageBytes / bytesPerPixel) return false;
    entry.byteSize = pixels * bytesPerPixel;
    return true;
}

} // namespace

bool PdfImageExtractor::isPdfFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }
    const QByteArray header = file.read(1024);
    return header.contains("%PDF-");
}

ScanResult PdfImageExtractor::scan(const QString& path,
                                   const ScanOptions& options,
                                   const Cancellation& cancel,
                                   const ProgressCallback& progress) {
    ScanResult result;
    result.filePath = path;

    if (cancel && cancel->load()) {
        result.cancelled = true;
        return result;
    }

    if (!QFile::exists(path)) {
        result.error = QStringLiteral("File does not exist.");
        return result;
    }

    ContextGuard guard;
    fz_context* ctx = guard.get();
    if (!ctx) {
        result.error = QStringLiteral("Failed to initialize PDF engine context.");
        return result;
    }

    pdf_document* doc = nullptr;
    const QByteArray pathUtf8 = path.toUtf8();
    fz_var(doc);

    fz_try(ctx) {
        doc = pdf_open_document(ctx, pathUtf8.constData());
    }
    fz_catch(ctx) {
        result.error = QString::fromUtf8(fz_caught_message(ctx));
        return result;
    }

    if (!doc) {
        result.error = QStringLiteral("Could not parse PDF document.");
        return result;
    }

    int pageCount = 0;
    fz_var(pageCount);
    fz_try(ctx) {
        pageCount = pdf_count_pages(ctx, doc);
    }
    fz_catch(ctx) {
        result.error = QString::fromUtf8(fz_caught_message(ctx));
        pdf_drop_document(ctx, doc);
        return result;
    }

    result.pageCount = pageCount;
    const int maxPages = std::clamp(options.maxPages, 1, MaxScanPages);
    const int maxImages = std::clamp(options.maxImages, 1, MaxImages);
    const int scanPageCount = std::min(pageCount, maxPages);
    if (pageCount > maxPages) {
        result.truncated = true;
        result.warning = QStringLiteral("Scan stopped at page limit (%1 of %2 pages).").arg(maxPages).arg(pageCount);
    }

    int nextId = 1;
    bool hitImageLimit = false;

    for (int p = 0; p < scanPageCount; ++p) {
        if (cancel && cancel->load()) {
            result.cancelled = true;
            pdf_drop_document(ctx, doc);
            return result;
        }

        if (progress) {
            progress(p + 1, scanPageCount, QStringLiteral("Scanning page %1 of %2...").arg(p + 1).arg(scanPageCount));
        }

        pdf_page* page = nullptr;
        fz_var(page);
        fz_try(ctx) {
            page = pdf_load_page(ctx, doc, p);
        }
        fz_catch(ctx) {
            continue;
        }
        if (!page) continue;

        const auto images = pageImages(ctx, page, cancel);
        for (int index = 0; index < images.size(); ++index) {
            if (cancel && cancel->load()) break;

            pdf_obj* obj = images[index];
            ImageEntry entry;
            if (!loadImageMetadata(ctx, obj, entry)) continue;
            if ((entry.isMask && !options.includeMasks) ||
                entry.width < options.minWidth || entry.height < options.minHeight) continue;

            if (result.images.size() >= maxImages) {
                result.truncated = true;
                result.warning = QStringLiteral("Scan stopped at image limit (%1 images).").arg(maxImages);
                hitImageLimit = true;
                break;
            }

            const int maxDim = std::max(1, options.thumbnailMaxDim);
            QSize thumbSize(entry.width, entry.height);
            if (thumbSize.width() > maxDim || thumbSize.height() > maxDim) {
                thumbSize.scale(maxDim, maxDim, Qt::KeepAspectRatio);
            }
            int thumbW = std::max(1, thumbSize.width());
            int thumbH = std::max(1, thumbSize.height());
            entry.thumbnail = loadImage(ctx, doc, obj, &thumbW, &thumbH);
            entry.id = nextId++;
            entry.pageNumber = p + 1;
            entry.objectIndex = index;
            result.images.append(entry);
        }

        pdf_drop_page(ctx, page);
        if (cancel && cancel->load()) {
            result.cancelled = true;
            break;
        }
        if (hitImageLimit) {
            break;
        }
    }

    pdf_drop_document(ctx, doc);
    return result;
}

QImage PdfImageExtractor::extractFullImage(const QString& path,
                                          const int pageNumber,
                                          const int objectIndex,
                                          const Cancellation& cancel) {
    return readPageImage<QImage>(path, pageNumber, objectIndex, cancel,
        [](fz_context* ctx, pdf_document* doc, pdf_obj* obj) {
            return loadImage(ctx, doc, obj);
        });
}

QByteArray PdfImageExtractor::extractImageBytes(const QString& path,
                                               const int pageNumber,
                                               const int objectIndex,
                                               QString& outExtension,
                                               const Cancellation& cancel) {
    outExtension = QStringLiteral("png");
    return readPageImage<QByteArray>(path, pageNumber, objectIndex, cancel,
        [&](fz_context* ctx, pdf_document* doc, pdf_obj* obj) {
            return extractObjectBytes(ctx, doc, obj, outExtension);
        });
}

bool PdfImageExtractor::saveNewFile(const QString& destinationPath, const QByteArray& data, QString& error) {
    if (QFile::exists(destinationPath)) {
        error = QStringLiteral("Destination file already exists. Overwrite is not permitted.");
        return false;
    }
    QFile file(destinationPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        error = QStringLiteral("Could not create destination file: %1").arg(file.errorString());
        return false;
    }
    if (file.write(data) != data.size() || !file.flush()) {
        file.close();
        file.remove(); // Remove incomplete residue
        error = QStringLiteral("Failed to write complete data to file.");
        return false;
    }
    return true;
}

ExtractionResult PdfImageExtractor::exportImages(const QString& path,
                                                 const QList<ImageEntry>& entries,
                                                 const QString& targetDir,
                                                 const Cancellation& cancel,
                                                 const ProgressCallback& progress) {
    ExtractionResult result;
    result.targetDir = targetDir;

    if (cancel && cancel->load()) {
        result.cancelled = true;
        return result;
    }

    QDir dir(targetDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        result.error = QStringLiteral("Output directory could not be created.");
        return result;
    }

    int total = 0;
    for (const auto& entry : entries) {
        if (entry.selected) ++total;
    }
    if (total == 0) {
        return result;
    }

    ContextGuard guard;
    fz_context* ctx = guard.get();
    if (!ctx) {
        result.error = QStringLiteral("Failed to initialize PDF engine context.");
        return result;
    }

    pdf_document* doc = nullptr;
    const QByteArray pathUtf8 = path.toUtf8();
    fz_var(doc);
    fz_try(ctx) {
        doc = pdf_open_document(ctx, pathUtf8.constData());
    }
    fz_catch(ctx) {
        result.error = QString::fromUtf8(fz_caught_message(ctx));
        return result;
    }
    if (!doc) {
        result.error = QStringLiteral("Could not parse PDF document.");
        return result;
    }

    const QFileInfo pdfInfo(path);
    const QString baseName = pdfInfo.completeBaseName();
    int current = 0;
    int cachedPageNumber = -1;
    pdf_page* cachedPage = nullptr;
    QList<pdf_obj*> cachedImages;

    for (const auto& entry : entries) {
        if (!entry.selected) continue;

        if (cancel && cancel->load()) {
            result.cancelled = true;
            break;
        }

        ++current;
        if (progress) {
            progress(current, total, QStringLiteral("Exporting image %1 of %2...").arg(current).arg(total));
        }

        if (entry.pageNumber != cachedPageNumber) {
            if (cachedPage) {
                pdf_drop_page(ctx, cachedPage);
                cachedPage = nullptr;
            }
            cachedImages.clear();
            cachedPageNumber = entry.pageNumber;
            if (entry.pageNumber >= 1) {
                fz_var(cachedPage);
                fz_try(ctx) {
                    cachedPage = pdf_load_page(ctx, doc, entry.pageNumber - 1);
                }
                fz_catch(ctx) {
                    cachedPage = nullptr;
                }
                if (cachedPage) {
                    cachedImages = pageImages(ctx, cachedPage, cancel);
                }
            }
        }

        if (cancel && cancel->load()) {
            result.cancelled = true;
            break;
        }

        QString extension;
        QByteArray bytes;
        if (cachedPage && entry.objectIndex >= 0 && entry.objectIndex < cachedImages.size()) {
            bytes = extractObjectBytes(ctx, doc, cachedImages[entry.objectIndex], extension);
        }
        if (bytes.isEmpty()) {
            ++result.failedCount;
            continue;
        }

        // Construct unique non-conflicting filename: baseName_p{page}_{id}.ext
        QString outFileName = QStringLiteral("%1_p%2_%3.%4")
                                  .arg(baseName)
                                  .arg(entry.pageNumber)
                                  .arg(entry.id, 3, 10, QLatin1Char('0'))
                                  .arg(extension);
        QString outPath = dir.filePath(outFileName);

        // If file exists, add numeric suffix
        int suffix = 1;
        while (QFile::exists(outPath)) {
            outFileName = QStringLiteral("%1_p%2_%3_(%4).%5")
                              .arg(baseName)
                              .arg(entry.pageNumber)
                              .arg(entry.id, 3, 10, QLatin1Char('0'))
                              .arg(suffix++)
                              .arg(extension);
            outPath = dir.filePath(outFileName);
        }

        QString writeError;
        if (saveNewFile(outPath, bytes, writeError)) {
            ++result.exportedCount;
            result.exportedPaths.append(outPath);
        } else {
            ++result.failedCount;
        }
    }

    if (cachedPage) {
        pdf_drop_page(ctx, cachedPage);
    }
    pdf_drop_document(ctx, doc);
    return result;
}

} // namespace pdfextract
