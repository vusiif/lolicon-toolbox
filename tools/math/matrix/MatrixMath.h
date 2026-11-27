#pragma once

#include "MatrixTypes.h"
#include <optional>
#include <QList>
#include <QString>

namespace matrix {

class MatrixMath {
public:
    static Matrix add(const Matrix& a, const Matrix& b);
    static Matrix subtract(const Matrix& a, const Matrix& b);
    static Matrix multiply(const Matrix& a, const Matrix& b);
    static Matrix scalarMultiply(const Matrix& a, double scalar);
    static Matrix power(const Matrix& a, int p);
    static Matrix transpose(const Matrix& a);

    static double determinant(const Matrix& a);
    static double trace(const Matrix& a);
    static int rank(const Matrix& a);
    static Matrix rref(const Matrix& a, int* rankOut = nullptr);
    static std::optional<Matrix> inverse(const Matrix& a);
    static bool isSymmetric(const Matrix& a, double tolerance = 1e-9);

    static QList<std::complex<double>> eigenvalues(const Matrix& a);

    static MatrixAnalysis analyze(const Matrix& a);
    static LinearSystemResult solveLinearSystem(const Matrix& A, const std::vector<double>& b);

    static Matrix parseMatrix(const QString& text);
    static QString formatMatrix(const Matrix& m, int precision = 4);
};

} // namespace matrix
