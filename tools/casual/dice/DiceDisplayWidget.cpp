#include "DiceDisplayWidget.h"

#include <QPainter>
#include <QRandomGenerator>
#include <algorithm>

namespace dice {

DiceDisplayWidget::DiceDisplayWidget(QWidget* parent) : QWidget(parent) {
    setMinimumSize(280, 100);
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

QSize DiceDisplayWidget::sizeHint() const {
    const int count = static_cast<int>(m_displayDice.size());
    if (count <= 0) return QSize(320, 90);

    const int cardW = (count > 24) ? 52 : 68;
    const int cardH = (count > 24) ? 52 : 68;
    const int gap = 8;
    const int padding = 12;

    const int availW = std::max(width() - padding * 2, 280);
    const int cols = std::max(1, (availW + gap) / (cardW + gap));
    const int rows = (count + cols - 1) / cols;

    return QSize(availW, padding * 2 + rows * cardH + (rows - 1) * gap);
}

void DiceDisplayWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect bounds = rect();
    p.fillRect(bounds, QColor(26, 26, 32));

    if (m_displayDice.empty()) {
        p.setPen(QColor(140, 140, 155));
        QFont f = p.font();
        f.setPointSize(10);
        p.setFont(f);
        p.drawText(bounds, Qt::AlignCenter, tr("Select dice and click Roll, or press Space to roll"));
        return;
    }

    const int count = static_cast<int>(m_displayDice.size());
    const int cardW = (count > 24) ? 52 : 68;
    const int cardH = (count > 24) ? 52 : 68;
    const int gap = 8;
    const int padding = 12;

    const int availW = bounds.width() - padding * 2;
    const int cols = std::max(1, (availW + gap) / (cardW + gap));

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
        QColor bgColor(38, 38, 48);
        QColor borderColor(60, 60, 75);
        QColor numColor(240, 240, 245);

        if (d.isCritSuccess) {
            bgColor = QColor(35, 55, 38);
            borderColor = QColor(103, 194, 58); // Green
            numColor = QColor(103, 194, 58);
        } else if (d.isCritFumble) {
            bgColor = QColor(55, 35, 38);
            borderColor = QColor(245, 108, 108); // Red
            numColor = QColor(245, 108, 108);
        }

        // Draw card background
        p.setPen(QPen(borderColor, (d.isCritSuccess || d.isCritFumble) ? 2 : 1));
        p.setBrush(bgColor);
        p.drawRoundedRect(cardRect, 8, 8);

        // Die type tag (e.g. D6, D20)
        p.setFont(tagFont);
        p.setPen(QColor(150, 150, 170));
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
