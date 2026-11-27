#pragma once

#include "PolynomialTypes.h"
#include <QList>
#include <QString>

namespace poly {

class PolynomialSolver {
public:
    static PolynomialResult solveLinear(double a, double b);
    static PolynomialResult solveQuadratic(double a, double b, double c);
    static PolynomialResult solveCubic(double a, double b, double c, double d);
    static PolynomialResult solveQuartic(double a, double b, double c, double d, double e);

    static PolynomialResult solve(const QList<double>& coefficients);

    static QString formatRoot(const std::complex<double>& root, int precision = 6);
    static QString formatEquation(const QList<double>& coefficients);

private:
    static void groupRoots(QList<ComplexRoot>& roots, double tolerance = 1e-6);
};

} // namespace poly
