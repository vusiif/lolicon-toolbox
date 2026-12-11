#include "ImageIoHelpers.h"

#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QObject>

namespace image_common {

QImage loadImageWithCap(const QString& path, QString* errorOut, const qint64 maxPixels) {
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize declaredSize = reader.size();
    if (declaredSize.isValid() && declaredSize.width() > 0 && declaredSize.height() > 0) {
        if (static_cast<qint64>(declaredSize.width()) * declaredSize.height() > maxPixels) {
            if (errorOut) {
                *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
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
            *errorOut = QObject::tr("Image exceeds 25M pixel limit (%1x%2).")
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
    if (imgSize.isValid() && (imgSize.width() > maxSize.width() || imgSize.height() > maxSize.height())) {
        reader.setScaledSize(imgSize.scaled(maxSize, Qt::KeepAspectRatio));
    }

    const QImage previewImg = reader.read();
    if (previewImg.isNull()) {
        return {};
    }

    QPixmap pix = QPixmap::fromImage(previewImg);
    if (pix.width() > maxSize.width() || pix.height() > maxSize.height()) {
        pix = pix.scaled(maxSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }
    return pix;
}

} // namespace image_common
