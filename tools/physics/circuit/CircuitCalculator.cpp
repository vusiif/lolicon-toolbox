#include "CircuitCalculator.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <QRegularExpression>
#include <QStringList>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

namespace circuit {

static double getMultiplier(QChar ch) {
    switch (ch.unicode()) {
    case 'T': case 't': return 1e12;
    case 'G': case 'g': return 1e9;
    case 'M': return 1e6;       // Capital M for Mega
    case 'k': case 'K': return 1e3;
    case 'm': return 1e-3;      // Small m for milli
    case 'u': case 'U': case 0x03BC: case 0x00B5: return 1e-6; // u or μ
    case 'n': case 'N': return 1e-9;
    case 'p': case 'P': return 1e-12;
    case 'f': case 'F': return 1e-15;
    case 'R': case 'r': return 1.0;
    default: return 1.0;
    }
}

std::optional<double> CircuitCalculator::parseEngineeringValue(const QString& rawInput) {
    QString s = rawInput.trimmed();
    if (s.isEmpty()) {
        return std::nullopt;
    }

    // Strip multi-char units (Ohm, ohms, Hz) case-insensitively and single-char SI units [ΩFHVWA] case-sensitively
    // so lowercase 'f' (femto) is preserved as an engineering prefix.
    s.remove(QRegularExpression(R"((ohms?|Hz)\s*$)", QRegularExpression::CaseInsensitiveOption));
    s.remove(QRegularExpression(R"([ΩFHVWA]\s*$)"));
    s = s.trimmed();
    if (s.isEmpty()) {
        return std::nullopt;
    }

    // Check for inline European schematic notation: e.g. "4k7", "2R2", "1u5", "0R47", "100R"
    static const QRegularExpression inlineRegex(R"(^(\d+)([RKMGTmunpfμ])(\d+)?$)", QRegularExpression::CaseInsensitiveOption);
    auto match = inlineRegex.match(s);
    if (match.hasMatch()) {
        QString intPart = match.captured(1);
        QChar unitChar = match.captured(2)[0];
        QString fracPart = match.captured(3);

        double base = intPart.toDouble();
        if (!fracPart.isEmpty()) {
            base += fracPart.toDouble() / std::pow(10.0, fracPart.length());
        }
        const double val = base * getMultiplier(unitChar);
        return std::isfinite(val) ? std::optional<double>(val) : std::nullopt;
    }

    // Check standard scientific or decimal with trailing prefix: e.g. "4.7k", "100u", "10M", "0.05"
    static const QRegularExpression prefixRegex(R"(^([+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?)\s*([rRkKMGTmunpfμ])?$)");
    auto matchPrefix = prefixRegex.match(s);
    if (matchPrefix.hasMatch()) {
        bool ok = false;
        double val = matchPrefix.captured(1).toDouble(&ok);
        if (!ok) {
            return std::nullopt;
        }
        QString unitCharStr = matchPrefix.captured(2);
        if (!unitCharStr.isEmpty()) {
            val *= getMultiplier(unitCharStr[0]);
        }
        return std::isfinite(val) ? std::optional<double>(val) : std::nullopt;
    }

    // Fallback: standard toDouble
    bool ok = false;
    double val = s.toDouble(&ok);
    if (ok && std::isfinite(val)) {
        return val;
    }

    return std::nullopt;
}

QString CircuitCalculator::formatEngineeringValue(double value, const QString& baseUnit, int precision) {
    if (std::isnan(value)) {
        return QString("NaN %1").arg(baseUnit);
    }
    if (std::isinf(value)) {
        return QString("∞ %1").arg(baseUnit);
    }
    if (value == 0.0) {
        return QString("0 %1").arg(baseUnit);
    }

    double absVal = std::abs(value);
    double scale = 1.0;
    QString prefix;

    if (absVal >= 1e12) {
        scale = 1e12;
        prefix = "T";
    } else if (absVal >= 1e9) {
        scale = 1e9;
        prefix = "G";
    } else if (absVal >= 1e6) {
        scale = 1e6;
        prefix = "M";
    } else if (absVal >= 1e3) {
        scale = 1e3;
        prefix = "k";
    } else if (absVal >= 1.0) {
        scale = 1.0;
        prefix = "";
    } else if (absVal >= 1e-3) {
        scale = 1e-3;
        prefix = "m";
    } else if (absVal >= 1e-6) {
        scale = 1e-6;
        prefix = "μ";
    } else if (absVal >= 1e-9) {
        scale = 1e-9;
        prefix = "n";
    } else if (absVal >= 1e-12) {
        scale = 1e-12;
        prefix = "p";
    } else {
        scale = 1e-15;
        prefix = "f";
    }

    double displayVal = value / scale;
    QString numStr = QString::number(displayVal, 'f', precision);
    // Trim trailing zeroes after decimal point
    if (numStr.contains('.')) {
        while (numStr.endsWith('0')) {
            numStr.chop(1);
        }
        if (numStr.endsWith('.')) {
            numStr.chop(1);
        }
    }

    if (prefix.isEmpty()) {
        return QString("%1 %2").arg(numStr, baseUnit).trimmed();
    }
    return QString("%1 %2%3").arg(numStr, prefix, baseUnit);
}

QList<double> CircuitCalculator::parseResistorList(const QString& input) {
    QList<double> result;
    // Split by commas, semicolons, whitespace, or newlines
    QStringList tokens = input.split(QRegularExpression(R"([,\s;]+)"), Qt::SkipEmptyParts);
    for (const auto& token : tokens) {
        auto valOpt = parseEngineeringValue(token);
        if (valOpt && *valOpt > 0.0) {
            result.append(*valOpt);
        }
    }
    return result;
}

ParallelResistorResult CircuitCalculator::calculateParallel(const QList<double>& resistors,
                                                           double appliedVoltage) {
    ParallelResistorResult result;
    result.appliedVoltage = appliedVoltage;

    if (resistors.isEmpty()) {
        result.summary = "No valid resistors provided";
        return result;
    }

    double minR = std::numeric_limits<double>::infinity();
    for (double r : resistors) {
        if (std::isfinite(r) && r > 0.0) {
            minR = std::min(minR, r);
        }
    }

    if (std::isfinite(minR) && minR > 0.0) {
        double scaledSum = 0.0;
        for (double r : resistors) {
            if (std::isfinite(r) && r > 0.0) {
                scaledSum += (minR / r);
            }
        }
        if (std::isfinite(scaledSum) && scaledSum > 0.0) {
            const double eqR = minR / scaledSum;
            result.equivalentResistance = std::isfinite(eqR) ? eqR : 0.0;
            const double cond = scaledSum / minR;
            result.conductance = std::isfinite(cond) ? cond : 0.0;
        }
    }

    result.formattedEquivalentResistance = formatEngineeringValue(result.equivalentResistance, "Ω");
    result.formattedConductance = formatEngineeringValue(result.conductance, "S");

    if (std::isfinite(appliedVoltage) && appliedVoltage > 0.0 && result.equivalentResistance > 0.0) {
        result.totalCurrent = appliedVoltage / result.equivalentResistance;
        result.totalPower = appliedVoltage * result.totalCurrent;

        result.formattedTotalCurrent = formatEngineeringValue(result.totalCurrent, "A");
        result.formattedTotalPower = formatEngineeringValue(result.totalPower, "W");
    }

    for (double r : resistors) {
        ParallelBranch b;
        b.resistance = r;
        b.formattedResistance = formatEngineeringValue(r, "Ω");
        if (std::isfinite(appliedVoltage) && appliedVoltage > 0.0 && std::isfinite(r) && r > 0.0) {
            b.current = appliedVoltage / r;
            b.power = b.current * appliedVoltage;
            b.formattedCurrent = formatEngineeringValue(b.current, "A");
            b.formattedPower = formatEngineeringValue(b.power, "W");
            if (std::isfinite(result.totalCurrent) && result.totalCurrent > 0.0) {
                b.currentRatio = (b.current / result.totalCurrent) * 100.0;
            }
        }
        result.branches.append(b);
    }

    result.summary = QString("Equivalent Resistance: %1 (Conductance: %2)")
        .arg(result.formattedEquivalentResistance, result.formattedConductance);

    return result;
}

TwoParallelResult CircuitCalculator::calculateTwoParallel(double r1, double r2) {
    TwoParallelResult result;
    result.r1 = r1;
    result.r2 = r2;

    if (!std::isfinite(r1) || !std::isfinite(r2) || r1 <= 0.0 || r2 <= 0.0) {
        result.summary = "Invalid resistor values (must be > 0)";
        return result;
    }

    const double smaller = std::min(r1, r2);
    const double larger = std::max(r1, r2);
    const double eq = smaller / (1.0 + smaller / larger);
    result.equivalentResistance = std::isfinite(eq) ? eq : 0.0;
    result.formattedR1 = formatEngineeringValue(r1, "Ω");
    result.formattedR2 = formatEngineeringValue(r2, "Ω");
    result.formattedEquivalent = formatEngineeringValue(result.equivalentResistance, "Ω");

    result.summary = QString("%1 ∥ %2 = %3")
        .arg(result.formattedR1, result.formattedR2, result.formattedEquivalent);

    return result;
}

ReactanceResult CircuitCalculator::calculateReactance(double frequencyHz,
                                                     double capacitanceF,
                                                     double inductanceH) {
    ReactanceResult result;
    result.frequencyHz = frequencyHz;
    result.capacitanceF = capacitanceF;
    result.inductanceH = inductanceH;

    result.formattedFrequency = formatEngineeringValue(frequencyHz, "Hz");
    result.formattedCapacitance = formatEngineeringValue(capacitanceF, "F");
    result.formattedInductance = formatEngineeringValue(inductanceH, "H");

    double omega = 2.0 * M_PI * frequencyHz;

    // X_L = omega * L
    if (std::isfinite(frequencyHz) && std::isfinite(inductanceH) && std::isfinite(omega)
        && frequencyHz > 0.0 && inductanceH > 0.0) {
        const double xl = omega * inductanceH;
        result.inductiveReactanceXl = std::isfinite(xl) ? xl : 0.0;
    } else {
        result.inductiveReactanceXl = 0.0;
    }

    // X_C = 1 / (omega * C)
    if (std::isfinite(frequencyHz) && std::isfinite(capacitanceF) && std::isfinite(omega)
        && frequencyHz > 0.0 && capacitanceF > 0.0) {
        const double denom = omega * capacitanceF;
        const double xc = (denom > 0.0 && std::isfinite(denom)) ? (1.0 / denom) : 0.0;
        result.capacitiveReactanceXc = std::isfinite(xc) ? xc : 0.0;
    } else {
        result.capacitiveReactanceXc = 0.0;
    }

    const double net = result.inductiveReactanceXl - result.capacitiveReactanceXc;
    result.netReactance = std::isfinite(net) ? net : 0.0;

    result.formattedXc = formatEngineeringValue(result.capacitiveReactanceXc, "Ω");
    result.formattedXl = formatEngineeringValue(result.inductiveReactanceXl, "Ω");
    result.formattedNetReactance = formatEngineeringValue(std::abs(result.netReactance), "Ω");

    if (capacitanceF > 0.0 && inductanceH > 0.0) {
        const double scale = std::max(result.inductiveReactanceXl, result.capacitiveReactanceXc);
        const double tol = scale * 1e-9;
        if (std::abs(result.netReactance) <= tol) {
            result.nature = CircuitNature::Resonant;
            result.natureDescription = "Resonant (谐振状态, X_L = X_C)";
        } else if (result.netReactance > 0.0) {
            result.nature = CircuitNature::Inductive;
            result.natureDescription = "Inductive (感性状态, X_L > X_C)";
        } else {
            result.nature = CircuitNature::Capacitive;
            result.natureDescription = "Capacitive (容性状态, X_C > X_L)";
        }
    } else if (inductanceH > 0.0) {
        result.nature = CircuitNature::Inductive;
        result.natureDescription = "Purely Inductive (纯感性)";
    } else if (capacitanceF > 0.0) {
        result.nature = CircuitNature::Capacitive;
        result.natureDescription = "Purely Capacitive (纯容性)";
    } else {
        result.nature = CircuitNature::Resonant;
        result.natureDescription = "Resistive / None";
    }

    result.summary = QString("X_C = %1, X_L = %2, Net X = %3 (%4)")
        .arg(result.formattedXc, result.formattedXl, result.formattedNetReactance, result.natureDescription);

    return result;
}

ResonanceResult CircuitCalculator::calculateResonance(std::optional<double> freqHz,
                                                     std::optional<double> indH,
                                                     std::optional<double> capF) {
    ResonanceResult result;
    const auto isValidPositive = [](const std::optional<double>& v) {
        return v.has_value() && std::isfinite(*v) && *v > 0.0;
    };

    bool valid = false;
    if (!freqHz.has_value() && isValidPositive(indH) && isValidPositive(capF)) {
        // Solve for f_0 = 1 / (2 * pi * sqrt(L) * sqrt(C))
        double l = *indH;
        double c = *capF;
        const double sqrtL = std::sqrt(l);
        const double sqrtC = std::sqrt(c);
        const double denom = 2.0 * M_PI * sqrtL * sqrtC;
        const double f0 = (denom > 0.0 && std::isfinite(denom)) ? (1.0 / denom) : 0.0;
        const double z0 = (sqrtC > 0.0) ? (sqrtL / sqrtC) : 0.0;
        if (std::isfinite(f0) && f0 > 0.0 && std::isfinite(z0) && z0 > 0.0) {
            result.frequencyHz = f0;
            result.inductanceH = l;
            result.capacitanceF = c;
            result.characteristicImpedanceZ0 = z0;
            valid = true;
        }
    } else if (!indH.has_value() && isValidPositive(freqHz) && isValidPositive(capF)) {
        // Solve for L = 1 / ((2 * pi * f_0)^2 * C)
        double f = *freqHz;
        double c = *capF;
        double omega = 2.0 * M_PI * f;
        const double lVal = (std::isfinite(omega) && omega > 0.0) ? ((1.0 / omega) / (omega * c)) : 0.0;
        const double z0 = (std::isfinite(lVal) && lVal > 0.0) ? (std::sqrt(lVal) / std::sqrt(c)) : 0.0;
        if (std::isfinite(lVal) && lVal > 0.0 && std::isfinite(z0) && z0 > 0.0) {
            result.inductanceH = lVal;
            result.frequencyHz = f;
            result.capacitanceF = c;
            result.characteristicImpedanceZ0 = z0;
            valid = true;
        }
    } else if (!capF.has_value() && isValidPositive(freqHz) && isValidPositive(indH)) {
        // Solve for C = 1 / ((2 * pi * f_0)^2 * L)
        double f = *freqHz;
        double l = *indH;
        double omega = 2.0 * M_PI * f;
        const double cVal = (std::isfinite(omega) && omega > 0.0) ? ((1.0 / omega) / (omega * l)) : 0.0;
        const double z0 = (std::isfinite(cVal) && cVal > 0.0) ? (std::sqrt(l) / std::sqrt(cVal)) : 0.0;
        if (std::isfinite(cVal) && cVal > 0.0 && std::isfinite(z0) && z0 > 0.0) {
            result.capacitanceF = cVal;
            result.frequencyHz = f;
            result.inductanceH = l;
            result.characteristicImpedanceZ0 = z0;
            valid = true;
        }
    }

    if (!valid) {
        result.summary = "Invalid input: two positive finite parameters are required";
        return result;
    }

    result.formattedFrequency = formatEngineeringValue(result.frequencyHz, "Hz");
    result.formattedInductance = formatEngineeringValue(result.inductanceH, "H");
    result.formattedCapacitance = formatEngineeringValue(result.capacitanceF, "F");
    result.formattedZ0 = formatEngineeringValue(result.characteristicImpedanceZ0, "Ω");

    result.summary = QString("f_0 = %1, L = %2, C = %3, Z_0 = %4")
        .arg(result.formattedFrequency, result.formattedInductance, result.formattedCapacitance, result.formattedZ0);

    return result;
}

} // namespace circuit
