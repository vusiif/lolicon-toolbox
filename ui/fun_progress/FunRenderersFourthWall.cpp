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
// 03. hijack — Button Heist (Interactive)
// ============================================================================
class HijackRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("hijack"); }
    void reset() override {
        m_t = 0.0;
        m_pokeTimer = 0.0;
        m_status = trFun("Loading...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_pokeTimer > 0.0) m_pokeTimer = std::max(0.0, m_pokeTimer - dt);
        m_t = std::fmod(m_t + dt, 8.2);
        if (m_t < 1.3) {
            const int pct = static_cast<int>(std::lround(easeOutCubic(m_t / 1.3) * 38.0));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Loading...");
        } else if (m_t < 2.2) {
            m_pct = QStringLiteral("38%");
            m_status = trFun("Out of battery... That Replay button looks tasty");
        } else if (m_t < 3.4) {
            m_pct = QStringLiteral("38%");
            m_status = trFun("Reaching for the Replay button...");
        } else if (m_t < 4.7) {
            m_pct = QStringLiteral("38%");
            m_status = trFun("CLICK! Dragging Replay button into the bar!");
        } else if (m_t < 6.4) {
            const int pct = static_cast<int>(std::lround(lerp(38.0, 100.0, easeOutCubic(seg(4.7, 6.2, m_t)))));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Chomp chomp! Button digested into fuel!");
        } else if (m_t < 7.6) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Spitting the button back crooked...");
        } else {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Straightening up like nothing happened");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = rect.width() - (input.compact ? 24.0 : 44.0);
        const double trackH = input.compact ? 16.0 : 24.0;
        const QRectF track(rect.center().x() - trackW * 0.5,
                           rect.bottom() - (input.compact ? 22.0 : 44.0), trackW, trackH);

        // Mock Replay button slot at top-right
        const QRectF btnHome(rect.right() - (input.compact ? 58.0 : 76.0),
                             rect.top() + (input.compact ? 3.0 : 10.0),
                             input.compact ? 48.0 : 62.0, input.compact ? 16.0 : 24.0);

        double fill = 0.38;
        if (m_t < 1.3) fill = easeOutCubic(m_t / 1.3) * 0.38;
        else if (m_t < 4.7) fill = 0.38;
        else if (m_t < 6.4) fill = lerp(0.38, 1.0, easeOutCubic(seg(4.7, 6.2, m_t)));
        else fill = 1.0;

        // Track with chewing wobble
        double chewY = 0.0;
        if (m_t >= 4.7 && m_t < 6.0) chewY = std::sin((m_t - 4.7) * 32.0) * 2.5;
        const QRectF trk = track.translated(0.0, chewY);
        drawComicTrack(p, trk, fill, (fill >= 0.99) ? pal.success : pal.accent, pal, 4.0);

        // Ghost dashed slot once button is stolen
        const bool stolen = (m_t >= 3.3 && m_t < 7.3);
        if (stolen) {
            p.save();
            p.setPen(QPen(pal.inkMuted, 1.2, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(btnHome, 4.0, 4.0);
            if (!input.compact) {
                p.setFont(ui::monoFont(7, false));
                p.drawText(btnHome, Qt::AlignCenter, trFun("Empty"));
            }
            p.restore();
        }

        // Compute stolen button position + angle + scale
        QPointF btnCenter = btnHome.center();
        double btnAngle = 0.0;
        double btnScale = 1.0;
        bool drawBtn = true;
        const QPointF mouth(trk.left() + trk.width() * 0.42, trk.center().y());

        if (m_t >= 3.3 && m_t < 4.7) {
            const double u = easeInOutCubic(seg(3.3, 4.7, m_t));
            btnCenter = QPointF(lerp(btnHome.center().x(), mouth.x(), u),
                                lerp(btnHome.center().y(), mouth.y(), u) - std::sin(u * kPi) * 18.0);
            btnAngle = lerp(0.0, -35.0, u);
            btnScale = lerp(1.0, 0.72, u);
        } else if (m_t >= 4.7 && m_t < 6.4) {
            drawBtn = false; // Eaten!
        } else if (m_t >= 6.4 && m_t < 7.4) {
            const double u = easeOutBack(seg(6.4, 7.2, m_t));
            btnCenter = QPointF(lerp(mouth.x(), btnHome.center().x(), u),
                                lerp(mouth.y(), btnHome.center().y(), u) - std::sin(clamp01(u) * kPi) * 20.0);
            btnAngle = lerp(45.0, 11.0, clamp01(u));
        } else if (m_t >= 7.4) {
            const double u = easeOutCubic(seg(7.4, 8.1, m_t));
            btnAngle = lerp(11.0, 0.0, u);
        }

        // Cartoon arm reaching from track to button
        if (m_t >= 2.2 && m_t < 4.8) {
            const QPointF shoulder(trk.left() + trk.width() * 0.46, trk.top());
            QPointF hand;
            if (m_t < 3.3) {
                const double u = easeOutCubic(seg(2.2, 3.3, m_t));
                hand = QPointF(lerp(shoulder.x(), btnHome.center().x(), u),
                               lerp(shoulder.y(), btnHome.center().y(), u));
            } else {
                hand = btnCenter;
            }
            const QPointF ctrl((shoulder.x() + hand.x()) * 0.5 - 24.0,
                               std::min(shoulder.y(), hand.y()) - 18.0);
            QPainterPath arm;
            arm.moveTo(shoulder);
            arm.quadTo(ctrl, hand);
            p.save();
            p.setPen(QPen(pal.border, 7.0, Qt::SolidLine, Qt::RoundCap));
            p.drawPath(arm);
            p.setPen(QPen(Qt::white, 3.5, Qt::SolidLine, Qt::RoundCap));
            p.drawPath(arm);
            // Little round gloved hand
            p.setBrush(Qt::white);
            p.setPen(QPen(pal.border, 1.8));
            p.drawEllipse(hand, 5.5, 5.5);
            p.restore();
        }

        if (drawBtn) {
            p.save();
            p.translate(btnCenter);
            p.rotate(btnAngle);
            p.scale(btnScale, btnScale);
            const QRectF local(-btnHome.width() * 0.5, -btnHome.height() * 0.5, btnHome.width(), btnHome.height());
            p.setBrush(pal.surface);
            p.setPen(QPen(pal.border, 1.6));
            p.drawRoundedRect(local, 4.0, 4.0);
            p.setFont(ui::monoFont(input.compact ? 7 : 8, true));
            p.setPen(pal.ink);
            p.drawText(local, Qt::AlignCenter, trFun("Replay"));
            p.restore();
        }

        if (m_pokeTimer > 0.0) {
            drawComicBubble(p, QPointF(trk.center().x(), trk.top() - 16.0), trFun("Don't poke!"),
                            pal, pal.yellow, QColor("#18181B"));
        } else if (!input.compact && m_t >= 4.7 && m_t < 6.0) {
            drawComicBubble(p, QPointF(mouth.x(), trk.top() - 18.0), trFun("Chomp chomp!"),
                            pal, pal.yellow, QColor("#18181B"));
        }
    }
    bool onPointerPress(const QPointF&, const QRectF&) override {
        m_pokeTimer = 1.0;
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    double m_pokeTimer = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 14. scope — Scope Creep (Interactive)
// ============================================================================
class ScopeRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("scope"); }
    void reset() override {
        m_doneUnits = 0.0;
        m_addons = 0;
        m_shipped = false;
        m_endTimer = 0.0;
        m_lastNote.clear();
        m_status = trFun("v1.0 Original Spec");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_shipped) {
            m_endTimer += dt;
            if (m_endTimer > 2.2) reset();
            return;
        }
        const double totalUnits = 1.0 + m_addons * 0.34;
        m_doneUnits += dt * 0.44;
        const double ratio = m_doneUnits / totalUnits;

        if (ratio >= 0.94 && m_addons < 4) {
            addScopeItem();
        } else if (m_doneUnits >= totalUnits) {
            m_doneUnits = totalUnits;
            m_shipped = true;
            m_endTimer = 0.0;
            m_pct = QStringLiteral("100%");
            m_status = (m_addons >= 8) ? trFun("SPEC OVERLOAD! Project cancelled!")
                                       : trFun("Finally shipped v1.0_final_REAL_v%1!").arg(m_addons + 1);
            return;
        }

        const int pct = static_cast<int>(std::lround(clamp01(m_doneUnits / totalUnits) * 100.0));
        m_pct = QStringLiteral("%1%").arg(pct);
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double totalUnits = 1.0 + m_addons * 0.34;
        const double fillRatio = clamp01(m_doneUnits / totalUnits);
        const double maxW = rect.width() - (input.compact ? 24.0 : 44.0);
        const double curW = lerp(maxW * 0.56, maxW, clamp01(m_addons / 6.0));
        const double trackH = input.compact ? 16.0 : 24.0;
        const QRectF track(rect.left() + (input.compact ? 12.0 : 20.0),
                           rect.center().y() + (input.compact ? 4.0 : 8.0) - trackH * 0.5,
                           curW, trackH);

        // Filename header above track
        if (!input.compact) {
            p.save();
            p.setFont(ui::monoFont(8, true));
            p.setPen(pal.inkMuted);
            const QString fname = (m_addons == 0) ? trFun("Plan_v1.0.fig")
                                : (m_addons < 4) ? trFun("Plan_final_v%1.fig").arg(m_addons + 1)
                                : trFun("Plan_final_BossWantsAI_v%1.fig").arg(m_addons + 1);
            p.drawText(QRectF(track.left(), track.top() - 26.0, maxW, 18.0), Qt::AlignVCenter | Qt::AlignLeft, fname);
            p.restore();
        }

        drawComicTrack(p, track, fillRatio, m_shipped ? pal.success : pal.accent, pal, 4.0);

        // Segment dividers for added scope
        if (m_addons > 0) {
            p.save();
            p.setPen(QPen(pal.border, 1.4, Qt::DashLine));
            for (int i = 0; i < m_addons; ++i) {
                const double frac = (1.0 + i * 0.34) / totalUnits;
                const double x = track.left() + track.width() * frac;
                p.drawLine(QPointF(x, track.top()), QPointF(x, track.bottom()));
            }
            p.restore();
        }

        // Checkered finish flag at right end
        const double fx = track.right() + 3.0;
        const double fy = track.top() - 6.0;
        p.save();
        p.setPen(QPen(pal.border, 1.8));
        p.drawLine(QPointF(fx, track.bottom()), QPointF(fx, fy));
        p.setBrush(pal.ink);
        p.drawRect(QRectF(fx, fy, 9.0, 7.0));
        p.setBrush(pal.surface);
        p.setPen(Qt::NoPen);
        p.drawRect(QRectF(fx, fy, 4.5, 3.5));
        p.drawRect(QRectF(fx + 4.5, fy + 3.5, 4.5, 3.5));
        p.restore();

        if (!input.compact && !m_lastNote.isEmpty()) {
            drawComicStamp(p, QPointF(track.right() - 36.0, track.bottom() + 20.0),
                           m_lastNote, -4.0, 1.0, 1.0,
                           pal.yellow, QColor("#18181B"), QColor("#18181B"));
        }
    }
    QString actionLabel() const override { return trFun("+ Scope"); }
    bool onActionClick() override {
        if (m_shipped) {
            reset();
            return true;
        }
        addScopeItem();
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    void addScopeItem() {
        static const std::array<const char*, 8> kTags = {{
            QT_TRANSLATE_NOOP("FunProgress", "+Copy tweak"),
            QT_TRANSLATE_NOOP("FunProgress", "+Export CSV"),
            QT_TRANSLATE_NOOP("FunProgress", "+Legacy compat"),
            QT_TRANSLATE_NOOP("FunProgress", "+IM webhook"),
            QT_TRANSLATE_NOOP("FunProgress", "+AI powered"),
            QT_TRANSLATE_NOOP("FunProgress", "+One more pass"),
            QT_TRANSLATE_NOOP("FunProgress", "+Dashboard mode"),
            QT_TRANSLATE_NOOP("FunProgress", "+i18n support"),
        }};
        if (m_addons < 8) {
            m_lastNote = trFun(kTags[m_addons]);
            ++m_addons;
            m_status = trFun("Just one tiny addition: %1").arg(m_lastNote);
        }
    }
    double m_doneUnits = 0.0;
    int m_addons = 0;
    bool m_shipped = false;
    double m_endTimer = 0.0;
    QString m_lastNote;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 16. keepyuppy — Percentage Keepy-Uppy (Interactive)
// ============================================================================
class KeepyUppyRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("keepyuppy"); }
    void reset() override {
        m_phase = 0; // 0: charge, 1: juggle, 2: caught dizzy
        m_t = 0.0;
        m_bounces = 0;
        m_ballX = 0.72;
        m_ballY = 0.58;
        m_vx = 0.0;
        m_vy = 0.0;
        m_rot = 0.0;
        m_paddleX = 0.5;
        m_badgeText = QStringLiteral("88%");
        m_status = trFun("Charging up to 88%...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t += dt;
        if (m_phase == 0) {
            const double u = easeOutCubic(clamp01(m_t / 1.2));
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(u * 88.0)));
            m_badgeText = m_pct;
            if (m_t >= 1.35) {
                m_phase = 1;
                m_t = 0.0;
                m_ballX = 0.78;
                m_ballY = 0.62;
                m_vx = -0.38;
                m_vy = -1.25;
                m_bounces = 0;
                m_status = trFun("Kicked the % badge into orbit!");
            }
        } else if (m_phase == 1) {
            m_vy += 2.25 * dt;
            m_ballX += m_vx * dt;
            m_ballY += m_vy * dt;
            m_rot += 290.0 * dt;

            if (m_ballX < 0.10) { m_ballX = 0.10; m_vx = std::abs(m_vx); scrambleLabel(); }
            if (m_ballX > 0.90) { m_ballX = 0.90; m_vx = -std::abs(m_vx); scrambleLabel(); }
            if (m_ballY < 0.14) { m_ballY = 0.14; m_vy = std::abs(m_vy) * 0.85; scrambleLabel(); }

            m_paddleX = lerp(m_paddleX, clampRange(m_ballX, 0.18, 0.82), clamp01(dt * 8.0));

            if (m_ballY >= 0.78 && m_vy > 0.0) {
                ++m_bounces;
                if (m_bounces >= 4) {
                    m_phase = 2;
                    m_t = 0.0;
                    m_ballY = 0.72;
                    m_rot = 180.0;
                    m_badgeText = QStringLiteral("100%!");
                    m_pct = QStringLiteral("100%!");
                    m_status = trFun("Caught it upside-down! (Dizzy 100%)");
                } else {
                    m_ballY = 0.78;
                    m_vy = -1.18;
                    m_vx = clampRange((m_ballX - 0.5) * -0.9 + (m_bounces % 2 == 0 ? 0.35 : -0.35), -0.6, 0.6);
                    scrambleLabel();
                    m_status = trFun("Juggle #%1!").arg(m_bounces);
                }
            }
        } else {
            if (m_t > 1.8) reset();
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const QRectF arena = rect.adjusted(6.0, 4.0, -6.0, -4.0);
        p.save();
        p.setPen(QPen(pal.border, 1.2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(arena, 4.0, 4.0);
        p.restore();

        // Bottom paddle / track
        const double barW = arena.width() * (m_phase == 0 ? 0.70 : 0.30);
        const double barH = input.compact ? 11.0 : 16.0;
        const double barCx = (m_phase == 0) ? arena.center().x() : (arena.left() + arena.width() * m_paddleX);
        const QRectF bar(barCx - barW * 0.5, arena.top() + arena.height() * 0.82 - barH * 0.5, barW, barH);
        const double fill = (m_phase == 0) ? easeOutCubic(clamp01(m_t / 1.2)) * 0.88 : 1.0;
        drawComicTrack(p, bar, fill, (m_phase == 2) ? pal.success : pal.accent, pal, 4.0);

        // Flying % badge
        const QPointF pos = (m_phase == 0)
            ? QPointF(bar.right() + 22.0, bar.center().y())
            : QPointF(arena.left() + arena.width() * m_ballX, arena.top() + arena.height() * m_ballY);

        p.save();
        p.translate(pos);
        p.rotate(m_phase == 0 ? 0.0 : m_rot);
        const QRectF pill(-24.0, -11.0, 48.0, 22.0);
        p.setBrush((m_phase == 2) ? pal.success : pal.yellow);
        p.setPen(QPen(pal.border, 1.8));
        p.drawRoundedRect(pill, 6.0, 6.0);
        p.setFont(ui::monoFont(input.compact ? 7 : 9, true));
        p.setPen((m_phase == 2) ? pal.accentText : QColor("#18181B"));
        p.drawText(pill, Qt::AlignCenter, m_badgeText);
        p.restore();
    }
    bool onPointerPress(const QPointF&, const QRectF&) override {
        if (m_phase != 1) {
            m_phase = 1;
            m_bounces = 0;
        }
        m_vy = -1.28;
        m_vx = (m_ballX > 0.5) ? -0.42 : 0.42;
        scrambleLabel();
        m_status = trFun("Manual kick!");
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    void scrambleLabel() {
        static const std::array<const char*, 5> kVals = {{"88%", "104%", "NaN%", "404%", "??%"}};
        m_badgeText = QString::fromUtf8(kVals[m_scrambleIdx % kVals.size()]);
        ++m_scrambleIdx;
        m_pct = m_badgeText;
    }
    int m_phase = 0;
    double m_t = 0.0;
    int m_bounces = 0;
    int m_scrambleIdx = 0;
    double m_ballX = 0.72, m_ballY = 0.58;
    double m_vx = 0.0, m_vy = 0.0;
    double m_rot = 0.0;
    double m_paddleX = 0.5;
    QString m_badgeText;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 20. approval — Five-Dept Approval (Interactive)
// ============================================================================
class ApprovalRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("approval"); }
    void reset() override {
        m_pos = 0.0; // 0.0 .. 4.0 (5 stations)
        m_reversing = false;
        m_bossWait = 0.0;
        m_stampTimer = 0.0;
        m_status = trFun("Submitted to Product...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_stampTimer > 0.0) m_stampTimer = std::max(0.0, m_stampTimer - dt);

        if (!m_reversing) {
            if (m_pos < 4.0) {
                m_pos = std::min(4.0, m_pos + dt * 1.05);
                const int st = std::min(4, static_cast<int>(std::floor(m_pos)));
                static const std::array<const char*, 5> kDept = {{
                    QT_TRANSLATE_NOOP("FunProgress", "Product approved ✓"),
                    QT_TRANSLATE_NOOP("FunProgress", "Engineering approved ✓"),
                    QT_TRANSLATE_NOOP("FunProgress", "Design approved ✓"),
                    QT_TRANSLATE_NOOP("FunProgress", "Legal approved ✓"),
                    QT_TRANSLATE_NOOP("FunProgress", "Waiting on Boss..."),
                }};
                m_status = trFun(kDept[st]);
                m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround((m_pos / 4.0) * 95.0)));
            } else {
                m_bossWait += dt;
                if (m_bossWait < 0.85) {
                    m_status = trFun("Boss: Seen...");
                } else if (m_bossWait < 1.85) {
                    m_status = trFun("Boss is typing... (never sends)");
                } else {
                    triggerReject();
                }
            }
        } else {
            m_pos = std::max(0.0, m_pos - dt * 2.9);
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround((m_pos / 4.0) * 95.0)));
            if (m_pos <= 0.001) {
                m_reversing = false;
                m_bossWait = 0.0;
                m_status = trFun("Back to square one...");
            }
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const std::array<QString, 5> names = {{
            trFun("PM"), trFun("Dev"), trFun("UX"), trFun("Legal"), trFun("Boss")
        }};
        const double padX = input.compact ? 18.0 : 32.0;
        const double lineY = rect.center().y() + (input.compact ? 2.0 : 8.0);
        const double lineW = std::max(60.0, rect.width() - padX * 2.0);
        const double startX = rect.left() + padX;

        // Track line
        p.save();
        p.setPen(QPen(pal.trackBg, 6.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(startX, lineY), QPointF(startX + lineW, lineY));
        p.setPen(QPen(m_reversing ? pal.danger : pal.accent, 6.0, Qt::SolidLine, Qt::RoundCap));
        p.drawLine(QPointF(startX, lineY), QPointF(startX + lineW * (m_pos / 4.0), lineY));

        // 5 Station nodes
        const double nodeR = input.compact ? 7.0 : 11.0;
        for (int i = 0; i < 5; ++i) {
            const double x = startX + lineW * (static_cast<double>(i) / 4.0);
            const bool passed = (!m_reversing && m_pos >= i + 0.05) || (m_reversing && m_pos > i + 0.15);
            p.setBrush(passed ? pal.success : pal.surface);
            p.setPen(QPen(pal.border, 1.8));
            p.drawEllipse(QPointF(x, lineY), nodeR, nodeR);
            if (!input.compact) {
                p.setFont(ui::monoFont(7, true));
                p.setPen(pal.inkMuted);
                p.drawText(QRectF(x - 24.0, lineY + nodeR + 4.0, 48.0, 16.0), Qt::AlignCenter, names[i]);
            }
        }

        // Moving form puck
        const double px = startX + lineW * (m_pos / 4.0);
        p.setBrush(m_reversing ? pal.danger : pal.yellow);
        p.setPen(QPen(pal.border, 1.8));
        p.drawEllipse(QPointF(px, lineY - (input.compact ? 10.0 : 18.0)), input.compact ? 7.0 : 10.0, input.compact ? 7.0 : 10.0);
        p.setFont(ui::monoFont(input.compact ? 7 : 8, true));
        p.setPen(m_reversing ? Qt::white : QColor("#18181B"));
        p.drawText(QRectF(px - 10.0, lineY - (input.compact ? 17.0 : 28.0), 20.0, input.compact ? 14.0 : 20.0),
                   Qt::AlignCenter, m_reversing ? QStringLiteral("×") : QStringLiteral("✓"));
        p.restore();

        if (m_stampTimer > 0.0) {
            drawComicStamp(p, QPointF(rect.center().x(), rect.top() + (input.compact ? 14.0 : 28.0)),
                           trFun("REJECTED"), -7.0, 1.0, clamp01(m_stampTimer / 0.3),
                           pal.danger, Qt::white, pal.border);
        }
    }
    QString actionLabel() const override { return trFun("Urge Boss"); }
    bool onActionClick() override {
        if (!m_reversing && m_pos >= 3.8) {
            triggerReject();
        } else if (!m_reversing) {
            m_pos = std::min(4.0, m_pos + 1.1);
        }
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    void triggerReject() {
        m_reversing = true;
        m_stampTimer = 1.3;
        m_status = trFun("Boss rejected! Redo from scratch!");
    }
    double m_pos = 0.0;
    bool m_reversing = false;
    double m_bossWait = 0.0;
    double m_stampTimer = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 26. shrink — Track Shrink Cheat (Interactive Handle Drag)
// ============================================================================
class ShrinkRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("shrink"); }
    void reset() override {
        m_t = 0.0;
        m_manual = false;
        m_dragging = false;
        m_trackScale = 1.0;
        m_realFill = 0.26;
        m_status = trFun("Stuck crawling at 26%...");
        m_pct = QStringLiteral("26%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_manual) return;
        m_t = std::fmod(m_t + dt, 7.4);
        if (m_t < 1.6) {
            m_realFill = easeOutCubic(m_t / 1.6) * 0.26;
            m_trackScale = 1.0;
            m_status = trFun("Stuck crawling at 26%...");
        } else if (m_t < 3.4) {
            m_realFill = 0.26;
            m_trackScale = lerp(1.0, 0.26, easeInOutCubic(seg(1.9, 3.3, m_t)));
            m_status = trFun("Dragging finish line left...");
        } else if (m_t < 5.4) {
            m_realFill = 0.26;
            m_trackScale = 0.26;
            m_status = trFun("100% ✓ (Cropped 74% of track)");
        } else {
            m_realFill = 0.26;
            m_trackScale = lerp(0.26, 1.0, easeOutBack(seg(5.4, 6.8, m_t)));
            m_status = trFun("Oops! Caught cheating!");
        }
        const int claimed = static_cast<int>(std::lround((m_realFill / std::max(0.10, m_trackScale)) * 100.0));
        m_pct = QStringLiteral("%1%").arg(claimed);
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double fullW = rect.width() - (input.compact ? 26.0 : 48.0);
        const double trackH = input.compact ? 16.0 : 24.0;
        const double leftX = rect.left() + (input.compact ? 13.0 : 24.0);
        const double topY = rect.center().y() - trackH * 0.5;
        const QRectF ghost(leftX, topY, fullW, trackH);

        // Dashed ghost frame showing cropped area
        p.save();
        p.setPen(QPen(pal.inkMuted, 1.3, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(ghost, 4.0, 4.0);
        p.restore();

        // Actual (shrunk) track
        const double curW = std::max(28.0, fullW * clampRange(m_trackScale, 0.14, 1.0));
        const QRectF track(leftX, topY, curW, trackH);
        const double claimedRatio = m_realFill / std::max(0.14, m_trackScale);
        drawComicTrack(p, track, clamp01(claimedRatio),
                       (claimedRatio >= 0.98) ? pal.success : pal.accent, pal, 4.0);

        // Draggable right handle
        const QRectF handle(track.right() - 4.0, track.top() - 4.0, 8.0, track.height() + 8.0);
        p.save();
        p.setBrush(pal.yellow);
        p.setPen(QPen(pal.border, 1.6));
        p.drawRoundedRect(handle, 3.0, 3.0);
        p.restore();

        // Fake cursor dragging handle during autoplay
        if (!m_manual && m_t >= 1.6 && m_t < 5.6) {
            const QPointF tip(handle.center().x() + 2.0, handle.center().y() + 4.0);
            QPolygonF cursor;
            cursor << tip << QPointF(tip.x(), tip.y() + 14.0)
                   << QPointF(tip.x() + 4.0, tip.y() + 10.0)
                   << QPointF(tip.x() + 10.0, tip.y() + 10.0);
            p.save();
            p.setBrush(Qt::white);
            p.setPen(QPen(QColor("#18181B"), 1.5));
            p.drawPolygon(cursor);
            p.restore();
        }

        if (claimedRatio >= 0.98) {
            drawComicStamp(p, QPointF(ghost.center().x() + 24.0, ghost.center().y()),
                           QStringLiteral("100% ✓"), -6.0, 0.95, 1.0,
                           pal.yellow, QColor("#18181B"), QColor("#18181B"));
        }
    }
    bool onPointerPress(const QPointF& pos, const QRectF& rect) override {
        m_manual = true;
        m_dragging = true;
        return onPointerMove(pos, rect);
    }
    bool onPointerMove(const QPointF& pos, const QRectF& rect) override {
        if (!m_dragging || rect.width() <= 40.0) return false;
        const double fullW = rect.width() - 48.0;
        const double u = clampRange((pos.x() - (rect.left() + 24.0)) / std::max(40.0, fullW), 0.16, 1.0);
        m_trackScale = u;
        const int claimed = static_cast<int>(std::lround((m_realFill / m_trackScale) * 100.0));
        m_pct = QStringLiteral("%1%").arg(claimed);
        m_status = trFun("Manual resize: claimed %1% (real 26%)").arg(claimed);
        return true;
    }
    bool onPointerRelease(const QPointF&, const QRectF&) override {
        m_dragging = false;
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    bool m_manual = false;
    bool m_dragging = false;
    double m_trackScale = 1.0;
    double m_realFill = 0.26;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 29. coffee — Coffee Life-Support (Interactive)
// ============================================================================
class CoffeeRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("coffee"); }
    void reset() override {
        m_caffeine = 0.85;
        m_progress = 0.12;
        m_t = 0.0;
        m_sleepTimer = 0.0;
        m_status = trFun("Caffeinated and cruising!");
        m_pct = QStringLiteral("12%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t += dt;
        m_caffeine = std::max(0.0, m_caffeine - dt * 0.22);

        if (m_caffeine > 1.05) {
            m_progress += dt * 0.34;
            m_status = trFun("OVERCAFFEINATED JITTER MODE!");
        } else if (m_caffeine > 0.35) {
            m_progress += dt * 0.16;
            m_status = trFun("Caffeinated and cruising...");
        } else if (m_caffeine > 0.08) {
            m_progress += dt * 0.04;
            m_status = trFun("Running low on coffee...");
        } else {
            m_sleepTimer += dt;
            m_progress = std::max(0.05, m_progress - dt * 0.14);
            m_status = trFun("Zzz... Regressing! Need iced Americano!");
            if (m_sleepTimer > 2.2) {
                m_caffeine = 0.90;
                m_sleepTimer = 0.0;
            }
        }

        if (m_progress >= 1.0) {
            m_progress = 0.08;
            m_caffeine = 0.85;
        }
        m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(m_progress * 100.0)));
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double jitter = (m_caffeine > 1.05) ? std::sin(m_t * 55.0) * 2.5 : 0.0;
        const double cupW = input.compact ? 24.0 : 38.0;
        const double cupH = input.compact ? 26.0 : 48.0;
        const QRectF cup(rect.left() + (input.compact ? 10.0 : 18.0),
                         rect.center().y() - cupH * 0.5 + jitter, cupW, cupH);

        // Coffee cup with dynamic liquid level
        p.save();
        p.setBrush(pal.surface);
        p.setPen(QPen(pal.border, 1.8));
        p.drawRoundedRect(cup, 4.0, 4.0);
        // Handle
        p.setBrush(Qt::NoBrush);
        p.drawArc(QRectF(cup.right() - 4.0, cup.top() + cupH * 0.22, 10.0, cupH * 0.52), -90 * 16, 180 * 16);

        const double lvl = clamp01(m_caffeine);
        if (lvl > 0.02) {
            const double lh = (cupH - 4.0) * lvl;
            p.setPen(Qt::NoPen);
            p.setBrush(m_caffeine > 1.05 ? pal.purple : QColor("#78350F"));
            p.drawRoundedRect(QRectF(cup.left() + 2.0, cup.bottom() - 2.0 - lh, cup.width() - 4.0, lh), 2.0, 2.0);
        }
        // Steam wisps
        if (lvl > 0.35 && !input.compact) {
            p.setPen(QPen(pal.inkMuted, 1.4, Qt::SolidLine, Qt::RoundCap));
            for (int i = 0; i < 2; ++i) {
                const double sx = cup.left() + cupW * (0.35 + i * 0.3);
                const double wave = std::sin(m_t * 5.0 + i * 2.0) * 3.0;
                p.drawLine(QPointF(sx, cup.top() - 3.0), QPointF(sx + wave, cup.top() - 13.0));
            }
        }
        p.restore();

        // Main striped progress bar
        const double trackX = cup.right() + (input.compact ? 14.0 : 22.0);
        const double trackW = std::max(60.0, rect.right() - trackX - (input.compact ? 10.0 : 20.0));
        const double trackH = input.compact ? 16.0 : 24.0;
        const QRectF track(trackX, rect.center().y() - trackH * 0.5 + jitter, trackW, trackH);
        const QColor fillCol = (m_caffeine > 1.05) ? pal.purple
                             : (m_caffeine <= 0.08 ? pal.inkMuted : pal.accent);
        drawComicTrack(p, track, m_progress, fillCol, pal, 4.0);
        if (m_caffeine > 0.35) {
            drawDiagonalStripes(p, QRectF(track.left(), track.top(), track.width() * m_progress, track.height()),
                                QColor(255, 255, 255, 55), 14.0, 5.0, m_t * (m_caffeine > 1.05 ? 160.0 : 55.0));
        }

        // Sleeping Zzz when out of caffeine
        if (m_caffeine <= 0.08) {
            p.save();
            p.setFont(ui::monoFont(input.compact ? 8 : 11, true));
            p.setPen(pal.info);
            const double dy = std::fmod(m_t * 14.0, 16.0);
            p.drawText(QPointF(track.center().x(), track.top() - 4.0 - dy), QStringLiteral("Zzz"));
            p.restore();
        }
    }
    bool onPointerPress(const QPointF&, const QRectF&) override { return onActionClick(); }
    QString actionLabel() const override { return trFun("Iced Americano"); }
    bool onActionClick() override {
        m_caffeine = std::min(1.45, m_caffeine + 0.45);
        m_sleepTimer = 0.0;
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_caffeine = 0.85;
    double m_progress = 0.12;
    double m_t = 0.0;
    double m_sleepTimer = 0.0;
    QString m_status;
    QString m_pct;
};

} // namespace

std::unique_ptr<IFunProgressRenderer> createFourthWallFunRenderer(const QString& id)
{
    if (id == QLatin1String("hijack")) return std::make_unique<HijackRenderer>();
    if (id == QLatin1String("scope")) return std::make_unique<ScopeRenderer>();
    if (id == QLatin1String("keepyuppy")) return std::make_unique<KeepyUppyRenderer>();
    if (id == QLatin1String("approval")) return std::make_unique<ApprovalRenderer>();
    if (id == QLatin1String("shrink")) return std::make_unique<ShrinkRenderer>();
    if (id == QLatin1String("coffee")) return std::make_unique<CoffeeRenderer>();
    return nullptr;
}

} // namespace ui::fun
