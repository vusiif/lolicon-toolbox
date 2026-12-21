#include "FunProgressCatalog.h"
#include "FunProgressHelpers.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <array>
#include <cmath>
#include <vector>

namespace ui::fun {
namespace {

inline QString trFun(const char* text) {
    return QCoreApplication::translate("FunProgress", text);
}

// ============================================================================
// 01. square — 2D Square Inflation
// ============================================================================
class SquareRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("square"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Loading 1D progress...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.4);
        if (m_t < 1.8) {
            const int p = static_cast<int>(std::lround(easeInOutCubic(m_t / 1.8) * 100.0));
            m_pct = QStringLiteral("%1%").arg(p);
            m_status = trFun("Loading 1D progress...");
        } else if (m_t < 2.25) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Wait... still growing?");
        } else if (m_t < 3.15) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Expanding into 2D!");
        } else if (m_t < 5.35) {
            const double v = lerp(13.0, 100.0, easeInOutCubic((m_t - 3.15) / 2.2));
            m_pct = QStringLiteral("%1%²").arg(static_cast<int>(std::lround(v)));
            m_status = trFun("Filling 2D area...");
        } else if (m_t < 6.45) {
            m_pct = QStringLiteral("100%² ✓");
            m_status = trFun("2D loading complete!");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Collapsing back to 1D...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double maxBox = input.compact ? std::min(rect.height() - 8.0, 42.0)
                                            : std::min(rect.height() - 28.0, std::min(rect.width() * 0.42, 126.0));
        const double w = input.compact ? std::min(rect.width() - 20.0, 220.0) : maxBox;
        const double baseH = input.compact ? 14.0 : 18.0;
        const double targetH = maxBox;

        double h = baseH;
        double fillW = 0.0;
        double fillH = baseH;
        double gridAlpha = 0.0;
        bool done = false;

        if (m_t < 1.8) {
            fillW = easeInOutCubic(m_t / 1.8);
        } else if (m_t < 2.25) {
            fillW = 1.0;
            const double sq = std::sin(seg(1.8, 2.25, m_t) * kPi);
            h = baseH - sq * 3.0;
            fillH = h;
        } else if (m_t < 3.15) {
            fillW = 1.0;
            const double u = easeOutBack(seg(2.25, 3.15, m_t));
            h = lerp(baseH, targetH, u);
            fillH = baseH;
            gridAlpha = smoothstep(2.4, 3.1, m_t);
        } else if (m_t < 5.35) {
            fillW = 1.0;
            h = targetH;
            gridAlpha = 1.0;
            fillH = lerp(baseH, targetH, easeInOutCubic(seg(3.15, 5.35, m_t)));
        } else if (m_t < 6.45) {
            fillW = 1.0;
            h = targetH;
            fillH = targetH;
            gridAlpha = 1.0;
            done = true;
        } else {
            const double u = easeInCubic(seg(6.45, 7.4, m_t));
            h = lerp(targetH, baseH, u);
            fillH = h * (1.0 - u);
            fillW = 1.0 - u;
            gridAlpha = 1.0 - u;
        }

        const double bottomY = rect.bottom() - (input.compact ? 5.0 : 14.0);
        const QRectF box(rect.center().x() - w * 0.5, bottomY - h, w, h);

        if (!pal.noShadow) {
            p.save();
            p.setPen(Qt::NoPen);
            p.setBrush(pal.shadow);
            p.drawRoundedRect(box.translated(2.5, 2.5), 4.0, 4.0);
            p.restore();
        }

        p.save();
        QPainterPath clip;
        clip.addRoundedRect(box, 4.0, 4.0);
        p.setClipPath(clip);
        p.fillRect(box, pal.trackBg);

        if (fillW > 0.005 && fillH > 0.5) {
            const QRectF fillR(box.left(), box.bottom() - fillH, box.width() * clamp01(fillW), fillH);
            p.fillRect(fillR, done ? pal.success : pal.accent);
        }

        if (gridAlpha > 0.02) {
            QColor gc = pal.border;
            gc.setAlphaF(gridAlpha * 0.25);
            p.setPen(QPen(gc, 1.0));
            for (int i = 1; i < 4; ++i) {
                const double gx = box.left() + box.width() * i / 4.0;
                const double gy = box.top() + box.height() * i / 4.0;
                p.drawLine(QPointF(gx, box.top()), QPointF(gx, box.bottom()));
                p.drawLine(QPointF(box.left(), gy), QPointF(box.right(), gy));
            }
        }
        p.restore();

        p.save();
        p.setPen(QPen(pal.border, 2.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(box, 4.0, 4.0);
        if (done) {
            p.setFont(ui::monoFont(input.compact ? 8 : 11, true));
            p.setPen(pal.accentText);
            p.drawText(box, Qt::AlignCenter, QStringLiteral("100%² ✓"));
        }
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 02. breakout — Border Breakout
// ============================================================================
class BreakoutRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("breakout"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Normal loading...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 6.2);
        if (m_t < 1.9) {
            const int pct = static_cast<int>(std::lround(easeInOutCubic(m_t / 1.9) * 100.0));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Approaching the border...");
        } else if (m_t < 2.35) {
            m_pct = QStringLiteral("101%!");
            m_status = trFun("Smashed right through the border!");
        } else if (m_t < 4.55) {
            const int pct = 102 + static_cast<int>(seg(2.35, 4.55, m_t) * 65.0);
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Escaping off-screen and wrapping around...");
        } else if (m_t < 5.65) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("100% (took the scenic route)");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Repairing cracked walls...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = std::min(rect.width() * 0.62, 240.0);
        const double trackH = input.compact ? 18.0 : 24.0;
        const QRectF track(rect.center().x() - trackW * 0.5, rect.center().y() - trackH * 0.5, trackW, trackH);

        double recoilX = 0.0;
        if (m_t >= 1.9 && m_t < 2.2) {
            recoilX = std::sin(seg(1.9, 2.2, m_t) * kPi * 3.0) * 4.0;
        } else if (m_t >= 4.4 && m_t < 4.7) {
            recoilX = -std::sin(seg(4.4, 4.7, m_t) * kPi * 3.0) * 4.0;
        }
        const QRectF trk = track.translated(recoilX, 0.0);

        const bool rightBroken = (m_t >= 1.9 && m_t < 5.75);
        const bool leftBroken = (m_t >= 4.35 && m_t < 5.75);

        double fillRatio = 0.0;
        if (m_t < 1.9) fillRatio = easeInOutCubic(m_t / 1.9);
        else if (m_t < 2.35) fillRatio = 1.0;
        else if (m_t < 4.55) fillRatio = std::max(0.0, 1.0 - seg(2.35, 3.0, m_t) * 0.85);
        else if (m_t < 5.65) fillRatio = 1.0;
        else fillRatio = 1.0 - seg(5.65, 6.2, m_t);

        drawComicTrack(p, trk, fillRatio, (m_t >= 4.55 && m_t < 5.65) ? pal.success : pal.accent, pal, 4.0);

        // Runner bursting right and wrapping from left
        if (m_t >= 1.9 && m_t < 4.65) {
            const double u = seg(1.9, 4.65, m_t);
            const double runLen = std::min(trackW * 0.55, 110.0);
            const double totalTravel = (rect.right() - trk.right()) + runLen + (trk.left() - rect.left()) + trackW * 0.5;
            double dist = u * totalTravel;
            double x = trk.right() + dist;
            if (x > rect.right() + 6.0) {
                x = rect.left() - runLen + (x - rect.right() - 6.0);
            }
            const QRectF runner(x, trk.top() + 2.0, runLen, trk.height() - 4.0);
            p.save();
            p.setBrush(pal.danger);
            p.setPen(QPen(pal.border, 1.5));
            p.drawRoundedRect(runner, 3.0, 3.0);
            drawDiagonalStripes(p, runner, QColor(255, 255, 255, 70), 12.0, 5.0, m_t * 90.0);
            p.restore();
        }

        // Jagged cracks on broken walls
        auto drawCrack = [&](double x, double dir) {
            p.save();
            p.setPen(QPen(pal.danger, 2.0));
            QPolygonF zig;
            zig << QPointF(x, trk.top() - 4.0)
                << QPointF(x + dir * 5.0, trk.top() + trk.height() * 0.3)
                << QPointF(x - dir * 3.0, trk.center().y())
                << QPointF(x + dir * 6.0, trk.bottom() - trk.height() * 0.25)
                << QPointF(x, trk.bottom() + 4.0);
            p.drawPolyline(zig);
            p.restore();
        };
        if (rightBroken) drawCrack(trk.right(), 1.0);
        if (leftBroken) drawCrack(trk.left(), -1.0);
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 04. cube3d — 3D Cube Unfold
// ============================================================================
class Cube3DRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("cube3d"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Filling 1D edge...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.2);
        if (m_t < 1.2) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(easeInOutCubic(m_t / 1.2) * 100.0)));
            m_status = trFun("Filling 1D edge...");
        } else if (m_t < 2.2) {
            m_pct = QStringLiteral("100%²");
            m_status = trFun("Rotating into 3D perspective...");
        } else if (m_t < 5.6) {
            const int edges = 4 + static_cast<int>(seg(2.2, 5.2, m_t) * 8.0);
            m_pct = QStringLiteral("%1/12").arg(std::min(12, edges));
            m_status = trFun("Tracing remaining 3D cube edges...");
        } else if (m_t < 6.4) {
            m_pct = QStringLiteral("100%³");
            m_status = trFun("Cube fully materialized!");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Flattening back to 1D...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        struct Vec3 { double x, y, z; };
        const double s = input.compact ? std::min(rect.height() * 0.34, 16.0)
                                       : std::min(rect.height(), rect.width()) * 0.24;

        double rotX = 0.0;
        double rotY = 0.0;
        double depthScale = 0.0;
        double heightScale = 0.0;
        double edgeProgress = 0.0; // 0..12

        if (m_t < 1.2) {
            edgeProgress = easeInOutCubic(m_t / 1.2);
        } else if (m_t < 2.2) {
            const double u = easeInOutCubic(seg(1.2, 2.2, m_t));
            rotX = lerp(0.0, -22.0, u);
            rotY = lerp(0.0, 32.0, u);
            heightScale = u;
            edgeProgress = 1.0 + u * 3.0;
        } else if (m_t < 5.6) {
            const double u = seg(2.2, 5.6, m_t);
            rotX = -22.0 + std::sin(u * kPi * 2.0) * 8.0;
            rotY = 32.0 + easeInOutCubic(u) * 180.0;
            heightScale = 1.0;
            depthScale = easeOutCubic(seg(2.2, 3.0, m_t));
            edgeProgress = 4.0 + seg(2.2, 5.2, m_t) * 8.0;
        } else if (m_t < 6.4) {
            rotX = -22.0;
            rotY = 212.0 + (m_t - 5.6) * 45.0;
            heightScale = 1.0;
            depthScale = 1.0;
            edgeProgress = 12.0;
        } else {
            const double u = easeInCubic(seg(6.4, 7.2, m_t));
            rotX = lerp(-22.0, 0.0, u);
            rotY = lerp(248.0, 360.0, u);
            heightScale = 1.0 - u;
            depthScale = 1.0 - u;
            edgeProgress = lerp(12.0, 0.0, u);
        }

        const double rx = rotX * kPi / 180.0;
        const double ry = rotY * kPi / 180.0;
        const double cx = std::cos(rx), sx = std::sin(rx);
        const double cy = std::cos(ry), sy = std::sin(ry);

        auto project = [&](Vec3 v) -> QPointF {
            v.y *= std::max(0.08, heightScale);
            v.z *= depthScale;
            const double x1 = v.x * cy + v.z * sy;
            const double z1 = -v.x * sy + v.z * cy;
            const double y2 = v.y * cx - z1 * sx;
            const double z2 = v.y * sx + z1 * cx;
            const double persp = 260.0 / (260.0 - z2);
            return QPointF(rect.center().x() + x1 * persp, rect.center().y() + y2 * persp);
        };

        const std::array<Vec3, 8> verts = {{
            {-s,  s,  s}, { s,  s,  s}, { s, -s,  s}, {-s, -s,  s},
            {-s,  s, -s}, { s,  s, -s}, { s, -s, -s}, {-s, -s, -s},
        }};
        const std::array<std::pair<int, int>, 12> edges = {{
            {0, 1}, {1, 2}, {2, 3}, {3, 0}, // front face
            {0, 4}, {1, 5}, {2, 6}, {3, 7}, // depth connectors
            {4, 5}, {5, 6}, {6, 7}, {7, 4}, // back face
        }};

        std::array<QPointF, 8> pts;
        for (int i = 0; i < 8; ++i) pts[i] = project(verts[i]);

        // Ghost wireframe
        p.save();
        QColor ghost = pal.border;
        ghost.setAlpha(60);
        p.setPen(QPen(ghost, 1.2, Qt::DashLine));
        for (const auto& [a, b] : edges) {
            if (depthScale > 0.05 || (a < 4 && b < 4)) {
                p.drawLine(pts[a], pts[b]);
            }
        }

        // Active traced edges
        const QColor edgeColor = (edgeProgress >= 11.9) ? pal.success : pal.accent;
        p.setPen(QPen(edgeColor, input.compact ? 2.4 : 3.2, Qt::SolidLine, Qt::RoundCap));
        for (int i = 0; i < 12; ++i) {
            const double frac = clamp01(edgeProgress - static_cast<double>(i));
            if (frac <= 0.001) continue;
            const QPointF a = pts[edges[i].first];
            const QPointF b = pts[edges[i].second];
            p.drawLine(a, QPointF(lerp(a.x(), b.x(), frac), lerp(a.y(), b.y(), frac)));
        }

        // Core dot when unfolded
        if (depthScale > 0.4) {
            p.setPen(QPen(pal.border, 1.5));
            p.setBrush(pal.warning);
            const double pulse = 4.0 + std::sin(m_t * 6.0) * 1.4;
            p.drawEllipse(rect.center(), pulse, pulse);
        }
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 07. tunnel — Infinite Zoom Tunnel
// ============================================================================
class TunnelRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("tunnel"); }
    void reset() override {
        m_t = 0.0;
        m_depth = 0;
        m_status = trFun("Entering layer 1...");
        m_pct = QStringLiteral("∞%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t += dt * 0.52;
        m_depth = static_cast<int>(std::floor(m_t * 5.0)) + 1;
        m_status = trFun("Entering layer %1...").arg(m_depth);
        m_pct = QStringLiteral("L%1").arg(m_depth);
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        p.save();
        p.fillRect(rect, pal.surfaceAlt);
        const double baseW = std::min(rect.width() * 0.48, 160.0);
        const double baseH = input.compact ? rect.height() * 0.56 : std::min(rect.height() * 0.34, 56.0);

        constexpr int kRings = 5;
        struct Ring { double phase; int idx; };
        std::array<Ring, kRings> rings;
        for (int i = 0; i < kRings; ++i) {
            const double raw = m_t + static_cast<double>(i) / static_cast<double>(kRings);
            const double phase = raw - std::floor(raw);
            const int idx = static_cast<int>(std::floor(raw)) * kRings + i;
            rings[i] = {phase, idx};
        }
        // Draw smallest (farthest) last or largest (closest) last? Draw largest background first, then smaller on top!
        std::sort(rings.begin(), rings.end(), [](const Ring& a, const Ring& b) {
            return a.phase > b.phase;
        });

        for (const auto& ring : rings) {
            const double scale = 0.22 * std::pow(28.0, ring.phase);
            const double w = baseW * scale;
            const double h = baseH * scale;
            const QRectF box(rect.center().x() - w * 0.5, rect.center().y() - h * 0.5, w, h);
            const bool inverted = (ring.idx % 2) == 0;
            const QColor fill = inverted ? pal.ink : pal.surface;
            const QColor fg = inverted ? pal.surface : pal.ink;

            p.setBrush(fill);
            p.setPen(QPen(inverted ? pal.accent : pal.border, std::clamp(scale * 1.8, 1.0, 4.0)));
            p.drawRoundedRect(box, std::min(8.0, h * 0.15), std::min(8.0, h * 0.15));

            if (h > 10.0 && h < rect.height() * 2.2) {
                QFont f = ui::monoFont(std::clamp(static_cast<int>(h * 0.36), 6, 36), true);
                p.setFont(f);
                p.setPen(fg);
                p.drawText(box, Qt::AlignCenter, QStringLiteral("LOADING"));
            }
        }
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    int m_depth = 1;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 12. giant — Runaway Scale Bar
// ============================================================================
class GiantRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("giant"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Loading normally...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 5.4);
        if (m_t < 1.5) {
            const int pct = static_cast<int>(std::lround(easeInOutCubic(m_t / 1.5) * 100.0));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Loading normally...");
        } else if (m_t < 3.5) {
            const int pct = 100 + static_cast<int>(easeInCubic(seg(1.5, 3.3, m_t)) * 899.0);
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Hey! Stop inflating!");
        } else if (m_t < 4.5) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Occupied the entire viewport");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Squeezing back into place...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double baseW = std::min(rect.width() * 0.34, 110.0);
        const double baseH = input.compact ? 12.0 : 16.0;
        double fill = 0.0;
        double scaleX = 1.0;
        double scaleY = 1.0;
        double shove = 0.0;
        bool flash = false;

        if (m_t < 1.5) {
            fill = easeInOutCubic(m_t / 1.5);
        } else if (m_t < 3.5) {
            fill = 1.0;
            const double u = easeInOutCubic(seg(1.5, 3.3, m_t));
            scaleX = lerp(1.0, rect.width() / std::max(baseW, 1.0) * 1.12, u);
            scaleY = lerp(1.0, rect.height() / std::max(baseH, 1.0) * 1.15, u);
            shove = u;
        } else if (m_t < 4.5) {
            fill = 1.0;
            scaleX = rect.width() / std::max(baseW, 1.0) * 1.12;
            scaleY = rect.height() / std::max(baseH, 1.0) * 1.15;
            shove = 1.0;
            flash = true;
        } else {
            const double u = easeOutCubic(seg(4.5, 5.4, m_t));
            fill = 1.0 - u;
            scaleX = lerp(rect.width() / std::max(baseW, 1.0) * 1.12, 1.0, u);
            scaleY = lerp(rect.height() / std::max(baseH, 1.0) * 1.15, 1.0, u);
            shove = 1.0 - u;
        }

        // Flanking labels pushed outward with rotation
        p.save();
        p.setFont(ui::monoFont(input.compact ? 8 : 9, true));
        p.setPen(pal.inkMuted);
        const double leftX = rect.center().x() - baseW * 0.5 - 38.0 - shove * rect.width() * 0.45;
        p.save();
        p.translate(leftX, rect.center().y());
        p.rotate(-shove * 28.0);
        p.drawText(QRectF(-34, -10, 68, 20), Qt::AlignCenter, QStringLiteral("Loading"));
        p.restore();

        const double rightX = rect.center().x() + baseW * 0.5 + 34.0 + shove * rect.width() * 0.45;
        p.save();
        p.translate(rightX, rect.center().y());
        p.rotate(shove * 28.0);
        p.drawText(QRectF(-30, -10, 60, 20), Qt::AlignCenter, m_pct);
        p.restore();
        p.restore();

        // Inflating bar
        const double bw = baseW * scaleX;
        const double bh = baseH * scaleY;
        const QRectF bar(rect.center().x() - bw * 0.5, rect.center().y() - bh * 0.5, bw, bh);
        drawComicTrack(p, bar, fill, flash ? pal.success : pal.accent, pal, 4.0);
        if (shove > 0.55) {
            p.save();
            p.setFont(ui::monoFont(input.compact ? 14 : 26, true));
            p.setPen(pal.accentText);
            p.drawText(rect, Qt::AlignCenter, flash ? QStringLiteral("100%") : m_pct);
            p.restore();
        }
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 18. zeno — Zeno's Paradox
// ============================================================================
class ZenoRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("zeno"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Precision: 0 decimal places");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.6);
        if (m_t < 1.2) {
            const double v = easeOutCubic(m_t / 1.2) * 90.0;
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(v)));
            m_status = trFun("Racing to 90%...");
        } else if (m_t < 6.4) {
            const int nines = 1 + std::min(5, static_cast<int>((m_t - 1.2) / 0.85));
            QString s = QStringLiteral("99");
            if (nines > 1) {
                s += QLatin1Char('.');
                s += QString(nines - 1, QLatin1Char('9'));
            }
            s += QLatin1Char('%');
            m_pct = s;
            m_status = trFun("Microscope precision: %1 decimals").arg(std::max(0, nines - 1));
        } else {
            m_pct = QStringLiteral("0.00%");
            m_status = trFun("Floating-point overflow! Back to 0%");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = rect.width() - (input.compact ? 18.0 : 36.0);
        const double trackH = input.compact ? 16.0 : 22.0;
        const QRectF track(rect.center().x() - trackW * 0.5,
                           rect.center().y() + (input.compact ? 6.0 : 12.0) - trackH * 0.5,
                           trackW, trackH);

        double fill = 0.0;
        if (m_t < 1.2) fill = easeOutCubic(m_t / 1.2) * 0.90;
        else if (m_t < 6.4) {
            const double steps = (m_t - 1.2) / 0.85;
            fill = 1.0 - std::pow(0.1, 1.0 + steps);
        } else {
            fill = 0.0;
        }

        drawComicTrack(p, track, fill, (m_t >= 6.4) ? pal.danger : pal.accent, pal, 4.0);

        // Microscope zoom ticks near the right edge
        if (m_t >= 1.2 && m_t < 6.4) {
            p.save();
            const double rightGapX = track.left() + track.width() * fill;
            p.setPen(QPen(pal.warning, 2.0));
            p.drawLine(QPointF(rightGapX, track.top() - 4.0), QPointF(rightGapX, track.bottom() + 4.0));
            p.restore();
        }

        // Big asymptotic readout above track
        p.save();
        p.setFont(ui::monoFont(input.compact ? 10 : 15, true));
        p.setPen((m_t >= 6.4) ? pal.danger : pal.ink);
        const QRectF lbl(rect.left() + 8.0, track.top() - (input.compact ? 18.0 : 30.0),
                         rect.width() - 16.0, input.compact ? 16.0 : 26.0);
        p.drawText(lbl, Qt::AlignCenter, m_pct);
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 22. gravity — Gravity Tilt Leak
// ============================================================================
class GravityRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("gravity"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Loading steadily...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 6.2);
        if (m_t < 2.2) {
            const int pct = static_cast<int>(std::lround(easeInOutCubic(m_t / 2.2) * 78.0));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Getting a little heavy on the left...");
        } else if (m_t < 4.7) {
            const int pct = static_cast<int>(std::lround(lerp(78.0, 2.0, easeInCubic(seg(2.5, 4.6, m_t)))));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Tilted! Progress is sliding back!");
        } else {
            m_pct = QStringLiteral("2%");
            m_status = trFun("Leveling back out...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = std::min(rect.width() - 36.0, 250.0);
        const double trackH = input.compact ? 16.0 : 22.0;

        double angleDeg = 0.0;
        double fill = 0.0;
        if (m_t < 2.2) {
            fill = easeInOutCubic(m_t / 2.2) * 0.78;
            angleDeg = -fill * 2.0;
        } else if (m_t < 4.7) {
            const double tiltU = easeOutCubic(seg(2.2, 2.8, m_t));
            angleDeg = lerp(-1.56, -10.5, tiltU) + std::sin((m_t - 2.2) * 14.0) * 0.6;
            fill = lerp(0.78, 0.02, easeInCubic(seg(2.5, 4.6, m_t)));
        } else {
            const double backU = easeOutBack(seg(4.7, 5.8, m_t));
            angleDeg = lerp(-10.5, 0.0, backU);
            fill = 0.02;
        }

        p.save();
        p.translate(rect.center());
        p.rotate(angleDeg);
        const QRectF track(-trackW * 0.5, -trackH * 0.5, trackW, trackH);
        drawComicTrack(p, track, fill, (angleDeg < -5.0) ? pal.warning : pal.accent, pal, 4.0);
        if (angleDeg < -4.0 && fill > 0.05) {
            drawDiagonalStripes(p, QRectF(track.left(), track.top(), track.width() * fill, track.height()),
                                QColor(255, 255, 255, 65), 14.0, 5.0, -m_t * 70.0);
        }
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 25. honest — Brutally Honest Bar
// ============================================================================
class HonestRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("honest"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Almost done!");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.6);
        if (m_t < 1.6) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(easeOutCubic(m_t / 1.6) * 92.0)));
            m_status = trFun("Almost done!");
        } else if (m_t < 2.7) {
            m_pct = QStringLiteral("92%?");
            m_status = trFun("...Okay I made that number up");
        } else if (m_t < 3.9) {
            const int pct = static_cast<int>(std::lround(lerp(92.0, 14.0, easeInOutCubic(seg(2.7, 3.9, m_t)))));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Rewinding to actual progress...");
        } else if (m_t < 5.3) {
            const int pct = static_cast<int>(std::lround(lerp(14.0, 47.0, easeOutCubic(seg(3.9, 5.3, m_t)))));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Honestly stuck around 47%");
        } else {
            m_pct = QStringLiteral("47% ✓");
            m_status = trFun("47% (Signed off & shipped!)");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = rect.width() - (input.compact ? 18.0 : 36.0);
        const double trackH = input.compact ? 16.0 : 22.0;
        const QRectF track(rect.center().x() - trackW * 0.5,
                           rect.center().y() + (input.compact ? 6.0 : 8.0) - trackH * 0.5,
                           trackW, trackH);

        double fill = 0.0;
        if (m_t < 1.6) fill = easeOutCubic(m_t / 1.6) * 0.92;
        else if (m_t < 2.7) fill = 0.92;
        else if (m_t < 3.9) fill = lerp(0.92, 0.14, easeInOutCubic(seg(2.7, 3.9, m_t)));
        else if (m_t < 5.3) fill = lerp(0.14, 0.47, easeOutCubic(seg(3.9, 5.3, m_t)));
        else fill = 0.47;

        const QColor fillCol = (m_t >= 2.7 && m_t < 3.9) ? pal.warning : pal.accent;
        drawComicTrack(p, track, fill, fillCol, pal, 4.0);

        if (!input.compact && m_t >= 1.6 && m_t < 5.3) {
            drawComicBubble(p, QPointF(rect.center().x(), track.top() - 22.0), m_status, pal,
                            pal.surface, pal.ink, rect.width() - 24.0);
        }

        if (m_t >= 5.3) {
            const double stampU = easeOutBack(seg(5.3, 5.75, m_t));
            drawComicStamp(p, QPointF(track.left() + track.width() * 0.52, track.center().y()),
                           trFun("DONE ✓"), -8.0, stampU, clamp01(seg(5.3, 5.5, m_t)),
                           pal.yellow, QColor("#18181B"), QColor("#18181B"));
        }
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 27. snake — Four-Edge Snake
// ============================================================================
class SnakeRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("snake"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Slithering along the bottom edge...");
        m_pct = QStringLiteral("0°");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 6.4);
        if (m_t < 4.2) {
            const double u = easeInOutCubic(m_t / 4.2);
            const int deg = static_cast<int>(std::lround(u * 360.0));
            m_pct = QStringLiteral("%1°").arg(deg);
            if (u < 0.25) m_status = trFun("Bottom edge...");
            else if (u < 0.50) m_status = trFun("Turning up the right wall!");
            else if (u < 0.75) m_status = trFun("Crawling across the ceiling!");
            else m_status = trFun("Closing the 360° loop...");
        } else if (m_t < 5.5) {
            m_pct = QStringLiteral("360° ✓");
            m_status = trFun("Closed loop! (Completely hollow inside)");
        } else {
            m_pct = QStringLiteral("0°");
            m_status = trFun("Unwinding...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double w = std::min(rect.width() - (input.compact ? 24.0 : 56.0), 230.0);
        const double h = input.compact ? std::min(rect.height() - 10.0, 34.0)
                                       : std::min(rect.height() - 36.0, 96.0);
        const QRectF box(rect.center().x() - w * 0.5, rect.center().y() - h * 0.5, w, h);
        const double thick = input.compact ? 6.0 : 10.0;

        double u = 0.0;
        if (m_t < 4.2) u = easeInOutCubic(m_t / 4.2);
        else if (m_t < 5.5) u = 1.0;
        else u = 1.0 - easeInCubic(seg(5.5, 6.4, m_t));

        p.save();
        p.setBrush(pal.trackBg);
        p.setPen(QPen(pal.border, 2.0));
        p.drawRoundedRect(box, 4.0, 4.0);

        const QColor segCol = (u >= 0.999) ? pal.success : pal.accent;
        p.setPen(Qt::NoPen);
        p.setBrush(segCol);
        // Bottom (0..0.25)
        const double s0 = clamp01(u / 0.25);
        if (s0 > 0.0) p.drawRect(QRectF(box.left(), box.bottom() - thick, box.width() * s0, thick));
        // Right (0.25..0.50)
        const double s1 = clamp01((u - 0.25) / 0.25);
        if (s1 > 0.0) p.drawRect(QRectF(box.right() - thick, box.bottom() - box.height() * s1, thick, box.height() * s1));
        // Top (0.50..0.75)
        const double s2 = clamp01((u - 0.50) / 0.25);
        if (s2 > 0.0) p.drawRect(QRectF(box.right() - box.width() * s2, box.top(), box.width() * s2, thick));
        // Left (0.75..1.0)
        const double s3 = clamp01((u - 0.75) / 0.25);
        if (s3 > 0.0) p.drawRect(QRectF(box.left(), box.top(), thick, box.height() * s3));

        // Re-stroke border cleanly
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(pal.border, 2.0));
        p.drawRoundedRect(box, 4.0, 4.0);

        p.setFont(ui::monoFont(input.compact ? 8 : 10, true));
        p.setPen(pal.inkMuted);
        p.drawText(box, Qt::AlignCenter, (u >= 0.999) ? QStringLiteral("360° ✓") : m_pct);
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 31. shy — Stage-Fright Bar (Interactive)
// ============================================================================
class ShyRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("shy"); }
    void reset() override {
        m_progress = 0.15;
        m_hovering = false;
        m_spookTimer = 0.0;
        m_autoTimer = 0.0;
        m_status = trFun("Sneaking forward while nobody's looking...");
        m_pct = QStringLiteral("15%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_autoTimer += dt;
        if (m_spookTimer > 0.0) m_spookTimer = std::max(0.0, m_spookTimer - dt);

        const bool spooked = m_hovering || m_spookTimer > 0.0;
        if (spooked) {
            m_progress = std::max(0.02, m_progress - dt * 0.75);
            m_status = trFun("Stop staring at me! (Hiding)");
        } else {
            m_progress += dt * 0.19;
            if (m_progress >= 0.94) {
                m_spookTimer = 1.6;
                m_status = trFun("Eek! Someone glanced over!");
            } else {
                m_status = trFun("Sneaking forward while nobody's looking...");
            }
        }
        m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(m_progress * 100.0)));
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = rect.width() - (input.compact ? 18.0 : 36.0);
        const double trackH = input.compact ? 16.0 : 22.0;
        const QRectF track(rect.center().x() - trackW * 0.5,
                           rect.center().y() + (input.compact ? 6.0 : 12.0) - trackH * 0.5,
                           trackW, trackH);

        const bool spooked = m_hovering || m_spookTimer > 0.0;
        const QColor fillCol = spooked ? pal.danger : pal.accent;
        drawComicTrack(p, track, m_progress, fillCol, pal, 4.0);

        // Cute peeking eyes at the tip of the fill bar
        const double tipX = track.left() + std::max(14.0, track.width() * m_progress) - 8.0;
        const double eyeY = track.center().y();
        p.save();
        p.setBrush(Qt::white);
        p.setPen(QPen(QColor("#18181B"), 1.2));
        p.drawEllipse(QPointF(tipX - 3.5, eyeY), 3.0, spooked ? 1.8 : 3.0);
        p.drawEllipse(QPointF(tipX + 3.5, eyeY), 3.0, spooked ? 1.8 : 3.0);
        p.setBrush(QColor("#18181B"));
        p.setPen(Qt::NoPen);
        const double pupilDx = spooked ? -1.2 : 1.0;
        p.drawEllipse(QPointF(tipX - 3.5 + pupilDx, eyeY), 1.3, 1.3);
        p.drawEllipse(QPointF(tipX + 3.5 + pupilDx, eyeY), 1.3, 1.3);
        p.restore();

        if (!input.compact) {
            drawComicBubble(p, QPointF(rect.center().x(), track.top() - 22.0),
                            spooked ? trFun("Don't look at me! >_<") : trFun("Loading quietly..."),
                            pal, spooked ? pal.yellow : pal.surface,
                            spooked ? QColor("#18181B") : pal.ink, rect.width() - 24.0);
        }
    }
    bool onPointerPress(const QPointF&, const QRectF&) override {
        m_spookTimer = 1.4;
        return true;
    }
    void onPointerHover(bool entered, const QPointF&, const QRectF&) override {
        m_hovering = entered;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_progress = 0.15;
    bool m_hovering = false;
    double m_spookTimer = 0.0;
    double m_autoTimer = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 32. nested — Recursive Loader Stack
// ============================================================================
class NestedRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("nested"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Loading main progress bar...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.6);
        if (m_t < 1.3) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(easeOutCubic(m_t / 1.3) * 99.0));
            m_status = trFun("Loading main bar...");
        } else if (m_t < 2.6) {
            m_pct = QStringLiteral("99%");
            m_status = trFun("Loading the bar's loader...");
        } else if (m_t < 3.9) {
            m_pct = QStringLiteral("99%");
            m_status = trFun("Loading the loader's loader...");
        } else if (m_t < 5.2) {
            m_pct = QStringLiteral("99%");
            m_status = trFun("Loading the final sub-loader...");
        } else if (m_t < 6.6) {
            m_pct = QStringLiteral("100%*");
            m_status = trFun("Loaded: the loader itself (payload 0%)");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Resetting stack...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const std::array<QString, 4> labels = {{
            trFun("Main Task"),
            trFun("Loader"),
            trFun("Sub-Loader"),
            trFun("Init"),
        }};
        const std::array<double, 4> startTimes = {{0.0, 1.3, 2.6, 3.9}};
        const bool allDone = (m_t >= 5.2 && m_t < 6.6);
        const double fadeOut = (m_t >= 6.6) ? (1.0 - seg(6.6, 7.6, m_t)) : 1.0;

        const int rows = input.compact ? 3 : 4;
        const double rowH = input.compact ? 11.0 : 24.0;
        const double gap = input.compact ? 4.0 : 10.0;
        const double totalH = rows * rowH + (rows - 1) * gap;
        const double topY = rect.center().y() - totalH * 0.5;

        p.save();
        p.setOpacity(fadeOut);
        for (int i = 0; i < rows; ++i) {
            if (m_t < startTimes[i]) continue;
            const double indent = i * (input.compact ? 12.0 : 18.0);
            const double x = rect.left() + 12.0 + indent;
            const double w = std::max(60.0, rect.width() - 24.0 - indent);
            const double y = topY + i * (rowH + gap);

            double ratio = 0.0;
            if (allDone) {
                ratio = 1.0;
            } else {
                const double u = easeOutCubic(seg(startTimes[i], startTimes[i] + 1.2, m_t));
                ratio = (i == rows - 1) ? u : u * 0.99;
            }

            const QRectF trk(x, y, w, rowH);
            drawComicTrack(p, trk, ratio, allDone ? pal.success : (i % 2 == 0 ? pal.accent : pal.purple), pal, 3.0);

            if (!input.compact) {
                p.setFont(ui::monoFont(8, true));
                p.setPen(pal.ink);
                const QString tag = QStringLiteral("%1 (%2%)")
                    .arg(labels[i])
                    .arg(static_cast<int>(std::lround(ratio * 100.0)));
                p.drawText(trk.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, tag);
            }
        }
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    QString m_status;
    QString m_pct;
};

} // namespace

std::unique_ptr<IFunProgressRenderer> createBaseFunRenderer(const QString& id)
{
    if (id == QLatin1String("square")) return std::make_unique<SquareRenderer>();
    if (id == QLatin1String("breakout")) return std::make_unique<BreakoutRenderer>();
    if (id == QLatin1String("cube3d")) return std::make_unique<Cube3DRenderer>();
    if (id == QLatin1String("tunnel")) return std::make_unique<TunnelRenderer>();
    if (id == QLatin1String("giant")) return std::make_unique<GiantRenderer>();
    if (id == QLatin1String("zeno")) return std::make_unique<ZenoRenderer>();
    if (id == QLatin1String("gravity")) return std::make_unique<GravityRenderer>();
    if (id == QLatin1String("honest")) return std::make_unique<HonestRenderer>();
    if (id == QLatin1String("snake")) return std::make_unique<SnakeRenderer>();
    if (id == QLatin1String("shy")) return std::make_unique<ShyRenderer>();
    if (id == QLatin1String("nested")) return std::make_unique<NestedRenderer>();
    return nullptr;
}

} // namespace ui::fun
