#include <QTest>
#include "MatrixMath.h"
#include "MatrixTypes.h"
#include <algorithm>
#include <cmath>
#include <limits>

using namespace matrix;

class TestMatrix : public QObject {
    Q_OBJECT

private slots:
    void testBasicArithmetic();
    void testMatrixMultiplication();
    void testDeterminant();
    void testInverse();
    void testRankAndRREF();
    void testEigenvalues();
    void testLinearSystemSolver();
    void testParserAndFormatter();
    void testGuardsAndNumericalStability();
};

void TestMatrix::testBasicArithmetic() {
    Matrix A(2, 2);
    A.at(0, 0) = 1; A.at(0, 1) = 2;
    A.at(1, 0) = 3; A.at(1, 1) = 4;

    Matrix B(2, 2);
    B.at(0, 0) = 5; B.at(0, 1) = 6;
    B.at(1, 0) = 7; B.at(1, 1) = 8;

    auto C = MatrixMath::add(A, B);
    QCOMPARE(C.at(0, 0), 6.0);
    QCOMPARE(C.at(0, 1), 8.0);
    QCOMPARE(C.at(1, 0), 10.0);
    QCOMPARE(C.at(1, 1), 12.0);

    auto D = MatrixMath::subtract(B, A);
    QCOMPARE(D.at(0, 0), 4.0);
    QCOMPARE(D.at(1, 1), 4.0);

    auto S = MatrixMath::scalarMultiply(A, 2.5);
    QCOMPARE(S.at(0, 0), 2.5);
    QCOMPARE(S.at(1, 1), 10.0);
}

void TestMatrix::testMatrixMultiplication() {
    Matrix A(2, 3);
    A.at(0, 0) = 1; A.at(0, 1) = 2; A.at(0, 2) = 3;
    A.at(1, 0) = 4; A.at(1, 1) = 5; A.at(1, 2) = 6;

    Matrix B(3, 2);
    B.at(0, 0) = 7;  B.at(0, 1) = 8;
    B.at(1, 0) = 9;  B.at(1, 1) = 1;
    B.at(2, 0) = 2;  B.at(2, 1) = 3;

    auto C = MatrixMath::multiply(A, B);
    QCOMPARE(C.rows, 2);
    QCOMPARE(C.cols, 2);

    // C(0,0) = 1*7 + 2*9 + 3*2 = 7 + 18 + 6 = 31
    QCOMPARE(C.at(0, 0), 31.0);
    // C(0,1) = 1*8 + 2*1 + 3*3 = 8 + 2 + 9 = 19
    QCOMPARE(C.at(0, 1), 19.0);
    // C(1,0) = 4*7 + 5*9 + 6*2 = 28 + 45 + 12 = 85
    QCOMPARE(C.at(1, 0), 85.0);
    // C(1,1) = 4*8 + 5*1 + 6*3 = 32 + 5 + 18 = 55
    QCOMPARE(C.at(1, 1), 55.0);

    // Identity check
    auto I = Matrix::identity(2);
    auto CI = MatrixMath::multiply(C, I);
    QCOMPARE(CI.at(0, 0), 31.0);
}

void TestMatrix::testDeterminant() {
    Matrix A(2, 2);
    A.at(0, 0) = 1; A.at(0, 1) = 2;
    A.at(1, 0) = 3; A.at(1, 1) = 4;
    QCOMPARE(MatrixMath::determinant(A), -2.0);

    Matrix B(3, 3);
    B.at(0, 0) = 1; B.at(0, 1) = 2; B.at(0, 2) = 3;
    B.at(1, 0) = 0; B.at(1, 1) = 1; B.at(1, 2) = 4;
    B.at(2, 0) = 5; B.at(2, 1) = 6; B.at(2, 2) = 0;
    QVERIFY(std::abs(MatrixMath::determinant(B) - 1.0) < 1e-6);
}

void TestMatrix::testInverse() {
    Matrix A(2, 2);
    A.at(0, 0) = 4; A.at(0, 1) = 7;
    A.at(1, 0) = 2; A.at(1, 1) = 6;

    auto invOpt = MatrixMath::inverse(A);
    QVERIFY(invOpt.has_value());

    auto prod = MatrixMath::multiply(A, *invOpt);
    QVERIFY(std::abs(prod.at(0, 0) - 1.0) < 1e-6);
    QVERIFY(std::abs(prod.at(0, 1) - 0.0) < 1e-6);
    QVERIFY(std::abs(prod.at(1, 0) - 0.0) < 1e-6);
    QVERIFY(std::abs(prod.at(1, 1) - 1.0) < 1e-6);

    // Singular matrix
    Matrix Sing(2, 2);
    Sing.at(0, 0) = 1; Sing.at(0, 1) = 2;
    Sing.at(1, 0) = 2; Sing.at(1, 1) = 4;
    QVERIFY(!MatrixMath::inverse(Sing).has_value());
}

void TestMatrix::testRankAndRREF() {
    Matrix A(3, 3);
    A.at(0, 0) = 1; A.at(0, 1) = 2; A.at(0, 2) = 3;
    A.at(1, 0) = 2; A.at(1, 1) = 4; A.at(1, 2) = 6;
    A.at(2, 0) = 3; A.at(2, 1) = 6; A.at(2, 2) = 9;
    QCOMPARE(MatrixMath::rank(A), 1);

    int rk = 0;
    auto rrefM = MatrixMath::rref(A, &rk);
    QCOMPARE(rk, 1);
    QCOMPARE(rrefM.at(0, 0), 1.0);
    QCOMPARE(rrefM.at(1, 1), 0.0);
}

void TestMatrix::testEigenvalues() {
    Matrix S(2, 2);
    S.at(0, 0) = 2; S.at(0, 1) = 1;
    S.at(1, 0) = 1; S.at(1, 1) = 2;

    auto evs = MatrixMath::eigenvalues(S);
    QCOMPARE(evs.size(), 2);

    bool has3 = false;
    bool has1 = false;
    for (const auto& ev : evs) {
        if (std::abs(ev.real() - 3.0) < 1e-5) has3 = true;
        if (std::abs(ev.real() - 1.0) < 1e-5) has1 = true;
    }
    QVERIFY(has3);
    QVERIFY(has1);

    Matrix mixed(4, 4);
    mixed.data = {0, -1, 0, 0,
                  1,  0, 0, 0,
                  0,  0, 2, 0,
                  0,  0, 0, 3};
    Matrix transform = Matrix::identity(4);
    transform.at(0, 2) = 2.0;
    transform.at(2, 1) = -1.0;
    transform.at(3, 0) = 1.0;
    const auto inverse = MatrixMath::inverse(transform);
    QVERIFY(inverse.has_value());
    const auto dense = MatrixMath::multiply(MatrixMath::multiply(transform, mixed), *inverse);
    const std::initializer_list<std::complex<double>> expectedValues{{0, 1}, {0, -1}, {2, 0}, {3, 0}};
    for (const auto& input : {mixed, dense}) {
        const auto values = MatrixMath::eigenvalues(input);
        QCOMPARE(values.size(), 4);
        for (const auto expected : expectedValues) {
            QVERIFY(std::any_of(values.cbegin(), values.cend(), [expected](const auto& value) {
                return std::abs(value - expected) < 1e-8;
            }));
        }
    }
}

void TestMatrix::testLinearSystemSolver() {
    // 2x + y = 5
    // x + 2y = 4
    // Solution: x = 2, y = 1
    Matrix A(2, 2);
    A.at(0, 0) = 2; A.at(0, 1) = 1;
    A.at(1, 0) = 1; A.at(1, 1) = 2;
    std::vector<double> b = {5.0, 4.0};

    auto sol = MatrixMath::solveLinearSystem(A, b);
    QCOMPARE(sol.status, LinearSystemStatus::UniqueSolution);
    QCOMPARE(sol.solution.size(), 2);
    QVERIFY(std::abs(sol.solution[0] - 2.0) < 1e-6);
    QVERIFY(std::abs(sol.solution[1] - 1.0) < 1e-6);

    // Inconsistent: x + y = 2 and x + y = 3
    Matrix Incons(2, 2);
    Incons.at(0, 0) = 1; Incons.at(0, 1) = 1;
    Incons.at(1, 0) = 1; Incons.at(1, 1) = 1;
    std::vector<double> bIncons = {2.0, 3.0};
    auto solIncons = MatrixMath::solveLinearSystem(Incons, bIncons);
    QCOMPARE(solIncons.status, LinearSystemStatus::NoSolution);

    // Underdetermined: x + 2y = 3 and 2x + 4y = 6
    Matrix Under(2, 2);
    Under.at(0, 0) = 1; Under.at(0, 1) = 2;
    Under.at(1, 0) = 2; Under.at(1, 1) = 4;
    std::vector<double> bInf = {3.0, 6.0};
    auto solInf = MatrixMath::solveLinearSystem(Under, bInf);
    QCOMPARE(solInf.status, LinearSystemStatus::InfiniteSolutions);
}

void TestMatrix::testParserAndFormatter() {
    QString raw = "1, 2, 3\n4  5  6\n7\t8\t9";
    auto M = MatrixMath::parseMatrix(raw);
    QCOMPARE(M.rows, 3);
    QCOMPARE(M.cols, 3);
    QCOMPARE(M.at(0, 0), 1.0);
    QCOMPARE(M.at(1, 1), 5.0);
    QCOMPARE(M.at(2, 2), 9.0);

    QString formatted = MatrixMath::formatMatrix(M);
    QVERIFY(formatted.contains("5"));
}

void TestMatrix::testGuardsAndNumericalStability() {
    // Negative and overflowing dimensions produce safe empty Matrix
    Matrix neg(-3, 4);
    QCOMPARE(neg.rows, 0);
    QCOMPARE(neg.cols, 0);
    QVERIFY(neg.data.empty());

    Matrix overflow(50000, 50000);
    QCOMPARE(overflow.rows, 0);
    QCOMPARE(overflow.cols, 0);
    QVERIFY(overflow.data.empty());

    Matrix negId = Matrix::identity(-2);
    QCOMPARE(negId.rows, 0);

    // Partial pivoting in RREF avoids catastrophic cancellation on tiny leading pivot
    Matrix illPivot(2, 2);
    illPivot.at(0, 0) = 1e-16; illPivot.at(0, 1) = 1.0;
    illPivot.at(1, 0) = 1.0;   illPivot.at(1, 1) = 1.0;
    int rk = 0;
    auto r = MatrixMath::rref(illPivot, &rk);
    QCOMPARE(rk, 2);
    QVERIFY(std::abs(r.at(0, 0) - 1.0) < 1e-12);
    QVERIFY(std::abs(r.at(0, 1)) < 1e-12);
    QVERIFY(std::abs(r.at(1, 0)) < 1e-12);
    QVERIFY(std::abs(r.at(1, 1) - 1.0) < 1e-12);

    // Scale-relative RREF tolerance handles uniformly small matrices
    Matrix tiny(2, 2);
    tiny.at(0, 0) = 1e-12; tiny.at(0, 1) = 2e-12;
    tiny.at(1, 0) = 3e-12; tiny.at(1, 1) = 4e-12;
    int tinyRk = 0;
    auto tinyRref = MatrixMath::rref(tiny, &tinyRk);
    QCOMPARE(tinyRk, 2);
    QVERIFY(std::abs(tinyRref.at(0, 0) - 1.0) < 1e-12);
    QVERIFY(std::abs(tinyRref.at(1, 1) - 1.0) < 1e-12);

    // Non-finite eigenvalues guard for n=1,2,3
    const double nan = std::numeric_limits<double>::quiet_NaN();
    Matrix m2(2, 2);
    m2.at(0, 0) = nan; m2.at(0, 1) = 1.0;
    m2.at(1, 0) = 0.0; m2.at(1, 1) = 2.0;
    QVERIFY(MatrixMath::eigenvalues(m2).isEmpty());

    Matrix m3(3, 3);
    m3.at(2, 2) = std::numeric_limits<double>::infinity();
    QVERIFY(MatrixMath::eigenvalues(m3).isEmpty());
}

QTEST_MAIN(TestMatrix)
#include "TestMatrix.moc"
