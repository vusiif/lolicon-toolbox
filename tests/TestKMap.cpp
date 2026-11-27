#include <QTest>
#include "KMapSolver.h"
#include "KMapTypes.h"

using namespace kmap;

class TestKMap : public QObject {
    Q_OBJECT

private slots:
    void testGrayCode();
    void testTwoVariableMinimization();
    void testThreeVariableMinimization();
    void testFourVariableCornerWrap();
    void testDontCareOptimization();
    void testCoverWithoutEssentialImplicants();
    void testAllZeroAndAllOne();
    void testPosDualSolver();
    void testExpressionParser();
    void testCodeExportGeneration();
};

void TestKMap::testGrayCode() {
    auto g1 = KMapSolver::generateGrayCode(1);
    QCOMPARE(g1.size(), 2);
    QCOMPARE(g1[0], 0);
    QCOMPARE(g1[1], 1);

    auto g2 = KMapSolver::generateGrayCode(2);
    QCOMPARE(g2.size(), 4);
    QCOMPARE(g2[0], 0);
    QCOMPARE(g2[1], 1);
    QCOMPARE(g2[2], 3);
    QCOMPARE(g2[3], 2);

    auto g3 = KMapSolver::generateGrayCode(3);
    QCOMPARE(g3.size(), 8);
    // Verify each adjacent element differs by exactly 1 bit
    for (size_t i = 0; i < g3.size(); ++i) {
        int diff = g3[i] ^ g3[(i + 1) % g3.size()];
        // Check power of 2
        QVERIFY(diff > 0 && (diff & (diff - 1)) == 0);
    }
}

void TestKMap::testTwoVariableMinimization() {
    // f(A, B) = m(0, 1) = A'B' + A'B = A'
    std::vector<CellState> states = {CellState::One, CellState::One, CellState::Zero, CellState::Zero};
    auto sol = KMapSolver::solve(2, states);

    QCOMPARE(sol.minimalCoverSop.size(), 1);
    QCOMPARE(sol.sopExpression, QStringLiteral("A'"));

    // f(A, B) = m(0, 3) = A'B' + AB (XOR/XNOR, prime implicants cannot combine)
    states = {CellState::One, CellState::Zero, CellState::Zero, CellState::One};
    sol = KMapSolver::solve(2, states);
    QCOMPARE(sol.minimalCoverSop.size(), 2);
}

void TestKMap::testThreeVariableMinimization() {
    // f(A, B, C) = m(0, 1, 2, 3) -> A=0 regardless of B, C -> A'
    std::vector<CellState> states(8, CellState::Zero);
    states[0] = CellState::One;
    states[1] = CellState::One;
    states[2] = CellState::One;
    states[3] = CellState::One;

    auto sol = KMapSolver::solve(3, states);
    QCOMPARE(sol.minimalCoverSop.size(), 1);
    QCOMPARE(sol.sopExpression, QStringLiteral("A'"));

    // f(A, B, C) = m(1, 3, 5, 7) -> C=1 regardless of A, B -> C
    std::fill(states.begin(), states.end(), CellState::Zero);
    states[1] = CellState::One;
    states[3] = CellState::One;
    states[5] = CellState::One;
    states[7] = CellState::One;

    sol = KMapSolver::solve(3, states);
    QCOMPARE(sol.minimalCoverSop.size(), 1);
    QCOMPARE(sol.sopExpression, QStringLiteral("C"));
}

void TestKMap::testFourVariableCornerWrap() {
    // Classical four-corner wrap: m(0, 2, 8, 10)
    // 0 = 0000, 2 = 0010, 8 = 1000, 10 = 1010
    // Variables: A B C D -> B=0, D=0 -> B'D'
    std::vector<CellState> states(16, CellState::Zero);
    states[0] = CellState::One;
    states[2] = CellState::One;
    states[8] = CellState::One;
    states[10] = CellState::One;

    auto sol = KMapSolver::solve(4, states);
    QCOMPARE(sol.minimalCoverSop.size(), 1);
    QCOMPARE(sol.sopExpression, QStringLiteral("B'D'"));
    QCOMPARE(sol.totalLiterals, 2);
}

void TestKMap::testDontCareOptimization() {
    // f(A, B, C, D) = m(4, 5, 6, 7, 8, 12) + d(0, 1, 2, 3)
    // Rows AB: 01 (4,5,6,7) is all 1.
    // CD 00 (0,4,8,12) with d(0) gives A'B + C'D'
    std::vector<int> ones = {4, 5, 6, 7, 8, 12};
    std::vector<int> dcs = {0, 1, 2, 3};

    auto sol = KMapSolver::solve(4, ones, dcs);
    QVERIFY(!sol.sopExpression.isEmpty());
    // Should cover all ones using don't cares
    for (const auto& imp : sol.minimalCoverSop) {
        QVERIFY(!imp.minterms.empty());
    }
    // Verify that all ones are covered
    std::set<int> covered;
    for (const auto& imp : sol.minimalCoverSop) {
        for (int m : imp.minterms) {
            covered.insert(m);
        }
    }
    for (int o : ones) {
        QVERIFY(covered.count(o) > 0);
    }
}

void TestKMap::testCoverWithoutEssentialImplicants() {
    const std::vector<int> ones{0, 1, 2, 5, 6, 7};
    const auto sol = KMapSolver::solve(3, ones, {});
    QVERIFY(sol.valid);
    QVERIFY(sol.essentialPrimeImplicants.empty());
    QCOMPARE(sol.minimalCoverSop.size(), 3);

    std::set<int> covered;
    for (const auto& implicant : sol.minimalCoverSop)
        covered.insert(implicant.minterms.begin(), implicant.minterms.end());
    QCOMPARE(covered, (std::set<int>{ones.begin(), ones.end()}));
}

void TestKMap::testAllZeroAndAllOne() {
    // All 0
    std::vector<CellState> zeroStates(16, CellState::Zero);
    auto zeroSol = KMapSolver::solve(4, zeroStates);
    QCOMPARE(zeroSol.sopExpression, QStringLiteral("0"));
    QCOMPARE(zeroSol.posExpression, QStringLiteral("0"));

    // All 1
    std::vector<CellState> oneStates(16, CellState::One);
    auto oneSol = KMapSolver::solve(4, oneStates);
    QCOMPARE(oneSol.sopExpression, QStringLiteral("1"));
    QCOMPARE(oneSol.posExpression, QStringLiteral("1"));
}

void TestKMap::testPosDualSolver() {
    // f(A, B) = m(0, 1) -> SOP = A' -> POS = A'
    std::vector<CellState> states = {CellState::One, CellState::One, CellState::Zero, CellState::Zero};
    auto sol = KMapSolver::solve(2, states);
    QCOMPARE(sol.posExpression, QStringLiteral("A'"));

    // f(A, B) = m(1, 2, 3) -> 0 at m(0) -> POS = (A + B)
    states = {CellState::Zero, CellState::One, CellState::One, CellState::One};
    sol = KMapSolver::solve(2, states);
    QCOMPARE(sol.posExpression, QStringLiteral("(A + B)"));
}

void TestKMap::testExpressionParser() {
    std::vector<CellState> states(8, CellState::Zero);
    QString error;
    std::vector<QString> varNames = {"A", "B", "C"};

    // Parse "A'B + C"
    bool ok = KMapSolver::parseExpression(3, "A'B + C", varNames, states, error);
    QVERIFY(ok);
    QVERIFY(error.isEmpty());

    // Evaluate expected minterms for A'B + C:
    // A'B: m2 (010), m3 (011)
    // C: m1 (001), m3 (011), m5 (101), m7 (111)
    // Combined: m1, m2, m3, m5, m7
    QCOMPARE(states[0], CellState::Zero);
    QCOMPARE(states[1], CellState::One);
    QCOMPARE(states[2], CellState::One);
    QCOMPARE(states[3], CellState::One);
    QCOMPARE(states[4], CellState::Zero);
    QCOMPARE(states[5], CellState::One);
    QCOMPARE(states[6], CellState::Zero);
    QCOMPARE(states[7], CellState::One);

    QVERIFY(KMapSolver::parseExpression(3, "AA' + BC", varNames, states, error));
    QCOMPARE(KMapSolver::solve(3, states).sopExpression, QStringLiteral("BC"));

    // Invalid variable token test
    std::vector<CellState> errStates(8, CellState::Zero);
    bool fail = KMapSolver::parseExpression(3, "X + Y", varNames, errStates, error);
    QVERIFY(!fail);
    QVERIFY(!error.isEmpty());
}

void TestKMap::testCodeExportGeneration() {
    std::vector<CellState> states(4, CellState::Zero);
    states[0] = CellState::One;
    states[1] = CellState::One;

    auto sol = KMapSolver::solve(2, states);
    QCOMPARE(sol.verilogCode, QStringLiteral("assign Y = ~A;"));
    QCOMPARE(sol.cCode, QStringLiteral("Y = !A;"));
}

QTEST_MAIN(TestKMap)
#include "TestKMap.moc"
