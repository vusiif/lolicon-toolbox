#pragma once

#include "FunProgressTypes.h"
#include "UiTheme.h"

#include <ElaTheme.h>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace ui::fun {

inline constexpr double kPi = 3.14159265358979323846;

inline double clamp01(double v) { return std::clamp(v, 0.0, 1.0); }
inline double clampRange(double v, double lo, double hi) { return std::clamp(v, lo, hi); }
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }
inline double seg(double a, double b, double t) {
    return (b > a) ? clamp01((t - a) / (b - a)) : (t >= b ? 1.0 : 0.0);
}
inline double smoothstep(double a, double b, double v) {
    const double u = seg(a, b, v);
    return u * u * (3.0 - 2.0 * u);
}
inline double easeOutCubic(double t) {
    const double u = 1.0 - clamp01(t);
    return 1.0 - u * u * u;
}
inline double easeInCubic(double t) {
    const double u = clamp01(t);
    return u * u * u;
}
inline double easeInOutCubic(double t) {
    const double u = clamp01(t);
    return u < 0.5 ? 4.0 * u * u * u : 1.0 - std::pow(-2.0 * u + 2.0, 3.0) / 2.0;
}
inline double easeOutBack(double t) {
    constexpr double c1 = 1.70158;
    constexpr double c3 = c1 + 1.0;
    const double u = clamp01(t) - 1.0;
    return 1.0 + c3 * u * u * u + c1 * u * u;
}

inline QColor mixColor(const QColor& a, const QColor& b, double t) {
    const double u = clamp01(t);
    return QColor(
        std::clamp(static_cast<int>(std::lround(lerp(a.red(), b.red(), u))), 0, 255),
        std::clamp(static_cast<int>(std::lround(lerp(a.green(), b.green(), u))), 0, 255),
        std::clamp(static_cast<int>(std::lround(lerp(a.blue(), b.blue(), u))), 0, 255),
        std::clamp(static_cast<int>(std::lround(lerp(a.alpha(), b.alpha(), u))), 0, 255));
}

inline FunProgressPalette paletteFromUiTheme() {
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const bool dark = eTheme && eTheme->getThemeMode() == ElaThemeType::Dark;

    FunProgressPalette out;
    out.bg = p.canvasBg;
    out.surface = p.surfaceBg;
    out.surfaceAlt = p.wellBg;
    out.trackBg = dark ? mixColor(p.wellBg, QColor("#090A0D"), 0.45)
                       : mixColor(p.wellBg, p.border, 0.28);
    out.ink = p.textPrimary;
    out.inkMuted = p.textSecondary;
    out.inkSubtle = p.textMuted;
    out.border = dark ? mixColor(p.borderStrong, p.textSecondary, 0.35) : p.textPrimary;
    out.shadow = dark ? QColor("#07080B") : p.textPrimary;
    out.accent = p.primary;
    out.accentHover = p.primaryHover;
    out.accentText = p.primaryText;
    out.success = p.success;
    out.warning = p.warning;
    out.danger = p.danger;
    out.info = dark ? QColor("#38BDF8") : QColor("#0284C7");
    out.purple = dark ? QColor("#A78BFA") : QColor("#7C3AED");
    out.yellow = dark ? QColor("#FDE047") : QColor("#FEF08A");
    out.isDark = dark;
    out.radius = std::clamp(m.radiusSm, 0, 8);
    out.borderWidth = std::max(1, m.borderWidth);
    out.noShadow = (m.shadowStyle == QLatin1String("none")) || (m.buttonStyle == QLatin1String("industrial"));
    return out;
}

inline void drawComicTrack(QPainter& p, const QRectF& track, double fillRatio, const QColor& fillColor,
                           const FunProgressPalette& pal, double radius = -1.0) {
    const double r = (radius >= 0.0) ? radius : static_cast<double>(std::min(pal.radius, 6));
    if (!pal.noShadow) {
        p.save();
        p.setPen(Qt::NoPen);
        p.setBrush(pal.shadow);
        p.drawRoundedRect(track.translated(2.0, 2.0), r, r);
        p.restore();
    }

    p.save();
    QPainterPath clipPath;
    clipPath.addRoundedRect(track, r, r);
    p.setClipPath(clipPath);

    p.fillRect(track, pal.trackBg);
    const double fw = track.width() * clamp01(fillRatio);
    if (fw > 0.5) {
        p.fillRect(QRectF(track.left(), track.top(), fw, track.height()), fillColor);
    }
    p.restore();

    p.save();
    p.setPen(QPen(pal.border, std::max(1.8, static_cast<double>(pal.borderWidth))));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(track, r, r);
    p.restore();
}

inline void drawDiagonalStripes(QPainter& p, const QRectF& rect, const QColor& stripeColor,
                                double spacing = 16.0, double bandWidth = 7.0, double phasePx = 0.0) {
    if (rect.width() <= 1.0 || rect.height() <= 1.0) return;
    p.save();
    p.setClipRect(rect);
    p.setPen(Qt::NoPen);
    p.setBrush(stripeColor);
    const double h = rect.height();
    const double off = std::fmod(phasePx, spacing);
    for (double x = -h - spacing; x < rect.width() + h + spacing; x += spacing) {
        QPolygonF poly;
        poly << QPointF(rect.left() + x + off, rect.top())
             << QPointF(rect.left() + x + off + bandWidth, rect.top())
             << QPointF(rect.left() + x + off + bandWidth - h * 0.65, rect.bottom())
             << QPointF(rect.left() + x + off - h * 0.65, rect.bottom());
        p.drawPolygon(poly);
    }
    p.restore();
}

inline void drawComicBubble(QPainter& p, const QPointF& anchorCenter, const QString& text,
                            const FunProgressPalette& pal, const QColor& bgOverride = {},
                            const QColor& inkOverride = {}, double maxWidth = 260.0) {
    if (text.isEmpty()) return;
    p.save();
    QFont f = p.font();
    f.setPointSizeF(8.5);
    f.setBold(true);
    p.setFont(f);
    const QFontMetricsF fm(f);
    const QString elided = fm.elidedText(text, Qt::ElideRight, std::max(60.0, maxWidth - 18.0));
    const double tw = fm.horizontalAdvance(elided);
    const double bw = std::min(maxWidth, tw + 18.0);
    const double bh = fm.height() + 8.0;
    const QRectF r(anchorCenter.x() - bw * 0.5, anchorCenter.y() - bh * 0.5, bw, bh);

    if (!pal.noShadow) {
        p.setPen(Qt::NoPen);
        p.setBrush(pal.shadow);
        p.drawRoundedRect(r.translated(1.5, 1.5), bh * 0.5, bh * 0.5);
    }
    p.setBrush(bgOverride.isValid() ? bgOverride : pal.surfaceAlt);
    p.setPen(QPen(pal.border, 1.5));
    p.drawRoundedRect(r, bh * 0.5, bh * 0.5);
    p.setPen(inkOverride.isValid() ? inkOverride : pal.ink);
    p.drawText(r, Qt::AlignCenter, elided);
    p.restore();
}

inline void drawComicStamp(QPainter& p, const QPointF& center, const QString& text,
                           double angleDeg, double scale, double opacity,
                           const QColor& bg, const QColor& fg, const QColor& border) {
    if (opacity <= 0.01 || text.isEmpty()) return;
    p.save();
    p.setOpacity(clamp01(opacity));
    p.translate(center);
    p.rotate(angleDeg);
    p.scale(scale, scale);

    QFont f = ui::monoFont(8, true);
    p.setFont(f);
    const QFontMetricsF fm(f);
    const double bw = fm.horizontalAdvance(text) + 14.0;
    const double bh = fm.height() + 6.0;
    const QRectF box(-bw * 0.5, -bh * 0.5, bw, bh);

    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#18181B"));
    p.drawRoundedRect(box.translated(2.0, 2.0), 4.0, 4.0);
    p.setBrush(bg);
    p.setPen(QPen(border, 2.0));
    p.drawRoundedRect(box, 4.0, 4.0);
    p.setPen(fg);
    p.drawText(box, Qt::AlignCenter, text);
    p.restore();
}

} // namespace ui::fun
