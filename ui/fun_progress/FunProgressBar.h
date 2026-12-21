#pragma once

#include "FunProgressTypes.h"

#include <QElapsedTimer>
#include <QString>
#include <QTimer>
#include <QWidget>
#include <memory>

class ElaProgressBar;
class QLabel;
class QToolButton;

namespace ui {

class FunProgressBar : public QWidget {
    Q_OBJECT
public:
    enum class DisplayMode {
        Inline, // Compact bar embedded inside real tool pages (~54px when fun, ~8px when classic)
        Stage,  // Full interactive stage canvas for gallery cards (~176-210px)
    };

    explicit FunProgressBar(QWidget* parent = nullptr, DisplayMode mode = DisplayMode::Inline);
    ~FunProgressBar() override;

    // QProgressBar / ElaProgressBar drop-in API
    void setRange(int minimum, int maximum);
    void setValue(int value);
    int value() const { return m_value; }
    int minimum() const { return m_minimum; }
    int maximum() const { return m_maximum; }
    void setTextVisible(bool visible);
    void setStatusPrefix(const QString& text);

    // Style & playback control
    DisplayMode displayMode() const { return m_mode; }
    void setStyleOverride(const QString& styleId); // empty = follow global ui::progressBarStyle()
    QString styleOverride() const { return m_styleOverride; }
    QString activeStyleId() const { return m_activeStyleId; }
    bool isClassicMode() const { return m_classicMode; }

    void setPaused(bool paused);
    bool isPaused() const { return m_paused; }
    void setViewportVisible(bool visible); // used by gallery viewport culling
    void replay();
    void randomizeNow();

    QString statusText() const;
    QString pctText() const;
    QString actionLabel() const;
    bool isActionHold() const;
    void triggerAction();
    void setActionHeld(bool held);

    // Exposed for deterministic testing
    void stepForTest(double dtSec);

signals:
    void statusUpdated();
    void styleChanged(const QString& styleId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void changeEvent(QEvent* event) override;

private:
    void resolveActiveStyle(bool rerollRandom);
    void syncClassicWidgets();
    void updateTimerState();
    void onTick();
    QRectF canvasRect() const;
    FunProgressInput buildInput() const;

    DisplayMode m_mode = DisplayMode::Inline;
    QString m_styleOverride;
    QString m_activeStyleId;
    bool m_classicMode = false;

    int m_minimum = 0;
    int m_maximum = 100;
    int m_value = 0;
    bool m_textVisible = false;
    QString m_statusPrefix;

    bool m_paused = false;
    bool m_viewportVisible = true;
    bool m_pointerPressed = false;
    bool m_hovering = false;

    ElaProgressBar* m_classicBar = nullptr;
    QToolButton* m_shuffleBtn = nullptr;
    QTimer m_timer;
    QElapsedTimer m_clock;
    std::unique_ptr<IFunProgressRenderer> m_renderer;
};

} // namespace ui
