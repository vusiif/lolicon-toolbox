#pragma once

#include <QColor>
#include <QImage>
#include <QPoint>
#include <QString>

namespace cutout {

enum class CutoutMode {
    ConnectedFloodFill, // Magic wand: removes only background connected to seed/border
    GlobalChroma        // Global chroma key: removes all matching pixels across the image
};

enum class ColorMetric {
    CieLab,             // Perceptually uniform CIELAB Delta-E
    PerceptualRgb,      // Weighted RGB (0.3R + 0.59G + 0.11B)
    EuclideanRgb        // Standard sqrt(dR^2 + dG^2 + dB^2)
};

struct CutoutOptions {
    QColor keyColor{Qt::white};
    CutoutMode mode{CutoutMode::ConnectedFloodFill};
    ColorMetric metric{ColorMetric::CieLab};
    int tolerance{25};        // 0 to 100
    int featherRadius{2};     // 0 to 10
    QPoint seedPoint{0, 0};   // Starting point for connected flood fill
    bool invert{false};       // Invert keep/remove mask
    QColor replacementBgColor{Qt::transparent}; // Transparent or replace with solid color (e.g. ID blue/white/red)
};

struct CutoutResult {
    QImage resultImage;
    int totalPixels{0};
    int removedPixels{0};
    double removedPercentage{0.0};
    QString summary;
};

} // namespace cutout
