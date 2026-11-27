#include "CutoutEngine.h"

#include <algorithm>
#include <cmath>
#include <queue>
#include <vector>

namespace cutout {

void CutoutEngine::rgbToLab(const QColor& rgb, double& L, double& a, double& b) {
    // 1. sRGB to linear RGB
    auto pivotRgb = [](double c) -> double {
        return (c > 0.04045) ? std::pow((c + 0.055) / 1.055, 2.4) : (c / 12.92);
    };

    double rLin = pivotRgb(rgb.redF());
    double gLin = pivotRgb(rgb.greenF());
    double bLin = pivotRgb(rgb.blueF());

    // 2. Linear RGB to XYZ (Observer = 2°, Illuminant = D65)
    double x = rLin * 0.4124564 + gLin * 0.3575761 + bLin * 0.1804375;
    double y = rLin * 0.2126729 + gLin * 0.7151522 + bLin * 0.0721750;
    double z = rLin * 0.0193339 + gLin * 0.1191920 + bLin * 0.9503041;

    // D65 reference white
    const double xn = 0.95047;
    const double yn = 1.00000;
    const double zn = 1.08883;

    auto pivotXyz = [](double t) -> double {
        const double delta = 6.0 / 29.0;
        return (t > delta * delta * delta) ? std::cbrt(t) : (t / (3.0 * delta * delta) + 4.0 / 29.0);
    };

    double fx = pivotXyz(x / xn);
    double fy = pivotXyz(y / yn);
    double fz = pivotXyz(z / zn);

    L = 116.0 * fy - 16.0;
    a = 500.0 * (fx - fy);
    b = 200.0 * (fy - fz);
}

double CutoutEngine::colorDistance(const QColor& c1, const QColor& c2, ColorMetric metric) {
    switch (metric) {
    case ColorMetric::CieLab: {
        double L1, a1, b1;
        double L2, a2, b2;
        rgbToLab(c1, L1, a1, b1);
        rgbToLab(c2, L2, a2, b2);
        double dL = L1 - L2;
        double da = a1 - a2;
        double db = b1 - b2;
        return std::sqrt(dL * dL + da * da + db * db);
    }
    case ColorMetric::PerceptualRgb: {
        double dr = c1.red() - c2.red();
        double dg = c1.green() - c2.green();
        double db = c1.blue() - c2.blue();
        // Weighted Euclidean distance, normalized to 0..100
        double dist = std::sqrt(0.3 * dr * dr + 0.59 * dg * dg + 0.11 * db * db);
        return (dist / 255.0) * 100.0;
    }
    case ColorMetric::EuclideanRgb: {
        double dr = c1.red() - c2.red();
        double dg = c1.green() - c2.green();
        double db = c1.blue() - c2.blue();
        double dist = std::sqrt(dr * dr + dg * dg + db * db);
        return (dist / (255.0 * std::sqrt(3.0))) * 100.0;
    }
    }
    return 0.0;
}

void CutoutEngine::applyFeather(std::vector<uint8_t>& alphaMask, int width, int height, int radius) {
    if (radius <= 0 || width <= 0 || height <= 0) return;

    std::vector<uint8_t> temp(alphaMask.size());
    int kernelSize = 2 * radius + 1;

    // Horizontal pass
    for (int y = 0; y < height; ++y) {
        int sum = 0;
        int rowOffset = y * width;
        // Prime window
        for (int k = -radius; k <= radius; ++k) {
            int cx = std::clamp(k, 0, width - 1);
            sum += alphaMask[rowOffset + cx];
        }
        for (int x = 0; x < width; ++x) {
            temp[rowOffset + x] = static_cast<uint8_t>(sum / kernelSize);
            int nextX = std::clamp(x + radius + 1, 0, width - 1);
            int prevX = std::clamp(x - radius, 0, width - 1);
            sum += alphaMask[rowOffset + nextX] - alphaMask[rowOffset + prevX];
        }
    }

    // Vertical pass
    for (int x = 0; x < width; ++x) {
        int sum = 0;
        for (int k = -radius; k <= radius; ++k) {
            int cy = std::clamp(k, 0, height - 1);
            sum += temp[cy * width + x];
        }
        for (int y = 0; y < height; ++y) {
            alphaMask[y * width + x] = static_cast<uint8_t>(sum / kernelSize);
            int nextY = std::clamp(y + radius + 1, 0, height - 1);
            int prevY = std::clamp(y - radius, 0, height - 1);
            sum += temp[nextY * width + x] - temp[prevY * width + x];
        }
    }
}

CutoutResult CutoutEngine::process(const QImage& sourceImage, const CutoutOptions& options) {
    CutoutResult result;
    if (sourceImage.isNull()) {
        result.summary = "Empty image";
        return result;
    }

    QImage src = sourceImage.convertToFormat(QImage::Format_ARGB32);
    int w = src.width();
    int h = src.height();
    int totalPx = w * h;

    result.totalPixels = totalPx;

    // Binary mask: 1 = background to remove, 0 = foreground to keep
    std::vector<uint8_t> bgMask(totalPx, 0);

    double tol = static_cast<double>(options.tolerance);

    if (options.mode == CutoutMode::GlobalChroma) {
        for (int y = 0; y < h; ++y) {
            const QRgb* line = reinterpret_cast<const QRgb*>(src.constScanLine(y));
            int rowOffset = y * w;
            for (int x = 0; x < w; ++x) {
                QColor pix(line[x]);
                if (colorDistance(pix, options.keyColor, options.metric) <= tol) {
                    bgMask[rowOffset + x] = 1;
                }
            }
        }
    } else {
        // Connected Flood Fill (Magic Wand)
        std::vector<uint8_t> visited(totalPx, 0);
        std::queue<QPoint> q;

        int sx = std::clamp(options.seedPoint.x(), 0, w - 1);
        int sy = std::clamp(options.seedPoint.y(), 0, h - 1);

        QColor seedColor(src.pixel(sx, sy));
        if (colorDistance(seedColor, options.keyColor, options.metric) <= tol) {
            q.push(QPoint(sx, sy));
            visited[sy * w + sx] = 1;
        } else {
            // Seed does not match keyColor; try the 4 image corners as common background roots
            const QPoint corners[] = { {0, 0}, {w - 1, 0}, {0, h - 1}, {w - 1, h - 1} };
            for (const auto& pt : corners) {
                if (colorDistance(QColor(src.pixel(pt)), options.keyColor, options.metric) <= tol) {
                    q.push(pt);
                    visited[pt.y() * w + pt.x()] = 1;
                }
            }
        }

        const int dx[] = {1, -1, 0, 0};
        const int dy[] = {0, 0, 1, -1};

        while (!q.empty()) {
            QPoint cur = q.front();
            q.pop();

            int cx = cur.x();
            int cy = cur.y();
            bgMask[cy * w + cx] = 1;

            for (int i = 0; i < 4; ++i) {
                int nx = cx + dx[i];
                int ny = cy + dy[i];
                if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                    int idx = ny * w + nx;
                    if (!visited[idx]) {
                        visited[idx] = 1;
                        QColor neighborColor(src.pixel(nx, ny));
                        if (colorDistance(neighborColor, options.keyColor, options.metric) <= tol) {
                            q.push(QPoint(nx, ny));
                        }
                    }
                }
            }
        }
    }

    // Convert bgMask (1=remove, 0=keep) to alphaMask (0=transparent, 255=opaque)
    std::vector<uint8_t> alphaMask(totalPx, 255);
    int removedCount = 0;

    for (int i = 0; i < totalPx; ++i) {
        bool isBg = (bgMask[i] == 1);
        if (options.invert) {
            isBg = !isBg;
        }
        if (isBg) {
            alphaMask[i] = 0;
            ++removedCount;
        } else {
            alphaMask[i] = 255;
        }
    }

    result.removedPixels = removedCount;
    result.removedPercentage = (totalPx > 0) ? (static_cast<double>(removedCount) * 100.0 / totalPx) : 0.0;

    // Apply edge feathering if requested
    if (options.featherRadius > 0) {
        applyFeather(alphaMask, w, h, options.featherRadius);
    }

    // Build destination image
    QImage dst(w, h, QImage::Format_ARGB32);

    bool replaceBg = (options.replacementBgColor.alpha() > 0 && options.replacementBgColor != Qt::transparent);
    QRgb bgRgb = replaceBg ? options.replacementBgColor.rgba() : 0;
    int bgR = qRed(bgRgb);
    int bgG = qGreen(bgRgb);
    int bgB = qBlue(bgRgb);

    for (int y = 0; y < h; ++y) {
        const QRgb* srcLine = reinterpret_cast<const QRgb*>(src.constScanLine(y));
        QRgb* dstLine = reinterpret_cast<QRgb*>(dst.scanLine(y));
        int rowOffset = y * w;

        for (int x = 0; x < w; ++x) {
            QRgb p = srcLine[x];
            int a = alphaMask[rowOffset + x];

            if (!replaceBg) {
                // Transparent output: apply alpha mask to original pixel
                int origA = qAlpha(p);
                int finalA = (origA * a) / 255;
                dstLine[x] = qRgba(qRed(p), qGreen(p), qBlue(p), finalA);
            } else {
                // Solid replacement background
                double alphaNorm = static_cast<double>(a) / 255.0;
                int r = static_cast<int>(qRed(p) * alphaNorm + bgR * (1.0 - alphaNorm));
                int g = static_cast<int>(qGreen(p) * alphaNorm + bgG * (1.0 - alphaNorm));
                int b = static_cast<int>(qBlue(p) * alphaNorm + bgB * (1.0 - alphaNorm));
                dstLine[x] = qRgba(std::clamp(r, 0, 255), std::clamp(g, 0, 255), std::clamp(b, 0, 255), 255);
            }
        }
    }

    result.resultImage = dst;
    result.summary = QString("Removed %1 pixels (%2%) from %3x%4 image")
        .arg(result.removedPixels)
        .arg(QString::number(result.removedPercentage, 'f', 1))
        .arg(w).arg(h);

    return result;
}

} // namespace cutout
