#pragma once

#include <QList>
#include <QString>

namespace circuit {

struct ParallelBranch {
    double resistance{0.0}; // Ohms
    double current{0.0};    // Amperes (if voltage > 0)
    double power{0.0};      // Watts (if voltage > 0)
    double currentRatio{0.0}; // Percentage (%)
    QString formattedResistance;
    QString formattedCurrent;
    QString formattedPower;
};

struct ParallelResistorResult {
    QList<ParallelBranch> branches;
    double equivalentResistance{0.0}; // Ohms
    double conductance{0.0};          // Siemens (S)
    double appliedVoltage{0.0};       // Volts
    double totalCurrent{0.0};         // Amperes
    double totalPower{0.0};           // Watts
    QString formattedEquivalentResistance;
    QString formattedConductance;
    QString formattedTotalCurrent;
    QString formattedTotalPower;
    QString summary;
};

struct TwoParallelResult {
    double r1{0.0};
    double r2{0.0};
    double equivalentResistance{0.0};
    QString formattedR1;
    QString formattedR2;
    QString formattedEquivalent;
    QString summary;
};

enum class CircuitNature {
    Resonant,
    Inductive,
    Capacitive
};

struct ReactanceResult {
    double frequencyHz{0.0};
    double capacitanceF{0.0};
    double inductanceH{0.0};
    double capacitiveReactanceXc{0.0}; // Ohms
    double inductiveReactanceXl{0.0};  // Ohms
    double netReactance{0.0};          // X = X_L - X_C (Ohms)
    CircuitNature nature{CircuitNature::Resonant};
    QString natureDescription;
    QString formattedFrequency;
    QString formattedCapacitance;
    QString formattedInductance;
    QString formattedXc;
    QString formattedXl;
    QString formattedNetReactance;
    QString summary;
};

struct ResonanceResult {
    double frequencyHz{0.0};
    double inductanceH{0.0};
    double capacitanceF{0.0};
    double characteristicImpedanceZ0{0.0}; // Z_0 = sqrt(L/C) (Ohms)
    QString formattedFrequency;
    QString formattedInductance;
    QString formattedCapacitance;
    QString formattedZ0;
    QString summary;
};

} // namespace circuit
