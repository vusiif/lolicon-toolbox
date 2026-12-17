#include "PrismTank.h"

#include <QPainter>
#include <QColor>
#include <algorithm>
#include <cmath>
#include <vector>

namespace prism {

namespace {

inline int clamp255(double v) {
    return std::clamp(static_cast<int>(std::round(v)), 0, 255);
}

// Separable fast box blur (1D horizontal pass)
void boxBlurHorizontal(const QImage& src, QImage& dst, int r) {
    const int w = src.width();
    const int h = src.height();
    const double invDiv = 1.0 / (2 * r + 1);

    for (int y = 0; y < h; ++y) {
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        QRgb* dstLine = reinterpret_cast<QRgb*>(dst.scanLine(y));

        int sumR = 0, sumG = 0, sumB = 0;

        // Initialize window
        for (int i = -r; i <= r; ++i) {
            const int cx = std::clamp(i, 0, w - 1);
            const QRgb px = srcLine[cx];
            sumR += qRed(px);
            sumG += qGreen(px);
            sumB += qBlue(px);
        }

        for (int x = 0; x < w; ++x) {
            dstLine[x] = qRgb(static_cast<int>(sumR * invDiv + 0.5),
                              static_cast<int>(sumG * invDiv + 0.5),
                              static_cast<int>(sumB * invDiv + 0.5));

            const int nextX = std::clamp(x + r + 1, 0, w - 1);
            const int prevX = std::clamp(x - r, 0, w - 1);

            const QRgb nextPx = srcLine[nextX];
            const QRgb prevPx = srcLine[prevX];

            sumR += qRed(nextPx) - qRed(prevPx);
            sumG += qGreen(nextPx) - qGreen(prevPx);
            sumB += qBlue(nextPx) - qBlue(prevPx);
        }
    }
}

// Separable fast box blur (1D vertical pass)
void boxBlurVertical(const QImage& src, QImage& dst, int r) {
    const int w = src.width();
    const int h = src.height();
    const double invDiv = 1.0 / (2 * r + 1);

    for (int x = 0; x < w; ++x) {
        int sumR = 0, sumG = 0, sumB = 0;

        for (int i = -r; i <= r; ++i) {
            const int cy = std::clamp(i, 0, h - 1);
            const QRgb px = *reinterpret_cast<const QRgb*>(src.constScanLine(cy) + x * sizeof(QRgb));
            sumR += qRed(px);
            sumG += qGreen(px);
            sumB += qBlue(px);
        }

        for (int y = 0; y < h; ++y) {
            QRgb* dstPx = reinterpret_cast<QRgb*>(dst.scanLine(y) + x * sizeof(QRgb));
            *dstPx = qRgb(static_cast<int>(sumR * invDiv + 0.5),
                          static_cast<int>(sumG * invDiv + 0.5),
                          static_cast<int>(sumB * invDiv + 0.5));

            const int nextY = std::clamp(y + r + 1, 0, h - 1);
            const int prevY = std::clamp(y - r, 0, h - 1);

            const QRgb nextPx = *reinterpret_cast<const QRgb*>(src.constScanLine(nextY) + x * sizeof(QRgb));
            const QRgb prevPx = *reinterpret_cast<const QRgb*>(src.constScanLine(prevY) + x * sizeof(QRgb));

            sumR += qRed(nextPx) - qRed(prevPx);
            sumG += qGreen(nextPx) - qGreen(prevPx);
            sumB += qBlue(nextPx) - qBlue(prevPx);
        }
    }
}

} // namespace

PrismResult PrismTank::generate(const QImage& imageA,
                               const QImage& imageB,
                               const PrismOptions& options) {
    PrismResult result;
    if (imageA.isNull()) {
        result.errorMessage = QStringLiteral("Image A is null or invalid.");
        return result;
    }
    if (imageB.isNull()) {
        result.errorMessage = QStringLiteral("Image B is null or invalid.");
        return result;
    }

    QSize targetSize;
    switch (options.sizeMode) {
    case SizeMode::ImageASize:
        targetSize = imageA.size();
        break;
    case SizeMode::ImageBSize:
        targetSize = imageB.size();
        break;
    case SizeMode::CustomSize:
        targetSize = options.customSize;
        break;
    case SizeMode::FitBoundingBox:
        targetSize = imageA.size().expandedTo(imageB.size());
        break;
    }

    if (targetSize.width() <= 0 || targetSize.height() <= 0) {
        targetSize = QSize(800, 800);
    }
    if (targetSize.width() > options.maxDimension || targetSize.height() > options.maxDimension) {
        targetSize = targetSize.scaled(options.maxDimension, options.maxDimension, Qt::KeepAspectRatio);
    }

    const QImage alignedA = alignImage(imageA, targetSize, options.alignMode);
    const QImage alignedB = alignImage(imageB, targetSize, options.alignMode);

    const int width = targetSize.width();
    const int height = targetSize.height();
    const int pitch = std::max(1, options.pitch);

    QImage output(targetSize, QImage::Format_RGB32);

    if (options.mode == SynthesisMode::Checkerboard) {
        for (int y = 0; y < height; ++y) {
            const QRgb* lineA = reinterpret_cast<const QRgb*>(alignedA.constScanLine(y));
            const QRgb* lineB = reinterpret_cast<const QRgb*>(alignedB.constScanLine(y));
            QRgb* outLine = reinterpret_cast<QRgb*>(output.scanLine(y));

            for (int x = 0; x < width; ++x) {
                const bool pickA = (((x / pitch) + (y / pitch)) % 2 == 0);
                outLine[x] = pickA ? lineA[x] : lineB[x];
            }
        }
    } else if (options.mode == SynthesisMode::VerticalStripes) {
        for (int y = 0; y < height; ++y) {
            const QRgb* lineA = reinterpret_cast<const QRgb*>(alignedA.constScanLine(y));
            const QRgb* lineB = reinterpret_cast<const QRgb*>(alignedB.constScanLine(y));
            QRgb* outLine = reinterpret_cast<QRgb*>(output.scanLine(y));

            for (int x = 0; x < width; ++x) {
                const bool pickA = ((x / pitch) % 2 == 0);
                outLine[x] = pickA ? lineA[x] : lineB[x];
            }
        }
    } else if (options.mode == SynthesisMode::HorizontalStripes) {
        for (int y = 0; y < height; ++y) {
            const QRgb* lineA = reinterpret_cast<const QRgb*>(alignedA.constScanLine(y));
            const QRgb* lineB = reinterpret_cast<const QRgb*>(alignedB.constScanLine(y));
            QRgb* outLine = reinterpret_cast<QRgb*>(output.scanLine(y));

            for (int x = 0; x < width; ++x) {
                const bool pickA = ((y / pitch) % 2 == 0);
                outLine[x] = pickA ? lineA[x] : lineB[x];
            }
        }
    } else if (options.mode == SynthesisMode::HighLowFrequency) {
        const QImage lowA = gaussianBlur(alignedA, options.blurRadius);
        const QImage highB = highPass(alignedB, options.blurRadius, options.highPassStrength);

        const double w = std::clamp(options.blendWeight, 0.0, 1.0);

        for (int y = 0; y < height; ++y) {
            const QRgb* lineLow = reinterpret_cast<const QRgb*>(lowA.constScanLine(y));
            const QRgb* lineHigh = reinterpret_cast<const QRgb*>(highB.constScanLine(y));
            QRgb* outLine = reinterpret_cast<QRgb*>(output.scanLine(y));

            for (int x = 0; x < width; ++x) {
                const QRgb pL = lineLow[x];
                const QRgb pH = lineHigh[x];

                const int r = clamp255((1.0 - w) * qRed(pL) + w * qRed(pH));
                const int g = clamp255((1.0 - w) * qGreen(pL) + w * qGreen(pH));
                const int b = clamp255((1.0 - w) * qBlue(pL) + w * qBlue(pH));

                outLine[x] = qRgb(r, g, b);
            }
        }
    }

    result.success = true;
    result.resultImage = output;
    return result;
}

QImage PrismTank::alignImage(const QImage& src,
                            const QSize& targetSize,
                            AlignMode alignMode) {
    if (src.isNull() || targetSize.isEmpty()) {
        QImage fallback(targetSize, QImage::Format_RGB32);
        fallback.fill(Qt::black);
        return fallback;
    }

    const QImage converted = src.convertToFormat(QImage::Format_RGB32);

    if (alignMode == AlignMode::Stretch) {
        return converted.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    if (alignMode == AlignMode::KeepAspectRatio) {
        QImage out(targetSize, QImage::Format_RGB32);
        out.fill(Qt::black);

        const QImage scaled = converted.scaled(targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        QPainter p(&out);
        const int offsetX = (targetSize.width() - scaled.width()) / 2;
        const int offsetY = (targetSize.height() - scaled.height()) / 2;
        p.drawImage(offsetX, offsetY, scaled);
        p.end();
        return out;
    }

    // CropCenter
    const double scale = std::max(static_cast<double>(targetSize.width()) / converted.width(),
                                  static_cast<double>(targetSize.height()) / converted.height());
    const int scaledW = std::max(1, static_cast<int>(std::round(converted.width() * scale)));
    const int scaledH = std::max(1, static_cast<int>(std::round(converted.height() * scale)));

    const QImage scaled = converted.scaled(scaledW, scaledH, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    const int cropX = std::max(0, (scaledW - targetSize.width()) / 2);
    const int cropY = std::max(0, (scaledH - targetSize.height()) / 2);

    return scaled.copy(cropX, cropY, targetSize.width(), targetSize.height());
}

QImage PrismTank::gaussianBlur(const QImage& src, int radius) {
    if (radius <= 0 || src.isNull()) {
        return src;
    }

    const int r = std::clamp(radius, 1, 100);
    const QImage converted = src.convertToFormat(QImage::Format_RGB32);

    QImage temp1(converted.size(), QImage::Format_RGB32);
    QImage temp2(converted.size(), QImage::Format_RGB32);

    // 3 passes of box blur approximate a true Gaussian blur closely (Central Limit Theorem)
    boxBlurHorizontal(converted, temp1, r);
    boxBlurVertical(temp1, temp2, r);

    boxBlurHorizontal(temp2, temp1, r);
    boxBlurVertical(temp1, temp2, r);

    boxBlurHorizontal(temp2, temp1, r);
    boxBlurVertical(temp1, temp2, r);

    return temp2;
}

QImage PrismTank::highPass(const QImage& src, int radius, double strength) {
    if (src.isNull()) return src;

    const QImage converted = src.convertToFormat(QImage::Format_RGB32);
    const QImage blurred = gaussianBlur(converted, radius);

    QImage out(converted.size(), QImage::Format_RGB32);
    const int w = converted.width();
    const int h = converted.height();

    for (int y = 0; y < h; ++y) {
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(converted.constScanLine(y));
        const QRgb* blurLine = reinterpret_cast<const QRgb*>(blurred.constScanLine(y));
        QRgb* outLine = reinterpret_cast<QRgb*>(out.scanLine(y));

        for (int x = 0; x < w; ++x) {
            const QRgb pS = srcLine[x];
            const QRgb pB = blurLine[x];

            const int r = clamp255(128.0 + strength * (qRed(pS) - qRed(pB)));
            const int g = clamp255(128.0 + strength * (qGreen(pS) - qGreen(pB)));
            const int b = clamp255(128.0 + strength * (qBlue(pS) - qBlue(pB)));

            outLine[x] = qRgb(r, g, b);
        }
    }

    return out;
}

QImage PrismTank::applyGratingMask(const QImage& src, const GratingOverlayConfig& config) {
    if (!config.enabled || src.isNull()) {
        return src;
    }

    QImage masked = (src.format() == QImage::Format_RGB32 || src.format() == QImage::Format_ARGB32)
                        ? src.copy()
                        : src.convertToFormat(QImage::Format_RGB32);
    if (masked.isNull()) {
        return {};
    }
    const int w = masked.width();
    const int h = masked.height();
    const int p = std::max(1, config.pitch);
    const int offset = config.offset;
    const QRgb maskColor = config.maskColor.rgb();

    for (int y = 0; y < h; ++y) {
        QRgb* line = reinterpret_cast<QRgb*>(masked.scanLine(y));
        for (int x = 0; x < w; ++x) {
            bool mask = false;
            if (config.gratingType == SynthesisMode::Checkerboard) {
                mask = ((((x + offset) / p) + (y / p)) % 2 != 0);
            } else if (config.gratingType == SynthesisMode::VerticalStripes) {
                mask = (((x + offset) / p) % 2 != 0);
            } else if (config.gratingType == SynthesisMode::HorizontalStripes) {
                mask = (((y + offset) / p) % 2 != 0);
            }

            if (mask) {
                line[x] = maskColor;
            }
        }
    }

    return masked;
}

QImage PrismTank::applyContrastRevealer(const QImage& src, const ContrastRevealerConfig& config) {
    if (!config.enabled || src.isNull()) {
        return src;
    }

    const QImage converted = src.convertToFormat(QImage::Format_RGB32);
    QImage out(converted.size(), QImage::Format_RGB32);

    std::vector<quint8> lut(256);
    const double invGamma = (config.gamma > 0.01) ? (1.0 / config.gamma) : 1.0;
    const double bDelta = config.brightness * 2.55;
    const double cFactor = (config.contrast >= 100) ? 100.0 : ((259.0 * (config.contrast + 255.0)) / (255.0 * (259.0 - config.contrast)));

    for (int i = 0; i < 256; ++i) {
        double v = std::pow(i / 255.0, invGamma) * 255.0;
        v = cFactor * ((v + bDelta) - 128.0) + 128.0;
        if (config.invert) {
            v = 255.0 - v;
        }
        int clamped = clamp255(v);
        if (config.threshold) {
            clamped = (clamped >= config.thresholdVal) ? 255 : 0;
        }
        lut[i] = static_cast<quint8>(clamped);
    }

    const int w = converted.width();
    const int h = converted.height();
    for (int y = 0; y < h; ++y) {
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(converted.constScanLine(y));
        QRgb* outLine = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < w; ++x) {
            const QRgb px = srcLine[x];
            outLine[x] = qRgb(lut[qRed(px)], lut[qGreen(px)], lut[qBlue(px)]);
        }
    }
    return out;
}

} // namespace prism
