#pragma once

#include "DiceTypes.h"
#include <QWidget>
#include <QTimer>
#include <vector>

namespace dice {

class DiceDisplayWidget : public QWidget {
    Q_OBJECT

public:
    explicit DiceDisplayWidget(QWidget* parent = nullptr);
    ~DiceDisplayWidget() override = default;

    void setRollBatch(const RollBatch& batch, bool animate = true);
    void clearDice();

    bool isRolling() const { return m_animTimer->isActive(); }

signals:
    void rollAnimationFinished();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    QSize sizeHint() const override;

private slots:
    void onAnimTick();

private:
    int columns() const;
    int canvasHeight() const;

    struct DisplayDie {
        int sides = 6;
        int value = 1;
        bool isCritSuccess = false;
        bool isCritFumble = false;
    };

    RollBatch m_finalBatch;
    std::vector<DisplayDie> m_displayDice;

    QTimer* m_animTimer{nullptr};
    int m_animTicksLeft = 0;
};

} // namespace dice
