#include <QTest>
#include "DiceRoller.h"
#include "DiceTypes.h"

using namespace dice;

class TestDice : public QObject {
    Q_OBJECT

private slots:
    void testSingleDieRoll();
    void testMultipleDiceRoll();
    void testModifierBonusAndPenalty();
    void testFormulaParserValid();
    void testFormulaParserInvalid();
    void testFormulaRollDirect();
    void testCriticalSuccessAndFumble();
    void testDistributionRange();
};

void TestDice::testSingleDieRoll() {
    for (int sides : {2, 4, 6, 8, 10, 12, 20, 100}) {
        auto batch = DiceRoller::roll(1, sides, 0);
        QCOMPARE(batch.diceCount, 1);
        QCOMPARE(batch.dieSides, sides);
        QCOMPARE(batch.dice.size(), 1);
        QVERIFY(batch.dice[0].value >= 1 && batch.dice[0].value <= sides);
        QCOMPARE(batch.totalSum, batch.dice[0].value);
    }
}

void TestDice::testMultipleDiceRoll() {
    auto batch = DiceRoller::roll(5, 6, 0);
    QCOMPARE(batch.diceCount, 5);
    QCOMPARE(batch.dice.size(), 5);

    int sum = 0;
    int minV = 7;
    int maxV = 0;
    for (const auto& d : batch.dice) {
        QVERIFY(d.value >= 1 && d.value <= 6);
        sum += d.value;
        minV = std::min(minV, d.value);
        maxV = std::max(maxV, d.value);
    }

    QCOMPARE(batch.totalSum, sum);
    QCOMPARE(batch.minVal, minV);
    QCOMPARE(batch.maxVal, maxV);
    QVERIFY(batch.avgVal >= 1.0 && batch.avgVal <= 6.0);
}

void TestDice::testModifierBonusAndPenalty() {
    auto bPlus = DiceRoller::roll(3, 6, 4);
    QCOMPARE(bPlus.modifier, 4);
    int sum = 0;
    for (const auto& d : bPlus.dice) sum += d.value;
    QCOMPARE(bPlus.totalSum, sum + 4);

    auto bMinus = DiceRoller::roll(2, 20, -3);
    QCOMPARE(bMinus.modifier, -3);
    sum = 0;
    for (const auto& d : bMinus.dice) sum += d.value;
    QCOMPARE(bMinus.totalSum, sum - 3);
}

void TestDice::testFormulaParserValid() {
    int count = 0, sides = 0, mod = 0;
    QString err;

    // "3d6"
    QVERIFY(DiceRoller::parseFormula("3d6", count, sides, mod, &err));
    QCOMPARE(count, 3);
    QCOMPARE(sides, 6);
    QCOMPARE(mod, 0);

    // "d20"
    QVERIFY(DiceRoller::parseFormula("d20", count, sides, mod, &err));
    QCOMPARE(count, 1);
    QCOMPARE(sides, 20);
    QCOMPARE(mod, 0);

    // "4d6+2"
    QVERIFY(DiceRoller::parseFormula("4d6+2", count, sides, mod, &err));
    QCOMPARE(count, 4);
    QCOMPARE(sides, 6);
    QCOMPARE(mod, 2);

    // "2D100 - 5"
    QVERIFY(DiceRoller::parseFormula("2D100 - 5", count, sides, mod, &err));
    QCOMPARE(count, 2);
    QCOMPARE(sides, 100);
    QCOMPARE(mod, -5);
}

void TestDice::testFormulaParserInvalid() {
    int count = 0, sides = 0, mod = 0;
    QString err;

    QVERIFY(!DiceRoller::parseFormula("", count, sides, mod, &err));
    QVERIFY(!DiceRoller::parseFormula("abc", count, sides, mod, &err));
    QVERIFY(!DiceRoller::parseFormula("1d1", count, sides, mod, &err)); // sides must be >= 2
    QVERIFY(!DiceRoller::parseFormula("0d6", count, sides, mod, &err)); // count must be >= 1
    QVERIFY(!DiceRoller::parseFormula("150d6", count, sides, mod, &err)); // count > 100
}

void TestDice::testFormulaRollDirect() {
    QString err;
    auto batch = DiceRoller::rollFormula("2d20+5", &err);
    QVERIFY(err.isEmpty());
    QCOMPARE(batch.diceCount, 2);
    QCOMPARE(batch.dieSides, 20);
    QCOMPARE(batch.modifier, 5);
    QVERIFY(batch.totalSum >= 7 && batch.totalSum <= 45);
    QVERIFY(!batch.breakdownText.isEmpty());
}

void TestDice::testCriticalSuccessAndFumble() {
    // Repeatedly roll D20 to verify crit flags logic
    bool sawSuccess = false;
    bool sawFumble = false;

    for (int i = 0; i < 200; ++i) {
        auto batch = DiceRoller::roll(1, 20, 0);
        if (batch.dice[0].value == 20) {
            QVERIFY(batch.dice[0].isCritSuccess);
            sawSuccess = true;
        } else {
            QVERIFY(!batch.dice[0].isCritSuccess);
        }

        if (batch.dice[0].value == 1) {
            QVERIFY(batch.dice[0].isCritFumble);
            sawFumble = true;
        } else {
            QVERIFY(!batch.dice[0].isCritFumble);
        }
    }
    // With 200 rolls on D20, probability of seeing at least one 20 and one 1 is > 99.99%
    QVERIFY(sawSuccess);
    QVERIFY(sawFumble);
}

void TestDice::testDistributionRange() {
    // 100 rolls of D6
    auto batch = DiceRoller::roll(100, 6, 0);
    QCOMPARE(batch.dice.size(), 100);
    for (const auto& d : batch.dice) {
        QVERIFY(d.value >= 1 && d.value <= 6);
    }
    QCOMPARE(batch.minVal >= 1, true);
    QCOMPARE(batch.maxVal <= 6, true);
}

QTEST_MAIN(TestDice)
#include "TestDice.moc"
