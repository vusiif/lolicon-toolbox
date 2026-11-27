#pragma once

#include "CutoutTypes.h"
#include <QColor>
#include <QImage>

namespace cutout {

class CutoutEngine {
public:
    static CutoutResult process(const QImage& sourceImage, const CutoutOptions& options);

    static double colorDistance(const QColor& c1, const QColor& c2, ColorMetric metric = ColorMetric::CieLab);

private:
    static void rgbToLab(const QColor& rgb, double& L, double& a, double& b);
    static void applyFeather(std::vector<uint8_t>& alphaMask, int width, int height, int radius);
};

} // namespace cutout
