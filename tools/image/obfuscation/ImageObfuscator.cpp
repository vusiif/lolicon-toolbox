#include "ImageObfuscator.h"

#include <QCryptographicHash>
#include <QElapsedTimer>
#include <cmath>
#include <limits>
#include <vector>
#include <thread>
#include <algorithm>

namespace obfuscation {

namespace {

constexpr qint64 MaxObfuscationPixels = 25'000'000;

class JavaRandom {
public:
    explicit JavaRandom(int64_t seed) {
        setSeed(seed);
    }

    void setSeed(int64_t seed) {
        seed_ = (seed ^ MULTIPLIER) & MASK;
    }

    int32_t next(int32_t bits) {
        seed_ = (seed_ * MULTIPLIER + ADDEND) & MASK;
        return static_cast<int32_t>(seed_ >> (48 - bits));
    }

    int32_t nextInt(int32_t bound) {
        if (bound <= 0) return 0;

        if ((bound & (bound - 1)) == 0) {
            return static_cast<int32_t>((static_cast<int64_t>(bound) * next(31)) >> 31);
        }

        int32_t bits = 0;
        int32_t val = 0;
        do {
            bits = next(31);
            val = bits % bound;
        } while (bits - val + (bound - 1) < 0);

        return val;
    }

private:
    int64_t seed_{0};
    static constexpr int64_t MULTIPLIER = 0x5DEECE66DLL;
    static constexpr int64_t ADDEND     = 0xBLL;
    static constexpr int64_t MASK       = (1LL << 48) - 1;
};

struct LogisticItem {
    double value;
    int32_t index;
};

std::vector<int32_t> generateLogisticPositions(double key, int32_t n) {
    if (key <= 0.0 || key >= 1.0) {
        key = 0.666;
    }
    std::vector<LogisticItem> arr(n);
    double x = key;
    arr[0] = {x, 0};
    for (int32_t i = 1; i < n; ++i) {
        x = 3.9999999 * x * (1.0 - x);
        arr[i] = {x, i};
    }
    std::stable_sort(arr.begin(), arr.end(), [](const LogisticItem& a, const LogisticItem& b) {
        return a.value < b.value;
    });
    std::vector<int32_t> positions(n);
    for (int32_t i = 0; i < n; ++i) {
        positions[i] = arr[i].index;
    }
    return positions;
}

// 2D Gilbert curve helper
int sgn(int x) {
    return (x > 0) - (x < 0);
}

void generate2d(int x, int y, int ax, int ay, int bx, int by, std::vector<QPoint>& out) {
    const int w = std::abs(ax + ay);
    const int h = std::abs(bx + by);

    const int dax = sgn(ax);
    const int day = sgn(ay);
    const int dbx = sgn(bx);
    const int dby = sgn(by);

    if (h == 1) {
        for (int i = 0; i < w; ++i) {
            out.emplace_back(x, y);
            x += dax;
            y += day;
        }
        return;
    }

    if (w == 1) {
        for (int i = 0; i < h; ++i) {
            out.emplace_back(x, y);
            x += dbx;
            y += dby;
        }
        return;
    }

    int ax2 = ax / 2;
    int ay2 = ay / 2;
    int bx2 = bx / 2;
    int by2 = by / 2;

    const int w2 = std::abs(ax2 + ay2);
    const int h2 = std::abs(bx2 + by2);

    if ((2 * w) > (3 * h)) {
        if ((w2 % 2) != 0 && w > 2) {
            ax2 += dax;
            ay2 += day;
        }
        generate2d(x, y, ax2, ay2, bx, by, out);
        generate2d(x + ax2, y + ay2, ax - ax2, ay - ay2, bx, by, out);
        return;
    }

    if ((h2 % 2) != 0 && h > 2) {
        bx2 += dbx;
        by2 += dby;
    }

    generate2d(x, y, bx2, by2, ax2, ay2, out);
    generate2d(x + bx2, y + by2, ax, ay, bx - bx2, by - by2, out);
    generate2d(x + (ax - dax) + (bx2 - dbx), y + (ay - day) + (by2 - dby),
               -bx2, -by2, -(ax - ax2), -(ay - ay2), out);
}

template <typename WorkerFunc>
void runParallelWorkers(int32_t total, WorkerFunc&& worker) {
    const int32_t hw = static_cast<int32_t>(std::thread::hardware_concurrency());
    const int32_t coreCount = std::clamp(hw, 1, 16);
    const int32_t taskCount = std::max(1, std::min(total, coreCount));
    const int32_t step = static_cast<int32_t>(std::ceil(static_cast<double>(total) / taskCount));

    if (taskCount > 1) {
        std::vector<std::thread> workers;
        workers.reserve(taskCount);
        for (int32_t k = 0; k < taskCount; ++k) {
            const int32_t begin = k * step;
            const int32_t end = std::min(begin + step, total);
            if (begin < end) {
                workers.emplace_back(worker, begin, end);
            }
        }
        for (auto& w : workers) {
            w.join();
        }
    } else {
        worker(0, total);
    }
}

} // namespace

int64_t ImageObfuscator::stringToLcgSeed(const QString& password) {
    bool ok = false;
    qint64 val = password.toLongLong(&ok);
    if (ok) return val;

    uint64_t h = 0;
    for (QChar ch : password) {
        h = 31ULL * h + static_cast<uint64_t>(ch.unicode());
    }
    return static_cast<int64_t>(h);
}

std::vector<int32_t> ImageObfuscator::shuffleMd5(const QString& key, int32_t length) {
    std::vector<int32_t> arr(length);
    for (int32_t i = 0; i < length; ++i) {
        arr[i] = i;
    }

    const QByteArray keyBytes = key.toUtf8();
    for (int32_t i = length - 1; i > 0; --i) {
        const QByteArray buf = keyBytes + QByteArray::number(i);
        const QByteArray hash = QCryptographicHash::hash(buf, QCryptographicHash::Md5);
        const auto* d = reinterpret_cast<const uint8_t*>(hash.constData());
        const uint32_t hexVal = (static_cast<uint32_t>(d[0]) << 20) |
                                (static_cast<uint32_t>(d[1]) << 12) |
                                (static_cast<uint32_t>(d[2]) << 4)  |
                                (static_cast<uint32_t>(d[3] >> 4) & 0x0F);
        const int32_t randIdx = static_cast<int32_t>(hexVal % static_cast<uint32_t>(i + 1));
        std::swap(arr[randIdx], arr[i]);
    }
    return arr;
}

int ImageObfuscator::calculateOffset(int width, int height, double key) {
    if (width <= 0 || height <= 0 || !std::isfinite(key)) {
        return 0;
    }
    const qint64 total = static_cast<qint64>(width) * height;
    const qint64 limit = std::min<qint64>(total, std::numeric_limits<int>::max());
    const double phi = (std::sqrt(5.0) - 1.0) / 2.0; // 0.6180339887...
    const double frac = std::fmod(phi * key, 1.0);
    const double raw = frac * static_cast<double>(limit);
    const qint64 rounded = static_cast<qint64>(std::floor(raw + 0.5));
    const qint64 modOffset = ((rounded % limit) + limit) % limit;
    return static_cast<int>(modOffset);
}

std::vector<QPoint> ImageObfuscator::generateGilbertCurve(int width, int height) {
    if (width <= 0 || height <= 0) return {};
    const qint64 total = static_cast<qint64>(width) * height;
    if (total > MaxObfuscationPixels) return {};
    std::vector<QPoint> pts;
    pts.reserve(static_cast<size_t>(total));
    if (width >= height) {
        generate2d(0, 0, width, 0, 0, height, pts);
    } else {
        generate2d(0, 0, 0, height, width, 0, pts);
    }
    return pts;
}

ObfuscationResult ImageObfuscator::obfuscate(const QImage& src, double key) {
    ScrambleOptions opt;
    opt.algorithm = ScrambleAlgorithm::Tomato;
    opt.doubleKey = key;
    return obfuscate(src, opt);
}

ObfuscationResult ImageObfuscator::deobfuscate(const QImage& src, double key) {
    ScrambleOptions opt;
    opt.algorithm = ScrambleAlgorithm::Tomato;
    opt.doubleKey = key;
    return deobfuscate(src, opt);
}

ImageMetrics ImageObfuscator::calculateMetrics(const QImage& img) {
    if (img.isNull() || img.width() <= 0 || img.height() <= 0) {
        return {
            .entropy = 0.0,
            .correlation = 0.0,
            .scrambleScore = 0.0f,
            .rHistogram = std::vector<float>(32, 0.0f),
            .gHistogram = std::vector<float>(32, 0.0f),
            .bHistogram = std::vector<float>(32, 0.0f)
        };
    }

    const QImage converted = (img.format() == QImage::Format_ARGB32 || img.format() == QImage::Format_RGB32)
                                 ? img
                                 : img.convertToFormat(QImage::Format_ARGB32);
    if (converted.isNull()) {
        return {
            .entropy = 0.0,
            .correlation = 0.0,
            .scrambleScore = 0.0f,
            .rHistogram = std::vector<float>(32, 0.0f),
            .gHistogram = std::vector<float>(32, 0.0f),
            .bHistogram = std::vector<float>(32, 0.0f)
        };
    }

    const int width = converted.width();
    const int height = converted.height();
    const int64_t totalPixels = static_cast<int64_t>(width) * height;

    std::vector<int32_t> rBins(32, 0);
    std::vector<int32_t> gBins(32, 0);
    std::vector<int32_t> bBins(32, 0);
    std::vector<int64_t> grayCounts(256, 0);

    double sumX = 0.0;
    double sumY = 0.0;
    double sumX2 = 0.0;
    double sumY2 = 0.0;
    double sumXY = 0.0;
    int64_t pairCount = 0;

    for (int y = 0; y < height; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(converted.constScanLine(y));
        for (int x = 0; x < width; ++x) {
            const QRgb px = line[x];
            const int r = qRed(px);
            const int g = qGreen(px);
            const int b = qBlue(px);

            rBins[r >> 3]++;
            gBins[g >> 3]++;
            bBins[b >> 3]++;

            const int gray = (r * 299 + g * 587 + b * 114) / 1000;
            grayCounts[gray]++;

            if (x < width - 1) {
                const QRgb nextPx = line[x + 1];
                const int nextGray = (qRed(nextPx) * 299 + qGreen(nextPx) * 587 + qBlue(nextPx) * 114) / 1000;

                const double gx = static_cast<double>(gray);
                const double gy = static_cast<double>(nextGray);
                sumX += gx;
                sumY += gy;
                sumX2 += gx * gx;
                sumY2 += gy * gy;
                sumXY += gx * gy;
                pairCount++;
            }
        }
    }

    // Shannon Information Entropy
    double entropy = 0.0;
    const double totalDouble = static_cast<double>(totalPixels);
    for (int i = 0; i < 256; ++i) {
        const int64_t count = grayCounts[i];
        if (count > 0) {
            const double p = static_cast<double>(count) / totalDouble;
            entropy -= p * (std::log(p) / std::log(2.0));
        }
    }
    entropy = std::clamp(entropy, 0.0, 8.0);

    // Pearson Correlation
    double correlation = 0.0;
    if (pairCount > 0) {
        const double n = static_cast<double>(pairCount);
        const double meanX = sumX / n;
        const double meanY = sumY / n;
        const double varX = (sumX2 / n) - (meanX * meanX);
        const double varY = (sumY2 / n) - (meanY * meanY);
        const double covXY = (sumXY / n) - (meanX * meanY);

        if (varX > 1e-4 && varY > 1e-4) {
            correlation = covXY / (std::sqrt(varX) * std::sqrt(varY));
        } else if (varX <= 1e-4 && varY <= 1e-4) {
            // Zero variance: every adjacent pixel has identical value, meaning perfect spatial correlation
            correlation = 1.0;
        }
    }
    correlation = std::clamp(correlation, -1.0, 1.0);

    // Scramble Score
    const double decorrelationFactor = 1.0 - std::clamp(correlation, 0.0, 1.0);
    const double entropyFactor = std::clamp(entropy / 8.0, 0.0, 1.0);
    const float score = static_cast<float>(std::clamp((decorrelationFactor * 0.6 + entropyFactor * 0.4) * 100.0, 0.0, 100.0));

    // Normalize Histograms
    const int32_t maxR = std::max(1, *std::max_element(rBins.begin(), rBins.end()));
    const int32_t maxG = std::max(1, *std::max_element(gBins.begin(), gBins.end()));
    const int32_t maxB = std::max(1, *std::max_element(bBins.begin(), bBins.end()));

    std::vector<float> rNorm(32), gNorm(32), bNorm(32);
    for (int i = 0; i < 32; ++i) {
        rNorm[i] = static_cast<float>(rBins[i]) / maxR;
        gNorm[i] = static_cast<float>(gBins[i]) / maxG;
        bNorm[i] = static_cast<float>(bBins[i]) / maxB;
    }

    return {
        .entropy = entropy,
        .correlation = correlation,
        .scrambleScore = score,
        .rHistogram = std::move(rNorm),
        .gHistogram = std::move(gNorm),
        .bHistogram = std::move(bNorm)
    };
}

ObfuscationResult ImageObfuscator::obfuscate(const QImage& src,
                                             const ScrambleOptions& options,
                                             const std::atomic_bool* cancel) {
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled."};
    }
    if (src.isNull() || src.width() <= 0 || src.height() <= 0) {
        return {.success = false, .errorMessage = "Input image is null or empty."};
    }
    if (static_cast<qint64>(src.width()) * src.height() > MaxObfuscationPixels) {
        return {.success = false,
                .errorMessage = QString("Image exceeds 25M pixel limit (%1x%2).").arg(src.width()).arg(src.height())};
    }
    ObfuscationResult res;
    switch (options.algorithm) {
        case ScrambleAlgorithm::Tomato:
            res = runTomato(src, options.doubleKey, false, cancel); break;
        case ScrambleAlgorithm::Block:
            res = runBlock(src, options.stringKey, options.blockCount, false, cancel); break;
        case ScrambleAlgorithm::RowPixel:
            res = runRowPixel(src, options.stringKey, false, cancel); break;
        case ScrambleAlgorithm::PerPixel:
            res = runPerPixel(src, options.stringKey, false, cancel); break;
        case ScrambleAlgorithm::PicEncryptRow:
            res = runPicEncryptRow(src, options.doubleKey, false, cancel); break;
        case ScrambleAlgorithm::PicEncryptRowColumn:
            res = runPicEncryptRowCol(src, options.doubleKey, false, cancel); break;
        case ScrambleAlgorithm::LcgShuffle:
            res = runLcgShuffle(src, options.stringKey, false, cancel); break;
        default:
            return {.success = false, .errorMessage = "Unknown scramble algorithm."};
    }
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled."};
    }
    if (res.success && !res.resultImage.isNull()) {
        res.metrics = calculateMetrics(res.resultImage);
    }
    return res;
}

ObfuscationResult ImageObfuscator::deobfuscate(const QImage& src,
                                               const ScrambleOptions& options,
                                               const std::atomic_bool* cancel) {
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled."};
    }
    if (src.isNull() || src.width() <= 0 || src.height() <= 0) {
        return {.success = false, .errorMessage = "Input image is null or empty."};
    }
    if (static_cast<qint64>(src.width()) * src.height() > MaxObfuscationPixels) {
        return {.success = false,
                .errorMessage = QString("Image exceeds 25M pixel limit (%1x%2).").arg(src.width()).arg(src.height())};
    }
    ObfuscationResult res;
    switch (options.algorithm) {
        case ScrambleAlgorithm::Tomato:
            res = runTomato(src, options.doubleKey, true, cancel); break;
        case ScrambleAlgorithm::Block:
            res = runBlock(src, options.stringKey, options.blockCount, true, cancel); break;
        case ScrambleAlgorithm::RowPixel:
            res = runRowPixel(src, options.stringKey, true, cancel); break;
        case ScrambleAlgorithm::PerPixel:
            res = runPerPixel(src, options.stringKey, true, cancel); break;
        case ScrambleAlgorithm::PicEncryptRow:
            res = runPicEncryptRow(src, options.doubleKey, true, cancel); break;
        case ScrambleAlgorithm::PicEncryptRowColumn:
            res = runPicEncryptRowCol(src, options.doubleKey, true, cancel); break;
        case ScrambleAlgorithm::LcgShuffle:
            res = runLcgShuffle(src, options.stringKey, true, cancel); break;
        default:
            return {.success = false, .errorMessage = "Unknown scramble algorithm."};
    }
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled."};
    }
    if (res.success && !res.resultImage.isNull()) {
        res.metrics = calculateMetrics(res.resultImage);
    }
    return res;
}

// ----------------------------------------------------------------------------
// Algorithm 0: Tomato (Gilbert Curve)
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runTomato(const QImage& src, double key, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const int w = src.width();
    const int h = src.height();
    const qint64 n64 = static_cast<qint64>(w) * h;
    if (n64 <= 1) {
        return {.success = true, .resultImage = src, .offset = 0, .elapsedMs = timer.elapsed(), .algorithm = ScrambleAlgorithm::Tomato};
    }
    if (n64 > MaxObfuscationPixels) {
        return {.success = false, .errorMessage = "Image exceeds 25M pixel limit."};
    }
    const size_t n = static_cast<size_t>(n64);

    QImage img = (src.format() == QImage::Format_ARGB32) ? src : src.convertToFormat(QImage::Format_ARGB32);
    if (img.isNull()) {
        return {.success = false, .errorMessage = "Failed to convert source image."};
    }
    const auto pts = generateGilbertCurve(w, h);
    if (pts.size() != n) {
        return {.success = false, .errorMessage = "Failed to generate Gilbert space-filling curve."};
    }

    int rawOffset = calculateOffset(w, h, key);
    qint64 offset64 = ((static_cast<qint64>(rawOffset) % n64) + n64) % n64;
    if (decrypt) {
        offset64 = (n64 - offset64) % n64;
    }
    const size_t offset = static_cast<size_t>(offset64);

    QImage dest(w, h, QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    const QRgb* srcBits = reinterpret_cast<const QRgb*>(img.constBits());
    QRgb* destBits = reinterpret_cast<QRgb*>(dest.bits());

    const size_t uw = static_cast<size_t>(w);
    for (size_t i = 0; i < n; ++i) {
        if ((i & 0x3FFFu) == 0 && cancel && cancel->load(std::memory_order_relaxed)) {
            return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::Tomato};
        }
        const QPoint srcPt = pts[i];
        const QPoint destPt = pts[(i + offset) % n];
        destBits[static_cast<size_t>(destPt.y()) * uw + static_cast<size_t>(destPt.x())] =
            srcBits[static_cast<size_t>(srcPt.y()) * uw + static_cast<size_t>(srcPt.x())];
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = rawOffset,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::Tomato
    };
}

// ----------------------------------------------------------------------------
// Algorithm 1: Block Scramble
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runBlock(const QImage& src, const QString& key, int blockCount, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const int width = src.width();
    const int height = src.height();
    const int xBlocks = blockCount > 0 ? blockCount : 32;
    const int yBlocks = blockCount > 0 ? blockCount : 32;

    const auto xArray = shuffleMd5(key, xBlocks);
    const auto yArray = shuffleMd5(key, yBlocks);

    const int newWidth = (width % xBlocks > 0) ? (width + xBlocks - (width % xBlocks)) : width;
    const int newHeight = (height % yBlocks > 0) ? (height + yBlocks - (height % yBlocks)) : height;
    if (static_cast<qint64>(newWidth) * newHeight > MaxObfuscationPixels * 2) {
        return {.success = false, .errorMessage = "Padded image exceeds maximum pixel limit."};
    }

    const int blockWidth = newWidth / xBlocks;
    const int blockHeight = newHeight / yBlocks;
    const size_t uWidth = static_cast<size_t>(width);
    const size_t uNewWidth = static_cast<size_t>(newWidth);

    QImage img = (src.format() == QImage::Format_ARGB32) ? src : src.convertToFormat(QImage::Format_ARGB32);
    if (img.isNull()) {
        return {.success = false, .errorMessage = "Failed to convert source image."};
    }
    const auto* srcPixels = reinterpret_cast<const int32_t*>(img.constBits());

    QImage dest(newWidth, newHeight, QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    auto* destPixels = reinterpret_cast<int32_t*>(dest.bits());

    auto worker = [&](int32_t begin, int32_t end) {
        if (!decrypt) {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                for (int32_t j = 0; j < newHeight; ++j) {
                    const int32_t n = j;
                    int32_t m = (xArray[(n / blockHeight) % xBlocks] * blockWidth + i) % newWidth;
                    m = xArray[m / blockWidth] * blockWidth + (m % blockWidth);
                    int32_t ny = (yArray[(m / blockWidth) % yBlocks] * blockHeight + n) % newHeight;
                    ny = yArray[ny / blockHeight] * blockHeight + (ny % blockHeight);
                    destPixels[static_cast<size_t>(i) + static_cast<size_t>(j) * uNewWidth] =
                        srcPixels[static_cast<size_t>(m % width) + static_cast<size_t>(ny % height) * uWidth];
                }
            }
        } else {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                for (int32_t j = 0; j < newHeight; ++j) {
                    const int32_t n = j;
                    int32_t m = (xArray[(n / blockHeight) % xBlocks] * blockWidth + i) % newWidth;
                    m = xArray[m / blockWidth] * blockWidth + (m % blockWidth);
                    int32_t ny = (yArray[(m / blockWidth) % yBlocks] * blockHeight + n) % newHeight;
                    ny = yArray[ny / blockHeight] * blockHeight + (ny % blockHeight);
                    destPixels[static_cast<size_t>(m) + static_cast<size_t>(ny) * uNewWidth] =
                        srcPixels[static_cast<size_t>(i % width) + static_cast<size_t>(j % height) * uWidth];
                }
            }
        }
    };

    runParallelWorkers(newWidth, worker);
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::Block};
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = 0,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::Block
    };
}

// ----------------------------------------------------------------------------
// Algorithm 2: Row Pixel Scramble
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runRowPixel(const QImage& src, const QString& key, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const int width = src.width();
    const int height = src.height();
    const auto xArray = shuffleMd5(key, width);

    QImage img = (src.format() == QImage::Format_ARGB32) ? src : src.convertToFormat(QImage::Format_ARGB32);
    if (img.isNull()) {
        return {.success = false, .errorMessage = "Failed to convert source image."};
    }
    const auto* srcPixels = reinterpret_cast<const int32_t*>(img.constBits());

    QImage dest(width, height, QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    auto* destPixels = reinterpret_cast<int32_t*>(dest.bits());

    const size_t uWidth = static_cast<size_t>(width);
    auto worker = [&](int32_t begin, int32_t end) {
        if (!decrypt) {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                for (int32_t j = 0; j < height; ++j) {
                    const int32_t m = xArray[(xArray[j % width] + i) % width];
                    const size_t rowOff = static_cast<size_t>(j) * uWidth;
                    destPixels[static_cast<size_t>(i) + rowOff] = srcPixels[static_cast<size_t>(m) + rowOff];
                }
            }
        } else {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                for (int32_t j = 0; j < height; ++j) {
                    const int32_t m = xArray[(xArray[j % width] + i) % width];
                    const size_t rowOff = static_cast<size_t>(j) * uWidth;
                    destPixels[static_cast<size_t>(m) + rowOff] = srcPixels[static_cast<size_t>(i) + rowOff];
                }
            }
        }
    };

    runParallelWorkers(width, worker);
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::RowPixel};
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = 0,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::RowPixel
    };
}

// ----------------------------------------------------------------------------
// Algorithm 3: Per-Pixel Scramble
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runPerPixel(const QImage& src, const QString& key, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const int width = src.width();
    const int height = src.height();
    const auto xArray = shuffleMd5(key, width);
    const auto yArray = shuffleMd5(key, height);

    QImage img = (src.format() == QImage::Format_ARGB32) ? src : src.convertToFormat(QImage::Format_ARGB32);
    if (img.isNull()) {
        return {.success = false, .errorMessage = "Failed to convert source image."};
    }
    const auto* srcPixels = reinterpret_cast<const int32_t*>(img.constBits());

    QImage dest(width, height, QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    auto* destPixels = reinterpret_cast<int32_t*>(dest.bits());

    const size_t uWidth = static_cast<size_t>(width);
    auto worker = [&](int32_t begin, int32_t end) {
        if (!decrypt) {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                for (int32_t j = 0; j < height; ++j) {
                    const int32_t m = xArray[(xArray[j % width] + i) % width];
                    const int32_t n = yArray[(yArray[m % height] + j) % height];
                    destPixels[static_cast<size_t>(i) + static_cast<size_t>(j) * uWidth] =
                        srcPixels[static_cast<size_t>(m) + static_cast<size_t>(n) * uWidth];
                }
            }
        } else {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                for (int32_t j = 0; j < height; ++j) {
                    const int32_t m = xArray[(xArray[j % width] + i) % width];
                    const int32_t n = yArray[(yArray[m % height] + j) % height];
                    destPixels[static_cast<size_t>(m) + static_cast<size_t>(n) * uWidth] =
                        srcPixels[static_cast<size_t>(i) + static_cast<size_t>(j) * uWidth];
                }
            }
        }
    };

    runParallelWorkers(width, worker);
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::PerPixel};
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = 0,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::PerPixel
    };
}

// ----------------------------------------------------------------------------
// Algorithm 4: PicEncrypt Row Scramble
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runPicEncryptRow(const QImage& src, double key, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const int width = src.width();
    const int height = src.height();
    const auto positions = generateLogisticPositions(key, width);

    QImage img = (src.format() == QImage::Format_ARGB32) ? src : src.convertToFormat(QImage::Format_ARGB32);
    if (img.isNull()) {
        return {.success = false, .errorMessage = "Failed to convert source image."};
    }
    const auto* srcPixels = reinterpret_cast<const int32_t*>(img.constBits());

    QImage dest(width, height, QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    auto* destPixels = reinterpret_cast<int32_t*>(dest.bits());

    const size_t uWidth = static_cast<size_t>(width);
    auto worker = [&](int32_t begin, int32_t end) {
        if (!decrypt) {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                const int32_t m = positions[i];
                for (int32_t j = 0; j < height; ++j) {
                    const size_t rowOff = static_cast<size_t>(j) * uWidth;
                    destPixels[static_cast<size_t>(i) + rowOff] = srcPixels[static_cast<size_t>(m) + rowOff];
                }
            }
        } else {
            for (int32_t i = begin; i < end; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                const int32_t m = positions[i];
                for (int32_t j = 0; j < height; ++j) {
                    const size_t rowOff = static_cast<size_t>(j) * uWidth;
                    destPixels[static_cast<size_t>(m) + rowOff] = srcPixels[static_cast<size_t>(i) + rowOff];
                }
            }
        }
    };

    runParallelWorkers(width, worker);
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::PicEncryptRow};
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = 0,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::PicEncryptRow
    };
}

// ----------------------------------------------------------------------------
// Algorithm 5: PicEncrypt Row + Column Scramble
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runPicEncryptRowCol(const QImage& src, double key, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const int width = src.width();
    const int height = src.height();
    const size_t uWidth = static_cast<size_t>(width);
    const size_t total = uWidth * static_cast<size_t>(height);

    QImage img = (src.format() == QImage::Format_ARGB32) ? src : src.convertToFormat(QImage::Format_ARGB32);
    if (img.isNull()) {
        return {.success = false, .errorMessage = "Failed to convert source image."};
    }
    const auto* srcPixels = reinterpret_cast<const int32_t*>(img.constBits());

    std::vector<int32_t> workingPixels(total);
    QImage dest(width, height, QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    auto* destPixels = reinterpret_cast<int32_t*>(dest.bits());

    // Precompute seeds
    std::vector<double> rowSeeds(height);
    double rx = (key > 0.0 && key < 1.0) ? key : 0.666;
    for (int j = 0; j < height; ++j) {
        rowSeeds[j] = rx;
        for (int step = 1; step < width; ++step) {
            rx = 3.9999999 * rx * (1.0 - rx);
        }
    }

    std::vector<double> colSeeds(width);
    double cx = (key > 0.0 && key < 1.0) ? key : 0.666;
    for (int i = 0; i < width; ++i) {
        colSeeds[i] = cx;
        for (int step = 1; step < height; ++step) {
            cx = 3.9999999 * cx * (1.0 - cx);
        }
    }

    if (!decrypt) {
        // Encrypt: Row pass (src -> working), then Col pass (working -> dest)
        auto rowWorker = [&](int32_t rBegin, int32_t rEnd) {
            for (int32_t j = rBegin; j < rEnd; ++j) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                const auto pos = generateLogisticPositions(rowSeeds[j], width);
                const size_t offset = static_cast<size_t>(j) * uWidth;
                for (int32_t i = 0; i < width; ++i) {
                    workingPixels[static_cast<size_t>(i) + offset] = srcPixels[static_cast<size_t>(pos[i]) + offset];
                }
            }
        };
        runParallelWorkers(height, rowWorker);
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::PicEncryptRowColumn};
        }

        auto colWorker = [&](int32_t cBegin, int32_t cEnd) {
            for (int32_t i = cBegin; i < cEnd; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                const auto pos = generateLogisticPositions(colSeeds[i], height);
                const size_t ui = static_cast<size_t>(i);
                for (int32_t j = 0; j < height; ++j) {
                    destPixels[ui + static_cast<size_t>(j) * uWidth] =
                        workingPixels[ui + static_cast<size_t>(pos[j]) * uWidth];
                }
            }
        };
        runParallelWorkers(width, colWorker);
    } else {
        // Decrypt: Col pass first (src -> working), then Row pass (working -> dest)
        auto colWorker = [&](int32_t cBegin, int32_t cEnd) {
            for (int32_t i = cBegin; i < cEnd; ++i) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                const auto pos = generateLogisticPositions(colSeeds[i], height);
                const size_t ui = static_cast<size_t>(i);
                for (int32_t j = 0; j < height; ++j) {
                    workingPixels[ui + static_cast<size_t>(pos[j]) * uWidth] =
                        srcPixels[ui + static_cast<size_t>(j) * uWidth];
                }
            }
        };
        runParallelWorkers(width, colWorker);
        if (cancel && cancel->load(std::memory_order_relaxed)) {
            return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::PicEncryptRowColumn};
        }

        auto rowWorker = [&](int32_t rBegin, int32_t rEnd) {
            for (int32_t j = rBegin; j < rEnd; ++j) {
                if (cancel && cancel->load(std::memory_order_relaxed)) return;
                const auto pos = generateLogisticPositions(rowSeeds[j], width);
                const size_t offset = static_cast<size_t>(j) * uWidth;
                for (int32_t i = 0; i < width; ++i) {
                    destPixels[static_cast<size_t>(pos[i]) + offset] = workingPixels[static_cast<size_t>(i) + offset];
                }
            }
        };
        runParallelWorkers(height, rowWorker);
    }
    if (cancel && cancel->load(std::memory_order_relaxed)) {
        return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::PicEncryptRowColumn};
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = 0,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::PicEncryptRowColumn
    };
}

// ----------------------------------------------------------------------------
// Algorithm 6: LCG In-Place Zero-Copy Shuffle
// ----------------------------------------------------------------------------
ObfuscationResult ImageObfuscator::runLcgShuffle(const QImage& src, const QString& key, bool decrypt, const std::atomic_bool* cancel) {
    QElapsedTimer timer;
    timer.start();

    const qint64 total64 = static_cast<qint64>(src.width()) * src.height();
    if (total64 <= 1) {
        return {.success = true, .resultImage = src, .offset = 0, .elapsedMs = timer.elapsed(), .algorithm = ScrambleAlgorithm::LcgShuffle};
    }
    if (total64 > MaxObfuscationPixels) {
        return {.success = false, .errorMessage = "Image exceeds 25M pixel limit."};
    }
    const int32_t total = static_cast<int32_t>(total64);

    const int64_t seed = stringToLcgSeed(key);
    QImage dest = (src.format() == QImage::Format_ARGB32) ? src.copy() : src.convertToFormat(QImage::Format_ARGB32);
    if (dest.isNull()) {
        return {.success = false, .errorMessage = "Failed to allocate output image."};
    }
    auto* pixels = reinterpret_cast<int32_t*>(dest.bits());

    JavaRandom rng(seed);

    if (!decrypt) {
        // Forward Fisher-Yates
        for (int32_t i = total - 1; i > 0; --i) {
            if ((i & 0xFFFF) == 0 && cancel && cancel->load(std::memory_order_relaxed)) {
                return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::LcgShuffle};
            }
            const int32_t j = rng.nextInt(i + 1);
            std::swap(pixels[i], pixels[j]);
        }
    } else {
        // Reverse Fisher-Yates
        std::vector<int32_t> swapIndices(total);
        for (int32_t i = total - 1; i > 0; --i) {
            if ((i & 0xFFFF) == 0 && cancel && cancel->load(std::memory_order_relaxed)) {
                return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::LcgShuffle};
            }
            swapIndices[i] = rng.nextInt(i + 1);
        }
        for (int32_t i = 1; i < total; ++i) {
            if ((i & 0xFFFF) == 0 && cancel && cancel->load(std::memory_order_relaxed)) {
                return {.success = false, .errorMessage = "Cancelled.", .algorithm = ScrambleAlgorithm::LcgShuffle};
            }
            const int32_t j = swapIndices[i];
            std::swap(pixels[i], pixels[j]);
        }
    }

    return {
        .success = true,
        .resultImage = dest,
        .offset = 0,
        .elapsedMs = timer.elapsed(),
        .algorithm = ScrambleAlgorithm::LcgShuffle
    };
}

} // namespace obfuscation
