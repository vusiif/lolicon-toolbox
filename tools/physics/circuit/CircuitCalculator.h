#pragma once

#include "CircuitTypes.h"
#include <optional>
#include <QList>
#include <QString>

namespace circuit {

class CircuitCalculator {
public:
    static std::optional<double> parseEngineeringValue(const QString& input);
    static QString formatEngineeringValue(double value, const QString& baseUnit, int precision = 3);

    static QList<double> parseResistorList(const QString& input);

    static ParallelResistorResult calculateParallel(const QList<double>& resistors,
                                                   double appliedVoltage = 0.0);

    static TwoParallelResult calculateTwoParallel(double r1, double r2);

    static ReactanceResult calculateReactance(double frequencyHz,
                                             double capacitanceF,
                                             double inductanceH);

    static ResonanceResult calculateResonance(std::optional<double> frequencyHz,
                                             std::optional<double> inductanceH,
                                             std::optional<double> capacitanceF);
};

} // namespace circuit
