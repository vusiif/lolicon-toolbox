#pragma once

#include "KMapTypes.h"
#include <vector>
#include <string>

namespace kmap {

class KMapSolver {
public:
    // Solve K-Map from cell states (size must be 2^varCount)
    static KMapSolution solve(int varCount,
                             const std::vector<CellState>& cellStates,
                             const std::vector<QString>& customVarNames = {});

    // Solve from explicit minterms and don't cares
    static KMapSolution solve(int varCount,
                             const std::vector<int>& ones,
                             const std::vector<int>& dontCares,
                             const std::vector<QString>& customVarNames = {});

    // Parse Boolean expression (e.g. "A'B + BC'D + A'C") into cell states
    static bool parseExpression(int varCount,
                               const QString& expr,
                               const std::vector<QString>& varNames,
                               std::vector<CellState>& outStates,
                               QString& error);

    // Helpers to generate Gray code indices for K-Map rows and columns
    static std::vector<int> generateGrayCode(int bits);

    // Convert an implicant mask (e.g. "0-1-") to SOP term (e.g. "A'C")
    static QString formatSopTerm(const std::string& mask, const std::vector<QString>& varNames);

    // Convert an implicant mask (e.g. "0-1-") to POS term (e.g. "(A + C')")
    static QString formatPosTerm(const std::string& mask, const std::vector<QString>& varNames);
};

} // namespace kmap
