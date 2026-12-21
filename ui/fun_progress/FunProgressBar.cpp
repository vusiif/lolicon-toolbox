#include "FunProgressBar.h"

#include "FunProgressCatalog.h"
#include "FunProgressHelpers.h"
#include "UiTheme.h"

#include <ElaIcon.h>
#include <ElaProgressBar.h>
#include <QCoreApplication>
#include <QEnterEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QToolButton>
#include <algorithm>

namespace ui {

namespace {
constexpr int kInlineFunHeight = 56;
constexpr int kInlineClassicHeight = 10;
constexpr int kStageMinHeight = 176;
constexpr int kFrameIntervalMs = 16; // ~60 FPS
} // namespace

FunProgressBar::FunProgressBar(QWidget* parent, const DisplayMode mode)
    : QWidget(parent),
      m_mode(mode)
{
    setMouseTracking(true);
    setAttribute(Qt::WA_Hover, true);
    setMinimumWidth(0);

    m_classicBar = new ElaProgressBar(this);
    m_classicBar->setTextVisible(false);
    m_classicBar->setFixedHeight(6);
    m_classicBar->hide();

    if (m_mode == DisplayMode::Inline) {
        m_shuffleBtn = new QToolButton(this);
        m_shuffleBtn->setObjectName(QStringLiteral("funProgressShuffleBtn"));
        m_shuffleBtn->setCursor(Qt::PointingHandCursor);
        m_shuffleBtn->setFixedSize(22, 22);
        m_shuffleBtn->setAutoRaise(true);
        m_shuffleBtn->setToolTip(QCoreApplication::translate("FunProgress", "Switch to another fun progress bar"));
        m_shuffleBtn->setAccessibleName(m_shuffleBtn->toolTip());
        connect(m_shuffleBtn, &QToolButton::clicked, this, &FunProgressBar::randomizeNow);
        m_shuffleBtn->hide();
    } else {
        setMinimumHeight(kStageMinHeight);
    }

    m_timer.setTimerType(Qt::PreciseTimer);
    m_timer.setInterval(kFrameIntervalMs);
    connect(&m_timer, &QTimer::timeout, this, &FunProgressBar::onTick);

    ui::onThemeChanged(this, [this] {
        syncClassicWidgets();
        update();
    });
    ui::onProgressBarStyleChanged(this, [this] {
        if (m_styleOverride.isEmpty()) {
            resolveActiveStyle(false);
        }
    });

    resolveActiveStyle(false);
}

FunProgressBar::~FunProgressBar()
{
    m_timer.stop();
}

void FunProgressBar::setRange(const int minimum, const int maximum)
{
    m_minimum = minimum;
    m_maximum = maximum;
    if (m_classicBar) m_classicBar->setRange(minimum, maximum);
    update();
}

void FunProgressBar::setValue(const int value)
{
    m_value = value;
    if (m_classicBar) m_classicBar->setValue(value);
    update();
}

void FunProgressBar::setTextVisible(const bool visible)
{
    m_textVisible = visible;
    if (m_classicBar) m_classicBar->setTextVisible(visible);
    update();
}

void FunProgressBar::setStatusPrefix(const QString& text)
{
    if (m_statusPrefix == text) return;
    m_statusPrefix = text;
    update();
}

void FunProgressBar::setStyleOverride(const QString& styleId)
{
    const QString trimmed = styleId.trimmed();
    if (m_styleOverride == trimmed && !m_activeStyleId.isEmpty()) return;
    m_styleOverride = trimmed;
    resolveActiveStyle(false);
}

void FunProgressBar::setPaused(const bool paused)
{
    if (m_paused == paused) return;
    m_paused = paused;
    updateTimerState();
    update();
}

void FunProgressBar::setViewportVisible(const bool visible)
{
    if (m_viewportVisible == visible) return;
    m_viewportVisible = visible;
    updateTimerState();
}

void FunProgressBar::replay()
{
    if (m_renderer) {
        m_renderer->reset();
        emit statusUpdated();
        update();
    }
}

void FunProgressBar::randomizeNow()
{
    if (m_classicMode) return;
    const QString nextId = pickRandomFunProgressStyleId(m_mode == DisplayMode::Inline, m_activeStyleId);
    m_activeStyleId = nextId;
    m_renderer = createFunProgressRenderer(nextId);
    if (m_renderer) m_renderer->reset();
    emit styleChanged(m_activeStyleId);
    emit statusUpdated();
    update();
}

QString FunProgressBar::statusText() const
{
    return m_renderer ? m_renderer->statusText() : QString();
}

QString FunProgressBar::pctText() const
{
    return m_renderer ? m_renderer->pctText() : QString();
}

QString FunProgressBar::actionLabel() const
{
    return m_renderer ? m_renderer->actionLabel() : QString();
}

bool FunProgressBar::isActionHold() const
{
    return m_renderer && m_renderer->isActionHold();
}

void FunProgressBar::triggerAction()
{
    if (m_renderer && m_renderer->onActionClick()) {
        emit statusUpdated();
        update();
    }
}

void FunProgressBar::setActionHeld(const bool held)
{
    if (m_renderer) {
        m_renderer->setActionHeld(held);
        emit statusUpdated();
        update();
    }
}

void FunProgressBar::stepForTest(const double dtSec)
{
    if (!m_renderer || dtSec <= 0.0) return;
    m_renderer->tick(std::min(dtSec, 0.05), buildInput());
    emit statusUpdated();
    update();
}

void FunProgressBar::resolveActiveStyle(const bool rerollRandom)
{
    const QString requested = m_styleOverride.isEmpty() ? ui::progressBarStyle() : m_styleOverride;

    if (m_mode == DisplayMode::Inline && requested == QLatin1String("classic")) {
        m_classicMode = true;
        m_activeStyleId = QStringLiteral("classic");
        m_renderer.reset();
        syncClassicWidgets();
        updateTimerState();
        emit styleChanged(m_activeStyleId);
        update();
        return;
    }

    m_classicMode = false;
    QString targetId = requested;
    if (targetId.isEmpty() || targetId == QLatin1String("random") || targetId == QLatin1String("classic")) {
        if (rerollRandom || m_activeStyleId.isEmpty() || m_activeStyleId == QLatin1String("classic")) {
            targetId = pickRandomFunProgressStyleId(m_mode == DisplayMode::Inline, m_activeStyleId);
        } else {
            targetId = m_activeStyleId;
        }
    } else if (!findFunProgressStyle(targetId)) {
        targetId = pickRandomFunProgressStyleId(m_mode == DisplayMode::Inline);
    }

    if (!m_renderer || m_activeStyleId != targetId) {
        m_activeStyleId = targetId;
        m_renderer = createFunProgressRenderer(targetId);
        if (m_renderer) m_renderer->reset();
        emit styleChanged(m_activeStyleId);
    }

    syncClassicWidgets();
    updateTimerState();
    emit statusUpdated();
    update();
}

void FunProgressBar::syncClassicWidgets()
{
    if (m_mode == DisplayMode::Inline) {
        const int targetH = m_classicMode ? kInlineClassicHeight : kInlineFunHeight;
        if (minimumHeight() != targetH || maximumHeight() != targetH) {
            setFixedHeight(targetH);
        }
    }
    if (m_classicBar) {
        m_classicBar->setVisible(m_classicMode);
        if (m_classicMode) {
            m_classicBar->setGeometry(0, std::max(0, (height() - 6) / 2), width(), 6);
        }
    }
    if (m_shuffleBtn) {
        const bool showBtn = !m_classicMode && m_mode == DisplayMode::Inline
            && m_styleOverride.isEmpty()
            && (ui::progressBarStyle() == QLatin1String("random"));
        m_shuffleBtn->setVisible(showBtn);
        if (showBtn) {
            const auto p = ui::activePalette();
            m_shuffleBtn->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::Shuffle, 12, p.textSecondary));
            m_shuffleBtn->setStyleSheet(QStringLiteral(
                "QToolButton { background: transparent; border: none; border-radius: 4px; }"
                "QToolButton:hover { background: %1; }")
                .arg(p.wellBg.name()));
            m_shuffleBtn->setGeometry(std::max(0, width() - 26), 4, 22, 22);
        }
    }
}

void FunProgressBar::updateTimerState()
{
    const bool shouldRun = !m_classicMode && m_renderer && isVisible() && m_viewportVisible && !m_paused;
    if (shouldRun) {
        if (!m_timer.isActive()) {
            m_clock.restart();
            m_timer.start();
        }
    } else if (m_timer.isActive()) {
        m_timer.stop();
    }
}

void FunProgressBar::onTick()
{
    if (m_classicMode || !m_renderer || m_paused || !isVisible() || !m_viewportVisible) {
        updateTimerState();
        return;
    }
    const qint64 elapsedMs = m_clock.restart();
    const double dt = std::clamp(static_cast<double>(elapsedMs) / 1000.0, 0.001, 0.05);
    m_renderer->tick(dt, buildInput());
    emit statusUpdated();
    update();
}

QRectF FunProgressBar::canvasRect() const
{
    if (m_mode == DisplayMode::Stage) {
        return QRectF(rect()).adjusted(2.0, 2.0, -2.0, -2.0);
    }
    const double rightReserve = (m_shuffleBtn && m_shuffleBtn->isVisible()) ? 28.0 : 4.0;
    return QRectF(2.0, 2.0, std::max(40.0, width() - rightReserve - 2.0), std::max(24.0, height() - 4.0));
}

FunProgressInput FunProgressBar::buildInput() const
{
    FunProgressInput in;
    if (m_maximum > m_minimum) {
        in.realProgress = std::clamp(
            static_cast<double>(m_value - m_minimum) / static_cast<double>(m_maximum - m_minimum),
            0.0, 1.0);
    } else {
        in.realProgress = -1.0;
    }
    in.interactive = true;
    in.compact = (m_mode == DisplayMode::Inline);
    in.paused = m_paused;
    return in;
}

void FunProgressBar::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    if (m_classicMode || !m_renderer) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::TextAntialiasing, true);

    const FunProgressPalette pal = fun::paletteFromUiTheme();
    const FunProgressInput input = buildInput();
    QRectF r = canvasRect();

    if (m_mode == DisplayMode::Inline) {
        // Subtle themed container frame for inline waiting strip
        p.save();
        p.setBrush(pal.surfaceAlt);
        p.setPen(QPen(pal.border, 1.2));
        p.drawRoundedRect(QRectF(rect()).adjusted(0.6, 0.6, -0.6, -0.6), pal.radius, pal.radius);
        p.restore();

        // Reserve crisp real-progress pill on the right when determinate (max > min)
        if (input.realProgress >= 0.0) {
            const int pctInt = static_cast<int>(std::lround(input.realProgress * 100.0));
            const QString badge = QStringLiteral("%1%").arg(pctInt);
            const QFont bf = ui::monoFont(8, true);
            const QFontMetricsF fm(bf);
            const double bw = std::max(38.0, fm.horizontalAdvance(badge) + 12.0);
            const double bx = r.right() - bw - 4.0;
            const QRectF pill(bx, r.center().y() - 11.0, bw, 22.0);
            p.save();
            p.setBrush(pal.accent);
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(pill, 4.0, 4.0);
            p.setFont(bf);
            p.setPen(pal.accentText);
            p.drawText(pill, Qt::AlignCenter, badge);
            p.restore();
            r.setRight(std::max(r.left() + 40.0, bx - 6.0));
        }

        // Optional status prefix tag on far left if wide enough
        if (!m_statusPrefix.isEmpty() && r.width() > 260.0) {
            const QFont sf = ui::monoFont(8, false);
            const QFontMetricsF fm(sf);
            const QString elided = fm.elidedText(m_statusPrefix, Qt::ElideRight, 110.0);
            const double sw = fm.horizontalAdvance(elided) + 10.0;
            const QRectF sr(r.left() + 4.0, r.top(), sw, r.height());
            p.save();
            p.setFont(sf);
            p.setPen(pal.inkMuted);
            p.drawText(sr, Qt::AlignVCenter | Qt::AlignLeft, elided);
            p.restore();
            r.setLeft(sr.right() + 4.0);
        }
    }

    p.save();
    p.setClipRect(r);
    m_renderer->paint(p, r, pal, input);
    p.restore();
}

void FunProgressBar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (m_mode == DisplayMode::Inline && m_styleOverride.isEmpty()
        && ui::progressBarStyle() == QLatin1String("random")) {
        resolveActiveStyle(true);
    }
    syncClassicWidgets();
    updateTimerState();
}

void FunProgressBar::hideEvent(QHideEvent* event)
{
    QWidget::hideEvent(event);
    m_pointerPressed = false;
    updateTimerState();
}

void FunProgressBar::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    syncClassicWidgets();
}

void FunProgressBar::mousePressEvent(QMouseEvent* event)
{
    if (!m_classicMode && m_renderer && event->button() == Qt::LeftButton) {
        m_pointerPressed = true;
        if (m_renderer->onPointerPress(event->position(), canvasRect())) {
            emit statusUpdated();
            update();
            event->accept();
            return;
        }
    }
    QWidget::mousePressEvent(event);
}

void FunProgressBar::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_classicMode && m_renderer) {
        const QRectF r = canvasRect();
        m_renderer->onPointerHover(true, event->position(), r);
        if (m_renderer->onPointerMove(event->position(), r)) {
            emit statusUpdated();
            update();
        }
    }
    QWidget::mouseMoveEvent(event);
}

void FunProgressBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (!m_classicMode && m_renderer && m_pointerPressed) {
        m_pointerPressed = false;
        if (m_renderer->onPointerRelease(event->position(), canvasRect())) {
            emit statusUpdated();
            update();
            event->accept();
            return;
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void FunProgressBar::enterEvent(QEnterEvent* event)
{
    m_hovering = true;
    if (!m_classicMode && m_renderer) {
        m_renderer->onPointerHover(true, event->position(), canvasRect());
        update();
    }
    QWidget::enterEvent(event);
}

void FunProgressBar::leaveEvent(QEvent* event)
{
    m_hovering = false;
    if (!m_classicMode && m_renderer) {
        m_renderer->onPointerHover(false, QPointF(-1.0, -1.0), canvasRect());
        update();
    }
    QWidget::leaveEvent(event);
}

void FunProgressBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        if (m_shuffleBtn) {
            m_shuffleBtn->setToolTip(QCoreApplication::translate("FunProgress", "Switch to another fun progress bar"));
            m_shuffleBtn->setAccessibleName(m_shuffleBtn->toolTip());
        }
        emit statusUpdated();
        update();
    }
}

} // namespace ui
