#include "MatrixMath.h"
#include "PolynomialSolver.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <QRegularExpression>
#include <QStringList>

namespace matrix {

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
            if (aik == 0.0) continue;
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
    double maxAbs = 0.0;
    for (double v : a.data) {
        if (!std::isfinite(v)) return 0.0;
        maxAbs = std::max(maxAbs, std::abs(v));
    }
    if (maxAbs == 0.0) {
        return 0.0;
    }
    const double pivotTol = std::max(
        std::numeric_limits<double>::min(),
        maxAbs * std::max(1e-12, std::numeric_limits<double>::epsilon() * static_cast<double>(n)));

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
        if (maxVal <= pivotTol) {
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
    if (m.rows <= 0 || m.cols <= 0) {
        if (rankOut) *rankOut = 0;
        return m;
    }

    double maxAbs = 0.0;
    for (double v : m.data) {
        if (!std::isfinite(v)) {
            if (rankOut) *rankOut = 0;
            return Matrix();
        }
        maxAbs = std::max(maxAbs, std::abs(v));
    }

    if (maxAbs == 0.0) {
        if (rankOut) *rankOut = 0;
        return m;
    }

    const double tol = std::max(
        1e-12 * maxAbs,
        std::numeric_limits<double>::epsilon() * static_cast<double>(std::max(m.rows, m.cols)) * maxAbs);

    int lead = 0;
    int rCount = 0;

    for (int r = 0; r < m.rows && lead < m.cols;) {
        int pivotRow = r;
        double maxColVal = std::abs(m.at(r, lead));
        for (int i = r + 1; i < m.rows; ++i) {
            const double v = std::abs(m.at(i, lead));
            if (v > maxColVal) {
                maxColVal = v;
                pivotRow = i;
            }
        }

        if (maxColVal <= tol) {
            for (int i = r; i < m.rows; ++i) {
                m.at(i, lead) = 0.0;
            }
            ++lead;
            continue;
        }

        if (pivotRow != r) {
            for (int c = 0; c < m.cols; ++c) {
                std::swap(m.at(pivotRow, c), m.at(r, c));
            }
        }

        const double div = m.at(r, lead);
        m.at(r, lead) = 1.0;
        for (int c = lead + 1; c < m.cols; ++c) {
            m.at(r, c) /= div;
        }

        for (int row = 0; row < m.rows; ++row) {
            if (row == r) continue;
            const double sub = m.at(row, lead);
            m.at(row, lead) = 0.0;
            if (std::abs(sub) > 0.0) {
                for (int c = lead + 1; c < m.cols; ++c) {
                    m.at(row, c) -= sub * m.at(r, c);
                }
            }
        }
        ++r;
        ++lead;
        ++rCount;
    }

    // Clean up tiny numerical noise relative to row scale
    for (int r = 0; r < m.rows; ++r) {
        double rowMax = 0.0;
        for (int c = 0; c < m.cols; ++c) {
            rowMax = std::max(rowMax, std::abs(m.at(r, c)));
        }
        const double cleanTol = std::max(1e-12, 1e-12 * rowMax);
        for (int c = 0; c < m.cols; ++c) {
            if (std::abs(m.at(r, c)) < cleanTol) {
                m.at(r, c) = 0.0;
            }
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
    double maxAbs = 0.0;
    for (double v : a.data) {
        if (!std::isfinite(v)) return std::nullopt;
        maxAbs = std::max(maxAbs, std::abs(v));
    }
    if (maxAbs == 0.0) {
        return std::nullopt;
    }
    const double pivotTol = std::max(
        std::numeric_limits<double>::min(),
        maxAbs * std::max(1e-12, std::numeric_limits<double>::epsilon() * static_cast<double>(n)));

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
        if (maxVal <= pivotTol) {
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
        double rowMax = 0.0;
        for (int c = 0; c < n; ++c) {
            const double val = aug.at(r, n + c);
            if (!std::isfinite(val)) {
                return std::nullopt;
            }
            rowMax = std::max(rowMax, std::abs(val));
        }
        const double cleanTol = std::numeric_limits<double>::epsilon() * static_cast<double>(n) * 64.0 * rowMax;
        for (int c = 0; c < n; ++c) {
            const double val = aug.at(r, n + c);
            inv.at(r, c) = (std::abs(val) <= cleanTol) ? 0.0 : val;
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

    double scale = 0.0;
    for (const double entry : a.data) {
        if (!std::isfinite(entry)) return {};
        scale = std::max(scale, std::abs(entry));
    }

    int n = a.rows;
    if (n == 1) {
        result.append(std::complex<double>(a.at(0, 0), 0.0));
        return result;
    }
    if (scale == 0.0) return QList<std::complex<double>>(n);

    if (n == 2) {
        // Normalize by scale to avoid overflow/underflow in trace/determinant
        Matrix s(2, 2);
        for (size_t i = 0; i < a.data.size(); ++i) {
            s.data[i] = a.data[i] / scale;
        }
        // lambda^2 - tr(S) lambda + det(S) = 0
        double tr = trace(s);
        double det = determinant(s);
        auto polyRes = poly::PolynomialSolver::solveQuadratic(1.0, -tr, det);
        for (const auto& r : polyRes.roots) {
            for (int k = 0; k < r.multiplicity; ++k) {
                result.append(r.value * scale);
            }
        }
        return result;
    }
    if (n == 3) {
        // Normalize by scale to avoid overflow/underflow in characteristic polynomial
        Matrix s(3, 3);
        for (size_t i = 0; i < a.data.size(); ++i) {
            s.data[i] = a.data[i] / scale;
        }
        // lambda^3 - tr(S) lambda^2 + M lambda - det(S) = 0
        double tr = trace(s);
        double det = determinant(s);
        double m11 = s.at(0, 0) * s.at(1, 1) - s.at(0, 1) * s.at(1, 0);
        double m22 = s.at(0, 0) * s.at(2, 2) - s.at(0, 2) * s.at(2, 0);
        double m33 = s.at(1, 1) * s.at(2, 2) - s.at(1, 2) * s.at(2, 1);
        double M = m11 + m22 + m33;

        auto polyRes = poly::PolynomialSolver::solveCubic(1.0, -tr, M, -det);
        for (const auto& r : polyRes.roots) {
            for (int k = 0; k < r.multiplicity; ++k) {
                result.append(r.value * scale);
            }
        }
        return result;
    }

    // A complex shift lets conjugate pairs converge to separate diagonal entries.
    using Complex = std::complex<double>;
    using ComplexMatrix = std::vector<std::vector<Complex>>;
    ComplexMatrix t(n, std::vector<Complex>(n));
    for (int row = 0; row < n; ++row)
        for (int col = 0; col < n; ++col)
            t[row][col] = a.at(row, col) / scale;

    constexpr int maxIterationsPerRoot = 256;
    constexpr double tolerance = 1e-12;
    for (int active = n; active > 1; --active) {
        const int last = active - 1;
        bool converged = false;
        for (int iteration = 0; iteration < maxIterationsPerRoot; ++iteration) {
            double lowerRowNorm = 0.0;
            for (int col = 0; col < last; ++col)
                lowerRowNorm = std::hypot(lowerRowNorm, std::abs(t[last][col]));
            if (lowerRowNorm <= tolerance) {
                result.append(t[last][last] * scale);
                converged = true;
                break;
            }

            const Complex center = (t[last - 1][last - 1] + t[last][last]) / 2.0;
            const Complex halfDifference = t[last][last] - center;
            const Complex spread = std::sqrt(halfDifference * halfDifference + t[last - 1][last] * t[last][last - 1]);
            const Complex first = center + spread;
            const Complex second = center - spread;
            Complex shift = std::abs(first - t[last][last]) <= std::abs(second - t[last][last]) ? first : second;
            if (iteration % 32 == 31)
                shift = t[last][last] + Complex(lowerRowNorm, lowerRowNorm);

            ComplexMatrix r = t;
            ComplexMatrix q(active, std::vector<Complex>(active));
            for (int i = 0; i < active; ++i) {
                r[i][i] -= shift;
                q[i][i] = 1.0;
            }
            // Unitary Givens rotations also handle singular shifted matrices.
            for (int col = 0; col < last; ++col) {
                for (int row = last; row > col; --row) {
                    const double norm = std::hypot(std::abs(r[row - 1][col]), std::abs(r[row][col]));
                    if (norm == 0.0) continue;
                    const Complex upper = r[row - 1][col] / norm;
                    const Complex lower = r[row][col] / norm;
                    for (int j = col; j < active; ++j) {
                        const Complex top = r[row - 1][j];
                        const Complex bottom = r[row][j];
                        r[row - 1][j] = std::conj(upper) * top + std::conj(lower) * bottom;
                        r[row][j] = -lower * top + upper * bottom;
                    }
                    r[row][col] = 0.0;
                    for (int j = 0; j < active; ++j) {
                        const Complex left = q[j][row - 1];
                        const Complex right = q[j][row];
                        q[j][row - 1] = left * upper + right * lower;
                        q[j][row] = -left * std::conj(lower) + right * std::conj(upper);
                    }
                }
            }
            for (int row = 0; row < active; ++row) {
                for (int col = 0; col < active; ++col) {
                    Complex value = row == col ? shift : Complex{};
                    for (int k = row; k < active; ++k)
                        value += r[row][k] * q[k][col];
                    t[row][col] = value;
                }
            }
        }
        if (!converged) return {};
    }
    result.append(t[0][0] * scale);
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

    const bool hasNonFiniteA = std::any_of(A.data.cbegin(), A.data.cend(),
                                           [](double v) { return !std::isfinite(v); });
    const bool hasNonFiniteB = std::any_of(b.cbegin(), b.cend(),
                                           [](double v) { return !std::isfinite(v); });
    if (hasNonFiniteA || hasNonFiniteB) {
        res.status = LinearSystemStatus::NoSolution;
        res.statusMessage = "Invalid non-finite value (NaN or Inf) in linear system";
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
    if (red.rows == 0 || red.cols == 0) {
        res.status = LinearSystemStatus::NoSolution;
        res.statusMessage = "Failed to reduce linear system";
        res.summary = res.statusMessage;
        return res;
    }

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
        res.solution[i] = (val == 0.0) ? 0.0 : val;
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
