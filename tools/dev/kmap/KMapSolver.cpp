#include "KMapSolver.h"

#include <QRegularExpression>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <algorithm>
#include <bit>
#include <cmath>
#include <set>
#include <map>

namespace kmap {

namespace {

struct Term {
    std::string mask;
    std::vector<int> minterms;
    bool combined = false;
};

int countOnes(const std::string& s) {
    int count = 0;
    for (char c : s) {
        if (c == '1') ++count;
    }
    return count;
}

std::string intToBinMask(int val, int bits) {
    std::string s(bits, '0');
    for (int i = bits - 1; i >= 0; --i) {
        s[bits - 1 - i] = ((val >> i) & 1) ? '1' : '0';
    }
    return s;
}

constexpr size_t kMaxSearchStates = 500000;

// Branch-and-bound exact minimum set cover with lower-bound pruning and state budget
void searchMinCover(size_t pos,
                    uint64_t uncoveredMask,
                    const std::vector<size_t>& activePIs,
                    const std::vector<uint64_t>& piCoverMasks,
                    const std::vector<int>& piLiteralCounts,
                    const std::vector<uint64_t>& suffixCoverMasks,
                    std::vector<size_t>& currentSelection,
                    int currentLiterals,
                    std::vector<size_t>& bestSelection,
                    int& bestLiterals,
                    size_t& statesVisited) {
    if (uncoveredMask == 0) {
        if (bestSelection.empty() || currentSelection.size() < bestSelection.size() ||
            (currentSelection.size() == bestSelection.size() && currentLiterals < bestLiterals)) {
            bestSelection = currentSelection;
            bestLiterals = currentLiterals;
        }
        return;
    }

    if (pos >= activePIs.size() || statesVisited >= kMaxSearchStates) {
        return;
    }
    ++statesVisited;

    // Prune if remaining PIs cannot possibly cover all uncovered minterms
    if ((suffixCoverMasks[pos] & uncoveredMask) != uncoveredMask) {
        return;
    }

    // Prune if current selection count already cannot beat best
    if (!bestSelection.empty() && currentSelection.size() >= bestSelection.size()) {
        return;
    }

    // Lower-bound pruning: ceil(remainingCount / maxCover)
    if (!bestSelection.empty()) {
        int maxCover = 0;
        for (size_t j = pos; j < activePIs.size(); ++j) {
            const int cov = std::popcount(piCoverMasks[activePIs[j]] & uncoveredMask);
            if (cov > maxCover) {
                maxCover = cov;
            }
        }
        if (maxCover == 0) {
            return;
        }
        const int remainingCount = std::popcount(uncoveredMask);
        const size_t minAdditional = static_cast<size_t>((remainingCount + maxCover - 1) / maxCover);
        if (currentSelection.size() + minAdditional > bestSelection.size()) {
            return;
        }
    }

    const size_t piIdx = activePIs[pos];

    // Option 1: Pick piIdx if it covers at least one uncovered minterm
    if ((piCoverMasks[piIdx] & uncoveredMask) != 0) {
        currentSelection.push_back(piIdx);
        searchMinCover(pos + 1,
                       uncoveredMask & ~piCoverMasks[piIdx],
                       activePIs,
                       piCoverMasks,
                       piLiteralCounts,
                       suffixCoverMasks,
                       currentSelection,
                       currentLiterals + piLiteralCounts[piIdx],
                       bestSelection,
                       bestLiterals,
                       statesVisited);
        currentSelection.pop_back();
    }

    // Option 2: Skip piIdx
    searchMinCover(pos + 1,
                   uncoveredMask,
                   activePIs,
                   piCoverMasks,
                   piLiteralCounts,
                   suffixCoverMasks,
                   currentSelection,
                   currentLiterals,
                   bestSelection,
                   bestLiterals,
                   statesVisited);
}

const std::vector<QColor> loopPalette = {
    QColor(64, 158, 255, 180),  // Light Blue
    QColor(103, 194, 58, 180),  // Light Green
    QColor(230, 162, 60, 180),  // Orange
    QColor(245, 108, 108, 180), // Coral
    QColor(155, 89, 182, 180),  // Purple
    QColor(26, 188, 156, 180),  // Teal
    QColor(233, 30, 99, 180),   // Pink
    QColor(243, 156, 18, 180)   // Gold
};

} // namespace

std::vector<int> KMapSolver::generateGrayCode(int bits) {
    if (bits <= 0) return {0};
    const int count = 1 << bits;
    std::vector<int> code(count);
    for (int i = 0; i < count; ++i) {
        code[i] = i ^ (i >> 1);
    }
    return code;
}

QString KMapSolver::formatSopTerm(const std::string& mask, const std::vector<QString>& varNames) {
    QString term;
    for (size_t i = 0; i < mask.size() && i < varNames.size(); ++i) {
        if (mask[i] == '1') {
            term += varNames[i];
        } else if (mask[i] == '0') {
            term += varNames[i] + "'";
        }
    }
    return term.isEmpty() ? QStringLiteral("1") : term;
}

QString KMapSolver::formatPosTerm(const std::string& mask, const std::vector<QString>& varNames) {
    QStringList literals;
    for (size_t i = 0; i < mask.size() && i < varNames.size(); ++i) {
        if (mask[i] == '0') {
            literals << varNames[i];
        } else if (mask[i] == '1') {
            literals << (varNames[i] + "'");
        }
    }
    if (literals.isEmpty()) {
        return QStringLiteral("0");
    }
    if (literals.size() == 1) {
        return literals.first();
    }
    return QString("(%1)").arg(literals.join(" + "));
}

KMapSolution KMapSolver::solve(int varCount,
                              const std::vector<CellState>& cellStates,
                              const std::vector<QString>& customVarNames) {
    std::vector<int> ones;
    std::vector<int> dontCares;
    const int total = 1 << varCount;
    for (int i = 0; i < total && i < static_cast<int>(cellStates.size()); ++i) {
        if (cellStates[i] == CellState::One) {
            ones.push_back(i);
        } else if (cellStates[i] == CellState::DontCare) {
            dontCares.push_back(i);
        }
    }
    return solve(varCount, ones, dontCares, customVarNames);
}

KMapSolution KMapSolver::solve(int varCount,
                              const std::vector<int>& ones,
                              const std::vector<int>& dontCares,
                              const std::vector<QString>& customVarNames) {
    KMapSolution sol;
    sol.varCount = std::clamp(varCount, 2, 6);

    // Setup variable names
    const std::vector<QString> defaultNames = {"A", "B", "C", "D", "E", "F"};
    sol.varNames = defaultNames;
    if (static_cast<int>(customVarNames.size()) >= sol.varCount) {
        for (int i = 0; i < sol.varCount; ++i) {
            sol.varNames[i] = customVarNames[i];
        }
    }
    sol.varNames.resize(sol.varCount);

    const int totalMinterms = 1 << sol.varCount;

    // Filter valid indices
    std::vector<int> validOnes;
    for (int m : ones) {
        if (m >= 0 && m < totalMinterms) validOnes.push_back(m);
    }
    std::sort(validOnes.begin(), validOnes.end());
    validOnes.erase(std::unique(validOnes.begin(), validOnes.end()), validOnes.end());

    std::vector<int> validDcs;
    for (int d : dontCares) {
        if (d >= 0 && d < totalMinterms &&
            std::find(validOnes.begin(), validOnes.end(), d) == validOnes.end()) {
            validDcs.push_back(d);
        }
    }
    std::sort(validDcs.begin(), validDcs.end());
    validDcs.erase(std::unique(validDcs.begin(), validDcs.end()), validDcs.end());

    QElapsedTimer timer;
    timer.start();

    // Trivial Case 1: No 1s -> F = 0
    if (validOnes.empty()) {
        sol.valid = true;
        sol.mintermCount = 0;
        sol.dontCareCount = static_cast<int>(validDcs.size());
        sol.sopExpression = QStringLiteral("0");
        sol.posExpression = QStringLiteral("0");
        sol.verilogCode = QStringLiteral("assign Y = 1'b0;");
        sol.cCode = QStringLiteral("Y = 0;");
        sol.stepLogs.push_back(QStringLiteral("All target minterms are 0 -> Constant FALSE."));
        sol.solveTimeMs = timer.nsecsElapsed() / 1e6;
        return sol;
    }

    // Trivial Case 2: All 2^n are covered -> F = 1
    if (validOnes.size() + validDcs.size() == static_cast<size_t>(totalMinterms)) {
        sol.valid = true;
        sol.mintermCount = static_cast<int>(validOnes.size());
        sol.dontCareCount = static_cast<int>(validDcs.size());
        sol.sopExpression = QStringLiteral("1");
        sol.posExpression = QStringLiteral("1");
        sol.verilogCode = QStringLiteral("assign Y = 1'b1;");
        sol.cCode = QStringLiteral("Y = 1;");
        sol.stepLogs.push_back(QStringLiteral("All minterms covered -> Constant TRUE."));
        Implicant allOne;
        allOne.mask = std::string(sol.varCount, '-');
        allOne.minterms = validOnes;
        allOne.isEssential = true;
        allOne.color = loopPalette[0];
        sol.primeImplicants.push_back(allOne);
        sol.minimalCoverSop.push_back(allOne);
        sol.minimalCoverPos.push_back(allOne);
        sol.solveTimeMs = timer.nsecsElapsed() / 1e6;
        return sol;
    }

    // Helper lambda to run Quine-McCluskey prime implicant generation
    auto generatePIs = [varCount = sol.varCount](const std::vector<int>& targetMinterms,
                                                 const std::vector<int>& dcs) -> std::vector<Implicant> {
        std::vector<int> allMinterms = targetMinterms;
        allMinterms.insert(allMinterms.end(), dcs.begin(), dcs.end());
        std::sort(allMinterms.begin(), allMinterms.end());
        allMinterms.erase(std::unique(allMinterms.begin(), allMinterms.end()), allMinterms.end());

        // Groups by popcount
        std::map<int, std::vector<Term>> groups;
        for (int m : allMinterms) {
            Term t;
            t.mask = intToBinMask(m, varCount);
            t.minterms = {m};
            groups[countOnes(t.mask)].push_back(t);
        }

        std::vector<Term> primeList;

        while (!groups.empty()) {
            std::map<int, std::vector<Term>> nextGroups;
            bool combinedAny = false;

            for (auto it = groups.begin(); it != groups.end(); ++it) {
                const int gIdx = it->first;
                auto nextIt = groups.find(gIdx + 1);
                if (nextIt == groups.end()) continue;

                auto& listA = it->second;
                auto& listB = nextIt->second;

                for (auto& tA : listA) {
                    for (auto& tB : listB) {
                        // Check if they differ in exactly one position
                        int diffCount = 0;
                        int diffPos = -1;
                        for (int k = 0; k < varCount; ++k) {
                            if (tA.mask[k] != tB.mask[k]) {
                                if (tA.mask[k] == '-' || tB.mask[k] == '-') {
                                    diffCount = 999;
                                    break;
                                }
                                ++diffCount;
                                diffPos = k;
                            }
                        }

                        if (diffCount == 1) {
                            tA.combined = true;
                            tB.combined = true;
                            combinedAny = true;

                            Term newT;
                            newT.mask = tA.mask;
                            newT.mask[diffPos] = '-';
                            newT.minterms = tA.minterms;
                            newT.minterms.insert(newT.minterms.end(), tB.minterms.begin(), tB.minterms.end());
                            std::sort(newT.minterms.begin(), newT.minterms.end());
                            newT.minterms.erase(std::unique(newT.minterms.begin(), newT.minterms.end()), newT.minterms.end());

                            // Check duplicate in nextGroups
                            auto& nextList = nextGroups[countOnes(newT.mask)];
                            bool alreadyHas = false;
                            for (const auto& existing : nextList) {
                                if (existing.mask == newT.mask) {
                                    alreadyHas = true;
                                    break;
                                }
                            }
                            if (!alreadyHas) {
                                nextList.push_back(newT);
                            }
                        }
                    }
                }
            }

            // Collect uncombined terms
            for (const auto& pair : groups) {
                for (const auto& t : pair.second) {
                    if (!t.combined) {
                        primeList.push_back(t);
                    }
                }
            }

            if (!combinedAny) break;
            groups = nextGroups;
        }

        // Deduplicate primeList by mask
        std::vector<Implicant> pis;
        std::set<std::string> seenMasks;
        for (const auto& t : primeList) {
            if (seenMasks.insert(t.mask).second) {
                Implicant imp;
                imp.mask = t.mask;
                imp.minterms = t.minterms;
                pis.push_back(imp);
            }
        }
        return pis;
    };

    // Helper lambda to find optimal cover for a set of target minterms given PIs
    auto findOptimalCover = [](const std::vector<int>& targetMinterms,
                               std::vector<Implicant>& candidatePIs) -> std::pair<std::vector<Implicant>, std::vector<Implicant>> {
        std::vector<Implicant> essentialPIs;
        std::vector<Implicant> finalCover;

        if (targetMinterms.empty()) {
            return {essentialPIs, finalCover};
        }

        // Map minterm index to index in targetMinterms (0 to K-1)
        std::map<int, size_t> mintermToBit;
        for (size_t i = 0; i < targetMinterms.size(); ++i) {
            mintermToBit[targetMinterms[i]] = i;
        }

        // Build cover bitmasks for each PI
        std::vector<uint64_t> piCoverMasks(candidatePIs.size(), 0);
        std::vector<int> piLiterals(candidatePIs.size(), 0);

        for (size_t i = 0; i < candidatePIs.size(); ++i) {
            int litCount = 0;
            for (char c : candidatePIs[i].mask) {
                if (c != '-') ++litCount;
            }
            piLiterals[i] = litCount;

            for (int m : candidatePIs[i].minterms) {
                auto it = mintermToBit.find(m);
                if (it != mintermToBit.end()) {
                    piCoverMasks[i] |= (1ULL << it->second);
                }
            }
        }

        // Step 1: Find Essential Prime Implicants (minterms with degree 1)
        uint64_t coveredMask = 0;
        std::set<size_t> selectedPIIndices;

        for (size_t mBit = 0; mBit < targetMinterms.size(); ++mBit) {
            int coverCount = 0;
            size_t lastPI = 0;
            for (size_t p = 0; p < candidatePIs.size(); ++p) {
                if ((piCoverMasks[p] & (1ULL << mBit)) != 0) {
                    ++coverCount;
                    lastPI = p;
                }
            }
            if (coverCount == 1) {
                if (selectedPIIndices.insert(lastPI).second) {
                    candidatePIs[lastPI].isEssential = true;
                    essentialPIs.push_back(candidatePIs[lastPI]);
                    finalCover.push_back(candidatePIs[lastPI]);
                    coveredMask |= piCoverMasks[lastPI];
                }
            }
        }

        uint64_t targetMask = (targetMinterms.size() >= 64) ? ~0ULL : ((1ULL << targetMinterms.size()) - 1);
        uint64_t remainingMask = targetMask & ~coveredMask;

        if (remainingMask == 0) {
            return {essentialPIs, finalCover};
        }

        // Step 2: Branch-and-bound for remaining uncovered minterms
        std::vector<size_t> activePIs;
        for (size_t p = 0; p < candidatePIs.size(); ++p) {
            if (!selectedPIIndices.contains(p) && (piCoverMasks[p] & remainingMask) != 0) {
                activePIs.push_back(p);
            }
        }
        std::sort(activePIs.begin(), activePIs.end(), [&](size_t a, size_t b) {
            const int covA = std::popcount(piCoverMasks[a] & remainingMask);
            const int covB = std::popcount(piCoverMasks[b] & remainingMask);
            if (covA != covB) return covA > covB;
            return piLiterals[a] < piLiterals[b];
        });

        // Seed bestPick with a fast greedy cover so lower-bound pruning is active immediately
        // and the state budget always has a valid fallback cover.
        std::vector<size_t> bestPick;
        int bestLits = 0;
        {
            uint64_t greedyUncovered = remainingMask;
            std::vector<bool> used(activePIs.size(), false);
            while (greedyUncovered != 0) {
                int bestIdx = -1;
                int bestGain = 0;
                int bestLit = 999999;
                for (size_t i = 0; i < activePIs.size(); ++i) {
                    if (used[i]) continue;
                    const int gain = std::popcount(piCoverMasks[activePIs[i]] & greedyUncovered);
                    if (gain > bestGain || (gain == bestGain && gain > 0 && piLiterals[activePIs[i]] < bestLit)) {
                        bestGain = gain;
                        bestLit = piLiterals[activePIs[i]];
                        bestIdx = static_cast<int>(i);
                    }
                }
                if (bestIdx < 0) break;
                used[bestIdx] = true;
                const size_t pIdx = activePIs[bestIdx];
                bestPick.push_back(pIdx);
                bestLits += piLiterals[pIdx];
                greedyUncovered &= ~piCoverMasks[pIdx];
            }
        }
        if (bestPick.empty()) {
            bestLits = 999999;
        }

        std::vector<uint64_t> suffixCoverMasks(activePIs.size() + 1, 0);
        for (size_t i = activePIs.size(); i > 0; --i) {
            suffixCoverMasks[i - 1] = suffixCoverMasks[i] | piCoverMasks[activePIs[i - 1]];
        }

        std::vector<size_t> currentPick;
        size_t statesVisited = 0;
        searchMinCover(0, remainingMask, activePIs, piCoverMasks, piLiterals,
                       suffixCoverMasks, currentPick, 0, bestPick, bestLits, statesVisited);

        for (size_t pIdx : bestPick) {
            if (selectedPIIndices.insert(pIdx).second) {
                finalCover.push_back(candidatePIs[pIdx]);
            }
        }

        return {essentialPIs, finalCover};
    };

    // Phase 1: SOP (Sum of Products)
    sol.primeImplicants = generatePIs(validOnes, validDcs);
    auto [epiSop, coverSop] = findOptimalCover(validOnes, sol.primeImplicants);
    sol.essentialPrimeImplicants = epiSop;
    sol.minimalCoverSop = coverSop;

    // Assign colors to SOP cover
    for (size_t i = 0; i < sol.minimalCoverSop.size(); ++i) {
        sol.minimalCoverSop[i].color = loopPalette[i % loopPalette.size()];
    }

    // Format SOP Expression
    QStringList sopTerms;
    for (const auto& imp : sol.minimalCoverSop) {
        sopTerms << formatSopTerm(imp.mask, sol.varNames);
    }
    sol.sopExpression = sopTerms.isEmpty() ? QStringLiteral("0") : sopTerms.join(" + ");

    // Phase 2: POS (Product of Sums)
    // Find minterms that are 0 (not in validOnes and not in validDcs)
    std::vector<int> zeros;
    for (int i = 0; i < totalMinterms; ++i) {
        if (std::find(validOnes.begin(), validOnes.end(), i) == validOnes.end() &&
            std::find(validDcs.begin(), validDcs.end(), i) == validDcs.end()) {
            zeros.push_back(i);
        }
    }

    if (zeros.empty()) {
        sol.posExpression = QStringLiteral("1");
    } else {
        auto zeroPIs = generatePIs(zeros, validDcs);
        auto [epiZero, coverZero] = findOptimalCover(zeros, zeroPIs);
        sol.minimalCoverPos = coverZero;

        QStringList posTerms;
        for (const auto& imp : coverZero) {
            posTerms << formatPosTerm(imp.mask, sol.varNames);
        }
        sol.posExpression = posTerms.join("");
    }

    // Code generators
    // Verilog
    QStringList verilogTerms;
    for (const auto& imp : sol.minimalCoverSop) {
        QStringList lits;
        for (size_t i = 0; i < imp.mask.size() && i < sol.varNames.size(); ++i) {
            if (imp.mask[i] == '1') lits << sol.varNames[i];
            else if (imp.mask[i] == '0') lits << ("~" + sol.varNames[i]);
        }
        verilogTerms << (lits.size() > 1 ? ("(" + lits.join(" & ") + ")") : lits.join(" & "));
    }
    sol.verilogCode = QString("assign Y = %1;").arg(verilogTerms.isEmpty() ? QStringLiteral("1'b0") : verilogTerms.join(" | "));

    // C++
    QStringList cTerms;
    for (const auto& imp : sol.minimalCoverSop) {
        QStringList lits;
        for (size_t i = 0; i < imp.mask.size() && i < sol.varNames.size(); ++i) {
            if (imp.mask[i] == '1') lits << sol.varNames[i];
            else if (imp.mask[i] == '0') lits << ("!" + sol.varNames[i]);
        }
        cTerms << (lits.size() > 1 ? ("(" + lits.join(" && ") + ")") : lits.join(" && "));
    }
    sol.cCode = QString("Y = %1;").arg(cTerms.isEmpty() ? QStringLiteral("0") : cTerms.join(" || "));

    // Step logs
    sol.stepLogs.push_back(QString("Target 1-Minterms (%1): %2")
                           .arg(validOnes.size()).arg(ones.empty() ? QStringLiteral("none") : QString::number(validOnes.front())));
    sol.stepLogs.push_back(QString("Prime Implicants Found: %1").arg(sol.primeImplicants.size()));
    sol.stepLogs.push_back(QString("Essential Prime Implicants: %1").arg(sol.essentialPrimeImplicants.size()));
    sol.stepLogs.push_back(QString("Minimal SOP Cover: %1 term(s)").arg(sol.minimalCoverSop.size()));
    sol.stepLogs.push_back(QString("Minimal POS Cover: %1 term(s)").arg(sol.minimalCoverPos.size()));

    sol.mintermCount = static_cast<int>(validOnes.size());
    sol.dontCareCount = static_cast<int>(validDcs.size());
    int litCount = 0;
    for (const auto& imp : sol.minimalCoverSop) {
        for (char c : imp.mask) {
            if (c == '0' || c == '1') ++litCount;
        }
    }
    sol.totalLiterals = litCount;
    sol.solveTimeMs = timer.nsecsElapsed() / 1e6;

    sol.valid = true;
    return sol;
}

bool KMapSolver::parseExpression(int varCount,
                                const QString& expr,
                                const std::vector<QString>& varNames,
                                std::vector<CellState>& outStates,
                                QString& error) {
    varCount = std::clamp(varCount, 2, 6);
    const int total = 1 << varCount;
    outStates.assign(total, CellState::Zero);

    QString clean;
    clean.reserve(expr.size());
    for (const QChar ch : expr) {
        if (!ch.isSpace()) {
            clean.append(ch);
        }
    }
    if (clean.isEmpty()) {
        return true;
    }

    const uint64_t allMask = (total >= 64) ? ~0ULL : ((1ULL << total) - 1ULL);
    std::vector<QString> resolvedNames(varCount);
    std::vector<uint64_t> varMasks(varCount, 0);
    for (int v = 0; v < varCount; ++v) {
        resolvedNames[v] = (v < static_cast<int>(varNames.size())) ? varNames[v] : QString(QChar('A' + v));
        for (int m = 0; m < total; ++m) {
            if (((m >> (varCount - 1 - v)) & 1) != 0) {
                varMasks[v] |= (1ULL << m);
            }
        }
    }

    struct Parser {
        const QString& input;
        const std::vector<QString>& names;
        const std::vector<uint64_t>& masks;
        uint64_t allMask;
        QString& error;
        qsizetype pos = 0;
        bool ok = true;

        int matchVarAt(qsizetype at) const {
            int matchedVar = -1;
            qsizetype matchedLen = 0;
            const QStringView tail = QStringView(input).mid(at);
            for (int v = 0; v < static_cast<int>(names.size()); ++v) {
                if (!names[v].isEmpty() && tail.startsWith(names[v], Qt::CaseInsensitive)) {
                    if (names[v].length() > matchedLen) {
                        matchedVar = v;
                        matchedLen = names[v].length();
                    }
                }
            }
            return matchedVar;
        }

        bool startsUnary() const {
            if (pos >= input.size()) return false;
            const QChar c = input[pos];
            if (c == '(' || c == '!' || c == '~' || c == '0' || c == '1') return true;
            return matchVarAt(pos) != -1;
        }

        uint64_t parseOr() {
            uint64_t val = parseAnd();
            while (ok && pos < input.size() && (input[pos] == '+' || input[pos] == '|')) {
                ++pos;
                val |= parseAnd();
            }
            return val;
        }

        uint64_t parseAnd() {
            uint64_t val = parseUnary();
            while (ok && pos < input.size()) {
                if (input[pos] == '&' || input[pos] == '*') {
                    ++pos;
                    val &= parseUnary();
                } else if (startsUnary()) {
                    val &= parseUnary();
                } else {
                    break;
                }
            }
            return val;
        }

        uint64_t parseUnary() {
            if (!ok) return 0;
            if (pos < input.size() && (input[pos] == '!' || input[pos] == '~')) {
                ++pos;
                if (pos >= input.size()) {
                    error = QCoreApplication::translate("KMapSolver", "Trailing negation operator.");
                    ok = false;
                    return 0;
                }
                return (~parseUnary()) & allMask;
            }
            uint64_t val = parsePrimary();
            while (ok && pos < input.size() && (input[pos] == '\'' || input[pos] == '`')) {
                ++pos;
                val = (~val) & allMask;
            }
            return val;
        }

        uint64_t parsePrimary() {
            if (!ok) return 0;
            if (pos >= input.size()) {
                error = QCoreApplication::translate("KMapSolver", "Unexpected end of expression.");
                ok = false;
                return 0;
            }
            if (input[pos] == '(') {
                ++pos;
                const uint64_t val = parseOr();
                if (!ok) return 0;
                if (pos >= input.size() || input[pos] != ')') {
                    error = QCoreApplication::translate("KMapSolver", "Missing closing parenthesis ')'.");
                    ok = false;
                    return 0;
                }
                ++pos;
                return val;
            }
            const int matchedVar = matchVarAt(pos);
            if (matchedVar != -1) {
                pos += names[matchedVar].length();
                return masks[matchedVar];
            }
            if (input[pos] == '0') {
                ++pos;
                return 0ULL;
            }
            if (input[pos] == '1') {
                ++pos;
                return allMask;
            }
            error = QCoreApplication::translate("KMapSolver", "Unrecognized variable token at: %1").arg(input.mid(pos));
            ok = false;
            return 0;
        }
    };

    Parser parser{clean, resolvedNames, varMasks, allMask, error};
    const uint64_t resultMask = parser.parseOr();
    if (!parser.ok) {
        return false;
    }
    if (parser.pos < clean.size()) {
        error = QCoreApplication::translate("KMapSolver", "Unexpected token at: %1").arg(clean.mid(parser.pos));
        return false;
    }

    for (int m = 0; m < total; ++m) {
        outStates[m] = ((resultMask >> m) & 1ULL) != 0 ? CellState::One : CellState::Zero;
    }
    return true;
}

} // namespace kmap
