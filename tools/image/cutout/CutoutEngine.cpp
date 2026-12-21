#include "CutoutEngine.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <queue>
#include <vector>

namespace cutout {

namespace {

constexpr size_t MaxCutoutPixels = 25'000'000;

const std::array<double, 256>& srgbToLinearLut() {
    static const std::array<double, 256> lut = [] {
        std::array<double, 256> table{};
        for (int i = 0; i < 256; ++i) {
            const double c = static_cast<double>(i) / 255.0;
            table[static_cast<size_t>(i)] = (c > 0.04045) ? std::pow((c + 0.055) / 1.055, 2.4) : (c / 12.92);
        }
        return table;
    }();
    return lut;
}

inline void linearRgbToLab(double rLin, double gLin, double bLin, double& L, double& a, double& b) {
    // Linear RGB to XYZ (Observer = 2°, Illuminant = D65)
    const double x = rLin * 0.4124564 + gLin * 0.3575761 + bLin * 0.1804375;
    const double y = rLin * 0.2126729 + gLin * 0.7151522 + bLin * 0.0721750;
    const double z = rLin * 0.0193339 + gLin * 0.1191920 + bLin * 0.9503041;

    constexpr double xn = 0.95047;
    constexpr double yn = 1.00000;
    constexpr double zn = 1.08883;
    constexpr double delta = 6.0 / 29.0;
    constexpr double delta3 = delta * delta * delta;
    constexpr double inv3Delta2 = 1.0 / (3.0 * delta * delta);
    constexpr double offset = 4.0 / 29.0;

    auto pivotXyz = [](double t) -> double {
        return (t > delta3) ? std::cbrt(t) : (t * inv3Delta2 + offset);
    };

    const double fx = pivotXyz(x / xn);
    const double fy = pivotXyz(y / yn);
    const double fz = pivotXyz(z / zn);

    L = 116.0 * fy - 16.0;
    a = 500.0 * (fx - fy);
    b = 200.0 * (fy - fz);
}

inline void qrgbToLab(QRgb px, double& L, double& a, double& b) {
    const auto& lut = srgbToLinearLut();
    linearRgbToLab(lut[static_cast<size_t>(qRed(px))],
                   lut[static_cast<size_t>(qGreen(px))],
                   lut[static_cast<size_t>(qBlue(px))], L, a, b);
}

} // namespace

void CutoutEngine::rgbToLab(const QColor& rgb, double& L, double& a, double& b) {
    auto pivotRgb = [](double c) -> double {
        return (c > 0.04045) ? std::pow((c + 0.055) / 1.055, 2.4) : (c / 12.92);
    };
    linearRgbToLab(pivotRgb(rgb.redF()), pivotRgb(rgb.greenF()), pivotRgb(rgb.blueF()), L, a, b);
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

bool CutoutEngine::applyFeather(std::vector<uint8_t>& alphaMask,
                                int width,
                                int height,
                                int radius,
                                const std::atomic_bool* cancel) {
    if (radius <= 0 || width <= 0 || height <= 0) return true;

    const size_t w = static_cast<size_t>(width);
    const size_t h = static_cast<size_t>(height);
    if (alphaMask.size() < w * h) return true;

    std::vector<uint8_t> temp(alphaMask.size());
    int kernelSize = 2 * radius + 1;

    // Horizontal pass
    for (int y = 0; y < height; ++y) {
        if (cancel && cancel->load(std::memory_order_relaxed)) return false;
        int sum = 0;
        const size_t rowOffset = static_cast<size_t>(y) * w;
        // Prime window
        for (int k = -radius; k <= radius; ++k) {
            int cx = std::clamp(k, 0, width - 1);
            sum += alphaMask[rowOffset + static_cast<size_t>(cx)];
        }
        for (int x = 0; x < width; ++x) {
            temp[rowOffset + static_cast<size_t>(x)] = static_cast<uint8_t>(sum / kernelSize);
            int nextX = std::clamp(x + radius + 1, 0, width - 1);
            int prevX = std::clamp(x - radius, 0, width - 1);
            sum += alphaMask[rowOffset + static_cast<size_t>(nextX)] - alphaMask[rowOffset + static_cast<size_t>(prevX)];
        }
    }

    // Vertical pass
    for (int x = 0; x < width; ++x) {
        if (cancel && cancel->load(std::memory_order_relaxed)) return false;
        int sum = 0;
        const size_t ux = static_cast<size_t>(x);
        for (int k = -radius; k <= radius; ++k) {
            int cy = std::clamp(k, 0, height - 1);
            sum += temp[static_cast<size_t>(cy) * w + ux];
        }
        for (int y = 0; y < height; ++y) {
            alphaMask[static_cast<size_t>(y) * w + ux] = static_cast<uint8_t>(sum / kernelSize);
            int nextY = std::clamp(y + radius + 1, 0, height - 1);
            int prevY = std::clamp(y - radius, 0, height - 1);
            sum += temp[static_cast<size_t>(nextY) * w + ux] - temp[static_cast<size_t>(prevY) * w + ux];
        }
    }
    return true;
}

CutoutResult CutoutEngine::process(const QImage& sourceImage,
                                   const CutoutOptions& options,
                                   const std::atomic_bool* cancel) {
    CutoutResult result;
    auto isCancelled = [cancel] {
        return cancel && cancel->load(std::memory_order_relaxed);
    };
    if (isCancelled()) {
        result.summary = "Cancelled";
        return result;
    }
    if (sourceImage.isNull() || sourceImage.width() <= 0 || sourceImage.height() <= 0) {
        result.summary = "Empty image";
        return result;
    }

    const int w = sourceImage.width();
    const int h = sourceImage.height();
    const size_t uw = static_cast<size_t>(w);
    const size_t uh = static_cast<size_t>(h);
    if (uw > MaxCutoutPixels / uh) {
        result.summary = QString("Image exceeds 25M pixel limit (%1x%2)").arg(w).arg(h);
        return result;
    }

    const size_t totalPx = uw * uh;
    result.totalPixels = static_cast<int>(totalPx);

    QImage src = (sourceImage.format() == QImage::Format_ARGB32)
                     ? sourceImage
                     : sourceImage.convertToFormat(QImage::Format_ARGB32);

    std::vector<const QRgb*> scanLines(uh);
    for (int y = 0; y < h; ++y) {
        scanLines[static_cast<size_t>(y)] = reinterpret_cast<const QRgb*>(src.constScanLine(y));
    }

    // Precompute key color components once before pixel loops
    double keyL = 0.0;
    double keyA = 0.0;
    double keyB = 0.0;
    if (options.metric == ColorMetric::CieLab) {
        rgbToLab(options.keyColor, keyL, keyA, keyB);
    }
    const int keyRed = options.keyColor.red();
    const int keyGreen = options.keyColor.green();
    const int keyBlue = options.keyColor.blue();
    const double tol = std::max(0.0, static_cast<double>(options.tolerance));
    const double tolSq = tol * tol;
    const double percScale = 255.0 / 100.0;
    const double percTolSq = (tol * percScale) * (tol * percScale);
    const double euclidScale = (255.0 * std::sqrt(3.0)) / 100.0;
    const double euclidTolSq = (tol * euclidScale) * (tol * euclidScale);

    auto matchesKey = [&](QRgb px) -> bool {
        switch (options.metric) {
        case ColorMetric::CieLab: {
            double L = 0.0, a = 0.0, b = 0.0;
            qrgbToLab(px, L, a, b);
            const double dL = L - keyL;
            const double da = a - keyA;
            const double db = b - keyB;
            return (dL * dL + da * da + db * db) <= tolSq;
        }
        case ColorMetric::PerceptualRgb: {
            const double dr = qRed(px) - keyRed;
            const double dg = qGreen(px) - keyGreen;
            const double db = qBlue(px) - keyBlue;
            return (0.3 * dr * dr + 0.59 * dg * dg + 0.11 * db * db) <= percTolSq;
        }
        case ColorMetric::EuclideanRgb: {
            const double dr = qRed(px) - keyRed;
            const double dg = qGreen(px) - keyGreen;
            const double db = qBlue(px) - keyBlue;
            return (dr * dr + dg * dg + db * db) <= euclidTolSq;
        }
        }
        return false;
    };

    // Binary mask: 1 = background to remove, 0 = foreground to keep
    std::vector<uint8_t> bgMask(totalPx, 0);

    if (options.mode == CutoutMode::GlobalChroma) {
        for (int y = 0; y < h; ++y) {
            if (isCancelled()) {
                result.summary = "Cancelled";
                return result;
            }
            const QRgb* line = scanLines[static_cast<size_t>(y)];
            const size_t rowOffset = static_cast<size_t>(y) * uw;
            for (int x = 0; x < w; ++x) {
                if (matchesKey(line[x])) {
                    bgMask[rowOffset + static_cast<size_t>(x)] = 1;
                }
            }
        }
    } else {
        // Connected Flood Fill (Magic Wand)
        std::vector<uint8_t> visited(totalPx, 0);
        std::queue<QPoint> q;

        int sx = std::clamp(options.seedPoint.x(), 0, w - 1);
        int sy = std::clamp(options.seedPoint.y(), 0, h - 1);

        if (matchesKey(scanLines[static_cast<size_t>(sy)][sx])) {
            q.push(QPoint(sx, sy));
            visited[static_cast<size_t>(sy) * uw + static_cast<size_t>(sx)] = 1;
        } else {
            // Seed does not match keyColor; try the 4 image corners as common background roots
            const QPoint corners[] = { {0, 0}, {w - 1, 0}, {0, h - 1}, {w - 1, h - 1} };
            for (const auto& pt : corners) {
                if (matchesKey(scanLines[static_cast<size_t>(pt.y())][pt.x()])) {
                    const size_t cIdx = static_cast<size_t>(pt.y()) * uw + static_cast<size_t>(pt.x());
                    if (!visited[cIdx]) {
                        q.push(pt);
                        visited[cIdx] = 1;
                    }
                }
            }
        }

        const int dx[] = {1, -1, 0, 0};
        const int dy[] = {0, 0, 1, -1};

        size_t iterCount = 0;
        while (!q.empty()) {
            if ((++iterCount & 0x3FFu) == 0 && isCancelled()) {
                result.summary = "Cancelled";
                return result;
            }
            QPoint cur = q.front();
            q.pop();

            int cx = cur.x();
            int cy = cur.y();
            bgMask[static_cast<size_t>(cy) * uw + static_cast<size_t>(cx)] = 1;

            for (int i = 0; i < 4; ++i) {
                int nx = cx + dx[i];
                int ny = cy + dy[i];
                if (nx >= 0 && nx < w && ny >= 0 && ny < h) {
                    const size_t idx = static_cast<size_t>(ny) * uw + static_cast<size_t>(nx);
                    if (!visited[idx]) {
                        visited[idx] = 1;
                        if (matchesKey(scanLines[static_cast<size_t>(ny)][nx])) {
                            q.push(QPoint(nx, ny));
                        }
                    }
                }
            }
        }
    }

    // Convert bgMask (1=remove, 0=keep) to alphaMask (0=transparent, 255=opaque)
    std::vector<uint8_t> alphaMask(totalPx, 255);
    size_t removedCount = 0;

    for (size_t i = 0; i < totalPx; ++i) {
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

    result.removedPixels = static_cast<int>(removedCount);
    result.removedPercentage = (totalPx > 0) ? (static_cast<double>(removedCount) * 100.0 / static_cast<double>(totalPx)) : 0.0;

    // Apply edge feathering if requested
    if (options.featherRadius > 0) {
        if (!applyFeather(alphaMask, w, h, options.featherRadius, cancel)) {
            result.summary = "Cancelled";
            return result;
        }
    }

    // Build destination image
    QImage dst(w, h, QImage::Format_ARGB32);

    bool replaceBg = (options.replacementBgColor.alpha() > 0 && options.replacementBgColor != Qt::transparent);
    QRgb bgRgb = replaceBg ? options.replacementBgColor.rgba() : 0;
    int bgR = qRed(bgRgb);
    int bgG = qGreen(bgRgb);
    int bgB = qBlue(bgRgb);

    for (int y = 0; y < h; ++y) {
        if (isCancelled()) {
            result.summary = "Cancelled";
            return result;
        }
        const QRgb* srcLine = scanLines[static_cast<size_t>(y)];
        QRgb* dstLine = reinterpret_cast<QRgb*>(dst.scanLine(y));
        const size_t rowOffset = static_cast<size_t>(y) * uw;

        for (int x = 0; x < w; ++x) {
            QRgb p = srcLine[x];
            const int alpha = qAlpha(p) * alphaMask[rowOffset + static_cast<size_t>(x)] / 255;

            if (!replaceBg) {
                dstLine[x] = qRgba(qRed(p), qGreen(p), qBlue(p), alpha);
            } else {
                const int background = 255 - alpha;
                const int r = (qRed(p) * alpha + bgR * background + 127) / 255;
                const int g = (qGreen(p) * alpha + bgG * background + 127) / 255;
                const int b = (qBlue(p) * alpha + bgB * background + 127) / 255;
                dstLine[x] = qRgb(r, g, b);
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
