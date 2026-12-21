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
// 05. shadow — Shadow Fuel
// ============================================================================
class ShadowRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("shadow"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Loading...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 8.2);
        if (m_t < 1.2) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(easeOutCubic(m_t / 1.2) * 30.0));
            m_status = trFun("Fuel running dry at 30%...");
        } else if (m_t < 2.6) {
            m_pct = QStringLiteral("30%");
            m_status = trFun("Peeling off the drop-shadow slab...");
        } else if (m_t < 4.5) {
            m_pct = QStringLiteral("30%");
            m_status = trFun("Stomping the shadow into fuel shards!");
        } else if (m_t < 6.4) {
            const int pct = static_cast<int>(std::lround(lerp(30.0, 100.0, easeOutCubic(seg(4.5, 6.2, m_t)))));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Burning shadow shards into progress!");
        } else {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Shadow requisitioned ✓");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = rect.width() - (input.compact ? 24.0 : 48.0);
        const double trackH = input.compact ? 16.0 : 24.0;
        const QRectF track(rect.center().x() - trackW * 0.5,
                           rect.center().y() + (input.compact ? 4.0 : 12.0) - trackH * 0.5,
                           trackW, trackH);

        double fill = 0.30;
        if (m_t < 1.2) fill = easeOutCubic(m_t / 1.2) * 0.30;
        else if (m_t < 4.5) fill = 0.30;
        else if (m_t < 6.4) fill = lerp(0.30, 1.0, easeOutCubic(seg(4.5, 6.2, m_t)));
        else fill = 1.0;

        // Shadow slab lifecycle: attached -> peeled above -> stomped -> shattered -> gone
        if (m_t < 4.6) {
            QRectF slab = track.translated(4.0, 4.0);
            double ang = 0.0;
            if (m_t >= 1.2 && m_t < 2.6) {
                const double u = easeInOutCubic(seg(1.2, 2.6, m_t));
                slab.translate(lerp(0.0, -4.0, u), lerp(0.0, input.compact ? -18.0 : -46.0, u));
                ang = std::sin(u * kPi) * -14.0;
            } else if (m_t >= 2.6) {
                const double stomp = std::abs(std::sin((m_t - 2.6) * 5.2)) * 10.0;
                slab.translate(-4.0, (input.compact ? -18.0 : -46.0) + stomp);
                ang = std::sin((m_t - 2.6) * 9.0) * 4.0;
            }
            p.save();
            p.translate(slab.center());
            p.rotate(ang);
            p.setPen(Qt::NoPen);
            p.setBrush(pal.shadow);
            p.drawRoundedRect(QRectF(-slab.width() * 0.5, -slab.height() * 0.5, slab.width(), slab.height()), 4.0, 4.0);
            p.restore();
        } else if (m_t < 6.0) {
            // 14 falling shadow shards raining into bar
            const double u = seg(4.6, 6.0, m_t);
            p.save();
            p.setBrush(pal.shadow);
            p.setPen(Qt::NoPen);
            for (int i = 0; i < 14; ++i) {
                const double x = track.left() + track.width() * ((i + 0.5) / 14.0);
                const double y = lerp(track.top() - (input.compact ? 16.0 : 42.0), track.center().y(),
                                      easeInCubic(clamp01(u * 1.4 - (i % 4) * 0.1)));
                p.drawRect(QRectF(x - 4.0, y - 3.0, 8.0, 6.0));
            }
            p.restore();
        }

        // Draw track without default shadow (we managed shadow explicitly!)
        FunProgressPalette noShadPal = pal;
        noShadPal.noShadow = true;
        drawComicTrack(p, track, fill, (fill >= 0.99) ? pal.success : pal.accent, noShadPal, 4.0);

        if (m_t >= 6.4) {
            drawComicStamp(p, QPointF(rect.center().x(), track.top() - (input.compact ? 10.0 : 24.0)),
                           trFun("SHADOW REQUISITIONED"), -4.0, 0.95, 1.0,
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
// 06. ring — Centrifugal Spinner (Interactive)
// ============================================================================
class RingRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("ring"); }
    void reset() override {
        m_t = 0.0;
        m_angle = 0.0;
        m_detached = false;
        m_arcX = 0.0; m_arcY = 0.0;
        m_vx = 0.0; m_vy = 0.0;
        m_spinRot = 0.0;
        m_restTime = 0.0;
        m_status = trFun("Spinning normally...");
        m_pct = QStringLiteral("60 RPM");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (!m_detached) {
            m_t += dt;
            const double omega = 180.0 + std::pow(m_t, 3.0) * 42.0; // deg/s
            m_angle = std::fmod(m_angle + omega * dt, 360.0);
            m_pct = QStringLiteral("%1 RPM").arg(static_cast<int>(omega / 6.0));
            if (m_t < 2.2) m_status = trFun("Spinning normally...");
            else if (m_t < 4.2) m_status = trFun("Accelerating dangerously fast!");
            else m_status = trFun("HOLD ON TO THE ARC!");
            if (m_t >= 4.8) {
                m_detached = true;
                m_arcX = 0.0;
                m_arcY = -0.25;
                m_vx = 1.15;
                m_vy = -0.85;
                m_spinRot = m_angle;
                m_restTime = 0.0;
                m_status = trFun("FLUNG OFF! Dizzy...");
                m_pct = QStringLiteral("0 RPM");
            }
        } else {
            m_restTime += dt;
            m_vy += 2.6 * dt;
            m_arcX += m_vx * dt;
            m_arcY += m_vy * dt;
            m_spinRot += m_vx * 260.0 * dt;
            if (m_arcX > 0.82) { m_arcX = 0.82; m_vx = -m_vx * 0.65; }
            if (m_arcX < -0.82) { m_arcX = -0.82; m_vx = -m_vx * 0.65; }
            if (m_arcY > 0.72) {
                m_arcY = 0.72;
                m_vy = -m_vy * 0.45;
                m_vx *= 0.78;
            }
            if (m_restTime > 2.8) reset();
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double r = input.compact ? std::min(rect.height() * 0.36, 17.0)
                                       : std::min(rect.height() * 0.30, 38.0);
        const double shake = (!m_detached && m_t > 2.8) ? (m_t - 2.8) * 1.6 : 0.0;
        const QPointF center(rect.center().x() + std::sin(m_t * 48.0) * shake,
                             rect.center().y() + std::cos(m_t * 41.0) * shake);

        p.save();
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(pal.trackBg, input.compact ? 4.5 : 7.5));
        p.drawEllipse(center, r, r);

        if (!m_detached) {
            p.setPen(QPen(pal.warning, input.compact ? 4.5 : 7.5, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(center.x() - r, center.y() - r, r * 2.0, r * 2.0),
                      static_cast<int>(-m_angle * 16.0), 100 * 16);
        } else {
            const QPointF pos(rect.center().x() + m_arcX * (rect.width() * 0.44),
                              rect.center().y() + m_arcY * (rect.height() * 0.44));
            p.translate(pos);
            p.rotate(m_spinRot);
            p.setPen(QPen(pal.danger, input.compact ? 4.5 : 7.5, Qt::SolidLine, Qt::RoundCap));
            p.drawArc(QRectF(-r * 0.6, -r * 0.6, r * 1.2, r * 1.2), 0, 100 * 16);
            p.resetTransform();
            if (!input.compact && m_restTime > 0.9) {
                drawComicBubble(p, QPointF(pos.x(), pos.y() - 22.0), trFun("Dizzy..."), pal,
                                pal.yellow, QColor("#18181B"));
            }
        }
        p.restore();
    }
    bool onPointerPress(const QPointF&, const QRectF&) override {
        if (m_detached) {
            reset();
            m_status = trFun("Snapped back!");
            return true;
        }
        return false;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    double m_angle = 0.0;
    bool m_detached = false;
    double m_arcX = 0.0, m_arcY = 0.0, m_vx = 0.0, m_vy = 0.0, m_spinRot = 0.0;
    double m_restTime = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 08. copypaste — Copy-Paste Assembly
// ============================================================================
class CopyPasteRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("copypaste"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Loading first 20%...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 8.0);
        if (m_t < 1.2) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(easeOutCubic(m_t / 1.2) * 20.0));
            m_status = trFun("Loading first 20%...");
        } else if (m_t < 2.2) {
            m_pct = QStringLiteral("20%");
            m_status = trFun("Ctrl+C (Copying 20% chunk)");
        } else if (m_t < 5.2) {
            const int pasted = 1 + std::min(4, static_cast<int>((m_t - 2.2) / 0.72) + 1);
            m_pct = QStringLiteral("%1%").arg(pasted * 20);
            static const std::array<const char*, 4> kMsgs = {{
                QT_TRANSLATE_NOOP("FunProgress", "Ctrl+V: Looks okay..."),
                QT_TRANSLATE_NOOP("FunProgress", "Ctrl+V: A bit crooked"),
                QT_TRANSLATE_NOOP("FunProgress", "Ctrl+V: Font glitched?!"),
                QT_TRANSLATE_NOOP("FunProgress", "Ctrl+V: Wait that's 20‰!"),
            }};
            m_status = trFun(kMsgs[std::clamp(pasted - 2, 0, 3)]);
        } else if (m_t < 6.8) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Paste Options ▾ -> Keep Text Only ✓");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Clearing clipboard...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double trackW = rect.width() - (input.compact ? 20.0 : 40.0);
        const double trackH = input.compact ? 18.0 : 28.0;
        const QRectF track(rect.center().x() - trackW * 0.5,
                           rect.center().y() + (input.compact ? 2.0 : 6.0) - trackH * 0.5,
                           trackW, trackH);

        p.save();
        p.setBrush(pal.trackBg);
        p.setPen(QPen(pal.border, 1.8));
        p.drawRoundedRect(track, 4.0, 4.0);

        const double slotW = track.width() / 5.0;
        const bool cleaned = (m_t >= 5.4 && m_t < 7.2);
        const int count = (m_t < 1.2) ? 1
                        : (m_t < 2.2) ? 1
                        : (m_t < 5.4) ? std::min(5, 2 + static_cast<int>((m_t - 2.2) / 0.72))
                        : (m_t < 7.2 ? 5 : 0);

        static const std::array<const char*, 5> kLabels = {{"20%", "20%", "2O%", "２０％", "20‰"}};
        static const std::array<double, 5> kTilt = {{0.0, -3.0, 5.5, -7.0, 8.5}};
        const double firstFrac = (m_t < 1.2) ? easeOutCubic(m_t / 1.2) : 1.0;

        for (int i = 0; i < count; ++i) {
            const double w = (i == 0) ? slotW * firstFrac : slotW;
            const QRectF segR(track.left() + i * slotW + 1.5, track.top() + 1.5, std::max(2.0, w - 3.0), track.height() - 3.0);
            p.save();
            if (!cleaned && i > 0) {
                p.translate(segR.center());
                p.rotate(kTilt[i]);
                p.translate(-segR.center());
            }
            p.setBrush(cleaned ? pal.success : (i == 4 ? pal.warning : pal.accent));
            p.setPen(QPen(pal.border, 1.2));
            p.drawRoundedRect(segR, 2.0, 2.0);
            if (!input.compact && w > 24.0) {
                p.setFont(ui::monoFont(7, true));
                p.setPen(pal.accentText);
                p.drawText(segR, Qt::AlignCenter, cleaned ? QStringLiteral("20%") : QString::fromUtf8(kLabels[i]));
            }
            p.restore();
        }

        // Selection marquee on slot 0 during Ctrl+C
        if (m_t >= 1.2 && m_t < 2.2) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(pal.warning, 2.0, Qt::DashLine));
            p.drawRect(QRectF(track.left() - 2.0, track.top() - 2.0, slotW + 4.0, track.height() + 4.0));
        }

        if (!input.compact) {
            if (m_t >= 1.4 && m_t < 2.2) {
                drawComicStamp(p, QPointF(track.left() + slotW * 0.5, track.top() - 22.0),
                               QStringLiteral("Ctrl+C"), -4.0, 0.95, 1.0, pal.ink, pal.surface, pal.border);
            } else if (m_t >= 2.2 && m_t < 5.2) {
                drawComicStamp(p, QPointF(track.left() + (count - 0.5) * slotW, track.top() - 22.0),
                               QStringLiteral("Ctrl+V"), 3.0, 0.95, 1.0, pal.yellow, QColor("#18181B"), QColor("#18181B"));
            } else if (cleaned) {
                drawComicStamp(p, QPointF(rect.center().x(), track.top() - 22.0),
                               trFun("Keep Text Only ✓"), 0.0, 0.95, 1.0, pal.success, pal.accentText, pal.border);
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

// ============================================================================
// 10. cssload — Self-Loading Stylesheet
// ============================================================================
class CssLoadRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("cssload"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Unstyled HTML [####........]");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 8.0);
        if (m_t < 5.2) {
            const double r = easeInOutCubic(m_t / 5.2);
            const int pct = static_cast<int>(std::lround(r * 100.0));
            m_pct = QStringLiteral("%1%").arg(pct);
            if (pct < 14) m_status = trFun("No CSS loaded yet...");
            else if (pct < 30) m_status = trFun("Loaded typography.css");
            else if (pct < 52) m_status = trFun("Loaded palette.css & layout.css");
            else if (pct < 76) m_status = trFun("Loaded track.css");
            else m_status = trFun("Loaded radius.css & shadow.css");
        } else if (m_t < 7.2) {
            m_pct = QStringLiteral("404!");
            m_status = trFun("404 Not Found: border.css! Borders fell off!");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Reloading stylesheets...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double ratio = (m_t < 5.2) ? easeInOutCubic(m_t / 5.2) : 1.0;
        const bool hasFont = ratio >= 0.14;
        const bool hasColor = ratio >= 0.30;
        const bool hasTrack = ratio >= 0.62;
        const bool hasRound = ratio >= 0.76;
        const bool crashed = (m_t >= 5.2 && m_t < 7.4);

        const QRectF card = rect.adjusted(10.0, 6.0, -10.0, -6.0);
        const double rad = hasRound ? 8.0 : 0.0;

        p.save();
        p.setBrush(hasColor ? pal.surface : Qt::white);
        p.setPen(Qt::NoPen);
        p.drawRoundedRect(card, rad, rad);

        // Inner progress bar or ASCII fallback
        const QRectF bar(card.left() + 14.0, card.center().y() - (input.compact ? 8.0 : 11.0),
                         card.width() - 28.0, input.compact ? 16.0 : 22.0);
        if (!hasTrack) {
            QFont f(hasFont ? QStringLiteral("Consolas") : QStringLiteral("Times New Roman"),
                    input.compact ? 8 : 10);
            p.setFont(f);
            p.setPen(hasColor ? pal.ink : QColor("#0000EE"));
            const int hashes = static_cast<int>(ratio * 16.0);
            const QString ascii = QStringLiteral("[%1%2] %3%")
                .arg(QString(hashes, QLatin1Char('#')),
                     QString(16 - hashes, QLatin1Char('.')),
                     QString::number(static_cast<int>(ratio * 100)));
            p.drawText(bar, Qt::AlignCenter, ascii);
        } else {
            p.setBrush(pal.trackBg);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(bar, rad * 0.5, rad * 0.5);
            p.setBrush(pal.accent);
            p.drawRoundedRect(QRectF(bar.left(), bar.top(), bar.width() * ratio, bar.height()), rad * 0.5, rad * 0.5);
        }

        // 4 border edges that detach and fall when border.css 404s!
        const double fallT = crashed ? seg(5.3, 6.9, m_t) : 0.0;
        const double drop = easeInCubic(fallT) * (rect.height() * 0.65);
        p.setPen(QPen(hasColor ? pal.border : Qt::black, 2.0));
        // Top, Bottom, Left, Right
        auto drawEdge = [&](QPointF a, QPointF b, double dy, double rotDeg) {
            p.save();
            const QPointF mid((a.x() + b.x()) * 0.5, (a.y() + b.y()) * 0.5 + dy);
            p.translate(mid);
            p.rotate(rotDeg);
            p.drawLine(QPointF(a.x() - (a.x() + b.x()) * 0.5, a.y() - (a.y() + b.y()) * 0.5),
                       QPointF(b.x() - (a.x() + b.x()) * 0.5, b.y() - (a.y() + b.y()) * 0.5));
            p.restore();
        };
        drawEdge(card.topLeft(), card.topRight(), drop * 0.9, fallT * 18.0);
        drawEdge(card.bottomLeft(), card.bottomRight(), drop * 1.1, -fallT * 14.0);
        drawEdge(card.topLeft(), card.bottomLeft(), drop * 1.0, -fallT * 26.0);
        drawEdge(card.topRight(), card.bottomRight(), drop * 1.0, fallT * 24.0);

        if (crashed) {
            drawComicStamp(p, card.center(), QStringLiteral("404 border.css"), -6.0, 1.0, 1.0,
                           pal.danger, Qt::white, QColor("#18181B"));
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
// 13. carry1 — Dropped Carry Digit (Interactive)
// ============================================================================
class Carry1Renderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("carry1"); }
    void reset() override {
        m_t = 0.0;
        m_reattached = false;
        m_reattachT = 0.0;
        m_status = trFun("Counting up to 99%...");
        m_pct = QStringLiteral("00%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_reattached) {
            m_reattachT += dt;
            m_pct = QStringLiteral("100%");
            m_status = trFun("Carry '1' reattached! 100%!");
            if (m_reattachT > 1.8) reset();
            return;
        }
        m_t = std::fmod(m_t + dt, 7.6);
        if (m_t < 2.2) {
            const int v = static_cast<int>(easeOutCubic(m_t / 2.2) * 99.0);
            m_pct = QStringLiteral("%1%").arg(v, 2, 10, QLatin1Char('0'));
            m_status = trFun("Counting up to 99%...");
        } else if (m_t < 2.7) {
            m_pct = QStringLiteral("99%");
            m_status = trFun("Carrying over to 100%...");
        } else if (m_t < 5.6) {
            m_pct = QStringLiteral("00%");
            m_status = trFun("Oops! The '1' fell right off!");
        } else {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Tossed the '1' back into place!");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const int fontSize = input.compact ? 20 : 42;
        QFont f = ui::monoFont(fontSize, true);
        p.save();
        p.setFont(f);

        const QString tail = (m_t < 2.7 && !m_reattached)
            ? QStringLiteral("%1%").arg(static_cast<int>(easeOutCubic(clamp01(m_t / 2.2)) * 99.0), 2, 10, QLatin1Char('0'))
            : QStringLiteral("00%");
        const double shake = (!m_reattached && m_t >= 2.2 && m_t < 2.7) ? std::sin(m_t * 50.0) * 3.0 : 0.0;
        const QPointF center = rect.center() + QPointF(14.0 + shake, 0.0);

        p.setPen((m_reattached || m_t >= 6.4) ? pal.success : pal.ink);
        p.drawText(QRectF(center.x() - 60.0, center.y() - 32.0, 140.0, 64.0), Qt::AlignCenter, tail);

        // The hundreds '1' digit
        const QPointF home(center.x() - (input.compact ? 38.0 : 66.0), center.y());
        if (m_reattached || m_t >= 2.7) {
            QPointF pos = home;
            double rot = 0.0;
            if (!m_reattached && m_t < 5.6) {
                const double u = seg(2.7, 4.2, m_t);
                const double dropY = rect.bottom() - (input.compact ? 12.0 : 22.0);
                pos = QPointF(lerp(home.x(), home.x() - (input.compact ? 26.0 : 54.0), easeOutCubic(u)),
                              lerp(home.y(), dropY, easeInCubic(u)));
                rot = lerp(0.0, -86.0, easeOutCubic(u));
            } else if (!m_reattached && m_t < 6.4) {
                const double u = easeOutBack(seg(5.6, 6.4, m_t));
                const double dropY = rect.bottom() - (input.compact ? 12.0 : 22.0);
                pos = QPointF(lerp(home.x() - (input.compact ? 26.0 : 54.0), home.x(), u),
                              lerp(dropY, home.y(), u) - std::sin(clamp01(u) * kPi) * 26.0);
                rot = lerp(-86.0, 0.0, clamp01(u));
            }
            p.save();
            p.translate(pos);
            p.rotate(rot);
            p.setPen((m_reattached || m_t >= 6.4) ? pal.success : pal.danger);
            p.drawText(QRectF(-20.0, -30.0, 40.0, 60.0), Qt::AlignCenter, QStringLiteral("1"));
            p.restore();
        }
        p.restore();
    }
    bool onPointerPress(const QPointF&, const QRectF&) override {
        if (m_t >= 2.7 && !m_reattached) {
            m_reattached = true;
            m_reattachT = 0.0;
            return true;
        }
        return false;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    bool m_reattached = false;
    double m_reattachT = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 15. letters — Title Harvest
// ============================================================================
class LettersRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("letters"); }
    void reset() override {
        m_t = 0.0;
        m_status = trFun("Harvesting letters from title...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.6);
        const int landed = std::clamp(static_cast<int>((m_t - 0.5) / 0.72), 0, 7);
        if (m_t < 5.6) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(std::lround(landed * 100.0 / 7.0)));
            m_status = trFun("Letters jumping into progress track (%1/7)...").arg(landed);
        } else if (m_t < 6.8) {
            m_pct = QStringLiteral("100%");
            m_status = trFun("Title harvested into progress!");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Returning letters to title...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        static const QString kWord = QStringLiteral("LOADING");
        const double cellW = std::min((rect.width() - 32.0) / 7.0, input.compact ? 22.0 : 32.0);
        const double totalW = cellW * 7.0;
        const double startX = rect.center().x() - totalW * 0.5;
        const double titleY = rect.top() + (input.compact ? 11.0 : 32.0);
        const double trackY = rect.bottom() - (input.compact ? 16.0 : 38.0);
        const double cellH = input.compact ? 16.0 : 28.0;

        // Track cells
        const QRectF track(startX, trackY - cellH * 0.5, totalW, cellH);
        p.save();
        p.setBrush(pal.trackBg);
        p.setPen(QPen(pal.border, 1.8));
        p.drawRoundedRect(track, 4.0, 4.0);

        // Dashed empty title ghost once harvested
        if (m_t >= 5.2 && m_t < 7.0) {
            p.setPen(QPen(pal.inkMuted, 1.2, Qt::DashLine));
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(QRectF(startX, titleY - 10.0, totalW, 20.0), 3.0, 3.0);
        }

        // Order in which letters leap
        static const std::array<int, 7> kOrder = {{2, 5, 0, 4, 1, 6, 3}};
        p.setFont(ui::monoFont(input.compact ? 8 : 11, true));

        for (int step = 0; step < 7; ++step) {
            const int letterIdx = kOrder[step];
            const double launchT = 0.4 + step * 0.65;
            const double landT = launchT + 0.55;
            const QPointF home(startX + (letterIdx + 0.5) * cellW, titleY);
            const QPointF dest(startX + (step + 0.5) * cellW, trackY);

            QPointF pos = home;
            bool inTrack = false;
            bool jumping = false;
            if (m_t >= 6.8) {
                const double backU = easeInOutCubic(seg(6.8, 7.6, m_t));
                pos = QPointF(lerp(dest.x(), home.x(), backU), lerp(dest.y(), home.y(), backU));
            } else if (m_t >= landT) {
                pos = dest;
                inTrack = true;
            } else if (m_t >= launchT) {
                const double u = seg(launchT, landT, m_t);
                pos = QPointF(lerp(home.x(), dest.x(), u),
                              lerp(home.y(), dest.y(), u) - std::sin(u * kPi) * (input.compact ? 10.0 : 28.0));
                jumping = true;
            }

            if (inTrack) {
                const QRectF tile(dest.x() - cellW * 0.5 + 1.5, trackY - cellH * 0.5 + 1.5, cellW - 3.0, cellH - 3.0);
                p.setBrush(m_t >= 5.6 ? pal.success : pal.accent);
                p.setPen(QPen(pal.border, 1.2));
                p.drawRoundedRect(tile, 2.0, 2.0);
                p.setPen(pal.accentText);
                p.drawText(tile, Qt::AlignCenter, kWord.mid(letterIdx, 1));
            } else {
                p.setPen(pal.ink);
                p.drawText(QRectF(pos.x() - 10.0, pos.y() - 10.0, 20.0, 20.0),
                           Qt::AlignCenter, kWord.mid(letterIdx, 1));
                if (jumping) {
                    // Tiny kicking legs!
                    p.setPen(QPen(pal.ink, 1.4));
                    p.drawLine(QPointF(pos.x() - 2.0, pos.y() + 6.0), QPointF(pos.x() - 5.0, pos.y() + 11.0));
                    p.drawLine(QPointF(pos.x() + 2.0, pos.y() + 6.0), QPointF(pos.x() + 5.0, pos.y() + 11.0));
                }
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

// ============================================================================
// 17. typing — Manual Block Typing
// ============================================================================
class TypingRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("typing"); }
    void reset() override {
        m_stepTimer = 0.0;
        m_stepIdx = 0;
        m_cells.clear();
        m_activeKey = 0; // 0 none, 1 block, 2 bksp, 3 enter
        m_keyFlash = 0.0;
        m_done = false;
        m_status = trFun("Typing progress blocks by hand...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        if (m_keyFlash > 0.0) m_keyFlash = std::max(0.0, m_keyFlash - dt * 6.0);
        m_stepTimer += dt;

        // Script: '+' types good block, 'x' types typo, '<' backspaces, 'E' hits Enter
        static const QString kScript = QStringLiteral("+++++x<++++a<+++++0<++++++E");
        const double interval = m_done ? 1.8 : 0.19;
        if (m_stepTimer < interval) return;
        m_stepTimer = 0.0;

        if (m_done) {
            reset();
            return;
        }

        if (m_stepIdx < kScript.size()) {
            const QChar ch = kScript.at(m_stepIdx++);
            if (ch == QLatin1Char('+')) {
                if (m_cells.size() < 20) m_cells.push_back({QStringLiteral("▓"), false});
                m_activeKey = 1; m_keyFlash = 1.0;
                m_status = trFun("Typing block...");
            } else if (ch == QLatin1Char('<')) {
                if (!m_cells.empty()) m_cells.pop_back();
                m_activeKey = 2; m_keyFlash = 1.0;
                m_status = trFun("Oops! Hitting Backspace...");
            } else if (ch == QLatin1Char('E')) {
                while (m_cells.size() < 20) m_cells.push_back({QStringLiteral("▓"), false});
                m_activeKey = 3; m_keyFlash = 1.0;
                m_done = true;
                m_status = trFun("Pressed Enter! Submitted 100% ✓");
            } else {
                if (m_cells.size() < 20) m_cells.push_back({QString(ch), true});
                m_activeKey = 1; m_keyFlash = 1.0;
                m_status = trFun("Typo '%1'! Fixing...").arg(ch);
            }
        }
        int good = 0;
        for (const auto& c : m_cells) if (!c.typo) ++good;
        m_pct = QStringLiteral("%1%").arg(std::min(100, good * 5));
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double fieldW = rect.width() - (input.compact ? 18.0 : 36.0);
        const double fieldH = input.compact ? 22.0 : 32.0;
        const QRectF field(rect.center().x() - fieldW * 0.5,
                           input.compact ? rect.center().y() - fieldH * 0.5 : rect.top() + 26.0,
                           fieldW, fieldH);

        p.save();
        p.setBrush(pal.surface);
        p.setPen(QPen(m_done ? pal.success : pal.border, 1.8));
        p.drawRoundedRect(field, 4.0, 4.0);

        const double cellW = (field.width() - 12.0) / 20.0;
        p.setFont(ui::monoFont(input.compact ? 8 : 11, true));
        for (size_t i = 0; i < m_cells.size(); ++i) {
            const QRectF cr(field.left() + 6.0 + static_cast<double>(i) * cellW, field.top() + 2.0,
                            cellW, field.height() - 4.0);
            p.setPen(m_cells[i].typo ? pal.danger : (m_done ? pal.success : pal.accent));
            p.drawText(cr, Qt::AlignCenter, m_cells[i].ch);
            if (m_cells[i].typo) {
                p.setPen(QPen(pal.danger, 1.5, Qt::DotLine));
                p.drawLine(QPointF(cr.left(), cr.bottom() - 2.0), QPointF(cr.right(), cr.bottom() - 2.0));
            }
        }

        // Caret
        if (!m_done) {
            const double cx = field.left() + 6.0 + static_cast<double>(m_cells.size()) * cellW + 1.0;
            p.setPen(QPen(pal.ink, 1.8));
            p.drawLine(QPointF(cx, field.top() + 5.0), QPointF(cx, field.bottom() - 5.0));
        }

        // 3 Keycaps below in stage mode
        if (!input.compact) {
            const std::array<QString, 3> keys = {{QStringLiteral("▓"), QStringLiteral("⌫"), QStringLiteral("Enter")}};
            const std::array<double, 3> widths = {{42.0, 46.0, 62.0}};
            const double totalKW = widths[0] + widths[1] + widths[2] + 16.0;
            double kx = rect.center().x() - totalKW * 0.5;
            const double ky = field.bottom() + 22.0;
            p.setFont(ui::monoFont(9, true));
            for (int i = 0; i < 3; ++i) {
                const bool pressed = (m_activeKey == i + 1 && m_keyFlash > 0.1);
                const QRectF kr(kx, ky + (pressed ? 2.5 : 0.0), widths[i], 28.0);
                if (!pressed && !pal.noShadow) {
                    p.setBrush(pal.shadow);
                    p.setPen(Qt::NoPen);
                    p.drawRoundedRect(kr.translated(0.0, 3.0), 5.0, 5.0);
                }
                p.setBrush(pressed ? pal.accent : pal.surfaceAlt);
                p.setPen(QPen(pal.border, 1.5));
                p.drawRoundedRect(kr, 5.0, 5.0);
                p.setPen(pressed ? pal.accentText : pal.ink);
                p.drawText(kr, Qt::AlignCenter, keys[i]);
                kx += widths[i] + 8.0;
            }
        }
        p.restore();
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    struct Cell { QString ch; bool typo; };
    double m_stepTimer = 0.0;
    int m_stepIdx = 0;
    std::vector<Cell> m_cells;
    int m_activeKey = 0;
    double m_keyFlash = 0.0;
    bool m_done = false;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 19. layers3d — Exploded 3D Layers (Interactive Orbit Drag)
// ============================================================================
class Layers3DRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("layers3d"); }
    void reset() override {
        m_t = 0.0;
        m_dragging = false;
        m_userYaw = 0.0;
        m_userPitch = 0.0;
        m_status = trFun("Loading 2D progress bar...");
        m_pct = QStringLiteral("0%");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.2);
        if (m_t < 1.2) {
            m_pct = QStringLiteral("%1%").arg(static_cast<int>(easeOutCubic(m_t / 1.2) * 26.0));
            m_status = trFun("Loading flat bar...");
        } else if (m_t < 4.4) {
            const int pct = static_cast<int>(lerp(26.0, 100.0, easeInOutCubic(seg(1.2, 4.4, m_t))));
            m_pct = QStringLiteral("%1%").arg(pct);
            m_status = trFun("Exploding Z-index layers...");
        } else if (m_t < 6.2) {
            m_pct = QStringLiteral("9999px");
            m_status = trFun("L1 fill layer escaped right! (fill.x = 9999px)");
        } else {
            m_pct = QStringLiteral("0%");
            m_status = trFun("Reassembling Z-stack...");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double explode = (m_t < 1.2) ? 0.0
                             : (m_t < 6.2) ? easeOutCubic(seg(1.2, 2.8, m_t))
                             : (1.0 - easeInCubic(seg(6.2, 7.2, m_t)));
        const double fill = (m_t < 1.2) ? easeOutCubic(m_t / 1.2) * 0.26
                          : (m_t < 4.4) ? lerp(0.26, 1.0, easeInOutCubic(seg(1.2, 4.4, m_t)))
                          : 1.0;
        const double escapeX = (m_t >= 4.4 && m_t < 6.2)
            ? easeInCubic(seg(4.6, 5.8, m_t)) * rect.width() * 0.85 : 0.0;

        const double barW = std::min(rect.width() * 0.54, 180.0);
        const double barH = input.compact ? 14.0 : 22.0;
        const double dx = explode * (input.compact ? 14.0 : 26.0) + m_userYaw * 0.4;
        const double dy = explode * (input.compact ? 9.0 : 22.0) + m_userPitch * 0.4;

        auto drawShearedRect = [&](const QPointF& offset, const QColor& fillC, const QColor& borderC,
                                   double wRatio, const QString& tag) {
            p.save();
            p.translate(rect.center() + offset);
            QTransform skew;
            skew.shear(-0.22 * explode, 0.08 * explode);
            p.setTransform(skew, true);
            const QRectF r(-barW * 0.5, -barH * 0.5, barW * wRatio, barH);
            p.setBrush(fillC);
            p.setPen(QPen(borderC, 1.6));
            p.drawRoundedRect(r, 4.0, 4.0);
            if (!input.compact && explode > 0.35 && !tag.isEmpty()) {
                p.setFont(ui::monoFont(7, true));
                p.setPen(pal.inkMuted);
                p.drawText(QPointF(r.right() + 6.0, 4.0), tag);
            }
            p.restore();
        };

        // L0: Track (back)
        drawShearedRect(QPointF(-dx, dy), pal.trackBg, pal.border, 1.0, QStringLiteral("L0 track"));
        // L1: Fill (middle, shoots off right at 100%)
        drawShearedRect(QPointF(escapeX, 0.0), pal.accent, pal.border, clamp01(fill), QStringLiteral("L1 fill"));
        // L2: Label overlay (front)
        QColor glass = pal.surface;
        glass.setAlpha(180);
        drawShearedRect(QPointF(dx, -dy), glass, pal.purple, 0.45, QStringLiteral("L2 label"));

        if (m_t >= 4.9 && m_t < 6.2) {
            drawComicStamp(p, QPointF(rect.center().x(), rect.bottom() - (input.compact ? 12.0 : 20.0)),
                           QStringLiteral("fill.x = 9999px"), -4.0, 0.9, 1.0,
                           pal.yellow, QColor("#18181B"), QColor("#18181B"));
        }
    }
    bool onPointerPress(const QPointF& pos, const QRectF&) override {
        m_dragging = true;
        m_dragStart = pos;
        return true;
    }
    bool onPointerMove(const QPointF& pos, const QRectF&) override {
        if (!m_dragging) return false;
        m_userYaw = clampRange((pos.x() - m_dragStart.x()) * 0.5, -45.0, 45.0);
        m_userPitch = clampRange((pos.y() - m_dragStart.y()) * 0.5, -35.0, 35.0);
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
    bool m_dragging = false;
    QPointF m_dragStart;
    double m_userYaw = 0.0;
    double m_userPitch = 0.0;
    QString m_status;
    QString m_pct;
};

// ============================================================================
// 21. dots — Sleepy Bouncing Dots (Interactive)
// ============================================================================
class DotsRenderer final : public IFunProgressRenderer {
public:
    QString id() const override { return QStringLiteral("dots"); }
    void reset() override {
        m_t = 0.0;
        m_pokeBounce.fill(0.0);
        m_status = trFun("Three dots bouncing in sync (3/3)");
        m_pct = QStringLiteral("3/3");
    }
    void tick(double dt, const FunProgressInput&) override {
        m_t = std::fmod(m_t + dt, 7.8);
        for (double& b : m_pokeBounce) b = std::max(0.0, b - dt * 3.5);

        if (m_t < 2.2) {
            m_pct = QStringLiteral("3/3");
            m_status = trFun("Three dots bouncing in sync...");
        } else if (m_t < 3.8) {
            m_pct = QStringLiteral("2/3");
            m_status = trFun("Dot #3 fell asleep mid-loading! (zZZ)");
        } else if (m_t < 4.5) {
            m_pct = QStringLiteral("2/3");
            m_status = trFun("Dot #2 headbutts sleepy Dot #3!");
        } else if (m_t < 6.4) {
            m_pct = QStringLiteral("2/3");
            m_status = trFun("Continuing with 2 dots...");
        } else {
            m_pct = QStringLiteral("3/3");
            m_status = trFun("Dot #3 rolled back in!");
        }
    }
    void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
               const FunProgressInput& input) override {
        const double r = input.compact ? 8.5 : 15.0;
        const double gap = input.compact ? 26.0 : 48.0;
        const double baseY = rect.center().y() + (input.compact ? 5.0 : 12.0);
        const double bounceH = input.compact ? 11.0 : 24.0;

        auto drawDot = [&](QPointF pos, const QColor& col, bool sleeping, bool angry) {
            p.save();
            p.setBrush(col);
            p.setPen(QPen(pal.border, 1.8));
            p.drawEllipse(pos, r, r);
            // Expressive eyes
            p.setPen(QPen(Qt::white, 1.8, Qt::SolidLine, Qt::RoundCap));
            if (sleeping) {
                p.drawLine(QPointF(pos.x() - r * 0.45, pos.y()), QPointF(pos.x() - r * 0.12, pos.y()));
                p.drawLine(QPointF(pos.x() + r * 0.12, pos.y()), QPointF(pos.x() + r * 0.45, pos.y()));
            } else {
                p.setBrush(Qt::white);
                p.setPen(Qt::NoPen);
                p.drawEllipse(QPointF(pos.x() - r * 0.28, pos.y() - r * 0.1), r * 0.18, r * 0.18);
                p.drawEllipse(QPointF(pos.x() + r * 0.28, pos.y() - r * 0.1), r * 0.18, r * 0.18);
                if (angry) {
                    p.setPen(QPen(pal.yellow, 1.8));
                    p.drawLine(QPointF(pos.x() - r * 0.45, pos.y() - r * 0.4), QPointF(pos.x() - r * 0.1, pos.y() - r * 0.2));
                    p.drawLine(QPointF(pos.x() + r * 0.45, pos.y() - r * 0.4), QPointF(pos.x() + r * 0.1, pos.y() - r * 0.2));
                }
            }
            p.restore();
        };

        // Dot 0
        const double b0 = std::max(0.0, std::sin(m_t * 5.0)) * bounceH + m_pokeBounce[0] * 14.0;
        drawDot(QPointF(rect.center().x() - gap, baseY - b0), pal.accent, false, false);

        // Dot 1 (headbutts Dot 2 around t = 3.8..4.4)
        double d1x = rect.center().x();
        double d1y = baseY - std::max(0.0, std::sin(m_t * 5.0 - 0.8)) * bounceH - m_pokeBounce[1] * 14.0;
        bool angry = false;
        if (m_t >= 3.7 && m_t < 4.5) {
            angry = true;
            const double u = seg(3.7, 4.5, m_t);
            d1x += std::sin(u * kPi) * (gap * 0.72);
            d1y = baseY;
        }
        drawDot(QPointF(d1x, d1y), pal.purple, false, angry);

        // Dot 2 (sleeps, gets bumped off right, rolls back)
        double d2x = rect.center().x() + gap;
        double d2y = baseY - m_pokeBounce[2] * 14.0;
        bool sleeping = false;
        if (m_t < 2.2) {
            d2y -= std::max(0.0, std::sin(m_t * 5.0 - 1.6)) * bounceH;
        } else if (m_t < 4.15) {
            sleeping = true;
        } else if (m_t < 6.4) {
            const double u = easeOutCubic(seg(4.15, 5.1, m_t));
            d2x += u * (rect.width() * 0.55);
            d2y -= std::sin(clamp01(u) * kPi) * 18.0;
        } else {
            const double u = easeOutBack(seg(6.4, 7.4, m_t));
            d2x = lerp(rect.right() + r, rect.center().x() + gap, u);
        }
        drawDot(QPointF(d2x, d2y), pal.warning, sleeping, false);

        if (sleeping) {
            p.save();
            p.setFont(ui::monoFont(input.compact ? 7 : 10, true));
            p.setPen(pal.info);
            p.drawText(QPointF(d2x + r * 0.4, d2y - r - 4.0), QStringLiteral("zZZ"));
            p.restore();
        }
    }
    bool onPointerPress(const QPointF& pos, const QRectF& rect) override {
        const double dx = pos.x() - rect.center().x();
        const int idx = (dx < -20.0) ? 0 : (dx > 20.0 ? 2 : 1);
        m_pokeBounce[idx] = 1.0;
        m_status = trFun("Poked dot #%1!").arg(idx + 1);
        return true;
    }
    QString statusText() const override { return m_status; }
    QString pctText() const override { return m_pct; }

private:
    double m_t = 0.0;
    std::array<double, 3> m_pokeBounce{};
    QString m_status;
    QString m_pct;
};

} // namespace

std::unique_ptr<IFunProgressRenderer> createMetaFunRenderer(const QString& id)
{
    if (id == QLatin1String("shadow")) return std::make_unique<ShadowRenderer>();
    if (id == QLatin1String("ring")) return std::make_unique<RingRenderer>();
    if (id == QLatin1String("copypaste")) return std::make_unique<CopyPasteRenderer>();
    if (id == QLatin1String("cssload")) return std::make_unique<CssLoadRenderer>();
    if (id == QLatin1String("carry1")) return std::make_unique<Carry1Renderer>();
    if (id == QLatin1String("letters")) return std::make_unique<LettersRenderer>();
    if (id == QLatin1String("typing")) return std::make_unique<TypingRenderer>();
    if (id == QLatin1String("layers3d")) return std::make_unique<Layers3DRenderer>();
    if (id == QLatin1String("dots")) return std::make_unique<DotsRenderer>();
    return nullptr;
}

} // namespace ui::fun
