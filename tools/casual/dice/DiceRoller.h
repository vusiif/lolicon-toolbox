#pragma once

#include "DiceTypes.h"
#include <QString>
#include <vector>

namespace dice {

class DiceRoller {
public:
    // Roll count dice, each having sides faces, plus an optional modifier
    static RollBatch roll(int count, int sides, int modifier = 0);

    // Parse standard TRPG dice notation, e.g. "4d6+2", "1d20-1", "d100", "2d10"
    static bool parseFormula(const QString& formula,
                            int& outCount,
                            int& outSides,
                            int& outModifier,
                            QString* outError = nullptr);

    // Roll parsed formula directly
    static RollBatch rollFormula(const QString& formula, QString* outError = nullptr);
};

} // namespace dice
