#include <QTest>
#include "CircuitCalculator.h"
#include "CircuitTypes.h"
#include <cmath>

using namespace circuit;

class TestCircuit : public QObject {
    Q_OBJECT

private slots:
    void testEngineeringParser();
    void testEngineeringFormatter();
    void testTwoResistorsParallel();
    void testMultiResistorsParallelAndVoltage();
    void testReactanceCalculation();
    void testResonanceCalculation();
};

void TestCircuit::testEngineeringParser() {
    auto v1 = CircuitCalculator::parseEngineeringValue("10k");
    QVERIFY(v1.has_value());
    QCOMPARE(*v1, 10000.0);

    auto v2 = CircuitCalculator::parseEngineeringValue("4k7");
    QVERIFY(v2.has_value());
    QCOMPARE(*v2, 4700.0);

    auto v3 = CircuitCalculator::parseEngineeringValue("2R2");
    QVERIFY(v3.has_value());
    QCOMPARE(*v3, 2.2);

    auto v4 = CircuitCalculator::parseEngineeringValue("100u");
    QVERIFY(v4.has_value());
    QCOMPARE(*v4, 1e-4);

    auto v5 = CircuitCalculator::parseEngineeringValue("100μF");
    QVERIFY(v5.has_value());
    QCOMPARE(*v5, 1e-4);

    auto v6 = CircuitCalculator::parseEngineeringValue("22n");
    QVERIFY(v6.has_value());
    QCOMPARE(*v6, 22e-9);

    auto v7 = CircuitCalculator::parseEngineeringValue("100pF");
    QVERIFY(v7.has_value());
    QCOMPARE(*v7, 100e-12);

    auto v8 = CircuitCalculator::parseEngineeringValue("10M");
    QVERIFY(v8.has_value());
    QCOMPARE(*v8, 1e7);

    auto v9 = CircuitCalculator::parseEngineeringValue("invalid_xyz");
    QVERIFY(!v9.has_value());
}

void TestCircuit::testEngineeringFormatter() {
    QCOMPARE(CircuitCalculator::formatEngineeringValue(4700.0, "Ω"), QString("4.7 kΩ"));
    QCOMPARE(CircuitCalculator::formatEngineeringValue(1e-7, "F"), QString("100 nF"));
    QCOMPARE(CircuitCalculator::formatEngineeringValue(0.0047, "H"), QString("4.7 mH"));
    QCOMPARE(CircuitCalculator::formatEngineeringValue(100.0, "Ω"), QString("100 Ω"));
}

void TestCircuit::testTwoResistorsParallel() {
    auto res1 = CircuitCalculator::calculateTwoParallel(10000.0, 10000.0);
    QCOMPARE(res1.equivalentResistance, 5000.0);
    QCOMPARE(res1.formattedEquivalent, QString("5 kΩ"));

    auto res2 = CircuitCalculator::calculateTwoParallel(6000.0, 3000.0);
    QCOMPARE(res2.equivalentResistance, 2000.0);
    QCOMPARE(res2.formattedEquivalent, QString("2 kΩ"));
}

void TestCircuit::testMultiResistorsParallelAndVoltage() {
    QList<double> rList = {10000.0, 10000.0, 5000.0};
    // 1/Req = 1/10000 + 1/10000 + 1/5000 = 0.0004 S -> Req = 2500 Ohms
    auto res = CircuitCalculator::calculateParallel(rList, 10.0);

    QCOMPARE(res.equivalentResistance, 2500.0);
    QCOMPARE(res.conductance, 0.0004);
    QCOMPARE(res.totalCurrent, 10.0 / 2500.0); // 0.004 A
    QCOMPARE(res.totalPower, 10.0 * 0.004);    // 0.04 W
    QCOMPARE(res.branches.size(), 3);
    QCOMPARE(res.branches[0].current, 0.001);
    QCOMPARE(res.branches[1].current, 0.001);
    QCOMPARE(res.branches[2].current, 0.002);
}

void TestCircuit::testReactanceCalculation() {
    double freq = 1000.0; // 1 kHz
    double c = 1e-7;      // 100 nF
    double l = 0.01;      // 10 mH

    auto res = CircuitCalculator::calculateReactance(freq, c, l);
    double expectedXc = 1.0 / (2.0 * 3.14159265358979323846 * freq * c);
    double expectedXl = 2.0 * 3.14159265358979323846 * freq * l;

    QVERIFY(std::abs(res.capacitiveReactanceXc - expectedXc) < 0.01);
    QVERIFY(std::abs(res.inductiveReactanceXl - expectedXl) < 0.01);
    QCOMPARE(res.nature, CircuitNature::Capacitive); // X_C (~1591) > X_L (~62.8)
}

void TestCircuit::testResonanceCalculation() {
    double l = 0.01; // 10 mH
    double c = 1e-7; // 100 nF

    // Solve for f_0
    auto resF = CircuitCalculator::calculateResonance(std::nullopt, l, c);
    double f0 = resF.frequencyHz;
    QVERIFY(f0 > 5000.0 && f0 < 5100.0);

    // Round trip: solve for C using f0 and L
    auto resC = CircuitCalculator::calculateResonance(f0, l, std::nullopt);
    QVERIFY(std::abs(resC.capacitanceF - c) < 1e-12);

    // Round trip: solve for L using f0 and C
    auto resL = CircuitCalculator::calculateResonance(f0, std::nullopt, c);
    QVERIFY(std::abs(resL.inductanceH - l) < 1e-6);
}

QTEST_MAIN(TestCircuit)
#include "TestCircuit.moc"
