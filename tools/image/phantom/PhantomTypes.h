#pragma once

#include <QString>
#include <QImage>
#include <QSize>

namespace phantom {

enum class Mode {
    Grayscale,      // Classic B&W (cleanest separation, zero color distortion)
    ColorSurface,   // Color surface image, optimized separation
    ColorHidden,    // Color hidden image, optimized separation
    FullColor       // Full color balanced blending
};

enum class AlignMode {
    KeepAspectRatio, // Fit inside target size, centered with transparent/neutral border
    CropCenter,      // Scale to cover target size, crop center
    Stretch          // Stretch to exact target size
};

enum class SizeMode {
    SurfaceImageSize, // Follow surface image dimensions
    HiddenImageSize,  // Follow hidden image dimensions
    CustomSize,       // User specified size
    FitBoundingBox    // Scale down if larger than maxDimension
};

struct PhantomOptions {
    Mode mode = Mode::Grayscale;
    AlignMode alignMode = AlignMode::KeepAspectRatio;
    SizeMode sizeMode = SizeMode::SurfaceImageSize;
    QSize customSize = QSize(800, 800);
    int maxDimension = 1920;

    // Luminance compression ranges:
    // Surface (white bg) brightness mapped to [whiteMin, 255]
    // Hidden (black bg) brightness mapped to [0, blackMax]
    int whiteMin = 128; // Default 128 (range 30 - 220)
    int blackMax = 128; // Default 128 (range 30 - 220)

    // Contrast adjustments: -50 to +50 (0 = neutral)
    int surfaceContrast = 0;
    int hiddenContrast = 0;

    // Brightness adjustments: -50 to +50 (0 = neutral)
    int surfaceBrightness = 0;
    int hiddenBrightness = 0;
};

struct LuminanceStats {
    float mean = 128.0f;
    float stdDev = 0.0f;
    float darkRatio = 0.0f;
    float lightRatio = 0.0f;
};

struct MirageTuneParams {
    int surfaceBrightness = 0;
    int surfaceContrast = 0;
    int hiddenBrightness = 0;
    int hiddenContrast = 0;
    int whiteMin = 128;
    int blackMax = 128;
    LuminanceStats surfaceStats;
    LuminanceStats hiddenStats;
};

struct PhantomResult {
    bool success = false;
    QString errorMessage;
    QImage resultImage;
};

} // namespace phantom
