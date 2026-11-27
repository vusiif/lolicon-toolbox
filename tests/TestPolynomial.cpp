#include <QTest>
#include "PolynomialSolver.h"
#include "PolynomialTypes.h"
#include <cmath>

using namespace poly;

class TestPolynomial : public QObject {
    Q_OBJECT

private slots:
    void testLinear();
    void testQuadraticReal();
    void testScaledQuadratic();
    void testQuadraticDoubleRoot();
    void testQuadraticComplex();
    void testCubicReal();
    void testCubicComplex();
    void testCubicCasusIrreducibilis();
    void testQuarticBiquadratic();
    void testQuarticPureComplex();
    void testQuarticGeneralFerrari();
};

void TestPolynomial::testLinear() {
    auto res = PolynomialSolver::solve({2.0, -6.0});
    QCOMPARE(res.degree, 1);
    QCOMPARE(res.realRootCount, 1);
    QCOMPARE(res.roots.size(), 1);
    QVERIFY(std::abs(res.roots[0].value.real() - 3.0) < 1e-6);
}

void TestPolynomial::testQuadraticReal() {
    // x^2 - 5x + 6 = 0 -> roots 3, 2
    auto res = PolynomialSolver::solve({1.0, -5.0, 6.0});
    QCOMPARE(res.degree, 2);
    QCOMPARE(res.realRootCount, 2);
    QCOMPARE(res.complexPairCount, 0);

    QVERIFY(std::abs(res.roots[0].value.real() - 3.0) < 1e-6);
    QVERIFY(std::abs(res.roots[1].value.real() - 2.0) < 1e-6);
}

void TestPolynomial::testScaledQuadratic() {
    for (double scale : {1e-6, 1e-100, 1e100}) {
        const auto result = PolynomialSolver::solve({scale, 0.0, -0.01 * scale});
        QCOMPARE(result.degree, 2);
        QCOMPARE(result.roots.size(), 2);
        QVERIFY(std::abs(result.roots[0].value.real() - 0.1) < 1e-12);
        QVERIFY(std::abs(result.roots[1].value.real() + 0.1) < 1e-12);
    }
}

void TestPolynomial::testQuadraticDoubleRoot() {
    // x^2 - 4x + 4 = 0 -> root 2 (multiplicity 2)
    auto res = PolynomialSolver::solve({1.0, -4.0, 4.0});
    QCOMPARE(res.degree, 2);
    QCOMPARE(res.roots.size(), 1);
    QCOMPARE(res.roots[0].multiplicity, 2);
    QVERIFY(std::abs(res.roots[0].value.real() - 2.0) < 1e-6);
}

void TestPolynomial::testQuadraticComplex() {
    // x^2 + 1 = 0 -> roots +i, -i
    auto res = PolynomialSolver::solve({1.0, 0.0, 1.0});
    QCOMPARE(res.degree, 2);
    QCOMPARE(res.realRootCount, 0);
    QCOMPARE(res.complexPairCount, 1);
    QCOMPARE(res.roots.size(), 2);
    QVERIFY(std::abs(std::abs(res.roots[0].value.imag()) - 1.0) < 1e-6);
}

void TestPolynomial::testCubicReal() {
    // (x + 2)(x^2 - 2x - 2) = x^3 - 6x - 4 = 0 -> roots -2, 1 + sqrt(3) ~= 2.732, 1 - sqrt(3) ~= -0.732
    auto res = PolynomialSolver::solve({1.0, 0.0, -6.0, -4.0});
    QCOMPARE(res.degree, 3);
    QCOMPARE(res.realRootCount, 3);
    QCOMPARE(res.complexPairCount, 0);

    bool hasNeg2 = false;
    for (const auto& r : res.roots) {
        if (std::abs(r.value.real() - (-2.0)) < 1e-5) hasNeg2 = true;
    }
    QVERIFY(hasNeg2);
}

void TestPolynomial::testCubicComplex() {
    // x^3 - 1 = 0 -> root 1, -0.5 +/- sqrt(3)/2 i
    auto res = PolynomialSolver::solve({1.0, 0.0, 0.0, -1.0});
    QCOMPARE(res.degree, 3);
    QCOMPARE(res.realRootCount, 1);
    QCOMPARE(res.complexPairCount, 1);

    bool hasOne = false;
    for (const auto& r : res.roots) {
        if (r.isReal && std::abs(r.value.real() - 1.0) < 1e-5) hasOne = true;
    }
    QVERIFY(hasOne);
}

void TestPolynomial::testCubicCasusIrreducibilis() {
    // x^3 - 3x + 1 = 0 (Delta < 0, 3 distinct real roots)
    auto res = PolynomialSolver::solve({1.0, 0.0, -3.0, 1.0});
    QCOMPARE(res.degree, 3);
    QCOMPARE(res.realRootCount, 3);
    QCOMPARE(res.complexPairCount, 0);

    for (const auto& r : res.roots) {
        QVERIFY(r.isReal);
        // Verify P(r) ~= 0
        double x = r.value.real();
        double pVal = x * x * x - 3.0 * x + 1.0;
        QVERIFY(std::abs(pVal) < 1e-5);
    }
}

void TestPolynomial::testQuarticBiquadratic() {
    // x^4 - 5x^2 + 4 = 0 -> roots +/- 1, +/- 2
    auto res = PolynomialSolver::solve({1.0, 0.0, -5.0, 0.0, 4.0});
    QCOMPARE(res.degree, 4);
    QCOMPARE(res.realRootCount, 4);
    QCOMPARE(res.complexPairCount, 0);

    QList<double> expected = {2.0, 1.0, -1.0, -2.0};
    for (double expVal : expected) {
        bool found = false;
        for (const auto& r : res.roots) {
            if (std::abs(r.value.real() - expVal) < 1e-5) found = true;
        }
        QVERIFY(found);
    }
}

void TestPolynomial::testQuarticPureComplex() {
    // x^4 + 1 = 0 -> 4 complex roots with magnitude 1
    auto res = PolynomialSolver::solve({1.0, 0.0, 0.0, 0.0, 1.0});
    QCOMPARE(res.degree, 4);
    QCOMPARE(res.realRootCount, 0);
    QCOMPARE(res.complexPairCount, 2);

    for (const auto& r : res.roots) {
        QVERIFY(!r.isReal);
        QVERIFY(std::abs(std::abs(r.value) - 1.0) < 1e-5);
    }
}

void TestPolynomial::testQuarticGeneralFerrari() {
    // (x-1)(x-2)(x-3)(x-4) = x^4 - 10x^3 + 35x^2 - 50x + 24 = 0
    auto res = PolynomialSolver::solve({1.0, -10.0, 35.0, -50.0, 24.0});
    QCOMPARE(res.degree, 4);
    QCOMPARE(res.realRootCount, 4);
    QCOMPARE(res.complexPairCount, 0);

    QList<double> expected = {4.0, 3.0, 2.0, 1.0};
    for (double expVal : expected) {
        bool found = false;
        for (const auto& r : res.roots) {
            if (std::abs(r.value.real() - expVal) < 1e-4) found = true;
        }
        QVERIFY(found);
    }
}

QTEST_MAIN(TestPolynomial)
#include "TestPolynomial.moc"
