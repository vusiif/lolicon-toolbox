#pragma once

#include <QString>
#include <QColor>
#include <vector>
#include <string>

namespace kmap {

enum class CellState : quint8 {
    Zero = 0,
    One = 1,
    DontCare = 2
};

struct Implicant {
    std::string mask;           // Binary string with '0', '1', '-' (e.g. "0-1-")
    std::vector<int> minterms;  // Minterm indices covered by this implicant
    bool isEssential = false;
    QColor color;
};

struct KMapSolution {
    bool valid = false;
    QString errorMessage;
    int varCount = 4;
    std::vector<QString> varNames; // Default: "A", "B", "C", "D"...

    std::vector<Implicant> primeImplicants;
    std::vector<Implicant> essentialPrimeImplicants;
    std::vector<Implicant> minimalCoverSop;
    std::vector<Implicant> minimalCoverPos;

    QString sopExpression;
    QString posExpression;
    QString verilogCode;
    QString cCode;

    int mintermCount = 0;
    int dontCareCount = 0;
    int totalLiterals = 0;
    double solveTimeMs = 0.0;

    std::vector<QString> stepLogs;
};

} // namespace kmap
