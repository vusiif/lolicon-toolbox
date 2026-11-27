#pragma once

#include "PrismTypes.h"
#include <QImage>

namespace prism {

class PrismTank {
public:
    static PrismResult generate(const QImage& imageA,
                               const QImage& imageB,
                               const PrismOptions& options);

    static QImage alignImage(const QImage& src,
                             const QSize& targetSize,
                             AlignMode alignMode);

    // Fast separable box/gaussian blur approximation for low-pass filtering
    static QImage gaussianBlur(const QImage& src, int radius);

    // High-pass filtering: src - gaussianBlur(src) + 128
    static QImage highPass(const QImage& src, int radius, double strength);

    // Apply optical grating mask to reveal hidden content
    static QImage applyGratingMask(const QImage& src, const GratingOverlayConfig& config);

    // Apply contrast/gamma/threshold filters to reveal hidden dark-level or bright-level details
    static QImage applyContrastRevealer(const QImage& src, const ContrastRevealerConfig& config);
};

} // namespace prism
