#pragma once

#include <complex>
#include <QList>
#include <QString>

namespace poly {

struct ComplexRoot {
    std::complex<double> value{0.0, 0.0};
    int multiplicity{1};
    bool isReal{true};
    QString formatted;
};

struct PolynomialResult {
    int degree{0};
    QList<double> coefficients; // [a_n, a_{n-1}, ..., a_0]
    QList<ComplexRoot> roots;
    int realRootCount{0};
    int complexPairCount{0};
    double discriminant{0.0};
    bool hasDiscriminant{false};
    QString equationString;
    QString summary;
};

} // namespace poly
