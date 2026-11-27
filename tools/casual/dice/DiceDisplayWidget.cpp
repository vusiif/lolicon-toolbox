#include "DiceDisplayWidget.h"

#include <QPainter>
#include <QRandomGenerator>
#include <QResizeEvent>
#include <algorithm>

namespace dice {

namespace {
constexpr int gap = 8;
constexpr int padding = 12;
int cardSize(qsizetype count) { return count > 24 ? 52 : 68; }
}

DiceDisplayWidget::DiceDisplayWidget(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(2 * padding + cardSize(1));
    setMinimumHeight(canvasHeight());
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

    m_animTimer = new QTimer(this);
    m_animTimer->setInterval(35);
    connect(m_animTimer, &QTimer::timeout, this, &DiceDisplayWidget::onAnimTick);
}

void DiceDisplayWidget::setRollBatch(const RollBatch& batch, bool animate) {
    m_finalBatch = batch;
    m_displayDice.clear();
    m_displayDice.reserve(batch.dice.size());

    for (const auto& d : batch.dice) {
        DisplayDie dd;
        dd.sides = d.sides;
        dd.value = d.value;
        dd.isCritSuccess = d.isCritSuccess;
        dd.isCritFumble = d.isCritFumble;
        m_displayDice.push_back(dd);
    }
    setMinimumHeight(canvasHeight());
    update();

    if (animate && !m_displayDice.empty()) {
        m_animTicksLeft = 10;
        m_animTimer->start();
    } else {
        m_animTimer->stop();
        update();
        emit rollAnimationFinished();
    }
}

void DiceDisplayWidget::clearDice() {
    m_animTimer->stop();
    m_displayDice.clear();
    m_finalBatch = {};
    setMinimumHeight(canvasHeight());
    update();
}

void DiceDisplayWidget::onAnimTick() {
    --m_animTicksLeft;

    if (m_animTicksLeft <= 0) {
        m_animTimer->stop();
        // Restore final values
        for (size_t i = 0; i < m_displayDice.size() && i < m_finalBatch.dice.size(); ++i) {
            m_displayDice[i].value = m_finalBatch.dice[i].value;
            m_displayDice[i].isCritSuccess = m_finalBatch.dice[i].isCritSuccess;
            m_displayDice[i].isCritFumble = m_finalBatch.dice[i].isCritFumble;
        }
        update();
        emit rollAnimationFinished();
        return;
    }

    // Scramble values during roll animation
    auto* rng = QRandomGenerator::global();
    for (auto& dd : m_displayDice) {
        dd.value = rng->bounded(1, dd.sides + 1);
        dd.isCritSuccess = false;
        dd.isCritFumble = false;
    }
    update();
}

int DiceDisplayWidget::columns() const {
    const int available = width() - padding * 2;
    return std::max(1, (available + gap) / (cardSize(m_displayDice.size()) + gap));
}

int DiceDisplayWidget::canvasHeight() const {
    if (m_displayDice.empty()) return 92;
    const int count = static_cast<int>(m_displayDice.size());
    const int cols = columns();
    const int rows = (count + cols - 1) / cols;
    return 2 * padding + rows * cardSize(count) + (rows - 1) * gap;
}

QSize DiceDisplayWidget::sizeHint() const {
    return QSize(320, canvasHeight());
}

void DiceDisplayWidget::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (event->size().width() != event->oldSize().width()) setMinimumHeight(canvasHeight());
}

void DiceDisplayWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect bounds = rect();
    const auto colors = palette();
    const auto base = colors.color(QPalette::Base);
    const bool dark = base.lightness() < 128;
    p.fillRect(bounds, colors.color(QPalette::Window));

    if (m_displayDice.empty()) {
        p.setPen(colors.color(QPalette::Text));
        QFont f = p.font();
        f.setPointSize(10);
        p.setFont(f);
        p.drawText(bounds.adjusted(padding, 0, -padding, 0), Qt::AlignCenter | Qt::TextWordWrap,
                   tr("Select dice and click Roll, or press Space to roll"));
        return;
    }

    const int count = static_cast<int>(m_displayDice.size());
    const int cardW = cardSize(count);
    const int cardH = cardW;
    const int cols = columns();

    QFont tagFont = p.font();
    tagFont.setPointSize((count > 24) ? 7 : 8);
    tagFont.setBold(true);

    QFont numFont = p.font();
    numFont.setPointSize((count > 24) ? 14 : 18);
    numFont.setBold(true);

    for (int i = 0; i < count; ++i) {
        const int r = i / cols;
        const int c = i % cols;
        const int x = padding + c * (cardW + gap);
        const int y = padding + r * (cardH + gap);
        const QRect cardRect(x, y, cardW, cardH);

        const auto& d = m_displayDice[i];

        // Background & border colors
        const QColor bgColor = base;
        QColor borderColor = colors.color(QPalette::Mid);
        QColor numColor = colors.color(QPalette::Text);

        if (d.isCritSuccess) {
            numColor = borderColor = dark ? QColor(103, 194, 58) : QColor(34, 120, 51);
        } else if (d.isCritFumble) {
            numColor = borderColor = dark ? QColor(245, 108, 108) : QColor(171, 43, 55);
        }

        // Draw card background
        p.setPen(QPen(borderColor, (d.isCritSuccess || d.isCritFumble) ? 2 : 1));
        p.setBrush(bgColor);
        p.drawRoundedRect(cardRect, 8, 8);

        // Die type tag (e.g. D6, D20)
        p.setFont(tagFont);
        p.setPen(colors.color(QPalette::PlaceholderText));
        const QRect tagRect(x + 4, y + 3, cardW - 8, 14);
        p.drawText(tagRect, Qt::AlignTop | Qt::AlignLeft, QString("D%1").arg(d.sides));

        // Center number
        p.setFont(numFont);
        p.setPen(numColor);
        const QRect numRect(x, y + 8, cardW, cardH - 12);
        p.drawText(numRect, Qt::AlignCenter, QString::number(d.value));
    }
}

} // namespace dice
