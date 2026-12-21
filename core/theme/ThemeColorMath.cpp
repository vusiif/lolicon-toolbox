#include "theme/ThemeColorMath.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace theme {
namespace {

constexpr std::array<int, 11> kShadeKeys = {50, 100, 200, 300, 400, 500, 600, 700, 800, 900, 950};
constexpr double kMaxHueRotationDeg = 20.0;

double linearizeChannel(double c) {
    const double clamped = std::clamp(c, 0.0, 1.0);
    if (clamped <= 0.04045) {
        return clamped / 12.92;
    }
    return std::pow((clamped + 0.055) / 1.055, 2.4);
}

QColor opaqueRgb(const QColor& c) {
    if (!c.isValid()) {
        return QColor(0, 0, 0);
    }
    const QColor rgb = c.toRgb();
    return QColor(rgb.red(), rgb.green(), rgb.blue());
}

QColor makeHslColor(double hueDeg, double sat, double light) {
    const double clampedSat = std::clamp(sat, 0.0, 1.0);
    const double clampedLight = std::clamp(light, 0.0, 1.0);
    if (clampedSat <= 0.0 || hueDeg < 0.0) {
        return QColor::fromHslF(-1.0, 0.0, clampedLight).toRgb();
    }
    double normHue = std::fmod(hueDeg, 360.0);
    if (normHue < 0.0) {
        normHue += 360.0;
    }
    return QColor::fromHslF(normHue / 360.0, clampedSat, clampedLight).toRgb();
}

double shortestSignedAngle(double fromDeg, double toDeg) {
    double diff = std::fmod(toDeg - fromDeg, 360.0);
    if (diff > 180.0) {
        diff -= 360.0;
    } else if (diff < -180.0) {
        diff += 360.0;
    }
    return diff;
}

double nearestAnchorDelta(double hueDeg, const std::array<double, 3>& anchors) {
    double bestDelta = 0.0;
    double bestAbs = 361.0;
    for (const double anchor : anchors) {
        const double delta = shortestSignedAngle(hueDeg, anchor);
        const double absDelta = std::abs(delta);
        if (absDelta < bestAbs) {
            bestAbs = absDelta;
            bestDelta = delta;
        }
    }
    return bestDelta;
}

QColor compositeOver(const QColor& fg, const QColor& bg) {
    const QColor s = fg.toRgb();
    const QColor d = bg.toRgb();
    const double a = std::clamp(static_cast<double>(s.alphaF()), 0.0, 1.0);
    auto mix = [a](int sc, int dc) {
        return std::clamp(static_cast<int>(std::lround(sc * a + dc * (1.0 - a))), 0, 255);
    };
    return QColor(mix(s.red(), d.red()), mix(s.green(), d.green()), mix(s.blue(), d.blue()));
}

} // namespace

double ThemeColorMath::relativeLuminance(const QColor& c) {
    const QColor rgb = opaqueRgb(c);
    const double r = linearizeChannel(rgb.redF());
    const double g = linearizeChannel(rgb.greenF());
    const double b = linearizeChannel(rgb.blueF());
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

double ThemeColorMath::contrastRatio(const QColor& a, const QColor& b) {
    const double l1 = relativeLuminance(a);
    const double l2 = relativeLuminance(b);
    const double lighter = std::max(l1, l2);
    const double darker = std::min(l1, l2);
    return (lighter + 0.05) / (darker + 0.05);
}

QColor ThemeColorMath::ensureContrast(const QColor& fg, const QColor& bg, double minRatio) {
    const QColor safeBg = opaqueRgb(bg);
    const QColor safeFg = opaqueRgb(fg);
    const int fgAlpha = fg.isValid() ? fg.alpha() : 255;
    const double target = std::max(1.0, minRatio);

    auto measureContrast = [&](const QColor& candidate) {
        if (fgAlpha < 255) {
            QColor translucent = candidate.toRgb();
            translucent.setAlpha(fgAlpha);
            return contrastRatio(compositeOver(translucent, safeBg), safeBg);
        }
        return contrastRatio(candidate, safeBg);
    };

    if (measureContrast(safeFg) >= target) {
        QColor result = safeFg;
        result.setAlpha(fgAlpha);
        return result;
    }

    const QColor hsl = safeFg.toHsl();
    const double hueF = hsl.hslHueF();
    const double satF = hsl.hslSaturationF();
    const double baseLight = hsl.lightnessF();

    const QColor white(255, 255, 255);
    const QColor black(0, 0, 0);
    const double whiteRatio = measureContrast(white);
    const double blackRatio = measureContrast(black);

    auto searchUp = [&]() -> std::pair<bool, QColor> {
        if (whiteRatio < target) {
            return {false, white};
        }
        double lo = baseLight;
        double hi = 1.0;
        for (int i = 0; i < 32; ++i) {
            const double mid = (lo + hi) * 0.5;
            if (measureContrast(QColor::fromHslF(hueF, satF, mid)) >= target) {
                hi = mid;
            } else {
                lo = mid;
            }
        }
        QColor candidate = QColor::fromHslF(hueF, satF, hi).toRgb();
        // Guard against 8-bit quantization rounding down slightly below target.
        while (measureContrast(candidate) < target && hi < 1.0) {
            hi = std::min(1.0, hi + 0.004);
            candidate = QColor::fromHslF(hueF, satF, hi).toRgb();
        }
        return {measureContrast(candidate) >= target, candidate};
    };

    auto searchDown = [&]() -> std::pair<bool, QColor> {
        if (blackRatio < target) {
            return {false, black};
        }
        double lo = 0.0;
        double hi = baseLight;
        for (int i = 0; i < 32; ++i) {
            const double mid = (lo + hi) * 0.5;
            if (measureContrast(QColor::fromHslF(hueF, satF, mid)) >= target) {
                lo = mid;
            } else {
                hi = mid;
            }
        }
        QColor candidate = QColor::fromHslF(hueF, satF, lo).toRgb();
        while (measureContrast(candidate) < target && lo > 0.0) {
            lo = std::max(0.0, lo - 0.004);
            candidate = QColor::fromHslF(hueF, satF, lo).toRgb();
        }
        return {measureContrast(candidate) >= target, candidate};
    };

    const auto up = searchUp();
    const auto down = searchDown();

    QColor chosen;
    if (up.first && down.first) {
        const double distUp = std::abs(up.second.toHsl().lightnessF() - baseLight);
        const double distDown = std::abs(baseLight - down.second.toHsl().lightnessF());
        chosen = (distUp <= distDown) ? up.second : down.second;
    } else if (up.first) {
        chosen = up.second;
    } else if (down.first) {
        chosen = down.second;
    } else {
        chosen = (whiteRatio >= blackRatio) ? white : black;
    }

    chosen.setAlpha(fgAlpha);
    return chosen;
}

ColorRamp ThemeColorMath::generateColorRamp(const QColor& base500) {
    ColorRamp ramp;
    const QColor base = opaqueRgb(base500);
    const QColor hsl = base.toHsl();
    const double baseHueF = hsl.hslHueF();
    const double baseHueDeg = (baseHueF >= 0.0) ? baseHueF * 360.0 : -1.0;
    const double baseSat = hsl.hslSaturationF();
    const double baseLight = hsl.lightnessF();

    const bool hasHue = (baseHueDeg >= 0.0 && baseSat > 0.001);
    const std::array<double, 3> lightAnchors = {60.0, 180.0, 300.0};
    const std::array<double, 3> darkAnchors = {0.0, 120.0, 240.0};

    const double lightDelta = hasHue ? std::clamp(nearestAnchorDelta(baseHueDeg, lightAnchors),
                                                  -kMaxHueRotationDeg, kMaxHueRotationDeg)
                                     : 0.0;
    const double darkDelta = hasHue ? std::clamp(nearestAnchorDelta(baseHueDeg, darkAnchors),
                                                 -kMaxHueRotationDeg, kMaxHueRotationDeg)
                                    : 0.0;

    // Normalized positions relative to shade 500.
    constexpr std::array<double, 11> kLightFactor = {
        1.00, 0.86, 0.68, 0.46, 0.22, // 50..400
        0.00,                         // 500
        0.22, 0.46, 0.68, 0.85, 1.00  // 600..950
    };

    const double topLight = std::max(0.97, baseLight);
    const double bottomLight = std::min(0.09, baseLight);

    for (size_t i = 0; i < kShadeKeys.size(); ++i) {
        const int key = kShadeKeys[i];
        if (key == 500) {
            ramp.shades.insert(key, base);
            continue;
        }
        const double factor = kLightFactor[i];
        double targetLight = baseLight;
        double targetSat = baseSat;
        double targetHue = baseHueDeg;

        if (key < 500) {
            targetLight = baseLight + (topLight - baseLight) * factor;
            if (hasHue) {
                targetHue = baseHueDeg + lightDelta * factor;
                // Gentle saturation compensation so tints stay crisp without turning neon.
                targetSat = baseSat * (1.0 - 0.12 * factor) + 0.05 * factor * baseSat;
            }
        } else {
            targetLight = baseLight - (baseLight - bottomLight) * factor;
            if (hasHue) {
                targetHue = baseHueDeg + darkDelta * factor;
                // Slight saturation boost keeps deep shades rich rather than muddy.
                targetSat = baseSat + (1.0 - baseSat) * 0.10 * factor;
            }
        }

        ramp.shades.insert(key, makeHslColor(targetHue, targetSat, targetLight));
    }

    return ramp;
}

ColorRamp ThemeColorMath::generateNeutralRamp(GreyTemperature temp) {
    ColorRamp ramp;
    double hueDeg = -1.0;
    double peakSat = 0.0;
    switch (temp) {
    case GreyTemperature::Cool:
        hueDeg = 215.0;
        peakSat = 0.11;
        break;
    case GreyTemperature::Neutral:
        hueDeg = -1.0;
        peakSat = 0.0;
        break;
    case GreyTemperature::Warm:
        hueDeg = 35.0;
        peakSat = 0.09;
        break;
    }

    constexpr std::array<double, 11> kNeutralLight = {
        0.980, 0.955, 0.900, 0.830, 0.680, 0.520, 0.390, 0.280, 0.200, 0.140, 0.090
    };
    constexpr std::array<double, 11> kNeutralSatScale = {
        0.75, 0.80, 0.85, 0.90, 0.95, 0.90, 0.95, 1.00, 1.00, 0.95, 0.90
    };

    for (size_t i = 0; i < kShadeKeys.size(); ++i) {
        const double sat = (hueDeg < 0.0) ? 0.0 : peakSat * kNeutralSatScale[i];
        ramp.shades.insert(kShadeKeys[i], makeHslColor(hueDeg, sat, kNeutralLight[i]));
    }
    return ramp;
}

QColor ThemeColorMath::blend(const QColor& a, const QColor& b, double t) {
    const double u = std::clamp(t, 0.0, 1.0);
    const QColor ra = a.isValid() ? a.toRgb() : QColor(0, 0, 0);
    const QColor rb = b.isValid() ? b.toRgb() : QColor(0, 0, 0);
    auto lerpByte = [u](int c1, int c2) {
        return std::clamp(static_cast<int>(std::lround(c1 + (c2 - c1) * u)), 0, 255);
    };
    return QColor(lerpByte(ra.red(), rb.red()),
                  lerpByte(ra.green(), rb.green()),
                  lerpByte(ra.blue(), rb.blue()),
                  lerpByte(ra.alpha(), rb.alpha()));
}

} // namespace theme
