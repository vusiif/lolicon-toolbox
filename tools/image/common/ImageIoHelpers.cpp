#include "ImageIoHelpers.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QObject>

namespace image_common {

namespace {

QString formatPixelLimit(const qint64 maxPixels) {
    if (maxPixels > 0 && maxPixels % 1'000'000 == 0) {
        return QStringLiteral("%1M").arg(maxPixels / 1'000'000);
    }
    return QString::number(maxPixels);
}

} // namespace

QImage loadImageWithCap(const QString& path, QString* errorOut, const qint64 maxPixels) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize declaredSize = reader.size();
    if (declaredSize.isValid() && declaredSize.width() > 0 && declaredSize.height() > 0) {
        if (static_cast<qint64>(declaredSize.width()) * declaredSize.height() > maxPixels) {
            if (errorOut) {
                *errorOut = QObject::tr("Image exceeds %1 pixel limit (%2x%3).")
                                .arg(formatPixelLimit(maxPixels))
                                .arg(declaredSize.width())
                                .arg(declaredSize.height());
            }
            return {};
        }
    }
    QImage img = reader.read();
    if (img.isNull()) {
        if (errorOut) {
            *errorOut = reader.errorString();
        }
        return {};
    }
    if (static_cast<qint64>(img.width()) * img.height() > maxPixels) {
        if (errorOut) {
            *errorOut = QObject::tr("Image exceeds %1 pixel limit (%2x%3).")
                            .arg(formatPixelLimit(maxPixels))
                            .arg(img.width())
                            .arg(img.height());
        }
        return {};
    }
    return img;
}

SaveStatus saveImageNewOnly(const QImage& image, const QString& path, const char* format) {
    if (image.isNull() || path.isEmpty()) {
        return SaveStatus::Failed;
    }

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        return QFileInfo::exists(path) ? SaveStatus::AlreadyExists : SaveStatus::Failed;
    }

    QByteArray fmt;
    if (format && *format) {
        fmt = QByteArray(format).toUpper();
    } else {
        fmt = QFileInfo(path).suffix().toLatin1().toUpper();
        if (fmt == "JPG") {
            fmt = "JPEG";
        } else if (fmt.isEmpty()) {
            fmt = "PNG";
        }
    }

    if (!image.save(&file, fmt.constData()) || !file.flush()) {
        file.close();
        file.remove();
        return SaveStatus::Failed;
    }

    file.close();
    return SaveStatus::Saved;
}

QPixmap loadScaledPreview(const QString& path, const QSize& maxSize) {
    if (path.isEmpty() || !maxSize.isValid() || maxSize.width() <= 0 || maxSize.height() <= 0) {
        return {};
    }

    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize imgSize = reader.size();
    if (imgSize.isValid() && imgSize.width() > 0 && imgSize.height() > 0) {
        if (static_cast<qint64>(imgSize.width()) * imgSize.height() > DefaultMaxInputPixels) {
            return {};
        }
        if (imgSize.width() > maxSize.width() || imgSize.height() > maxSize.height()) {
            reader.setScaledSize(imgSize.scaled(maxSize, Qt::KeepAspectRatio));
        }
    }

    const QImage previewImg = reader.read();
    if (previewImg.isNull() ||
        static_cast<qint64>(previewImg.width()) * previewImg.height() > DefaultMaxInputPixels) {
        return {};
    }

    QPixmap pix = QPixmap::fromImage(previewImg);
    if (pix.width() > maxSize.width() || pix.height() > maxSize.height()) {
        pix = pix.scaled(maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return pix;
}

} // namespace image_common
