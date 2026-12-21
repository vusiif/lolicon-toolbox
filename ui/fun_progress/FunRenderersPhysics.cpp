#include "FunProgressCatalog.h"
#include "FunProgressHelpers.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QRandomGenerator>
#include <array>
#include <cmath>
#include <vector>

namespace ui::fun {
namespace {

inline QString trFun(const char* text) {
    return QCoreApplication::translate("FunProgress", text);
}

inline double rand01() {
    return QRandomGenerator::global()->generateDouble();
}

// ============================================================================
// 09. balloon — Over-Inflation Burst (Interactive)
// ============================================================================
class BalloonRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("balloon"); }
    void reset() override {
        m_pctVal = 0.0;
        m_popped = false;
        m_popTime = 0.0;
        m_pumpAnim = 0.0;
        m_shards.clear();
        m_status = trFun("Pumping air steadily...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_pumpAnim > 0.0) m_pumpAnim = std::max(0.0, m_pumpAnim - dt * 4.5);

        if (!m_popped) {
            const double rate = (m_pctVal < 100.0) ? 46.0 : (58.0 + (m_pctVal - 100.0) * 0.35);
            m_pctVal += dt * rate;
            if (m_pctVal >= 320.0) {
                triggerPop();
            } else if (m_pctVal < 100.0) {
                m_status = trFun("Pumping air steadily...");
            } else if (m_pctVal < 220.0) {
                m_status = trFun("Past 100%! Pressure rising!");
            } else {
                m_status = trFun("CRITICAL OVERPRESSURE!");
            }
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(m_pctVal)));
        } else {
            m_popTime += dt;
            for (auto& s : m_shards) {
                s.vy += 420.0 * dt;
                s.x += s.vx * dt;
                s.y += s.vy * dt;
                s.angle += s.spin * dt;
                s.life = std::max(0.0, s.life - dt * 0.6);
            }
            m_pct = QStringLiteral("BANG!");
            m_status = (m_popTime < 1.1) ? trFun("POPPED at 320%!") : trFun("Deflated... replacing balloon");
            if (m_popTime > 2.3) reset();
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double cy = rect.center().y();
        const double pumpW = input.compact ? 22.0 : 34.0;
        const double gaugeR = input.compact ? 14.0 : 24.0;
        const double leftX = rect.left() + 10.0;
        const double rightX = rect.right() - 10.0 - gaugeR * 2.0;

        // Left Air Pump
        p.save();
        const QRectF pumpBody(leftX, cy - (input.compact ? 10.0 : 18.0), pumpW, input.compact ? 20.0 : 36.0);
        p.setBrush(pal.surface);
        p.setPen(QPen(pal.border, 1.8));
        p.drawRoundedRect(pumpBody, 4.0, 4.0);
        const double handleOffset = m_pumpAnim * (input.compact ? 6.0 : 10.0);
        p.setPen(QPen(pal.border, 2.2));
        p.drawLine(QPointF(pumpBody.center().x(), pumpBody.top()),
                   QPointF(pumpBody.center().x(), pumpBody.top() - 8.0 + handleOffset));
        p.drawLine(QPointF(pumpBody.left() + 3.0, pumpBody.top() - 8.0 + handleOffset),
                   QPointF(pumpBody.right() - 3.0, pumpBody.top() - 8.0 + handleOffset));
        p.restore();

        // Right Pressure Gauge
        const QPointF gCenter(rightX + gaugeR, cy);
        p.save();
        p.setBrush(pal.surface);
        p.setPen(QPen(pal.border, 1.8));
        p.drawEllipse(gCenter, gaugeR, gaugeR);
        // Red danger arc
        p.setPen(QPen(pal.danger, 2.5));
        p.drawArc(QRectF(gCenter.x() - gaugeR + 4, gCenter.y() - gaugeR + 4, (gaugeR - 4) * 2, (gaugeR - 4) * 2),
                  -20 * 16, 70 * 16);
        // Needle
        const double needleAng = m_popped
            ? (0.9 + std::sin(m_popTime * 22.0) * 0.25)
            : lerp(-2.3, 0.85, clamp01(m_pctVal / 320.0));
        p.setPen(QPen(pal.danger, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(gCenter, QPointF(gCenter.x() + std::cos(needleAng) * (gaugeR - 5.0),
                                    gCenter.y() + std::sin(needleAng) * (gaugeR - 5.0)));
        p.restore();

        // Center Balloon / Track
        const double areaLeft = pumpBody.right() + 10.0;
        const double areaRight = gCenter.x() - gaugeR - 10.0;
        const double availW = std::max(50.0, areaRight - areaLeft);
        const double cx = (areaLeft + areaRight) * 0.5;

        // Hose line
        p.save();
        p.setPen(QPen(pal.border, 2.0));
        p.drawLine(QPointF(pumpBody.right(), cy), QPointF(areaLeft + 8.0, cy));
        p.restore();

        if (!m_popped) {
            const double over = clamp01((m_pctVal - 100.0) / 220.0);
            const double shake = over * (input.compact ? 2.0 : 4.0);
            const double sx = std::sin(m_pctVal * 1.4) * shake;
            const double sy = std::cos(m_pctVal * 1.9) * shake;
            const double baseH = input.compact ? 16.0 : 24.0;
            const double maxH = input.compact ? rect.height() - 8.0 : rect.height() - 26.0;
            const double h = lerp(baseH, maxH, easeOutCubic(over));
            const double w = lerp(availW * 0.82, availW, easeOutCubic(over));
            const double r = lerp(4.0, h * 0.48, over);

            const QRectF balloon(cx - w * 0.5 + sx, cy - h * 0.5 + sy, w, h);
            const QColor col = (over < 0.01) ? pal.accent
                             : mixColor(pal.warning, pal.danger, clamp01(over * 1.25));
            drawComicTrack(p, balloon, clamp01(m_pctVal / 100.0), col, pal, r);

            if (over > 0.05) {
                p.save();
                QPainterPath clip;
                clip.addRoundedRect(balloon, r, r);
                p.setClipPath(clip);
                drawDiagonalStripes(p, balloon, QColor(255, 255, 255, 55), 14.0, 5.0, m_pctVal * 0.8);
                // Specular highlight
                p.setPen(Qt::NoPen);
                p.setBrush(QColor(255, 255, 255, 110));
                p.drawEllipse(QRectF(balloon.left() + w * 0.14, balloon.top() + h * 0.14, w * 0.22, h * 0.22));
                p.restore();
            }
            if (over > 0.45) {
                // Stress cracks
                p.save();
                p.setPen(QPen(pal.border, 1.8));
                p.drawLine(QPointF(cx - 8, cy - 6), QPointF(cx + 2, cy + 1));
                p.drawLine(QPointF(cx + 2, cy + 1), QPointF(cx - 4, cy + 9));
                p.restore();
            }
            p.save();
            p.setFont(ui::monoFont(input.compact ? 8 : 11, true));
            p.setPen(pal.accentText);
            p.drawText(balloon, Qt::AlignCenter, m_pct);
            p.restore();
        } else {
            // Shockwave ring & BANG starburst
            if (m_popTime < 0.7) {
                const double u = m_popTime / 0.7;
                p.save();
                QColor ringC = pal.danger;
                ringC.setAlphaF(1.0 - u);
                p.setPen(QPen(ringC, 3.0 * (1.0 - u) + 1.0));
                p.setBrush(Qt::NoBrush);
                const double rad = lerp(12.0, std::min(availW, rect.height()) * 0.55, easeOutCubic(u));
                p.drawEllipse(QPointF(cx, cy), rad, rad);
                p.restore();
            }
            // Rubber shards
            for (const auto& s : m_shards) {
                if (s.life <= 0.01) continue;
                p.save();
                p.setOpacity(s.life);
                p.translate(cx + s.x, cy + s.y);
                p.rotate(s.angle);
                p.setBrush(s.color);
                p.setPen(QPen(pal.border, 1.0));
                p.drawRect(QRectF(-s.w * 0.5, -s.h * 0.5, s.w, s.h));
                p.restore();
            }
            if (m_popTime < 1.0) {
                drawComicStamp(p, QPointF(cx, cy), QStringLiteral("BANG!"), -10.0,
                               easeOutBack(clamp01(m_popTime / 0.2)), 1.0 - seg(0.6, 1.0, m_popTime),
                               pal.yellow, QColor("#18181B"), QColor("#18181B"));
            } else {
                // Deflated floppy ribbon
                p.save();
                QPainterPath ribbon;
                ribbon.moveTo(areaLeft + 8.0, cy);
                ribbon.cubicTo(cx - 18.0, cy + 12.0, cx + 10.0, cy + 4.0, cx + 32.0, cy + 14.0);
                p.setPen(QPen(pal.danger, 4.0, Qt::SolidLine, Qt::RoundCap));
                p.drawPath(ribbon);
                p.restore();
            }
        }
    }
    bool onPointerPress(const QPointF&, const QRectF&) override { return onActionClick(); }
    QString actionLabel() const override { return trFun("Pump"); }
    bool onActionClick() override {
        if (m_popped) {
            reset();
            return true;
        }
        m_pumpAnim = 1.0;
        m_pctVal += 32.0;
        if (m_pctVal >= 320.0) triggerPop();
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    struct Shard {
        double x, y, vx, vy, angle, spin, w, h, life;
        QColor color;
    };
    void triggerPop() {
        m_popped = true;
        m_popTime = 0.0;
        m_shards.clear();
        const std::array<QColor, 4> cols = {{QColor("#EF4444"), QColor("#F97316"), QColor("#FACC15"), QColor("#FB7185")}};
        for (int i = 0; i < 36; ++i) {
            const double ang = rand01() * kPi * 2.0;
            const double spd = 60.0 + rand01() * 190.0;
            m_shards.push_back({
                0.0, 0.0, std::cos(ang) * spd, std::sin(ang) * spd - 70.0,
                rand01() * 360.0, (rand01() - 0.5) * 480.0,
                4.0 + rand01() * 6.0, 3.0 + rand01() * 5.0,
                1.0, cols[i % cols.size()]
            });
        }
    }
    double m_pctVal = 0.0;
    bool m_popped = false;
    double m_popTime = 0.0;
    double m_pumpAnim = 0.0;
    std::vector<Shard> m_shards;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 11. boss — Three-Phase Boss Bar (Interactive)
// ============================================================================
class BossRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("boss"); }
    void reset() override {
        m_phase = 1;
        m_hp = 1.0;
        m_trail = 1.0;
        m_bannerTimer = 0.0;
        m_endTimer = 0.0;
        m_shake = 0.0;
        m_autoSlashCd = 0.55;
        m_floats.clear();
        m_status = trFun("Phase I: Loading Demon");
        m_pct = QStringLiteral("100%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_shake > 0.0) m_shake = std::max(0.0, m_shake - dt * 5.0);
        if (m_bannerTimer > 0.0) m_bannerTimer = std::max(0.0, m_bannerTimer - dt);

        for (auto& f : m_floats) {
            f.y -= 28.0 * dt;
            f.life = std::max(0.0, f.life - dt * 1.15);
        }
        m_floats.erase(std::remove_if(m_floats.begin(), m_floats.end(),
                                      [](const FloatDmg& f) { return f.life <= 0.0; }),
                       m_floats.end());

        m_trail = std::max(m_hp, m_trail - dt * 0.42);

        if (m_phase <= 3) {
            m_autoSlashCd -= dt;
            if (m_autoSlashCd <= 0.0 && m_bannerTimer <= 0.0) {
                dealDamage(0.11, false);
                m_autoSlashCd = 0.58;
            }
        } else {
            m_endTimer += dt;
            if (m_endTimer < 1.25) {
                m_status = trFun("VICTORY ACHIEVED");
                m_pct = QStringLiteral("0%");
            } else if (m_endTimer < 2.8) {
                m_status = trFun("YOU DIED (Server Timeout)");
                m_pct = QStringLiteral("∞%");
            } else {
                reset();
            }
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double sx = std::sin(m_shake * 42.0) * m_shake * 5.0;
        const double sy = std::cos(m_shake * 35.0) * m_shake * 3.0;

        const double barW = rect.width() - (input.compact ? 20.0 : 40.0);
        const double barH = input.compact ? 15.0 : (m_phase == 1 ? 18.0 : (m_phase == 2 ? 23.0 : 28.0));
        const QRectF bar(rect.center().x() - barW * 0.5 + sx,
                         rect.center().y() + (input.compact ? 5.0 : 12.0) - barH * 0.5 + sy,
                         barW, barH);

        // Boss title & phase pips
        if (!input.compact) {
            p.save();
            p.setFont(ui::headingFont(9, true));
            p.setPen(pal.ink);
            const QString title = (m_phase == 1) ? trFun("LOADING BAR, FIRST OF ITS NAME")
                                : (m_phase == 2) ? trFun("AWAKENED PROGRESS BAR (PHASE II)")
                                : trFun("ETERNAL LOADING OVERLORD (PHASE III)");
            p.drawText(QRectF(bar.left(), bar.top() - 24.0, bar.width() - 60.0, 20.0),
                       Qt::AlignVCenter | Qt::AlignLeft, title);
            // Pips I, II, III
            for (int i = 0; i < 3; ++i) {
                const bool active = (i + 1) <= std::min(m_phase, 3);
                const QRectF pip(bar.right() - 52.0 + i * 18.0, bar.top() - 20.0, 14.0, 12.0);
                p.setBrush(active ? (i == 2 ? pal.warning : pal.danger) : pal.trackBg);
                p.setPen(QPen(pal.border, 1.2));
                p.drawRoundedRect(pip, 2.0, 2.0);
            }
            p.restore();
        }

        // Bar frame + delayed yellow trail + active HP bar
        p.save();
        p.setBrush(pal.trackBg);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(bar, 3.0, 3.0);

        if (m_trail > 0.005) {
            p.setBrush(pal.warning);
            p.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * clamp01(m_trail), bar.height()), 3.0, 3.0);
        }
        if (m_hp > 0.005) {
            const QColor hpCol = (m_phase == 1) ? pal.danger : (m_phase == 2 ? pal.purple : pal.danger);
            const QRectF hpR(bar.left(), bar.top(), bar.width() * clamp01(m_hp), bar.height());
            p.setBrush(hpCol);
            p.drawRoundedRect(hpR, 3.0, 3.0);
            if (m_phase >= 3) {
                drawDiagonalStripes(p, hpR, QColor("#FACC15"), 16.0, 6.0, m_trail * 120.0 + m_autoSlashCd * 80.0);
            }
        }
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(pal.border, 2.0));
        p.drawRoundedRect(bar, 3.0, 3.0);
        p.restore();

        // Floating damage numbers
        for (const auto& f : m_floats) {
            p.save();
            p.setOpacity(f.life);
            p.setFont(ui::monoFont(f.crit ? 10 : 8, true));
            p.setPen(f.crit ? pal.warning : pal.danger);
            p.drawText(QPointF(bar.left() + bar.width() * f.xRatio, bar.top() + f.y), f.text);
            p.restore();
        }

        // Phase transition / Ending banner
        if (m_bannerTimer > 0.0) {
            const QString msg = (m_phase == 2) ? trFun("PHASE II") : trFun("PHASE III · FINAL");
            drawComicStamp(p, rect.center(), msg, 0.0, 1.05, clamp01(m_bannerTimer / 0.3),
                           pal.ink, pal.warning, pal.warning);
        } else if (m_phase > 3) {
            const bool died = (m_endTimer >= 1.25);
            drawComicStamp(p, rect.center(),
                           died ? QStringLiteral("YOU DIED") : QStringLiteral("VICTORY ACHIEVED"),
                           0.0, 1.1, 1.0,
                           QColor("#111114"), died ? QColor("#EF4444") : QColor("#FACC15"),
                           died ? QColor("#EF4444") : QColor("#FACC15"));
        }
    }
    bool onPointerPress(const QPointF&, const QRectF&) override { return onActionClick(); }
    QString actionLabel() const override { return trFun("Slash"); }
    bool onActionClick() override {
        if (m_phase > 3) {
            reset();
            return true;
        }
        const bool crit = rand01() > 0.65;
        dealDamage(crit ? 0.24 : 0.14, crit);
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    struct FloatDmg { double xRatio, y, life; bool crit; QString text; };
    void dealDamage(double dmg, bool crit) {
        m_hp = std::max(0.0, m_hp - dmg);
        m_shake = crit ? 1.0 : 0.55;
        m_floats.push_back({
            clamp01(m_hp + 0.04), -6.0, 1.0, crit,
            crit ? trFun("CRIT +%1%").arg(static_cast<int>(dmg * 100))
                 : QStringLiteral("+%1%").arg(static_cast<int>(dmg * 100))
        });
        if (m_hp <= 0.001) {
            ++m_phase;
            if (m_phase == 2) {
                m_hp = 1.0; m_trail = 1.0; m_bannerTimer = 0.9;
                m_status = trFun("Phase II: 200% HP Awakening!");
                m_pct = QStringLiteral("200%");
            } else if (m_phase == 3) {
                m_hp = 1.0; m_trail = 1.0; m_bannerTimer = 0.9;
                m_status = trFun("Phase III: Infinite Final Form!");
                m_pct = QStringLiteral("∞%");
            } else {
                m_endTimer = 0.0;
                m_status = trFun("VICTORY ACHIEVED");
                m_pct = QStringLiteral("0%");
            }
        } else {
            const int mult = (m_phase == 1) ? 100 : (m_phase == 2 ? 200 : 999);
            m_pct = (m_phase == 3) ? QStringLiteral("∞%")
                                   : QStringLiteral("%1%").arg(static_cast<int>(std::lround(m_hp * mult)));
        }
    }
    int m_phase = 1;
    double m_hp = 1.0;
    double m_trail = 1.0;
    double m_bannerTimer = 0.0;
    double m_endTimer = 0.0;
    double m_shake = 0.0;
    double m_autoSlashCd = 0.55;
    std::vector<FloatDmg> m_floats;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 23. boil — Thermal Boil-Off (Interactive Hold + Mouse Fan)
// ============================================================================
class BoilRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("boil"); }
    void reset() override {
        m_temp = 28.0;
        m_progress = 0.22;
        m_coolingHeld = false;
        m_fanBoost = 0.0;
        m_fanAngle = 0.0;
        m_t = 0.0;
        m_won = false;
        m_winTimer = 0.0;
        m_status = trFun("Heating up...");
        m_pct = QStringLiteral("22%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t += dt;
        m_fanBoost = std::max(0.0, m_fanBoost - dt * 1.8);
        const bool cooling = m_coolingHeld || m_fanBoost > 0.15;
        if (cooling) m_fanAngle += dt * 720.0;

        if (m_won) {
            m_winTimer += dt;
            if (m_winTimer > 2.2) reset();
            return;
        }

        if (cooling) {
            m_temp = std::max(28.0, m_temp - dt * (m_coolingHeld ? 52.0 : 38.0));
        } else {
            m_temp = std::min(138.0, m_temp + dt * 24.0);
        }

        if (m_temp < 88.0) {
            m_progress += dt * (cooling ? 0.24 : 0.14);
            m_status = cooling ? trFun("Cooling down! Progress surging!")
                               : trFun("Warming up (%1°C)").arg(static_cast<int>(m_temp));
        } else if (m_temp < 105.0) {
            m_progress += dt * 0.02;
            m_status = trFun("Simmering at %1°C...").arg(static_cast<int>(m_temp));
        } else {
            m_progress = std::max(0.04, m_progress - dt * 0.22);
            m_status = trFun("BOILING! Progress evaporating! (%1°C)").arg(static_cast<int>(m_temp));
            if (m_progress <= 0.045 && m_temp > 130.0) {
                // Auto condensate drip cycle
                m_temp = 58.0;
                m_progress = 0.26;
            }
        }

        if (m_progress >= 1.0) {
            m_progress = 1.0;
            m_won = true;
            m_winTimer = 0.0;
            m_status = trFun("Cooled to 100% ✓");
        }
        m_pct = QStringLiteral("%1% · %2°C")
            .arg(static_cast<int>(std::lround(m_progress * 100.0)))
            .arg(static_cast<int>(std::lround(m_temp)));
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double thermoW = input.compact ? 14.0 : 20.0;
        const double tubeW = std::max(60.0, rect.width() - thermoW - (input.compact ? 26.0 : 54.0));
        const double tubeH = input.compact ? 16.0 : 26.0;
        const QRectF tube(rect.left() + (input.compact ? 10.0 : 18.0),
                          rect.center().y() - tubeH * 0.5, tubeW, tubeH);

        const double hot = clamp01((m_temp - 40.0) / 85.0);
        const QColor liquid = m_won ? pal.success
                            : (hot < 0.5 ? mixColor(pal.info, pal.warning, hot * 2.0)
                                         : mixColor(pal.warning, pal.danger, (hot - 0.5) * 2.0));

        // Burner flames under tube
        if (!input.compact && !m_coolingHeld && m_fanBoost <= 0.15) {
            p.save();
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 4; ++i) {
                const double fx = tube.left() + tube.width() * (0.2 + i * 0.2);
                const double fh = 10.0 + std::sin(m_t * 14.0 + i * 1.7) * 3.5;
                QPolygonF flame;
                flame << QPointF(fx - 6.0, tube.bottom() + 18.0)
                      << QPointF(fx, tube.bottom() + 18.0 - fh)
                      << QPointF(fx + 6.0, tube.bottom() + 18.0);
                p.setBrush(i % 2 == 0 ? pal.danger : pal.warning);
                p.drawPolygon(flame);
            }
            p.restore();
        }

        // Glass tube & liquid
        drawComicTrack(p, tube, m_progress, liquid, pal, tubeH * 0.35);

        // Boiling bubbles & rising steam
        if (m_temp > 85.0) {
            p.save();
            p.setPen(QPen(Qt::white, 1.2));
            p.setBrush(QColor(255, 255, 255, 130));
            for (int i = 0; i < 6; ++i) {
                const double bx = tube.left() + 8.0 + std::fmod(i * 37.0 + m_t * 18.0, std::max(10.0, tube.width() * m_progress - 12.0));
                const double phase = std::fmod(m_t * 1.8 + i * 0.27, 1.0);
                const double by = tube.bottom() - phase * (tube.height() + (input.compact ? 6.0 : 28.0));
                p.drawEllipse(QPointF(bx, by), 2.2 + phase * 2.0, 2.2 + phase * 2.0);
            }
            p.restore();
        }

        // Cooling wind lines + mini fan
        if (m_coolingHeld || m_fanBoost > 0.15) {
            p.save();
            p.setPen(QPen(pal.info, 1.6, Qt::DashLine));
            for (int i = 0; i < 3; ++i) {
                const double wy = tube.top() - 6.0 - i * 5.0;
                p.drawLine(QPointF(tube.left() + 8.0, wy), QPointF(tube.right() - 8.0, wy));
            }
            p.restore();
        }

        // Right thermometer
        const QRectF thermo(tube.right() + (input.compact ? 8.0 : 14.0),
                            rect.top() + (input.compact ? 6.0 : 18.0),
                            thermoW * 0.55,
                            rect.height() - (input.compact ? 12.0 : 36.0));
        p.save();
        p.setBrush(pal.trackBg);
        p.setPen(QPen(pal.border, 1.5));
        p.drawRoundedRect(thermo, 4.0, 4.0);
        const double mh = thermo.height() * clamp01((m_temp - 20.0) / 120.0);
        p.setPen(Qt::NoPen);
        p.setBrush(liquid);
        p.drawRoundedRect(QRectF(thermo.left() + 1.5, thermo.bottom() - mh, thermo.width() - 3.0, mh), 3.0, 3.0);
        p.restore();
    }
    bool onPointerMove(const QPointF& pos, const QRectF&) override {
        if (m_lastPos.x() >= 0.0) {
            const double dist = std::hypot(pos.x() - m_lastPos.x(), pos.y() - m_lastPos.y());
            if (dist > 3.0) m_fanBoost = std::min(1.0, m_fanBoost + dist * 0.015);
        }
        m_lastPos = pos;
        return m_fanBoost > 0.15;
    }
    QString actionLabel() const override { return trFun("Hold Cool"); }
    bool isActionHold() const override { return true; }
    void setActionHeld(bool held) override { m_coolingHeld = held; }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_temp = 28.0;
    double m_progress = 0.22;
    bool m_coolingHeld = false;
    double m_fanBoost = 0.0;
    double m_fanAngle = 0.0;
    double m_t = 0.0;
    bool m_won = false;
    double m_winTimer = 0.0;
    QPointF m_lastPos{-1.0, -1.0};
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 24. brickbreaker — Brick-Breaker Wrecker (Interactive)
// ============================================================================
class BrickBreakerRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("brickbreaker"); }
    void reset() override {
        m_phase = 0; // 0: build bricks, 1: flash, 2: smash, 3: clear
        m_t = 0.0;
        m_builtCount = 0;
        m_bricks.fill(true);
        m_paddleX = 0.5;
        m_manualPaddle = false;
        m_balls.clear();
        m_status = trFun("Stacking progress bricks...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t += dt;
        if (m_phase == 0) {
            m_builtCount = std::min(20, static_cast<int>(m_t * 14.0));
            m_pct = QStringLiteral("%1%").arg(m_builtCount * 5);
            m_status = trFun("Building 20 progress bricks...");
            if (m_builtCount >= 20) {
                m_phase = 1;
                m_t = 0.0;
                m_status = trFun("100% Complete? Wait...");
            }
        } else if (m_phase == 1) {
            if (m_t > 0.65) {
                m_phase = 2;
                m_t = 0.0;
                spawnBall();
                m_status = trFun("Smashing every loaded brick!");
            }
        } else if (m_phase == 2) {
            if (!m_manualPaddle && !m_balls.empty()) {
                // Auto-pilot tracks lowest ball
                double targetX = m_balls.front().x;
                double maxY = m_balls.front().y;
                for (const auto& b : m_balls) {
                    if (b.y > maxY) { maxY = b.y; targetX = b.x; }
                }
                m_paddleX = lerp(m_paddleX, clampRange(targetX, 0.14, 0.86), clamp01(dt * 9.0));
            }
            for (auto& b : m_balls) {
                b.x += b.vx * dt;
                b.y += b.vy * dt;
                if (b.x < 0.04) { b.x = 0.04; b.vx = std::abs(b.vx); }
                if (b.x > 0.96) { b.x = 0.96; b.vx = -std::abs(b.vx); }
                if (b.y < 0.06) { b.y = 0.06; b.vy = std::abs(b.vy); }
                if (b.y > 0.82 && b.y < 0.92 && std::abs(b.x - m_paddleX) < 0.18 && b.vy > 0.0) {
                    b.vy = -std::abs(b.vy);
                    b.vx = clampRange((b.x - m_paddleX) * 3.4, -0.95, 0.95);
                }
                if (b.y > 1.05) {
                    b.x = m_paddleX; b.y = 0.78; b.vy = -0.82;
                }
                // Brick collision (10x2 grid at y in [0.10, 0.38])
                if (b.y >= 0.08 && b.y <= 0.40) {
                    const int col = std::clamp(static_cast<int>(b.x * 10.0), 0, 9);
                    const int row = (b.y < 0.24) ? 0 : 1;
                    const int idx = row * 10 + col;
                    if (m_bricks[idx]) {
                        m_bricks[idx] = false;
                        b.vy = -b.vy;
                    }
                }
            }
            int alive = 0;
            for (bool ok : m_bricks) if (ok) ++alive;
            m_pct = QStringLiteral("%1%").arg(alive * 5);
            if (alive == 0 || m_t > 12.0) {
                m_bricks.fill(false);
                m_phase = 3;
                m_t = 0.0;
                m_pct = QStringLiteral("0%");
                m_status = trFun("Progress wiped! STAGE CLEAR!");
            }
        } else {
            if (m_t > 1.8) reset();
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const QRectF arena = rect.adjusted(6.0, 4.0, -6.0, -4.0);
        p.save();
        p.setBrush(pal.isDark ? QColor("#0B0D14") : QColor("#18181B"));
        p.setPen(QPen(pal.border, 1.8));
        p.drawRoundedRect(arena, 5.0, 5.0);

        // Bricks (10x2)
        const std::array<QColor, 5> rowCols = {{
            QColor("#EF4444"), QColor("#F97316"), QColor("#FACC15"), QColor("#22C55E"), QColor("#38BDF8")
        }};
        const double padX = 6.0;
        const double bw = (arena.width() - padX * 2.0) / 10.0;
        const double bh = arena.height() * 0.13;
        for (int i = 0; i < 20; ++i) {
            if (m_phase == 0 && i >= m_builtCount) continue;
            if (!m_bricks[i]) continue;
            const int r = i / 10;
            const int c = i % 10;
            const QRectF br(arena.left() + padX + c * bw + 1.5,
                            arena.top() + arena.height() * 0.10 + r * (bh + 3.0),
                            bw - 3.0, bh);
            p.setBrush(rowCols[(c / 2 + r) % rowCols.size()]);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(br, 2.0, 2.0);
        }

        // Paddle & Balls
        if (m_phase == 2) {
            const double pw = arena.width() * 0.24;
            const double px = arena.left() + arena.width() * m_paddleX - pw * 0.5;
            const double py = arena.top() + arena.height() * 0.85;
            p.setBrush(pal.accent);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(px, py, pw, input.compact ? 5.0 : 8.0), 3.0, 3.0);

            p.setBrush(Qt::white);
            for (const auto& b : m_balls) {
                p.drawEllipse(QPointF(arena.left() + b.x * arena.width(),
                                      arena.top() + b.y * arena.height()),
                              input.compact ? 3.0 : 4.5, input.compact ? 3.0 : 4.5);
            }
        } else if (m_phase == 1) {
            p.setFont(ui::monoFont(input.compact ? 8 : 11, true));
            p.setPen(QColor("#FACC15"));
            p.drawText(arena, Qt::AlignCenter, trFun("100% DONE?"));
        } else if (m_phase == 3) {
            p.setFont(ui::monoFont(input.compact ? 8 : 11, true));
            p.setPen(QColor("#4ADE80"));
            p.drawText(arena, Qt::AlignCenter, trFun("0% · STAGE CLEAR"));
        }
        p.restore();
    }
    bool onPointerMove(const QPointF& pos, const QRectF& rect) override {
        if (m_phase != 2 || rect.width() <= 1.0) return false;
        m_manualPaddle = true;
        m_paddleX = clampRange((pos.x() - rect.left()) / rect.width(), 0.14, 0.86);
        return true;
    }
    bool onPointerPress(const QPointF&, const QRectF&) override { return onActionClick(); }
    QString actionLabel() const override { return trFun("+1 Ball"); }
    bool onActionClick() override {
        if (m_phase != 2) {
            m_phase = 2;
            m_bricks.fill(true);
            m_balls.clear();
        }
        if (m_balls.size() < 6) spawnBall();
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    struct Ball { double x, y, vx, vy; };
    void spawnBall() {
        const double vx = (rand01() > 0.5 ? 1.0 : -1.0) * (0.45 + rand01() * 0.35);
        m_balls.push_back({m_paddleX, 0.78, vx, -0.82});
    }
    int m_phase = 0;
    double m_t = 0.0;
    int m_builtCount = 0;
    std::array<bool, 20> m_bricks{};
    double m_paddleX = 0.5;
    bool m_manualPaddle = false;
    std::vector<Ball> m_balls;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 28. magnet — Like-Pole Repulsion (Interactive Drag + Flip Pole)
// ============================================================================
class MagnetRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("magnet"); }
    void reset() override {
        m_pos = 0.08;
        m_vel = 0.0;
        m_attempts = 0;
        m_flipped = false;
        m_snapped = false;
        m_snapTimer = 0.0;
        m_dragging = false;
        m_status = trFun("N-pole approaching N-pole...");
        m_pct = QStringLiteral("8%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_snapped) {
            m_snapTimer += dt;
            if (m_snapTimer > 1.9) reset();
            return;
        }
        if (m_dragging) return;

        if (!m_flipped) {
            // Drive forward, nonlinearly repelled near 0.72
            m_vel += 0.95 * dt;
            const double dist = std::max(0.05, 0.88 - m_pos);
            if (dist < 0.34) {
                m_vel -= (0.28 / (dist * dist)) * dt;
            }
            m_pos += m_vel * dt;
            if (m_pos < 0.06) {
                m_pos = 0.06;
                m_vel = std::abs(m_vel) * 0.4 + 0.15;
                ++m_attempts;
                if (m_attempts >= 3) {
                    m_flipped = true;
                    m_status = trFun("Finish magnet gave up and flipped to S!");
                } else {
                    m_status = trFun("Repelled! Attempt %1/3...").arg(m_attempts);
                }
            }
            if (m_pos > 0.76) {
                m_pos = 0.76;
                m_vel = -0.88;
                m_status = trFun("Like poles repel! Bounced back!");
            }
        } else {
            // Magnetic attraction snap!
            m_vel += 3.8 * dt;
            m_pos += m_vel * dt;
            if (m_pos >= 1.0) {
                m_pos = 1.0;
                m_snapped = true;
                m_snapTimer = 0.0;
                m_status = trFun("CLACK! Magnetically locked at 100%!");
            }
        }
        m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(clamp01(m_pos) * 100.0)));
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double magW = input.compact ? 28.0 : 38.0;
        const double magH = input.compact ? 18.0 : 26.0;
        const double trackW = std::max(80.0, rect.width() - magW - (input.compact ? 26.0 : 48.0));
        const double leftX = rect.left() + (input.compact ? 10.0 : 20.0);
        const double cy = rect.center().y();

        const QRectF track(leftX, cy - magH * 0.5, trackW, magH);
        drawComicTrack(p, track, m_pos, m_snapped ? pal.success : pal.accent, pal, 4.0);

        auto drawMagnet = [&](const QRectF& box, bool leftIsS) {
            p.save();
            const QRectF halfL(box.left(), box.top(), box.width() * 0.5, box.height());
            const QRectF halfR(box.center().x(), box.top(), box.width() * 0.5, box.height());
            p.setPen(Qt::NoPen);
            p.setBrush(leftIsS ? pal.info : pal.danger);
            p.drawRect(halfL);
            p.setBrush(leftIsS ? pal.danger : pal.info);
            p.drawRect(halfR);
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(pal.border, 1.8));
            p.drawRoundedRect(box, 3.0, 3.0);
            p.setFont(ui::monoFont(input.compact ? 7 : 9, true));
            p.setPen(Qt::white);
            p.drawText(halfL, Qt::AlignCenter, leftIsS ? QStringLiteral("S") : QStringLiteral("N"));
            p.drawText(halfR, Qt::AlignCenter, leftIsS ? QStringLiteral("N") : QStringLiteral("S"));
            p.restore();
        };

        // Moving left magnet (S|N)
        const double headX = track.left() + std::max(magW, track.width() * clamp01(m_pos)) - magW;
        const QRectF leftMag(headX, cy - magH * 0.5, magW, magH);
        drawMagnet(leftMag, true);

        // Right end-stop magnet (N|S normally, flips to S|N)
        const QRectF rightMag(track.right() + 4.0, cy - magH * 0.5, magW, magH);
        drawMagnet(rightMag, m_flipped);

        // Repulsion field arcs between magnets
        const double gap = rightMag.left() - leftMag.right();
        if (gap > 6.0 && gap < 80.0 && !m_flipped) {
            p.save();
            p.setPen(QPen(pal.danger, 1.4, Qt::DashLine));
            const double midX = (leftMag.right() + rightMag.left()) * 0.5;
            p.drawArc(QRectF(midX - 10.0, cy - 16.0, 20.0, 32.0), 30 * 16, 120 * 16);
            p.drawArc(QRectF(midX - 10.0, cy - 16.0, 20.0, 32.0), 210 * 16, 120 * 16);
            p.restore();
        }
    }
    bool onPointerPress(const QPointF& pos, const QRectF& rect) override {
        m_dragging = true;
        return onPointerMove(pos, rect);
    }
    bool onPointerMove(const QPointF& pos, const QRectF& rect) override {
        if (!m_dragging || rect.width() <= 1.0) return false;
        const double u = clampRange((pos.x() - rect.left() - 16.0) / std::max(40.0, rect.width() - 60.0), 0.06, 0.98);
        m_pos = m_flipped ? u : std::min(u, 0.74);
        m_vel = 0.0;
        return true;
    }
    bool onPointerRelease(const QPointF&, const QRectF&) override {
        m_dragging = false;
        return true;
    }
    QString actionLabel() const override { return trFun("Flip Pole"); }
    bool onActionClick() override {
        m_flipped = !m_flipped;
        m_snapped = false;
        m_vel = 0.25;
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_pos = 0.08;
    double m_vel = 0.0;
    int m_attempts = 0;
    bool m_flipped = false;
    bool m_snapped = false;
    double m_snapTimer = 0.0;
    bool m_dragging = false;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 30. slot — 777 Slot Progress (Interactive)
// ============================================================================
class SlotRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("slot"); }
    void reset() override {
        m_spinIndex = 0;
        m_pity = 0;
        m_spinning = false;
        m_spinTimer = 0.0;
        m_autoWait = 0.4;
        m_r1 = QStringLiteral("0");
        m_r2 = QStringLiteral("0");
        m_r3 = QStringLiteral("%");
        m_fillRatio = 0.0;
        m_debtMode = false;
        m_jackpot = false;
        m_status = trFun("Pull the lever to roll your progress!");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_spinning) {
            m_spinTimer += dt;
            static const std::array<const char*, 5> kUnits = {{"%", "‰", "×0", "+1", "-%"}};
            if (m_spinTimer < 0.75) {
                m_r1 = QString::number(QRandomGenerator::global()->bounded(10));
            } else {
                m_r1 = m_targetR1;
            }
            if (m_spinTimer < 1.15) {
                m_r2 = QString::number(QRandomGenerator::global()->bounded(10));
            } else {
                m_r2 = m_targetR2;
            }
            if (m_spinTimer < 1.55) {
                m_r3 = QString::fromUtf8(kUnits[QRandomGenerator::global()->bounded(5)]);
            } else {
                m_r3 = m_targetR3;
                m_spinning = false;
                m_fillRatio = m_targetFill;
                m_debtMode = m_targetDebt;
                m_jackpot = m_targetJackpot;
                m_status = m_targetStatus;
                m_pct = m_targetPct;
                m_autoWait = m_jackpot ? 2.4 : 1.7;
            }
        } else {
            m_autoWait -= dt;
            if (m_autoWait <= 0.0) {
                startPull(false);
            }
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double reelW = input.compact ? 26.0 : 42.0;
        const double reelH = input.compact ? 22.0 : 44.0;
        const double gap = 6.0;
        const double reelsTotalW = reelW * 3.0 + gap * 2.0;
        const double startX = rect.center().x() - reelsTotalW * 0.5 - 10.0;
        const double topY = input.compact ? rect.top() + 4.0 : rect.top() + 18.0;

        const std::array<QString, 3> vals = {{m_r1, m_r2, m_r3}};
        for (int i = 0; i < 3; ++i) {
            const QRectF r(startX + i * (reelW + gap), topY, reelW, reelH);
            p.save();
            p.setBrush(m_jackpot ? pal.yellow : pal.surface);
            p.setPen(QPen(pal.border, 1.8));
            p.drawRoundedRect(r, 4.0, 4.0);
            p.setFont(ui::monoFont(input.compact ? 9 : 15, true));
            p.setPen(m_jackpot ? QColor("#18181B") : (i == 2 ? pal.accent : pal.ink));
            p.drawText(r, Qt::AlignCenter, vals[i]);
            p.restore();
        }

        // Lever knob on right of reels
        const double lx = startX + reelsTotalW + 10.0;
        const double lyTop = topY + (m_spinning ? reelH * 0.65 : 4.0);
        p.save();
        p.setPen(QPen(pal.border, 2.5));
        p.drawLine(QPointF(lx, topY + reelH * 0.75), QPointF(lx + 4.0, lyTop));
        p.setBrush(pal.danger);
        p.setPen(QPen(pal.border, 1.5));
        p.drawEllipse(QPointF(lx + 4.0, lyTop), 5.0, 5.0);
        p.restore();

        // Result bar below
        const double barW = std::min(rect.width() - 28.0, 240.0);
        const double barH = input.compact ? 11.0 : 18.0;
        const QRectF bar(rect.center().x() - barW * 0.5,
                         topY + reelH + (input.compact ? 5.0 : 18.0), barW, barH);
        if (m_debtMode) {
            drawComicTrack(p, bar, 0.0, pal.danger, pal, 4.0);
            const double dw = bar.width() * clamp01(m_fillRatio);
            p.save();
            p.setBrush(pal.danger);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(QRectF(bar.right() - dw, bar.top() + 1.0, dw, bar.height() - 2.0), 3.0, 3.0);
            p.restore();
        } else {
            drawComicTrack(p, bar, m_fillRatio, m_jackpot ? pal.success : pal.accent, pal, 4.0);
        }

        if (!input.compact && m_jackpot) {
            drawComicStamp(p, QPointF(rect.center().x(), bar.bottom() + 20.0),
                           trFun("JACKPOT 100%!"), -3.0, 1.0, 1.0,
                           pal.yellow, QColor("#18181B"), QColor("#18181B"));
        }
    }
    bool onPointerPress(const QPointF&, const QRectF&) override { return onActionClick(); }
    QString actionLabel() const override { return trFun("Pull Lever"); }
    bool onActionClick() override {
        startPull(true);
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    void startPull(bool manual) {
        m_spinning = true;
        m_spinTimer = 0.0;
        m_jackpot = false;
        m_debtMode = false;
        m_status = trFun("Spinning reels...");

        struct Preset { const char* a; const char* b; const char* c; double fill; bool debt; bool win; const char* pct; const char* msg; };
        static const std::array<Preset, 5> kScript = {{
            {"9", "9", "×0", 0.0, false, false, "0%", QT_TRANSLATE_NOOP("FunProgress", "99 × 0 = 0%! Brutal!")},
            {"9", "8", "‰", 0.098, false, false, "9.8%", QT_TRANSLATE_NOOP("FunProgress", "98 per-mille = 9.8%...")},
            {"8", "8", "%", 0.88, false, false, "88%", QT_TRANSLATE_NOOP("FunProgress", "So close! 88%!")},
            {"4", "2", "-%", 0.42, true, false, "-42%", QT_TRANSLATE_NOOP("FunProgress", "In progress debt (-42%)!")},
            {"9", "9", "+1", 1.0, false, true, "100%!", QT_TRANSLATE_NOOP("FunProgress", "99 + 1 = 100% JACKPOT!")},
        }};

        int idx = 0;
        if (!manual) {
            idx = m_spinIndex % static_cast<int>(kScript.size());
            ++m_spinIndex;
        } else {
            ++m_pity;
            if (m_pity >= 5) {
                idx = 4;
                m_pity = 0;
            } else {
                idx = static_cast<int>(QRandomGenerator::global()->bounded(static_cast<quint32>(kScript.size())));
                if (idx == 4) m_pity = 0;
            }
        }
        const auto& p = kScript[idx];
        m_targetR1 = QString::fromUtf8(p.a);
        m_targetR2 = QString::fromUtf8(p.b);
        m_targetR3 = QString::fromUtf8(p.c);
        m_targetFill = p.fill;
        m_targetDebt = p.debt;
        m_targetJackpot = p.win;
        m_targetPct = QString::fromUtf8(p.pct);
        m_targetStatus = trFun(p.msg);
    }

    int m_spinIndex = 0;
    int m_pity = 0;
    bool m_spinning = false;
    double m_spinTimer = 0.0;
    double m_autoWait = 0.4;
    QString m_r1, m_r2, m_r3;
    QString m_targetR1, m_targetR2, m_targetR3, m_targetPct, m_targetStatus;
    double m_fillRatio = 0.0;
    double m_targetFill = 0.0;
    bool m_debtMode = false;
    bool m_targetDebt = false;
    bool m_jackpot = false;
    bool m_targetJackpot = false;
    QString m_status;
    QString m_pct;
};

} // namespace

std::unique_ptr<IFunProgressRenderer> createPhysicsFunRenderer(const QString& id)
{
    if (id == QLatin1String("balloon")) return std::make_unique<BalloonRenderer>();
    if (id == QLatin1String("boss")) return std::make_unique<BossRenderer>();
    if (id == QLatin1String("boil")) return std::make_unique<BoilRenderer>();
    if (id == QLatin1String("brickbreaker")) return std::make_unique<BrickBreakerRenderer>();
    if (id == QLatin1String("magnet")) return std::make_unique<MagnetRenderer>();
    if (id == QLatin1String("slot")) return std::make_unique<SlotRenderer>();
    return nullptr;
}

} // namespace ui::fun
