#pragma once

#include <complex>
#include <optional>
#include <vector>
#include <QList>
#include <QString>

namespace matrix {

struct Matrix {
    int rows{0};
    int cols{0};
    std::vector<double> data;

    Matrix() = default;
    Matrix(int r, int c, double defaultVal = 0.0) : rows(r), cols(c), data(static_cast<size_t>(r * c), defaultVal) {}

    double at(int r, int c) const {
        return data[static_cast<size_t>(r * cols + c)];
    }

    double& at(int r, int c) {
        return data[static_cast<size_t>(r * cols + c)];
    }

    bool isSquare() const {
        return rows > 0 && rows == cols;
    }

    static Matrix identity(int n) {
        Matrix m(n, n, 0.0);
        for (int i = 0; i < n; ++i) {
            m.at(i, i) = 1.0;
        }
        return m;
    }

    static Matrix zeros(int r, int c) {
        return Matrix(r, c, 0.0);
    }
};

struct MatrixAnalysis {
    int rows{0};
    int cols{0};
    bool isSquare{false};
    bool isSymmetric{false};
    double determinant{0.0};
    bool hasDeterminant{false};
    double trace{0.0};
    bool hasTrace{false};
    int rank{0};
    Matrix rref;
    std::optional<Matrix> inverse;
    Matrix transpose;
    QList<std::complex<double>> eigenvalues;
    QString summary;
};

enum class LinearSystemStatus {
    UniqueSolution,
    InfiniteSolutions,
    NoSolution
};

struct LinearSystemResult {
    LinearSystemStatus status{LinearSystemStatus::NoSolution};
    std::vector<double> solution;
    QString statusMessage;
    QString summary;
};

} // namespace matrix
