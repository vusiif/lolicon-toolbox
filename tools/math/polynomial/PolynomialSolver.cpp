#include "PolynomialSolver.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace poly {

static const double EPS = 1e-12;

static bool allFinite(std::initializer_list<double> vals) {
    return std::all_of(vals.begin(), vals.end(), [](double v) { return std::isfinite(v); });
}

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
    double coeffScale = 0.0;
    for (double c : coeffs) {
        coeffScale = std::max(coeffScale, std::abs(c));
    }
    const double derivTol = std::max(std::numeric_limits<double>::min(), coeffScale * 1e-14);
    const double valTol = std::max(std::numeric_limits<double>::min(), coeffScale * 1e-15);

    for (int iter = 0; iter < 6; ++iter) {
        auto val = evalPoly(coeffs, root);
        auto deriv = evalPolyDeriv(coeffs, root);
        if (!std::isfinite(val.real()) || !std::isfinite(val.imag())
            || !std::isfinite(deriv.real()) || !std::isfinite(deriv.imag())) {
            break;
        }
        if (std::abs(deriv) <= derivTol || std::abs(val) <= valTol) {
            break;
        }
        auto delta = val / deriv;
        const auto candidate = root - delta;
        if (!std::isfinite(candidate.real()) || !std::isfinite(candidate.imag())) {
            break;
        }
        root = candidate;
        if (std::abs(delta) <= std::max(std::numeric_limits<double>::min(), 1e-14 * std::abs(root))) {
            break;
        }
    }

    // Scale-relative & residual-checked zero snapping so genuinely tiny roots are not zeroed out
    if (root.imag() != 0.0 && std::abs(root.imag()) <= 1e-10 * std::abs(root.real())) {
        const std::complex<double> snapped(root.real(), 0.0);
        if (std::abs(evalPoly(coeffs, snapped)) <= std::abs(evalPoly(coeffs, root)) * 10.0 + valTol) {
            root.imag(0.0);
        }
    }
    if (root.real() != 0.0 && std::abs(root.real()) <= 1e-10 * std::abs(root.imag())) {
        const std::complex<double> snapped(0.0, root.imag());
        if (std::abs(evalPoly(coeffs, snapped)) <= std::abs(evalPoly(coeffs, root)) * 10.0 + valTol) {
            root.real(0.0);
        }
    }
    if (!coeffs.isEmpty() && std::abs(root) <= 1e-14 &&
        std::abs(evalPoly(coeffs, std::complex<double>(0.0, 0.0))) <= std::abs(evalPoly(coeffs, root))) {
        root = std::complex<double>(0.0, 0.0);
    }
}

static QString formatComponent(double v, int precision) {
    if (v == 0.0) {
        return QString::number(0.0, 'f', precision);
    }
    const double absV = std::abs(v);
    if (absV < 1e-4 || absV >= 1e9) {
        return QString::number(v, 'g', precision);
    }
    return QString::number(v, 'f', precision);
}

QString PolynomialSolver::formatRoot(const std::complex<double>& root, int precision) {
    double r = root.real();
    double i = root.imag();
    const double mag = std::abs(root);
    const double relTol = 1e-9 * mag;

    if (i == 0.0 || std::abs(i) <= relTol) {
        return formatComponent(r, precision);
    }
    if (r == 0.0 || std::abs(r) <= relTol) {
        if (std::abs(i - 1.0) < 1e-9) return "i";
        if (std::abs(i + 1.0) < 1e-9) return "-i";
        return QString("%1 i").arg(formatComponent(i, precision));
    }

    QString sign = (i >= 0.0) ? "+" : "-";
    double absI = std::abs(i);
    QString iStr = (std::abs(absI - 1.0) < 1e-9) ? "i" : QString("%1 i").arg(formatComponent(absI, precision));

    return QString("%1 %2 %3").arg(formatComponent(r, precision), sign, iStr);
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
                g.multiplicity += r.multiplicity;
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
    if (!allFinite({a, b})) {
        res.summary = "Invalid non-finite coefficient (NaN or Inf)";
        return res;
    }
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
    if (!allFinite({a, b, c})) {
        PolynomialResult res;
        res.degree = 2;
        res.coefficients = {a, b, c};
        res.summary = "Invalid non-finite coefficient (NaN or Inf)";
        return res;
    }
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
    if (!allFinite({a, b, c, d})) {
        PolynomialResult res;
        res.degree = 3;
        res.coefficients = {a, b, c, d};
        res.summary = "Invalid non-finite coefficient (NaN or Inf)";
        return res;
    }
    const double maxTail = std::max({std::abs(b), std::abs(c), std::abs(d)});
    if (a == 0.0 || (maxTail > 0.0 && std::abs(a) <= 1e-12 * maxTail)) {
        return solveQuadratic(b, c, d);
    }

    PolynomialResult res;
    res.degree = 3;
    res.coefficients = {a, b, c, d};
    res.equationString = formatEquation(res.coefficients);

    double A = b / a;
    double B = c / a;
    double C = d / a;

    const double rootScale = std::max({std::abs(A), std::sqrt(std::abs(B)), std::cbrt(std::abs(C))});
    int scaleExp = 0;
    if (rootScale > 0.0) {
        std::frexp(rootScale, &scaleExp);
        A = std::ldexp(A, -scaleExp);
        B = std::ldexp(B, -2 * scaleExp);
        C = std::ldexp(C, -3 * scaleExp);
    }
    const QList<double> scaledCoeffs = {1.0, A, B, C};

    double p = B - (A * A) / 3.0;
    double q = C - (A * B) / 3.0 + (2.0 * A * A * A) / 27.0;

    const double t1 = (q / 2.0) * (q / 2.0);
    const double t2 = (p / 3.0) * (p / 3.0) * (p / 3.0);
    double delta = t1 + t2;
    const double deltaTol = (rootScale > 0.0)
        ? std::max(1e-12 * std::max(t1, std::abs(t2)), 1e-28)
        : 0.0;
    res.discriminant = (std::abs(delta) <= deltaTol) ? 0.0 : std::ldexp(delta, 6 * scaleExp);
    res.hasDiscriminant = true;

    QList<ComplexRoot> rawRoots;

    if (delta > deltaTol) {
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

        polishRoot(scaledCoeffs, r1.value);
        polishRoot(scaledCoeffs, r2.value);
        polishRoot(scaledCoeffs, r3.value);
        r1.value = std::complex<double>(std::ldexp(r1.value.real(), scaleExp), std::ldexp(r1.value.imag(), scaleExp));
        r2.value = std::complex<double>(std::ldexp(r2.value.real(), scaleExp), std::ldexp(r2.value.imag(), scaleExp));
        r3.value = std::complex<double>(std::ldexp(r3.value.real(), scaleExp), std::ldexp(r3.value.imag(), scaleExp));
        r1.formatted = formatRoot(r1.value);
        r2.formatted = formatRoot(r2.value);
        r3.formatted = formatRoot(r3.value);

        rawRoots << r1 << r2 << r3;
        res.realRootCount = 1;
        res.complexPairCount = 1;
        res.summary = "One real root and two complex conjugate roots (Cardano's formula)";
    } else if (delta < -deltaTol) {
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

        polishRoot(scaledCoeffs, r1.value);
        polishRoot(scaledCoeffs, r2.value);
        polishRoot(scaledCoeffs, r3.value);
        r1.value = std::complex<double>(std::ldexp(r1.value.real(), scaleExp), std::ldexp(r1.value.imag(), scaleExp));
        r2.value = std::complex<double>(std::ldexp(r2.value.real(), scaleExp), std::ldexp(r2.value.imag(), scaleExp));
        r3.value = std::complex<double>(std::ldexp(r3.value.real(), scaleExp), std::ldexp(r3.value.imag(), scaleExp));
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

        polishRoot(scaledCoeffs, r1.value);
        polishRoot(scaledCoeffs, r2.value);
        polishRoot(scaledCoeffs, r3.value);
        r1.value = std::complex<double>(std::ldexp(r1.value.real(), scaleExp), std::ldexp(r1.value.imag(), scaleExp));
        r2.value = std::complex<double>(std::ldexp(r2.value.real(), scaleExp), std::ldexp(r2.value.imag(), scaleExp));
        r3.value = std::complex<double>(std::ldexp(r3.value.real(), scaleExp), std::ldexp(r3.value.imag(), scaleExp));
        r1.formatted = formatRoot(r1.value);
        r2.formatted = formatRoot(r2.value);
        r3.formatted = formatRoot(r3.value);

        rawRoots << r1 << r2 << r3;
        res.realRootCount = 3;
        res.summary = "Multiple real roots (Δ = 0)";
    }

    const double groupTol = (rootScale > 0.0) ? std::ldexp(1e-6, scaleExp) : 1e-6;
    groupRoots(rawRoots, groupTol);
    res.roots = rawRoots;
    return res;
}

PolynomialResult PolynomialSolver::solveQuartic(double a, double b, double c, double d, double e) {
    if (!allFinite({a, b, c, d, e})) {
        PolynomialResult res;
        res.degree = 4;
        res.coefficients = {a, b, c, d, e};
        res.summary = "Invalid non-finite coefficient (NaN or Inf)";
        return res;
    }
    const double maxTail = std::max({std::abs(b), std::abs(c), std::abs(d), std::abs(e)});
    if (a == 0.0 || (maxTail > 0.0 && std::abs(a) <= 1e-12 * maxTail)) {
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

    const double rootScale = std::max({
        std::abs(A),
        std::sqrt(std::abs(B)),
        std::cbrt(std::abs(C)),
        std::pow(std::abs(D), 0.25)
    });
    int scaleExp = 0;
    if (rootScale > 0.0) {
        std::frexp(rootScale, &scaleExp);
        A = std::ldexp(A, -scaleExp);
        B = std::ldexp(B, -2 * scaleExp);
        C = std::ldexp(C, -3 * scaleExp);
        D = std::ldexp(D, -4 * scaleExp);
    }
    const QList<double> scaledCoeffs = {1.0, A, B, C, D};

    double p = B - (3.0 * A * A) / 8.0;
    double q = C - (A * B) / 2.0 + (A * A * A) / 8.0;
    double r = D - (A * C) / 4.0 + (A * A * B) / 16.0 - (3.0 * A * A * A * A) / 256.0;

    QList<ComplexRoot> rawRoots;

    auto solveBiquadratic = [&]() {
        // Biquadratic equation: y^4 + p y^2 + r = 0
        // Let z = y^2 -> z^2 + p z + r = 0
        auto zRes = solveQuadratic(1.0, p, r);
        for (const auto& zRoot : zRes.roots) {
            std::complex<double> sqrtZ = std::sqrt(zRoot.value);
            std::complex<double> y1 = sqrtZ;
            std::complex<double> y2 = -sqrtZ;

            ComplexRoot r1{y1 - A / 4.0, zRoot.multiplicity, false, ""};
            ComplexRoot r2{y2 - A / 4.0, zRoot.multiplicity, false, ""};
            polishRoot(scaledCoeffs, r1.value);
            polishRoot(scaledCoeffs, r2.value);
            r1.isReal = (r1.value.imag() == 0.0 || std::abs(r1.value.imag()) <= 1e-9 * std::abs(r1.value));
            r2.isReal = (r2.value.imag() == 0.0 || std::abs(r2.value.imag()) <= 1e-9 * std::abs(r2.value));
            r1.value = std::complex<double>(std::ldexp(r1.value.real(), scaleExp), std::ldexp(r1.value.imag(), scaleExp));
            r2.value = std::complex<double>(std::ldexp(r2.value.real(), scaleExp), std::ldexp(r2.value.imag(), scaleExp));
            r1.formatted = formatRoot(r1.value);
            r2.formatted = formatRoot(r2.value);

            rawRoots << r1 << r2;
        }
        res.summary = "Quartic resolved via Biquadratic reduction (q = 0)";
    };

    const double qTol = 1e-11 * std::max({1.0, std::abs(p), std::sqrt(std::abs(r))});
    if (std::abs(q) <= qTol) {
        solveBiquadratic();
    } else {
        // Resolvent cubic in m: m^3 + p m^2 + ((p^2 - 4r)/4) m - q^2/8 = 0
        double c2 = p;
        double c1 = (p * p - 4.0 * r) / 4.0;
        double c0 = -(q * q) / 8.0;

        auto cubicRes = solveCubic(1.0, c2, c1, c0);
        // Any nonzero root m of the resolvent cubic yields a valid factorization.
        // Prefer a well-conditioned real root m > 0, otherwise fall back to the root with largest |m|
        // (guaranteed |S| = sqrt(2|m|) >= |q|^(1/3) by Vieta's formulas).
        double maxMag = 0.0;
        for (const auto& cr : cubicRes.roots) {
            maxMag = std::max(maxMag, std::abs(cr.value));
        }

        std::complex<double> m(0.0, 0.0);
        bool foundM = false;
        for (const auto& cr : cubicRes.roots) {
            if (cr.isReal && cr.value.real() > 0.0 && cr.value.real() >= 1e-4 * maxMag) {
                if (!foundM || cr.value.real() > m.real()) {
                    m = std::complex<double>(cr.value.real(), 0.0);
                    foundM = true;
                }
            }
        }

        if (!foundM) {
            for (const auto& cr : cubicRes.roots) {
                if (!foundM || std::abs(cr.value) > std::abs(m)) {
                    m = cr.value;
                    foundM = true;
                }
            }
        }

        const std::complex<double> S = foundM ? std::sqrt(2.0 * m) : std::complex<double>(0.0, 0.0);
        QList<std::complex<double>> yList;
        if (!foundM || std::abs(S) < 1e-12) {
            // Defensive Durand-Kerner fallback so nonzero q is never discarded into biquadratic form
            QList<std::complex<double>> z = {
                std::complex<double>(1.0, 0.0),
                std::complex<double>(0.4, 0.9),
                std::complex<double>(-0.65, 0.72),
                std::complex<double>(-0.91, -0.3)
            };
            for (int iter = 0; iter < 100; ++iter) {
                double maxDelta = 0.0;
                for (int i = 0; i < 4; ++i) {
                    std::complex<double> denom(1.0, 0.0);
                    for (int j = 0; j < 4; ++j) {
                        if (i != j) denom *= (z[i] - z[j]);
                    }
                    if (std::abs(denom) <= 1e-30) continue;
                    const std::complex<double> delta = evalPoly(scaledCoeffs, z[i]) / denom;
                    z[i] -= delta;
                    maxDelta = std::max(maxDelta, std::abs(delta));
                }
                if (maxDelta < 1e-14) break;
            }
            yList = z;
        } else {
            auto solveMonicQuadratic = [](const std::complex<double>& B, const std::complex<double>& C) {
                const std::complex<double> disc = B * B - 4.0 * C;
                const std::complex<double> sqrtD = std::sqrt(disc);
                const std::complex<double> rPlus = (-B + sqrtD) / 2.0;
                const std::complex<double> rMinus = (-B - sqrtD) / 2.0;
                const std::complex<double> bigRoot = (std::abs(rPlus) >= std::abs(rMinus)) ? rPlus : rMinus;
                const std::complex<double> smallRoot = (std::abs(bigRoot) > 0.0) ? (C / bigRoot) : std::complex<double>(0.0, 0.0);
                return std::pair<std::complex<double>, std::complex<double>>{bigRoot, smallRoot};
            };

            // Quadratic 1: y^2 - S y + (p/2 + m + q/(2S)) = 0
            const auto [y1, y2] = solveMonicQuadratic(-S, p / 2.0 + m + q / (2.0 * S));
            // Quadratic 2: y^2 + S y + (p/2 + m - q/(2S)) = 0
            const auto [y3, y4] = solveMonicQuadratic(S, p / 2.0 + m - q / (2.0 * S));

            const std::complex<double> shift(A / 4.0, 0.0);
            yList = {y1 - shift, y2 - shift, y3 - shift, y4 - shift};
        }

        for (auto val : yList) {
            polishRoot(scaledCoeffs, val);
            ComplexRoot cr;
            cr.isReal = (val.imag() == 0.0 || std::abs(val.imag()) <= 1e-9 * std::abs(val));
            cr.value = std::complex<double>(std::ldexp(val.real(), scaleExp), std::ldexp(val.imag(), scaleExp));
            cr.multiplicity = 1;
            cr.formatted = formatRoot(cr.value);
            rawRoots.append(cr);
        }
        res.summary = "Quartic resolved via Ferrari's method (Resolvent Cubic reduction)";
    }

    const double groupTol = (rootScale > 0.0) ? std::ldexp(1e-6, scaleExp) : 1e-6;
    groupRoots(rawRoots, groupTol);
    res.roots = rawRoots;

    int rCount = 0;
    int cCount = 0;
    for (const auto& root : res.roots) {
        if (root.isReal) {
            rCount += root.multiplicity;
        } else {
            cCount += root.multiplicity;
        }
    }
    res.realRootCount = rCount;
    res.complexPairCount = cCount / 2;

    return res;
}

PolynomialResult PolynomialSolver::solve(const QList<double>& coeffs) {
    if (std::any_of(coeffs.cbegin(), coeffs.cend(), [](double v) { return !std::isfinite(v); })) {
        PolynomialResult res;
        res.degree = coeffs.isEmpty() ? 0 : static_cast<int>(coeffs.size()) - 1;
        res.coefficients = coeffs;
        res.summary = "Invalid non-finite coefficient (NaN or Inf)";
        return res;
    }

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
