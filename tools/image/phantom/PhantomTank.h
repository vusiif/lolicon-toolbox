#pragma once

#include "PhantomTypes.h"
#include <QImage>

namespace phantom {

class PhantomTank {
public:
    static PhantomResult generate(const QImage& surfaceImage,
                                 const QImage& hiddenImage,
                                 const PhantomOptions& options);

    static QImage alignImage(const QImage& src,
                             const QSize& targetSize,
                             AlignMode alignMode,
                             bool forSurfaceImage);

    static QImage adjustBrightnessContrast(const QImage& src,
                                          int brightness,
                                          int contrast);

    // Helper to simulate display on a given background color
    static QImage renderOnBackground(const QImage& phantomImage, const QColor& bg);

    // RePix-derived fast O(N) luminance histogram statistics calculation (BT.601)
    static LuminanceStats calculateLuminanceStats(const QImage& img);

    // RePix-derived automatic brightness, contrast and compression range optimizer
    static MirageTuneParams autoOptimize(const QImage& surfaceImage, const QImage& hiddenImage);
};

} // namespace phantom
