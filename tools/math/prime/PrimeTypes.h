#pragma once

#include <QString>
#include <vector>
#include <cstdint>

namespace prime {

struct FactorTerm {
    uint64_t prime = 0;
    int exponent = 0;
};

struct PrimeAnalysisResult {
    uint64_t number = 0;
    bool isPrime = false;
    bool isComposite = false;
    bool isSpecial = false; // 0 or 1
    QString statusDescription; // e.g. "Prime Number", "Composite Number"

    std::vector<FactorTerm> primeFactors;
    QString factorizationExpression; // e.g. "2^4 × 3^3 × 5^2 × 7"

    uint64_t divisorCount = 0;       // tau(n)
    QString divisorSum;             // Exact decimal sigma(n), which can exceed uint64_t.
    std::vector<uint64_t> allDivisors; // sorted list
    bool divisorsTruncated = false;

    uint64_t prevPrime = 0;
    uint64_t nextPrime = 0;

    double calculationTimeMs = 0.0;
};

} // namespace prime
