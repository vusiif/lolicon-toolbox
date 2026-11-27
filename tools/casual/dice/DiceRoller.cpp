#include "DiceRoller.h"

#include <QCoreApplication>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QStringList>
#include <algorithm>
#include <numeric>

namespace dice {

RollBatch DiceRoller::roll(int count, int sides, int modifier) {
    RollBatch batch;
    batch.diceCount = std::clamp(count, 1, 100);
    batch.dieSides = std::clamp(sides, 2, 1000);
    batch.modifier = modifier;
    batch.timestamp = QDateTime::currentDateTime();

    // Format formula
    if (batch.modifier > 0) {
        batch.formula = QString("%1d%2 + %3").arg(batch.diceCount).arg(batch.dieSides).arg(batch.modifier);
    } else if (batch.modifier < 0) {
        batch.formula = QString("%1d%2 - %3").arg(batch.diceCount).arg(batch.dieSides).arg(-batch.modifier);
    } else {
        batch.formula = QString("%1d%2").arg(batch.diceCount).arg(batch.dieSides);
    }

    auto* rng = QRandomGenerator::global();
    batch.dice.reserve(batch.diceCount);

    int sum = 0;
    int minVal = batch.dieSides + 1;
    int maxVal = 0;

    QStringList dieStrList;
    dieStrList.reserve(batch.diceCount);

    for (int i = 0; i < batch.diceCount; ++i) {
        DieResult res;
        res.sides = batch.dieSides;
        res.value = rng->bounded(1, batch.dieSides + 1);

        if (batch.dieSides >= 4) {
            res.isCritSuccess = (res.value == batch.dieSides);
            res.isCritFumble = (res.value == 1);
        }

        sum += res.value;
        minVal = std::min(minVal, res.value);
        maxVal = std::max(maxVal, res.value);

        dieStrList << QString::number(res.value);
        batch.dice.push_back(res);
    }

    batch.minVal = minVal;
    batch.maxVal = maxVal;
    batch.avgVal = static_cast<double>(sum) / batch.diceCount;
    batch.totalSum = sum + batch.modifier;

    // Breakdown text
    QString breakdown;
    if (batch.diceCount == 1) {
        if (batch.modifier > 0) {
            breakdown = QString("%1 + %2 = %3").arg(sum).arg(batch.modifier).arg(batch.totalSum);
        } else if (batch.modifier < 0) {
            breakdown = QString("%1 - %2 = %3").arg(sum).arg(-batch.modifier).arg(batch.totalSum);
        } else {
            breakdown = QString::number(sum);
        }
    } else {
        const QString rollsJoined = dieStrList.join(" + ");
        if (batch.modifier > 0) {
            breakdown = QString("(%1) + %2 = %3").arg(rollsJoined).arg(batch.modifier).arg(batch.totalSum);
        } else if (batch.modifier < 0) {
            breakdown = QString("(%1) - %2 = %3").arg(rollsJoined).arg(-batch.modifier).arg(batch.totalSum);
        } else {
            breakdown = QString("(%1) = %2").arg(rollsJoined).arg(batch.totalSum);
        }
    }
    batch.breakdownText = breakdown;

    return batch;
}

bool DiceRoller::parseFormula(const QString& formula,
                              int& outCount,
                              int& outSides,
                              int& outModifier,
                              QString* outError) {
    const QString trimmed = formula.trimmed();
    if (trimmed.isEmpty()) {
        if (outError) *outError = QCoreApplication::translate("DiceRoller", "Formula cannot be empty.");
        return false;
    }

    static const QRegularExpression regex(QStringLiteral(R"(^\s*(\d*)\s*[dD]\s*(\d+)\s*(?:([+-])\s*(\d+))?\s*$)"));
    const auto match = regex.match(trimmed);
    if (!match.hasMatch()) {
        if (outError) {
            *outError = QCoreApplication::translate("DiceRoller", "Invalid dice formula. Expected format like 3d6, 1d20+2, or d100.");
        }
        return false;
    }

    const QString countStr = match.captured(1);
    const QString sidesStr = match.captured(2);
    const QString signStr = match.captured(3);
    const QString modStr = match.captured(4);

    int count = 1;
    if (!countStr.isEmpty()) {
        bool ok = false;
        count = countStr.toInt(&ok);
        if (!ok || count < 1 || count > 100) {
            if (outError) *outError = QCoreApplication::translate("DiceRoller", "Dice count must be between 1 and 100.");
            return false;
        }
    }

    bool okSides = false;
    int sides = sidesStr.toInt(&okSides);
    if (!okSides || sides < 2 || sides > 1000) {
        if (outError) *outError = QCoreApplication::translate("DiceRoller", "Dice sides must be between 2 and 1000.");
        return false;
    }

    int modifier = 0;
    if (!modStr.isEmpty()) {
        bool okMod = false;
        int m = modStr.toInt(&okMod);
        if (!okMod || m > 9999) {
            if (outError) *outError = QCoreApplication::translate("DiceRoller", "Modifier is out of range.");
            return false;
        }
        modifier = (signStr == QStringLiteral("-")) ? -m : m;
    }

    outCount = count;
    outSides = sides;
    outModifier = modifier;
    return true;
}

RollBatch DiceRoller::rollFormula(const QString& formula, QString* outError) {
    int count = 1;
    int sides = 6;
    int modifier = 0;
    if (!parseFormula(formula, count, sides, modifier, outError)) {
        RollBatch empty;
        return empty;
    }
    return roll(count, sides, modifier);
}

} // namespace dice
