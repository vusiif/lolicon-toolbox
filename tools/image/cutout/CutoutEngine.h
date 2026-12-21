#pragma once

#include "CutoutTypes.h"
#include <QColor>
#include <QImage>
#include <atomic>

namespace cutout {

class CutoutEngine {
public:
    static CutoutResult process(const QImage& sourceImage,
                                const CutoutOptions& options,
                                const std::atomic_bool* cancel = nullptr);

    static double colorDistance(const QColor& c1, const QColor& c2, ColorMetric metric = ColorMetric::CieLab);

private:
    static void rgbToLab(const QColor& rgb, double& L, double& a, double& b);
    static bool applyFeather(std::vector<uint8_t>& alphaMask,
                             int width,
                             int height,
                             int radius,
                             const std::atomic_bool* cancel = nullptr);
};

} // namespace cutout
