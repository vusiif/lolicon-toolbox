#include "PhantomTank.h"

#include <QPainter>
#include <QColor>
#include <algorithm>
#include <cmath>
#include <vector>

namespace phantom {

namespace {

inline int clamp255(double val) {
    return std::clamp(static_cast<int>(std::round(val)), 0, 255);
}

} // namespace

PhantomResult PhantomTank::generate(const QImage& surfaceImage,
                                   const QImage& hiddenImage,
                                   const PhantomOptions& options) {
    PhantomResult result;
    if (surfaceImage.isNull()) {
        result.errorMessage = QStringLiteral("Surface image (white background) is null or invalid.");
        return result;
    }
    if (hiddenImage.isNull()) {
        result.errorMessage = QStringLiteral("Hidden image (black background) is null or invalid.");
        return result;
    }

    QSize targetSize;
    switch (options.sizeMode) {
    case SizeMode::SurfaceImageSize:
        targetSize = surfaceImage.size();
        break;
    case SizeMode::HiddenImageSize:
        targetSize = hiddenImage.size();
        break;
    case SizeMode::CustomSize:
        targetSize = options.customSize;
        break;
    case SizeMode::FitBoundingBox:
        targetSize = surfaceImage.size().expandedTo(hiddenImage.size());
        break;
    }

    if (targetSize.width() <= 0 || targetSize.height() <= 0) {
        targetSize = QSize(800, 800);
    }
    if (targetSize.width() > options.maxDimension || targetSize.height() > options.maxDimension) {
        targetSize = targetSize.scaled(options.maxDimension, options.maxDimension, Qt::KeepAspectRatio);
    }

    QImage surfaceAligned = alignImage(surfaceImage, targetSize, options.alignMode, true);
    QImage hiddenAligned = alignImage(hiddenImage, targetSize, options.alignMode, false);

    if (options.surfaceBrightness != 0 || options.surfaceContrast != 0) {
        surfaceAligned = adjustBrightnessContrast(surfaceAligned, options.surfaceBrightness, options.surfaceContrast);
    }
    if (options.hiddenBrightness != 0 || options.hiddenContrast != 0) {
        hiddenAligned = adjustBrightnessContrast(hiddenAligned, options.hiddenBrightness, options.hiddenContrast);
    }

    const double wMin = std::clamp(options.whiteMin, 1, 254);
    const double bMax = std::clamp(options.blackMax, 1, 254);

    QImage output(targetSize, QImage::Format_ARGB32);

    const int width = targetSize.width();
    const int height = targetSize.height();

    auto calcChannel = [](int alpha, double cw, double cb) -> int {
        const double aNorm = alpha / 255.0;
        const bool hasBlack = (aNorm > 1e-4);
        const bool hasWhite = (1.0 - aNorm > 1e-4);
        const double vFromB = hasBlack ? (cb / aNorm) : 0.0;
        const double vFromW = hasWhite ? (255.0 - (255.0 - cw) / (1.0 - aNorm)) : 255.0;
        if (!hasWhite) {
            return clamp255(vFromB);
        }
        if (!hasBlack) {
            return clamp255(vFromW);
        }
        return clamp255(0.5 * vFromB + 0.5 * vFromW);
    };

    for (int y = 0; y < height; ++y) {
        const QRgb* surfLine = reinterpret_cast<const QRgb*>(surfaceAligned.constScanLine(y));
        const QRgb* hidLine = reinterpret_cast<const QRgb*>(hiddenAligned.constScanLine(y));
        QRgb* outLine = reinterpret_cast<QRgb*>(output.scanLine(y));

        for (int x = 0; x < width; ++x) {
            const QRgb sRgb = surfLine[x];
            const QRgb hRgb = hidLine[x];

            if (options.mode == Mode::Grayscale) {
                const int yW = qGray(sRgb);
                const int yB = qGray(hRgb);

                double yWMapped = wMin + (255.0 - wMin) * (yW / 255.0);
                double yBMapped = bMax * (yB / 255.0);

                if (yWMapped < yBMapped) {
                    yWMapped = yBMapped;
                }

                const double delta = yWMapped - yBMapped;
                const int alpha = clamp255(255.0 - delta);
                int c = 0;
                if (alpha > 0) {
                    c = clamp255(255.0 * yBMapped / static_cast<double>(alpha));
                }
                outLine[x] = qRgba(c, c, c, alpha);
            } else if (options.mode == Mode::ColorSurface) {
                const int yB = qGray(hRgb);
                const double yBMapped = bMax * (yB / 255.0);

                double rW = wMin + (255.0 - wMin) * (qRed(sRgb) / 255.0);
                double gW = wMin + (255.0 - wMin) * (qGreen(sRgb) / 255.0);
                double bW = wMin + (255.0 - wMin) * (qBlue(sRgb) / 255.0);

                rW = std::max(rW, yBMapped);
                gW = std::max(gW, yBMapped);
                bW = std::max(bW, yBMapped);

                const double dR = rW - yBMapped;
                const double dG = gW - yBMapped;
                const double dB = bW - yBMapped;
                const double minDelta = std::min({dR, dG, dB});

                const int alpha = std::clamp(static_cast<int>(std::round(255.0 - minDelta)), 1, 255);

                const int r = calcChannel(alpha, rW, yBMapped);
                const int g = calcChannel(alpha, gW, yBMapped);
                const int b = calcChannel(alpha, bW, yBMapped);

                outLine[x] = qRgba(r, g, b, alpha);
            } else if (options.mode == Mode::ColorHidden) {
                const int yW = qGray(sRgb);
                const double yWMapped = wMin + (255.0 - wMin) * (yW / 255.0);

                double rB = bMax * (qRed(hRgb) / 255.0);
                double gB = bMax * (qGreen(hRgb) / 255.0);
                double bB = bMax * (qBlue(hRgb) / 255.0);

                rB = std::min(rB, yWMapped);
                gB = std::min(gB, yWMapped);
                bB = std::min(bB, yWMapped);

                const double dR = yWMapped - rB;
                const double dG = yWMapped - gB;
                const double dB = yWMapped - bB;
                const double minDelta = std::min({dR, dG, dB});

                const int alpha = std::clamp(static_cast<int>(std::round(255.0 - minDelta)), 1, 255);

                const int r = calcChannel(alpha, yWMapped, rB);
                const int g = calcChannel(alpha, yWMapped, gB);
                const int b = calcChannel(alpha, yWMapped, bB);

                outLine[x] = qRgba(r, g, b, alpha);
            } else {
                // FullColor
                double rW = wMin + (255.0 - wMin) * (qRed(sRgb) / 255.0);
                double gW = wMin + (255.0 - wMin) * (qGreen(sRgb) / 255.0);
                double bW = wMin + (255.0 - wMin) * (qBlue(sRgb) / 255.0);

                double rB = bMax * (qRed(hRgb) / 255.0);
                double gB = bMax * (qGreen(hRgb) / 255.0);
                double bB = bMax * (qBlue(hRgb) / 255.0);

                if (rW < rB) rW = rB;
                if (gW < gB) gW = gB;
                if (bW < bB) bW = bB;

                const double dR = rW - rB;
                const double dG = gW - gB;
                const double dB = bW - bB;
                const double minDelta = std::min({dR, dG, dB});

                const int alpha = std::clamp(static_cast<int>(std::round(255.0 - minDelta)), 1, 255);

                const int r = calcChannel(alpha, rW, rB);
                const int g = calcChannel(alpha, gW, gB);
                const int b = calcChannel(alpha, bW, bB);

                outLine[x] = qRgba(r, g, b, alpha);
            }
        }
    }

    result.success = true;
    result.resultImage = output;
    return result;
}

QImage PhantomTank::alignImage(const QImage& src,
                              const QSize& targetSize,
                              AlignMode alignMode,
                              bool forSurfaceImage) {
    if (src.isNull() || targetSize.isEmpty()) {
        QImage fallback(targetSize, QImage::Format_ARGB32);
        fallback.fill(forSurfaceImage ? Qt::white : Qt::black);
        return fallback;
    }

    const QImage converted = src.convertToFormat(QImage::Format_ARGB32);

    if (alignMode == AlignMode::Stretch) {
        return converted.scaled(targetSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    if (alignMode == AlignMode::KeepAspectRatio) {
        QImage out(targetSize, QImage::Format_ARGB32);
        out.fill(forSurfaceImage ? Qt::white : Qt::black);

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

QImage PhantomTank::adjustBrightnessContrast(const QImage& src,
                                           int brightness,
                                           int contrast) {
    if (brightness == 0 && contrast == 0) {
        return src;
    }

    const QImage converted = src.convertToFormat(QImage::Format_ARGB32);
    QImage out(converted.size(), QImage::Format_ARGB32);

    const double bDelta = brightness * 2.55;
    const double cFactor = (259.0 * (contrast + 255.0)) / (255.0 * (259.0 - contrast));

    std::vector<quint8> lut(256);
    for (int i = 0; i < 256; ++i) {
        const double vB = i + bDelta;
        const double vC = cFactor * (vB - 128.0) + 128.0;
        lut[i] = static_cast<quint8>(clamp255(vC));
    }

    for (int y = 0; y < converted.height(); ++y) {
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(converted.constScanLine(y));
        QRgb* outLine = reinterpret_cast<QRgb*>(out.scanLine(y));
        for (int x = 0; x < converted.width(); ++x) {
            const QRgb px = srcLine[x];
            outLine[x] = qRgba(lut[qRed(px)], lut[qGreen(px)], lut[qBlue(px)], qAlpha(px));
        }
    }

    return out;
}

QImage PhantomTank::renderOnBackground(const QImage& phantomImage, const QColor& bg) {
    if (phantomImage.isNull()) {
        return {};
    }
    QImage canvas(phantomImage.size(), QImage::Format_RGB32);
    canvas.fill(bg);
    QPainter painter(&canvas);
    painter.drawImage(0, 0, phantomImage);
    painter.end();
    return canvas;
}

LuminanceStats PhantomTank::calculateLuminanceStats(const QImage& img) {
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return {128.0f, 0.0f, 0.0f, 0.0f};
    }

    const QImage converted = (img.format() == QImage::Format_ARGB32 || img.format() == QImage::Format_RGB32)
                                 ? img
                                 : img.convertToFormat(QImage::Format_ARGB32);

    const int64_t totalPixels = static_cast<int64_t>(converted.width()) * converted.height();
    double sumY = 0.0;
    int64_t darkCount = 0;
    int64_t lightCount = 0;

    for (int y = 0; y < converted.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(converted.constScanLine(y));
        for (int x = 0; x < converted.width(); ++x) {
            const QRgb px = line[x];
            const float yVal = 0.299f * qRed(px) + 0.587f * qGreen(px) + 0.114f * qBlue(px);
            sumY += yVal;
            if (yVal < 64.0f) darkCount++;
            else if (yVal > 192.0f) lightCount++;
        }
    }

    const float mean = static_cast<float>(sumY / totalPixels);

    double varSum = 0.0;
    for (int y = 0; y < converted.height(); ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(converted.constScanLine(y));
        for (int x = 0; x < converted.width(); ++x) {
            const QRgb px = line[x];
            const float yVal = 0.299f * qRed(px) + 0.587f * qGreen(px) + 0.114f * qBlue(px);
            const float diff = yVal - mean;
            varSum += diff * diff;
        }
    }

    const float stdDev = std::sqrt(static_cast<float>(varSum / totalPixels));
    const float darkRatio = static_cast<float>(darkCount) / totalPixels;
    const float lightRatio = static_cast<float>(lightCount) / totalPixels;

    return {mean, stdDev, darkRatio, lightRatio};
}

MirageTuneParams PhantomTank::autoOptimize(const QImage& surfaceImage, const QImage& hiddenImage) {
    const auto coverStats = calculateLuminanceStats(surfaceImage);
    const auto hiddenStats = calculateLuminanceStats(hiddenImage);

    // 1. Cover tuning (Target mean ~190f on white background)
    float rawCoverBrightness = 0.0f;
    if (coverStats.mean < 190.0f) {
        rawCoverBrightness = std::clamp((190.0f - coverStats.mean) * 0.45f, 0.0f, 40.0f);
    } else {
        rawCoverBrightness = std::clamp((190.0f - coverStats.mean) * 0.2f, -15.0f, 0.0f);
    }
    const int coverBrightness = std::clamp(static_cast<int>(std::round(rawCoverBrightness)), -50, 50);

    float rawCoverContrastFactor = 1.0f;
    if (coverStats.stdDev < 35.0f) {
        rawCoverContrastFactor = std::clamp(1.0f + (35.0f - coverStats.stdDev) / 70.0f, 1.0f, 1.35f);
    } else if (coverStats.stdDev > 65.0f) {
        rawCoverContrastFactor = std::clamp(1.0f - (coverStats.stdDev - 65.0f) / 150.0f, 0.85f, 1.0f);
    }
    // Convert contrast factor (0.85~1.35) to integer contrast (-50~50)
    int coverContrast = 0;
    if (std::abs(rawCoverContrastFactor - 1.0f) > 1e-4) {
        const double cVal = (255.0 * 259.0 * (rawCoverContrastFactor - 1.0)) / (259.0 + 255.0 * rawCoverContrastFactor);
        coverContrast = std::clamp(static_cast<int>(std::round(cVal)), -50, 50);
    }

    // 2. Hidden tuning (Target mean ~75f on black background)
    float rawHiddenBrightness = 0.0f;
    if (hiddenStats.mean > 75.0f) {
        rawHiddenBrightness = std::clamp((75.0f - hiddenStats.mean) * 0.45f, -40.0f, 0.0f);
    } else {
        rawHiddenBrightness = std::clamp((75.0f - hiddenStats.mean) * 0.25f, 0.0f, 25.0f);
    }
    const int hiddenBrightness = std::clamp(static_cast<int>(std::round(rawHiddenBrightness)), -50, 50);

    const float rawHiddenContrastFactor = (hiddenStats.stdDev < 40.0f) ? 1.15f : 1.05f;
    int hiddenContrast = 0;
    {
        const double cVal = (255.0 * 259.0 * (rawHiddenContrastFactor - 1.0)) / (259.0 + 255.0 * rawHiddenContrastFactor);
        hiddenContrast = std::clamp(static_cast<int>(std::round(cVal)), -50, 50);
    }

    // 3. Dynamic luminance compression boundaries
    int whiteMin = 128;
    if (coverStats.darkRatio > 0.25f) {
        whiteMin = std::min(160, 128 + static_cast<int>((coverStats.darkRatio - 0.25f) * 80.0f));
    }
    int blackMax = 128;
    if (hiddenStats.lightRatio > 0.25f) {
        blackMax = std::max(96, 128 - static_cast<int>((hiddenStats.lightRatio - 0.25f) * 80.0f));
    }

    return {
        .surfaceBrightness = coverBrightness,
        .surfaceContrast = coverContrast,
        .hiddenBrightness = hiddenBrightness,
        .hiddenContrast = hiddenContrast,
        .whiteMin = whiteMin,
        .blackMax = blackMax,
        .surfaceStats = coverStats,
        .hiddenStats = hiddenStats
    };
}

} // namespace phantom
