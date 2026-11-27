#pragma once

#include "PrimeTypes.h"
#include <vector>
#include <cstdint>

namespace prime {

class PrimeMath {
public:
    // Deterministic 100% exact primality test for all 64-bit unsigned integers
    static bool isPrime(uint64_t n);

    // Find all prime factors using trial division + Pollard's rho
    static std::vector<uint64_t> factorize(uint64_t n);

    // Full analysis of number n: factors, expression, divisors, adjacent primes
    static PrimeAnalysisResult analyze(uint64_t n);

    // Find adjacent primes
    static uint64_t findNextPrime(uint64_t n);
    static uint64_t findPrevPrime(uint64_t n);

    // 64-bit modular arithmetic helpers
    static uint64_t mulMod(uint64_t a, uint64_t b, uint64_t m);
    static uint64_t powerMod(uint64_t base, uint64_t exp, uint64_t mod);
};

} // namespace prime
