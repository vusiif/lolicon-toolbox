#include "PdfImageExtractor.h"
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QBuffer>
#include <algorithm>
#include <cmath>

// MuPDF C headers
extern "C" {
#include <mupdf/fitz.h>
#include <mupdf/pdf.h>
}

namespace pdfextract {
namespace {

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

bool isImageObject(fz_context* ctx, pdf_obj* obj) {
    if (!obj || !pdf_is_dict(ctx, obj)) return false;
    pdf_obj* type = pdf_dict_get(ctx, obj, PDF_NAME(Subtype));
    return pdf_name_eq(ctx, type, PDF_NAME(Image));
}

QImage pixmapToQImage(fz_context* ctx, fz_pixmap* pix) {
    if (!ctx || !pix || pix->w <= 0 || pix->h <= 0 || !pix->samples) {
        return {};
    }

    fz_pixmap* rgbPix = nullptr;
    bool freeRgbPix = false;

    // Convert CMYK or other non-RGB colorspaces to standard RGB
    if (pix->colorspace && pix->colorspace != fz_device_rgb(ctx) && pix->colorspace != fz_device_gray(ctx)) {
        fz_try(ctx) {
            rgbPix = fz_convert_pixmap(ctx, pix, fz_device_rgb(ctx), nullptr, nullptr, fz_default_color_params, 1);
            freeRgbPix = true;
        }
        fz_catch(ctx) {
            rgbPix = nullptr;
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

    if (n == 4 && rgbPix->alpha) {
        result = QImage(samples, w, h, stride, QImage::Format_RGBA8888).copy();
    } else if (n == 3) {
        result = QImage(samples, w, h, stride, QImage::Format_RGB888).copy();
    } else if (n == 1) {
        result = QImage(samples, w, h, stride, QImage::Format_Grayscale8).copy();
    } else if (n == 2 && rgbPix->alpha) {
        // Gray + Alpha
        QImage tmp(w, h, QImage::Format_ARGB32);
        for (int y = 0; y < h; ++y) {
            const unsigned char* src = samples + y * stride;
            auto* dst = reinterpret_cast<QRgb*>(tmp.scanLine(y));
            for (int x = 0; x < w; ++x) {
                const unsigned char g = src[x * 2];
                const unsigned char a = src[x * 2 + 1];
                dst[x] = qRgba(g, g, g, a);
            }
        }
        result = tmp;
    }

    if (freeRgbPix && rgbPix) {
        fz_drop_pixmap(ctx, rgbPix);
    }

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
    fz_try(ctx) {
        pageCount = pdf_count_pages(ctx, doc);
    }
    fz_catch(ctx) {
        result.error = QString::fromUtf8(fz_caught_message(ctx));
        pdf_drop_document(ctx, doc);
        return result;
    }

    result.pageCount = pageCount;
    int nextId = 1;

    for (int p = 0; p < pageCount; ++p) {
        if (cancel && cancel->load()) {
            result.cancelled = true;
            pdf_drop_document(ctx, doc);
            return result;
        }

        if (progress) {
            progress(p + 1, pageCount, QStringLiteral("Scanning page %1 of %2...").arg(p + 1).arg(pageCount));
        }

        pdf_page* page = nullptr;
        fz_try(ctx) {
            page = pdf_load_page(ctx, doc, p);
        }
        fz_catch(ctx) {
            continue;
        }
        if (!page) continue;

        pdf_obj* resources = nullptr;
        fz_try(ctx) {
            resources = pdf_page_resources(ctx, page);
        }
        fz_catch(ctx) {
            resources = nullptr;
        }

        if (resources) {
            pdf_obj* xobjects = pdf_dict_get(ctx, resources, PDF_NAME(XObject));
            if (xobjects && pdf_is_dict(ctx, xobjects)) {
                const int xobjCount = pdf_dict_len(ctx, xobjects);
                for (int k = 0; k < xobjCount; ++k) {
                    if (cancel && cancel->load()) {
                        result.cancelled = true;
                        pdf_drop_page(ctx, page);
                        pdf_drop_document(ctx, doc);
                        return result;
                    }

                    pdf_obj* obj = pdf_dict_get_val(ctx, xobjects, k);
                    if (!obj || !isImageObject(ctx, obj)) {
                        continue;
                    }

                    const bool isMask = pdf_to_bool(ctx, pdf_dict_get(ctx, obj, PDF_NAME(ImageMask)));
                    if (isMask && !options.includeMasks) {
                        continue;
                    }

                    const int width = pdf_to_int(ctx, pdf_dict_get(ctx, obj, PDF_NAME(Width)));
                    const int height = pdf_to_int(ctx, pdf_dict_get(ctx, obj, PDF_NAME(Height)));

                    if (width < options.minWidth || height < options.minHeight) {
                        continue;
                    }

                    QString formatName;
                    const ImageFormat format = detectFormat(ctx, obj, formatName);

                    // Compute thumbnail dimensions
                    int thumbW = width;
                    int thumbH = height;
                    const int maxDim = std::max(1, options.thumbnailMaxDim);
                    if (thumbW > maxDim || thumbH > maxDim) {
                        if (thumbW >= thumbH) {
                            thumbH = std::max(1, static_cast<int>(std::round(static_cast<double>(thumbH) * maxDim / thumbW)));
                            thumbW = maxDim;
                        } else {
                            thumbW = std::max(1, static_cast<int>(std::round(static_cast<double>(thumbW) * maxDim / thumbH)));
                            thumbH = maxDim;
                        }
                    }

                    // Render lightweight thumbnail
                    QImage thumbnail;
                    fz_image* img = nullptr;
                    fz_try(ctx) {
                        img = pdf_load_image(ctx, doc, obj);
                        if (img) {
                            int targetW = thumbW;
                            int targetH = thumbH;
                            fz_pixmap* pix = fz_get_pixmap_from_image(ctx, img, nullptr, nullptr, &targetW, &targetH);
                            if (pix) {
                                thumbnail = pixmapToQImage(ctx, pix);
                                fz_drop_pixmap(ctx, pix);
                            }
                            fz_drop_image(ctx, img);
                        }
                    }
                    fz_catch(ctx) {
                        // Keep thumbnail null on failure, metadata is still collected
                    }

                    ImageEntry entry;
                    entry.id = nextId++;
                    entry.pageNumber = p + 1;
                    entry.objectIndex = k;
                    entry.width = width;
                    entry.height = height;
                    entry.format = format;
                    entry.formatName = formatName;
                    entry.isMask = isMask;
                    entry.thumbnail = thumbnail;
                    entry.selected = true;

                    // Rough estimate of byte size
                    entry.byteSize = static_cast<qint64>(width) * height * (format == ImageFormat::Jpeg ? 1 : 3);

                    result.images.append(entry);
                }
            }
        }

        pdf_drop_page(ctx, page);
    }

    pdf_drop_document(ctx, doc);
    return result;
}

QImage PdfImageExtractor::extractFullImage(const QString& path,
                                          const int pageNumber,
                                          const int objectIndex,
                                          const Cancellation& cancel) {
    if (pageNumber < 1 || objectIndex < 0) return {};

    ContextGuard guard;
    fz_context* ctx = guard.get();
    if (!ctx) return {};

    pdf_document* doc = nullptr;
    const QByteArray pathUtf8 = path.toUtf8();
    fz_try(ctx) {
        doc = pdf_open_document(ctx, pathUtf8.constData());
    }
    fz_catch(ctx) {
        return {};
    }
    if (!doc) return {};

    QImage result;
    pdf_page* page = nullptr;
    fz_try(ctx) {
        page = pdf_load_page(ctx, doc, pageNumber - 1);
        if (page) {
            pdf_obj* resources = pdf_page_resources(ctx, page);
            pdf_obj* xobjects = pdf_dict_get(ctx, resources, PDF_NAME(XObject));
            if (xobjects && objectIndex < pdf_dict_len(ctx, xobjects)) {
                pdf_obj* obj = pdf_dict_get_val(ctx, xobjects, objectIndex);
                if (obj && isImageObject(ctx, obj)) {
                    fz_image* img = pdf_load_image(ctx, doc, obj);
                    if (img) {
                        fz_pixmap* pix = fz_get_pixmap_from_image(ctx, img, nullptr, nullptr, nullptr, nullptr);
                        if (pix) {
                            result = pixmapToQImage(ctx, pix);
                            fz_drop_pixmap(ctx, pix);
                        }
                        fz_drop_image(ctx, img);
                    }
                }
            }
            pdf_drop_page(ctx, page);
        }
        pdf_drop_document(ctx, doc);
    }
    fz_catch(ctx) {
        if (page) pdf_drop_page(ctx, page);
        if (doc) pdf_drop_document(ctx, doc);
        return {};
    }

    return result;
}

QByteArray PdfImageExtractor::extractImageBytes(const QString& path,
                                               const int pageNumber,
                                               const int objectIndex,
                                               QString& outExtension,
                                               const Cancellation& cancel) {
    outExtension = QStringLiteral("png");
    if (pageNumber < 1 || objectIndex < 0) return {};

    ContextGuard guard;
    fz_context* ctx = guard.get();
    if (!ctx) return {};

    pdf_document* doc = nullptr;
    const QByteArray pathUtf8 = path.toUtf8();
    fz_try(ctx) {
        doc = pdf_open_document(ctx, pathUtf8.constData());
    }
    fz_catch(ctx) {
        return {};
    }
    if (!doc) return {};

    QByteArray bytes;
    pdf_page* page = nullptr;
    fz_try(ctx) {
        page = pdf_load_page(ctx, doc, pageNumber - 1);
        if (page) {
            pdf_obj* resources = pdf_page_resources(ctx, page);
            pdf_obj* xobjects = pdf_dict_get(ctx, resources, PDF_NAME(XObject));
            if (xobjects && objectIndex < pdf_dict_len(ctx, xobjects)) {
                pdf_obj* obj = pdf_dict_get_val(ctx, xobjects, objectIndex);
                if (obj && isImageObject(ctx, obj)) {
                    QString fmtName;
                    const ImageFormat fmt = detectFormat(ctx, obj, fmtName);

                    // If it is DCTDecode (JPEG), dump the raw stream directly for 100% lossless output
                    if (fmt == ImageFormat::Jpeg) {
                        fz_buffer* rawBuf = pdf_load_raw_stream(ctx, obj);
                        if (rawBuf) {
                            unsigned char* rawData = nullptr;
                            const size_t rawSize = fz_buffer_storage(ctx, rawBuf, &rawData);
                            if (rawData && rawSize > 0) {
                                bytes = QByteArray(reinterpret_cast<const char*>(rawData), static_cast<qsizetype>(rawSize));
                                outExtension = QStringLiteral("jpg");
                            }
                            fz_drop_buffer(ctx, rawBuf);
                        }
                    }

                    // Fallback to rendering pixmap and encoding to PNG
                    if (bytes.isEmpty()) {
                        fz_image* img = pdf_load_image(ctx, doc, obj);
                        if (img) {
                            fz_pixmap* pix = fz_get_pixmap_from_image(ctx, img, nullptr, nullptr, nullptr, nullptr);
                            if (pix) {
                                const QImage qimg = pixmapToQImage(ctx, pix);
                                if (!qimg.isNull()) {
                                    QBuffer buffer(&bytes);
                                    buffer.open(QIODevice::WriteOnly);
                                    qimg.save(&buffer, "PNG");
                                    outExtension = QStringLiteral("png");
                                }
                                fz_drop_pixmap(ctx, pix);
                            }
                            fz_drop_image(ctx, img);
                        }
                    }
                }
            }
            pdf_drop_page(ctx, page);
        }
        pdf_drop_document(ctx, doc);
    }
    fz_catch(ctx) {
        if (page) pdf_drop_page(ctx, page);
        if (doc) pdf_drop_document(ctx, doc);
        return {};
    }

    return bytes;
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

    QDir dir(targetDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        result.error = QStringLiteral("Output directory could not be created.");
        return result;
    }

    const QFileInfo pdfInfo(path);
    const QString baseName = pdfInfo.completeBaseName();
    int current = 0;
    const int total = entries.size();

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

        QString extension;
        const QByteArray bytes = extractImageBytes(path, entry.pageNumber, entry.objectIndex, extension, cancel);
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

    return result;
}

} // namespace pdfextract
