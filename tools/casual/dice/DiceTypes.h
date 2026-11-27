#pragma once

#include <QString>
#include <QDateTime>
#include <vector>

namespace dice {

struct DieResult {
    int sides = 6;
    int value = 1;
    bool isCritSuccess = false; // Maximum value on die (for sides >= 4)
    bool isCritFumble = false;  // Natural 1 (for sides >= 4)
};

struct RollBatch {
    QString formula;           // e.g. "4d6 + 2"
    int diceCount = 1;
    int dieSides = 6;
    int modifier = 0;
    std::vector<DieResult> dice;
    int totalSum = 0;
    int minVal = 0;
    int maxVal = 0;
    double avgVal = 0.0;
    QDateTime timestamp;
    QString breakdownText;     // e.g. "(4 + 6 + 2 + 5) + 2 = 19"
};

} // namespace dice
