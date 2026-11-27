#pragma once

#include <QString>
#include <QImage>
#include <QSize>

namespace prism {

enum class SynthesisMode {
    Checkerboard,       // Pixel-level or block chessboard interleaving
    VerticalStripes,    // Vertical optical slit grating
    HorizontalStripes,  // Horizontal optical slit grating
    HighLowFrequency    // Hybrid vision: Low-frequency (distance) + High-frequency (close-up)
};

enum class AlignMode {
    KeepAspectRatio, // Fit inside target size, centered
    CropCenter,      // Scale to cover target size, crop center
    Stretch          // Stretch to exact target size
};

enum class SizeMode {
    ImageASize,      // Follow Image A dimensions
    ImageBSize,      // Follow Image B dimensions
    CustomSize,      // User defined size
    FitBoundingBox   // Bounding box of both
};

struct PrismOptions {
    SynthesisMode mode = SynthesisMode::Checkerboard;
    AlignMode alignMode = AlignMode::KeepAspectRatio;
    SizeMode sizeMode = SizeMode::ImageASize;
    QSize customSize = QSize(800, 800);
    int maxDimension = 1920;

    // Pitch for stripes / checkerboard (1 = single pixel level)
    int pitch = 1;

    // Parameters for HighLowFrequency mode
    int blurRadius = 8;          // Gaussian blur radius for low-frequency image
    double highPassStrength = 1.2; // Edge multiplier for high-frequency image
    double blendWeight = 0.5;     // 0.0 (all Low-Freq) to 1.0 (all High-Freq)
};

struct PrismResult {
    bool success = false;
    QString errorMessage;
    QImage resultImage;
};

// Grating revealer configuration (for interlaced tanks)
struct GratingOverlayConfig {
    bool enabled = false;
    SynthesisMode gratingType = SynthesisMode::Checkerboard;
    int pitch = 1;
    int offset = 0;       // Phase offset to switch between Image A and B
    QColor maskColor = Qt::black;
};

// Contrast / Gamma / Threshold revealer (for community dark-range steganography tanks)
struct ContrastRevealerConfig {
    bool enabled = false;
    int contrast = 0;       // -100 to +100 (extreme positive values reveal subtle hidden shades)
    int brightness = 0;     // -100 to +100
    double gamma = 1.0;     // 0.1 to 5.0 (stretches dark tones into visible range)
    bool invert = false;    // Negative color
    bool threshold = false; // Binarize
    int thresholdVal = 128; // 0 to 255
};

} // namespace prism
