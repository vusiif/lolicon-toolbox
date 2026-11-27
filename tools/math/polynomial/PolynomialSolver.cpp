#include "PolynomialSolver.h"

#include <algorithm>
#include <cmath>
#include <limits>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace poly {

static const double EPS = 1e-12;

static double safeCbrt(double val) {
    if (val >= 0.0) return std::cbrt(val);
    return -std::cbrt(-val);
}

static std::complex<double> evalPoly(const QList<double>& coeffs, const std::complex<double>& x) {
    std::complex<double> result = 0.0;
    for (double c : coeffs) {
        result = result * x + c;
    }
    return result;
}

static std::complex<double> evalPolyDeriv(const QList<double>& coeffs, const std::complex<double>& x) {
    std::complex<double> result = 0.0;
    int deg = coeffs.size() - 1;
    for (int i = 0; i < deg; ++i) {
        result = result * x + static_cast<double>(deg - i) * coeffs[i];
    }
    return result;
}

static void polishRoot(const QList<double>& coeffs, std::complex<double>& root) {
    for (int iter = 0; iter < 4; ++iter) {
        auto val = evalPoly(coeffs, root);
        auto deriv = evalPolyDeriv(coeffs, root);
        if (std::abs(deriv) < 1e-12 || std::abs(val) < 1e-14) {
            break;
        }
        auto delta = val / deriv;
        root -= delta;
        if (std::abs(delta) < 1e-15) {
            break;
        }
    }
    // Snap small values to exact zero
    if (std::abs(root.imag()) < 1e-10) {
        root.imag(0.0);
    }
    if (std::abs(root.real()) < 1e-10) {
        root.real(0.0);
    }
}

QString PolynomialSolver::formatRoot(const std::complex<double>& root, int precision) {
    double r = root.real();
    double i = root.imag();

    if (std::abs(i) < 1e-9) {
        return QString::number(r, 'f', precision);
    }
    if (std::abs(r) < 1e-9) {
        if (std::abs(i - 1.0) < 1e-9) return "i";
        if (std::abs(i + 1.0) < 1e-9) return "-i";
        return QString("%1 i").arg(QString::number(i, 'f', precision));
    }

    QString sign = (i >= 0.0) ? "+" : "-";
    double absI = std::abs(i);
    QString iStr = (std::abs(absI - 1.0) < 1e-9) ? "i" : QString("%1 i").arg(QString::number(absI, 'f', precision));

    return QString("%1 %2 %3").arg(QString::number(r, 'f', precision), sign, iStr);
}

QString PolynomialSolver::formatEquation(const QList<double>& coeffs) {
    if (coeffs.isEmpty()) return "0 = 0";

    int deg = coeffs.size() - 1;
    QStringList terms;

    for (int i = 0; i <= deg; ++i) {
        double c = coeffs[i];
        if (c == 0.0 && deg > 0) continue;

        int power = deg - i;
        QString term;
        double absC = std::abs(c);
        QString sign = (terms.isEmpty()) ? ((c < 0.0) ? "-" : "") : ((c >= 0.0) ? " + " : " - ");

        if (power == 0) {
            term = QString::number(absC, 'g', 6);
        } else if (power == 1) {
            if (std::abs(absC - 1.0) < EPS) {
                term = "x";
            } else {
                term = QString("%1x").arg(QString::number(absC, 'g', 6));
            }
        } else {
            if (std::abs(absC - 1.0) < EPS) {
                term = QString("x^%1").arg(power);
            } else {
                term = QString("%1x^%2").arg(QString::number(absC, 'g', 6)).arg(power);
            }
        }

        terms.append(sign + term);
    }

    if (terms.isEmpty()) return "0 = 0";
    return terms.join("") + " = 0";
}

void PolynomialSolver::groupRoots(QList<ComplexRoot>& roots, double tolerance) {
    QList<ComplexRoot> grouped;

    for (const auto& r : roots) {
        bool found = false;
        for (auto& g : grouped) {
            if (std::abs(g.value - r.value) < tolerance) {
                g.multiplicity += 1;
                found = true;
                break;
            }
        }
        if (!found) {
            grouped.append(r);
        }
    }

    // Sort: real roots first (descending), then complex by real descending
    std::sort(grouped.begin(), grouped.end(), [](const ComplexRoot& a, const ComplexRoot& b) {
        if (a.isReal != b.isReal) return a.isReal > b.isReal;
        if (a.isReal) return a.value.real() > b.value.real();
        if (std::abs(a.value.real() - b.value.real()) > 1e-9) {
            return a.value.real() > b.value.real();
        }
        return a.value.imag() > b.value.imag();
    });

    roots = grouped;
}

PolynomialResult PolynomialSolver::solveLinear(double a, double b) {
    PolynomialResult res;
    res.degree = 1;
    res.coefficients = {a, b};
    res.equationString = formatEquation(res.coefficients);

    if (a == 0.0) {
        res.summary = (b == 0.0) ? "Identity: 0 = 0 (Infinite solutions)" : "Contradiction: No solution";
        return res;
    }

    ComplexRoot r;
    r.value = -b / a;
    r.isReal = true;
    r.multiplicity = 1;
    r.formatted = formatRoot(r.value);

    res.roots.append(r);
    res.realRootCount = 1;
    res.summary = QString("Single real root: x = %1").arg(r.formatted);
    return res;
}

PolynomialResult PolynomialSolver::solveQuadratic(double a, double b, double c) {
    if (a == 0.0) {
        return solveLinear(b, c);
    }

    PolynomialResult res;
    res.degree = 2;
    res.coefficients = {a, b, c};
    res.equationString = formatEquation(res.coefficients);

    int exponent = 0;
    std::frexp(std::max({std::abs(a), std::abs(b), std::abs(c)}), &exponent);
    a = std::ldexp(a, -exponent);
    b = std::ldexp(b, -exponent);
    c = std::ldexp(c, -exponent);
    const double bSquared = b * b;
    const double fourAC = 4.0 * a * c;
    const double delta = bSquared - fourAC;
    const double tolerance = std::numeric_limits<double>::epsilon() * std::max(bSquared, std::abs(fourAC));
    const bool doubleRoot = std::abs(delta) <= tolerance;
    res.discriminant = doubleRoot ? 0.0 : std::ldexp(delta, 2 * exponent);
    res.hasDiscriminant = true;

    QList<ComplexRoot> rawRoots;

    if (doubleRoot) {
        double rVal = -b / (2.0 * a);
        ComplexRoot r;
        r.value = rVal;
        r.isReal = true;
        r.multiplicity = 2;
        r.formatted = formatRoot(r.value);
        rawRoots.append(r);
        res.realRootCount = 2;
        res.summary = QString("Double real root: x = %1 (Δ = 0)").arg(r.formatted);
    } else if (delta > 0.0) {
        double sqrtDelta = std::sqrt(delta);
        double q = -0.5 * (b + ((b >= 0.0) ? sqrtDelta : -sqrtDelta));
        double r1 = q / a;
        double r2 = c / q;

        ComplexRoot cr1{r1, 1, true, ""};
        ComplexRoot cr2{r2, 1, true, ""};
        cr1.formatted = formatRoot(cr1.value);
        cr2.formatted = formatRoot(cr2.value);

        rawRoots.append(cr1);
        rawRoots.append(cr2);
        res.realRootCount = 2;
        res.summary = QString("Two distinct real roots (Δ = %1 > 0)").arg(res.discriminant);
    } else {
        double realPart = -b / (2.0 * a);
        double imagPart = std::sqrt(-delta) / (2.0 * std::abs(a));

        ComplexRoot cr1{std::complex<double>(realPart, imagPart), 1, false, ""};
        ComplexRoot cr2{std::complex<double>(realPart, -imagPart), 1, false, ""};
        cr1.formatted = formatRoot(cr1.value);
        cr2.formatted = formatRoot(cr2.value);

        rawRoots.append(cr1);
        rawRoots.append(cr2);
        res.complexPairCount = 1;
        res.summary = QString("Pair of complex conjugate roots (Δ = %1 < 0)").arg(res.discriminant);
    }

    groupRoots(rawRoots, 0.0);
    res.roots = rawRoots;
    return res;
}

PolynomialResult PolynomialSolver::solveCubic(double a, double b, double c, double d) {
    if (std::abs(a) < EPS) {
        return solveQuadratic(b, c, d);
    }

    PolynomialResult res;
    res.degree = 3;
    res.coefficients = {a, b, c, d};
    res.equationString = formatEquation(res.coefficients);

    double A = b / a;
    double B = c / a;
    double C = d / a;

    double p = B - (A * A) / 3.0;
    double q = C - (A * B) / 3.0 + (2.0 * A * A * A) / 27.0;

    double delta = (q / 2.0) * (q / 2.0) + (p / 3.0) * (p / 3.0) * (p / 3.0);
    res.discriminant = delta;
    res.hasDiscriminant = true;

    QList<ComplexRoot> rawRoots;

    if (delta > 1e-12) {
        // One real root, two complex conjugate roots
        double sqrtDelta = std::sqrt(delta);
        double u = safeCbrt(-q / 2.0 + sqrtDelta);
        double v = safeCbrt(-q / 2.0 - sqrtDelta);

        std::complex<double> y1(u + v, 0.0);
        std::complex<double> y2(-0.5 * (u + v), 0.5 * std::sqrt(3.0) * (u - v));
        std::complex<double> y3(-0.5 * (u + v), -0.5 * std::sqrt(3.0) * (u - v));

        ComplexRoot r1{y1 - A / 3.0, 1, true, ""};
        ComplexRoot r2{y2 - A / 3.0, 1, false, ""};
        ComplexRoot r3{y3 - A / 3.0, 1, false, ""};

        polishRoot(res.coefficients, r1.value);
        polishRoot(res.coefficients, r2.value);
        polishRoot(res.coefficients, r3.value);
        r1.formatted = formatRoot(r1.value);
        r2.formatted = formatRoot(r2.value);
        r3.formatted = formatRoot(r3.value);

        rawRoots << r1 << r2 << r3;
        res.realRootCount = 1;
        res.complexPairCount = 1;
        res.summary = "One real root and two complex conjugate roots (Cardano's formula)";
    } else if (delta < -1e-12) {
        // Casus Irreducibilis: 3 distinct real roots
        double m = 2.0 * std::sqrt(-p / 3.0);
        double rVal = std::sqrt(-(p / 3.0) * (p / 3.0) * (p / 3.0));
        double arg = -q / (2.0 * rVal);
        arg = std::clamp(arg, -1.0, 1.0);
        double theta = std::acos(arg) / 3.0;

        double y1 = m * std::cos(theta);
        double y2 = m * std::cos(theta - 2.0 * M_PI / 3.0);
        double y3 = m * std::cos(theta - 4.0 * M_PI / 3.0);

        ComplexRoot r1{y1 - A / 3.0, 1, true, ""};
        ComplexRoot r2{y2 - A / 3.0, 1, true, ""};
        ComplexRoot r3{y3 - A / 3.0, 1, true, ""};

        polishRoot(res.coefficients, r1.value);
        polishRoot(res.coefficients, r2.value);
        polishRoot(res.coefficients, r3.value);
        r1.formatted = formatRoot(r1.value);
        r2.formatted = formatRoot(r2.value);
        r3.formatted = formatRoot(r3.value);

        rawRoots << r1 << r2 << r3;
        res.realRootCount = 3;
        res.summary = "Three distinct real roots (Casus Irreducibilis, Trigonometric method)";
    } else {
        // delta == 0: multiple roots
        double u = safeCbrt(-q / 2.0);
        double y1 = 2.0 * u;
        double y2 = -u;
        double y3 = -u;

        ComplexRoot r1{y1 - A / 3.0, 1, true, ""};
        ComplexRoot r2{y2 - A / 3.0, 1, true, ""};
        ComplexRoot r3{y3 - A / 3.0, 1, true, ""};

        polishRoot(res.coefficients, r1.value);
        polishRoot(res.coefficients, r2.value);
        polishRoot(res.coefficients, r3.value);
        r1.formatted = formatRoot(r1.value);
        r2.formatted = formatRoot(r2.value);
        r3.formatted = formatRoot(r3.value);

        rawRoots << r1 << r2 << r3;
        res.realRootCount = 3;
        res.summary = "Multiple real roots (Δ = 0)";
    }

    groupRoots(rawRoots);
    res.roots = rawRoots;
    return res;
}

PolynomialResult PolynomialSolver::solveQuartic(double a, double b, double c, double d, double e) {
    if (std::abs(a) < EPS) {
        return solveCubic(b, c, d, e);
    }

    PolynomialResult res;
    res.degree = 4;
    res.coefficients = {a, b, c, d, e};
    res.equationString = formatEquation(res.coefficients);

    double A = b / a;
    double B = c / a;
    double C = d / a;
    double D = e / a;

    double p = B - (3.0 * A * A) / 8.0;
    double q = C - (A * B) / 2.0 + (A * A * A) / 8.0;
    double r = D - (A * C) / 4.0 + (A * A * B) / 16.0 - (3.0 * A * A * A * A) / 256.0;

    QList<ComplexRoot> rawRoots;

    if (std::abs(q) < 1e-11) {
        // Biquadratic equation: y^4 + p y^2 + r = 0
        // Let z = y^2 -> z^2 + p z + r = 0
        auto zRes = solveQuadratic(1.0, p, r);
        for (const auto& zRoot : zRes.roots) {
            std::complex<double> sqrtZ = std::sqrt(zRoot.value);
            std::complex<double> y1 = sqrtZ;
            std::complex<double> y2 = -sqrtZ;

            ComplexRoot r1{y1 - A / 4.0, zRoot.multiplicity, std::abs(y1.imag()) < 1e-9, ""};
            ComplexRoot r2{y2 - A / 4.0, zRoot.multiplicity, std::abs(y2.imag()) < 1e-9, ""};
            polishRoot(res.coefficients, r1.value);
            polishRoot(res.coefficients, r2.value);
            r1.isReal = (std::abs(r1.value.imag()) < 1e-9);
            r2.isReal = (std::abs(r2.value.imag()) < 1e-9);
            r1.formatted = formatRoot(r1.value);
            r2.formatted = formatRoot(r2.value);

            rawRoots << r1 << r2;
        }
        res.summary = "Quartic resolved via Biquadratic reduction (q = 0)";
    } else {
        // Resolvent cubic in m: m^3 + p m^2 + ((p^2 - 4r)/4) m - q^2/8 = 0
        double c2 = p;
        double c1 = (p * p - 4.0 * r) / 4.0;
        double c0 = -(q * q) / 8.0;

        auto cubicRes = solveCubic(1.0, c2, c1, c0);
        // Find largest real root m > 0
        double m = 0.0;
        bool foundM = false;
        for (const auto& cr : cubicRes.roots) {
            if (cr.isReal && cr.value.real() > 1e-12) {
                if (!foundM || cr.value.real() > m) {
                    m = cr.value.real();
                    foundM = true;
                }
            }
        }

        if (!foundM || m <= 0.0) {
            // Fallback: pick root with smallest imaginary part
            for (const auto& cr : cubicRes.roots) {
                if (!foundM || std::abs(cr.value.imag()) < std::abs(m)) {
                    m = cr.value.real();
                    foundM = true;
                }
            }
        }

        double S = std::sqrt(std::max(0.0, 2.0 * m));
        if (S < 1e-12) {
            S = 1e-12;
        }

        // Quadratic 1: y^2 - S y + (p/2 + m + q/(2S)) = 0
        std::complex<double> B1(-S, 0.0);
        std::complex<double> C1(p / 2.0 + m + q / (2.0 * S), 0.0);
        std::complex<double> disc1 = B1 * B1 - 4.0 * C1;
        std::complex<double> sqrtD1 = std::sqrt(disc1);
        std::complex<double> y1 = (-B1 + sqrtD1) / 2.0;
        std::complex<double> y2 = (-B1 - sqrtD1) / 2.0;

        // Quadratic 2: y^2 + S y + (p/2 + m - q/(2S)) = 0
        std::complex<double> B2(S, 0.0);
        std::complex<double> C2(p / 2.0 + m - q / (2.0 * S), 0.0);
        std::complex<double> disc2 = B2 * B2 - 4.0 * C2;
        std::complex<double> sqrtD2 = std::sqrt(disc2);
        std::complex<double> y3 = (-B2 + sqrtD2) / 2.0;
        std::complex<double> y4 = (-B2 - sqrtD2) / 2.0;

        std::complex<double> shift(A / 4.0, 0.0);
        QList<std::complex<double>> yList = {y1 - shift, y2 - shift, y3 - shift, y4 - shift};

        for (auto val : yList) {
            polishRoot(res.coefficients, val);
            ComplexRoot cr;
            cr.value = val;
            cr.isReal = (std::abs(val.imag()) < 1e-9);
            cr.multiplicity = 1;
            cr.formatted = formatRoot(cr.value);
            rawRoots.append(cr);
        }
        res.summary = "Quartic resolved via Ferrari's method (Resolvent Cubic reduction)";
    }

    groupRoots(rawRoots);
    res.roots = rawRoots;

    int rCount = 0;
    int cCount = 0;
    for (const auto& r : res.roots) {
        if (r.isReal) {
            rCount += r.multiplicity;
        } else {
            cCount += r.multiplicity;
        }
    }
    res.realRootCount = rCount;
    res.complexPairCount = cCount / 2;

    return res;
}

PolynomialResult PolynomialSolver::solve(const QList<double>& coeffs) {
    QList<double> c = coeffs;
    while (c.size() > 1 && c.first() == 0.0) {
        c.removeFirst();
    }

    if (c.isEmpty()) {
        PolynomialResult res;
        res.summary = "Empty equation";
        return res;
    }

    int deg = c.size() - 1;
    switch (deg) {
    case 0: {
        PolynomialResult res;
        res.degree = 0;
        res.coefficients = c;
        res.equationString = formatEquation(c);
        res.summary = (std::abs(c[0]) < EPS) ? "Identity: 0 = 0 (All x are solutions)" : "Contradiction: No solution";
        return res;
    }
    case 1:
        return solveLinear(c[0], c[1]);
    case 2:
        return solveQuadratic(c[0], c[1], c[2]);
    case 3:
        return solveCubic(c[0], c[1], c[2], c[3]);
    case 4:
        return solveQuartic(c[0], c[1], c[2], c[3], c[4]);
    default: {
        PolynomialResult res;
        res.degree = deg;
        res.coefficients = c;
        res.summary = QString("Degree %1 exceeds maximum degree 4").arg(deg);
        return res;
    }
    }
}

} // namespace poly
