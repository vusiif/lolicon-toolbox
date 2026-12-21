#pragma once

#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>

class QPainter;

namespace ui {

enum class FunProgressCategory {
    ClassicGag,
    Physics,
    FourthWall,
    Workplace,
    Arcade,
    Meta,
    Optical,
};

struct FunProgressInfo {
    int index = 0;            // 1..32
    QString id;               // stable ASCII slug, e.g. "square", "balloon"
    const char* name = "";    // QT_TRANSLATE_NOOP("FunProgress", ...)
    const char* subtitle = "";// QT_TRANSLATE_NOOP("FunProgress", ...)
    const char* interactionHint = ""; // QT_TRANSLATE_NOOP("FunProgress", ...), empty if passive
    FunProgressCategory category = FunProgressCategory::ClassicGag;
    bool compactFriendly = true; // prioritized for inline compact waiting bars in random mode
    bool tallStage = false;      // benefits from taller card height in gallery
};

struct FunProgressPalette {
    QColor bg;
    QColor surface;
    QColor surfaceAlt;
    QColor trackBg;
    QColor ink;
    QColor inkMuted;
    QColor inkSubtle;
    QColor border;
    QColor shadow;
    QColor accent;
    QColor accentHover;
    QColor accentText;
    QColor success;
    QColor warning;
    QColor danger;
    QColor info;
    QColor purple;
    QColor yellow;
    bool isDark = false;
    int radius = 6;
    int borderWidth = 2;
    bool noShadow = false;
};

struct FunProgressInput {
    // -1.0 means indeterminate waiting or showcase loop; 0.0..1.0 is real determinate progress.
    double realProgress = -1.0;
    bool interactive = true;
    bool compact = false;
    bool paused = false;
};

class IFunProgressRenderer {
public:
    virtual ~IFunProgressRenderer() = default;

    virtual QString id() const = 0;
    virtual void reset() = 0;
    virtual void tick(double dt, const FunProgressInput& input) = 0;
    virtual void paint(QPainter& p, const QRectF& rect, const FunProgressPalette& pal,
                       const FunProgressInput& input) = 0;

    virtual QString statusText() const { return {}; }
    virtual QString pctText() const { return {}; }

    // Pointer interaction hooks in local widget coordinates relative to rect.
    virtual bool onPointerPress(const QPointF& pos, const QRectF& rect) {
        Q_UNUSED(pos);
        Q_UNUSED(rect);
        return false;
    }
    virtual bool onPointerMove(const QPointF& pos, const QRectF& rect) {
        Q_UNUSED(pos);
        Q_UNUSED(rect);
        return false;
    }
    virtual bool onPointerRelease(const QPointF& pos, const QRectF& rect) {
        Q_UNUSED(pos);
        Q_UNUSED(rect);
        return false;
    }
    virtual void onPointerHover(bool entered, const QPointF& pos, const QRectF& rect) {
        Q_UNUSED(entered);
        Q_UNUSED(pos);
        Q_UNUSED(rect);
    }

    // Optional card action button (e.g., "Pump", "+ Requirement", "Urge Boss", "Iced Americano", "Pull Lever").
    virtual QString actionLabel() const { return {}; }
    virtual bool onActionClick() { return false; }
    virtual bool isActionHold() const { return false; }
    virtual void setActionHeld(bool held) { Q_UNUSED(held); }
};

} // namespace ui
