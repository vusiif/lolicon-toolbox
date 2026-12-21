#pragma once

#include "ObfuscationTypes.h"
#include <QImage>
#include <QPoint>
#include <QString>
#include <atomic>
#include <vector>
#include <cstdint>

namespace obfuscation {

class ImageObfuscator {
public:
    // Unified entry points supporting all 7 scramble algorithms
    static ObfuscationResult obfuscate(const QImage& src,
                                       const ScrambleOptions& options,
                                       const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult deobfuscate(const QImage& src,
                                         const ScrambleOptions& options,
                                         const std::atomic_bool* cancel = nullptr);

    // Legacy Tomato helpers for backward compatibility with existing tests
    static ObfuscationResult obfuscate(const QImage& src, double key = 1.0);
    static ObfuscationResult deobfuscate(const QImage& src, double key = 1.0);

    // Mathematical and cryptographic helpers
    static std::vector<QPoint> generateGilbertCurve(int width, int height);
    static int calculateOffset(int width, int height, double key = 1.0);
    static std::vector<int32_t> shuffleMd5(const QString& key, int32_t length);
    static int64_t stringToLcgSeed(const QString& password);

    // RePix-derived Shannon Information Entropy, correlation, and scramble quality metrics
    static ImageMetrics calculateMetrics(const QImage& img);

private:
    static ObfuscationResult runTomato(const QImage& src, double key, bool decrypt, const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult runBlock(const QImage& src, const QString& key, int blockCount, bool decrypt, const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult runRowPixel(const QImage& src, const QString& key, bool decrypt, const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult runPerPixel(const QImage& src, const QString& key, bool decrypt, const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult runPicEncryptRow(const QImage& src, double key, bool decrypt, const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult runPicEncryptRowCol(const QImage& src, double key, bool decrypt, const std::atomic_bool* cancel = nullptr);
    static ObfuscationResult runLcgShuffle(const QImage& src, const QString& key, bool decrypt, const std::atomic_bool* cancel = nullptr);
};

} // namespace obfuscation
