#include "MatrixMath.h"
#include "PolynomialSolver.h"

#include <algorithm>
#include <cmath>
#include <QRegularExpression>
#include <QStringList>

namespace matrix {

static const double EPS = 1e-10;

Matrix MatrixMath::add(const Matrix& a, const Matrix& b) {
    if (a.rows != b.rows || a.cols != b.cols) {
        return Matrix();
    }
    Matrix result(a.rows, a.cols);
    for (size_t i = 0; i < a.data.size(); ++i) {
        result.data[i] = a.data[i] + b.data[i];
    }
    return result;
}

Matrix MatrixMath::subtract(const Matrix& a, const Matrix& b) {
    if (a.rows != b.rows || a.cols != b.cols) {
        return Matrix();
    }
    Matrix result(a.rows, a.cols);
    for (size_t i = 0; i < a.data.size(); ++i) {
        result.data[i] = a.data[i] - b.data[i];
    }
    return result;
}

Matrix MatrixMath::multiply(const Matrix& a, const Matrix& b) {
    if (a.cols != b.rows || a.rows == 0 || a.cols == 0 || b.cols == 0) {
        return Matrix();
    }
    Matrix result(a.rows, b.cols, 0.0);
    for (int r = 0; r < a.rows; ++r) {
        for (int k = 0; k < a.cols; ++k) {
            double aik = a.at(r, k);
            if (std::abs(aik) < EPS) continue;
            for (int c = 0; c < b.cols; ++c) {
                result.at(r, c) += aik * b.at(k, c);
            }
        }
    }
    return result;
}

Matrix MatrixMath::scalarMultiply(const Matrix& a, double scalar) {
    Matrix result(a.rows, a.cols);
    for (size_t i = 0; i < a.data.size(); ++i) {
        result.data[i] = a.data[i] * scalar;
    }
    return result;
}

Matrix MatrixMath::power(const Matrix& a, int p) {
    if (!a.isSquare() || p < 0) {
        return Matrix();
    }
    if (p == 0) {
        return Matrix::identity(a.rows);
    }
    Matrix base = a;
    Matrix res = Matrix::identity(a.rows);
    int exp = p;
    while (exp > 0) {
        if (exp & 1) {
            res = multiply(res, base);
        }
        base = multiply(base, base);
        exp >>= 1;
    }
    return res;
}

Matrix MatrixMath::transpose(const Matrix& a) {
    Matrix result(a.cols, a.rows);
    for (int r = 0; r < a.rows; ++r) {
        for (int c = 0; c < a.cols; ++c) {
            result.at(c, r) = a.at(r, c);
        }
    }
    return result;
}

double MatrixMath::determinant(const Matrix& a) {
    if (!a.isSquare()) {
        return 0.0;
    }
    int n = a.rows;
    if (n == 1) return a.at(0, 0);
    if (n == 2) return a.at(0, 0) * a.at(1, 1) - a.at(0, 1) * a.at(1, 0);
    if (n == 3) {
        return a.at(0, 0) * (a.at(1, 1) * a.at(2, 2) - a.at(1, 2) * a.at(2, 1))
             - a.at(0, 1) * (a.at(1, 0) * a.at(2, 2) - a.at(1, 2) * a.at(2, 0))
             + a.at(0, 2) * (a.at(1, 0) * a.at(2, 1) - a.at(1, 1) * a.at(2, 0));
    }

    // General n x n Gaussian elimination
    Matrix U = a;
    double det = 1.0;
    for (int col = 0; col < n; ++col) {
        int pivotRow = col;
        double maxVal = std::abs(U.at(col, col));
        for (int r = col + 1; r < n; ++r) {
            double v = std::abs(U.at(r, col));
            if (v > maxVal) {
                maxVal = v;
                pivotRow = r;
            }
        }
        if (maxVal < EPS) {
            return 0.0;
        }
        if (pivotRow != col) {
            for (int c = col; c < n; ++c) {
                std::swap(U.at(col, c), U.at(pivotRow, c));
            }
            det = -det;
        }

        double pivot = U.at(col, col);
        det *= pivot;

        for (int r = col + 1; r < n; ++r) {
            double factor = U.at(r, col) / pivot;
            for (int c = col; c < n; ++c) {
                U.at(r, c) -= factor * U.at(col, c);
            }
        }
    }
    return det;
}

double MatrixMath::trace(const Matrix& a) {
    if (!a.isSquare()) return 0.0;
    double tr = 0.0;
    for (int i = 0; i < a.rows; ++i) {
        tr += a.at(i, i);
    }
    return tr;
}

Matrix MatrixMath::rref(const Matrix& a, int* rankOut) {
    Matrix m = a;
    int lead = 0;
    int rCount = 0;

    for (int r = 0; r < m.rows; ++r) {
        if (lead >= m.cols) break;
        int i = r;
        while (std::abs(m.at(i, lead)) < EPS) {
            ++i;
            if (i == m.rows) {
                i = r;
                ++lead;
                if (lead == m.cols) break;
            }
        }
        if (lead >= m.cols) break;

        if (i != r) {
            for (int c = 0; c < m.cols; ++c) {
                std::swap(m.at(i, c), m.at(r, c));
            }
        }

        double div = m.at(r, lead);
        if (std::abs(div) > EPS) {
            for (int c = 0; c < m.cols; ++c) {
                m.at(r, c) /= div;
            }
        }

        for (int row = 0; row < m.rows; ++row) {
            if (row != r) {
                double sub = m.at(row, lead);
                if (std::abs(sub) > EPS) {
                    for (int c = 0; c < m.cols; ++c) {
                        m.at(row, c) -= sub * m.at(r, c);
                    }
                }
            }
        }
        ++lead;
        ++rCount;
    }

    // Clean up numerical noise
    for (size_t k = 0; k < m.data.size(); ++k) {
        if (std::abs(m.data[k]) < EPS) {
            m.data[k] = 0.0;
        }
    }

    if (rankOut) {
        *rankOut = rCount;
    }
    return m;
}

int MatrixMath::rank(const Matrix& a) {
    int r = 0;
    rref(a, &r);
    return r;
}

std::optional<Matrix> MatrixMath::inverse(const Matrix& a) {
    if (!a.isSquare()) {
        return std::nullopt;
    }
    int n = a.rows;
    // Augmented matrix [A | I]
    Matrix aug(n, 2 * n, 0.0);
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c) {
            aug.at(r, c) = a.at(r, c);
        }
        aug.at(r, n + r) = 1.0;
    }

    // Gauss-Jordan elimination
    for (int col = 0; col < n; ++col) {
        int pivotRow = col;
        double maxVal = std::abs(aug.at(col, col));
        for (int r = col + 1; r < n; ++r) {
            double v = std::abs(aug.at(r, col));
            if (v > maxVal) {
                maxVal = v;
                pivotRow = r;
            }
        }
        if (maxVal < EPS) {
            return std::nullopt; // Singular matrix
        }
        if (pivotRow != col) {
            for (int c = 0; c < 2 * n; ++c) {
                std::swap(aug.at(col, c), aug.at(pivotRow, c));
            }
        }

        double pivot = aug.at(col, col);
        for (int c = 0; c < 2 * n; ++c) {
            aug.at(col, c) /= pivot;
        }

        for (int r = 0; r < n; ++r) {
            if (r != col) {
                double factor = aug.at(r, col);
                for (int c = 0; c < 2 * n; ++c) {
                    aug.at(r, c) -= factor * aug.at(col, c);
                }
            }
        }
    }

    Matrix inv(n, n);
    for (int r = 0; r < n; ++r) {
        for (int c = 0; c < n; ++c) {
            double val = aug.at(r, n + c);
            inv.at(r, c) = (std::abs(val) < EPS) ? 0.0 : val;
        }
    }
    return inv;
}

bool MatrixMath::isSymmetric(const Matrix& a, double tolerance) {
    if (!a.isSquare()) return false;
    for (int r = 0; r < a.rows; ++r) {
        for (int c = r + 1; c < a.cols; ++c) {
            if (std::abs(a.at(r, c) - a.at(c, r)) > tolerance) {
                return false;
            }
        }
    }
    return true;
}

QList<std::complex<double>> MatrixMath::eigenvalues(const Matrix& a) {
    QList<std::complex<double>> result;
    if (!a.isSquare() || a.rows == 0) {
        return result;
    }

    int n = a.rows;
    if (n == 1) {
        result.append(std::complex<double>(a.at(0, 0), 0.0));
        return result;
    }
    if (n == 2) {
        // lambda^2 - tr(A) lambda + det(A) = 0
        double tr = trace(a);
        double det = determinant(a);
        auto polyRes = poly::PolynomialSolver::solveQuadratic(1.0, -tr, det);
        for (const auto& r : polyRes.roots) {
            for (int k = 0; k < r.multiplicity; ++k) {
                result.append(r.value);
            }
        }
        return result;
    }
    if (n == 3) {
        // lambda^3 - tr(A) lambda^2 + M lambda - det(A) = 0
        double tr = trace(a);
        double det = determinant(a);
        double m11 = a.at(0, 0) * a.at(1, 1) - a.at(0, 1) * a.at(1, 0);
        double m22 = a.at(0, 0) * a.at(2, 2) - a.at(0, 2) * a.at(2, 0);
        double m33 = a.at(1, 1) * a.at(2, 2) - a.at(1, 2) * a.at(2, 1);
        double M = m11 + m22 + m33;

        auto polyRes = poly::PolynomialSolver::solveCubic(1.0, -tr, M, -det);
        for (const auto& r : polyRes.roots) {
            for (int k = 0; k < r.multiplicity; ++k) {
                result.append(r.value);
            }
        }
        return result;
    }

    // QR algorithm for general n x n (up to 8 x 8)
    Matrix T = a;
    for (int iter = 0; iter < 100; ++iter) {
        // Shift using Wilkinson shift on bottom 2x2
        double d = (T.at(n - 2, n - 2) - T.at(n - 1, n - 1)) / 2.0;
        double signD = (d >= 0.0) ? 1.0 : -1.0;
        double shift = T.at(n - 1, n - 1) - (T.at(n - 1, n - 2) * T.at(n - 2, n - 1)) / (d + signD * std::sqrt(d * d + T.at(n - 1, n - 2) * T.at(n - 2, n - 1) + 1e-15));

        Matrix Tshift = T;
        for (int i = 0; i < n; ++i) {
            Tshift.at(i, i) -= shift;
        }

        // Gram-Schmidt QR decomposition
        Matrix Q(n, n, 0.0);
        Matrix R(n, n, 0.0);

        for (int j = 0; j < n; ++j) {
            std::vector<double> v(n);
            for (int i = 0; i < n; ++i) v[i] = Tshift.at(i, j);

            for (int i = 0; i < j; ++i) {
                double dot = 0.0;
                for (int k = 0; k < n; ++k) dot += Q.at(k, i) * Tshift.at(k, j);
                R.at(i, j) = dot;
                for (int k = 0; k < n; ++k) v[k] -= dot * Q.at(k, i);
            }

            double norm = 0.0;
            for (int k = 0; k < n; ++k) norm += v[k] * v[k];
            norm = std::sqrt(norm);
            R.at(j, j) = norm;
            if (norm > 1e-14) {
                for (int k = 0; k < n; ++k) Q.at(k, j) = v[k] / norm;
            }
        }

        T = multiply(R, Q);
        for (int i = 0; i < n; ++i) {
            T.at(i, i) += shift;
        }
    }

    for (int i = 0; i < n; ++i) {
        result.append(std::complex<double>(T.at(i, i), 0.0));
    }
    return result;
}

MatrixAnalysis MatrixMath::analyze(const Matrix& a) {
    MatrixAnalysis res;
    res.rows = a.rows;
    res.cols = a.cols;
    res.isSquare = a.isSquare();
    res.transpose = transpose(a);

    int rk = 0;
    res.rref = rref(a, &rk);
    res.rank = rk;

    if (res.isSquare) {
        res.isSymmetric = isSymmetric(a);
        res.determinant = determinant(a);
        res.hasDeterminant = true;
        res.trace = trace(a);
        res.hasTrace = true;
        res.inverse = inverse(a);
        res.eigenvalues = eigenvalues(a);

        QString invStr = res.inverse ? "Invertible" : "Singular (Non-invertible)";
        res.summary = QString("%1x%2 Matrix | det = %3 | rank = %4 | trace = %5 | %6")
            .arg(a.rows).arg(a.cols)
            .arg(QString::number(res.determinant, 'g', 6))
            .arg(res.rank)
            .arg(QString::number(res.trace, 'g', 6))
            .arg(invStr);
    } else {
        res.summary = QString("%1x%2 Rectangular Matrix | rank = %3")
            .arg(a.rows).arg(a.cols).arg(res.rank);
    }

    return res;
}

LinearSystemResult MatrixMath::solveLinearSystem(const Matrix& A, const std::vector<double>& b) {
    LinearSystemResult res;
    if (A.rows == 0 || A.cols == 0 || static_cast<int>(b.size()) != A.rows) {
        res.status = LinearSystemStatus::NoSolution;
        res.statusMessage = "Dimension mismatch: b vector length must equal row count of A";
        res.summary = res.statusMessage;
        return res;
    }

    int m = A.rows;
    int n = A.cols;

    // Augmented matrix [A | b]
    Matrix aug(m, n + 1, 0.0);
    for (int r = 0; r < m; ++r) {
        for (int c = 0; c < n; ++c) {
            aug.at(r, c) = A.at(r, c);
        }
        aug.at(r, n) = b[r];
    }

    int rankAug = 0;
    Matrix red = rref(aug, &rankAug);

    // Compute rank of A alone
    int rankA = rank(A);

    if (rankAug > rankA) {
        res.status = LinearSystemStatus::NoSolution;
        res.statusMessage = "Inconsistent system: 0 = 1 (No solution exists)";
        res.summary = res.statusMessage;
        return res;
    }

    if (rankA < n) {
        res.status = LinearSystemStatus::InfiniteSolutions;
        res.statusMessage = QString("Underdetermined system (Rank %1 < %2 Variables): Infinitely many solutions").arg(rankA).arg(n);
        res.summary = res.statusMessage;
        return res;
    }

    // Exactly one unique solution
    res.status = LinearSystemStatus::UniqueSolution;
    res.solution.resize(n);
    QStringList solTerms;
    for (int i = 0; i < n; ++i) {
        double val = red.at(i, n);
        res.solution[i] = (std::abs(val) < EPS) ? 0.0 : val;
        solTerms.append(QString("x_%1 = %2").arg(i + 1).arg(QString::number(res.solution[i], 'g', 6)));
    }
    res.statusMessage = "Unique solution found";
    res.summary = solTerms.join(", ");
    return res;
}

Matrix MatrixMath::parseMatrix(const QString& text) {
    QString clean = text.trimmed();
    if (clean.isEmpty()) return Matrix();

    QStringList lines = clean.split(QRegularExpression(R"([\r\n]+)"), Qt::SkipEmptyParts);
    if (lines.isEmpty()) return Matrix();

    std::vector<std::vector<double>> rowsData;
    int maxCols = 0;

    for (const auto& line : lines) {
        QStringList tokens = line.split(QRegularExpression(R"([,\t\s;]+)"), Qt::SkipEmptyParts);
        if (tokens.isEmpty()) continue;
        std::vector<double> rowVals;
        for (const auto& t : tokens) {
            bool ok = false;
            double v = t.toDouble(&ok);
            rowVals.push_back(ok ? v : 0.0);
        }
        maxCols = std::max(maxCols, static_cast<int>(rowVals.size()));
        rowsData.push_back(rowVals);
    }

    int rCount = static_cast<int>(rowsData.size());
    if (rCount == 0 || maxCols == 0) return Matrix();

    Matrix result(rCount, maxCols, 0.0);
    for (int r = 0; r < rCount; ++r) {
        for (size_t c = 0; c < rowsData[r].size(); ++c) {
            result.at(r, static_cast<int>(c)) = rowsData[r][c];
        }
    }
    return result;
}

QString MatrixMath::formatMatrix(const Matrix& m, int precision) {
    if (m.rows == 0 || m.cols == 0) return "[]";

    QStringList lines;
    for (int r = 0; r < m.rows; ++r) {
        QStringList rowStr;
        for (int c = 0; c < m.cols; ++c) {
            double v = m.at(r, c);
            rowStr.append(QString::number(v, 'g', precision));
        }
        lines.append(rowStr.join("\t"));
    }
    return lines.join("\n");
}

} // namespace matrix
