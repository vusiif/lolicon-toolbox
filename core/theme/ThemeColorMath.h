#pragma once

#include <QColor>
#include <QMap>

namespace theme {

enum class GreyTemperature {
    Cool,
    Neutral,
    Warm
};

struct ColorRamp {
    QMap<int, QColor> shades; // keys: 50,100,200,300,400,500,600,700,800,900,950
};

class ThemeColorMath {
public:
    // WCAG 2.1 relative luminance in [0.0, 1.0].
    static double relativeLuminance(const QColor& c);

    // WCAG 2.1 contrast ratio in [1.0, 21.0].
    static double contrastRatio(const QColor& a, const QColor& b);

    // Adjusts foreground lightness toward black or white while preserving hue
    // and saturation as much as possible until contrastRatio >= minRatio.
    static QColor ensureContrast(const QColor& fg, const QColor& bg, double minRatio = 4.5);

    // Generates an 11-stop ramp (50..950) with HSL saturation compensation and
    // <= 20 degree hue rotation toward luminous anchors (60/180/300) when
    // lightening or deep anchors (0/120/240) when darkening.
    static ColorRamp generateColorRamp(const QColor& base500);

    // Generates an 11-stop harmonious neutral ramp (50..950).
    static ColorRamp generateNeutralRamp(GreyTemperature temp);

    // Linear RGB interpolation between a and b; t is clamped to [0.0, 1.0].
    static QColor blend(const QColor& a, const QColor& b, double t);
};

} // namespace theme
