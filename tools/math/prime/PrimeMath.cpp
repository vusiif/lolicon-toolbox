#include "PrimeMath.h"

#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QStringList>
#include <algorithm>
#include <numeric>
#include <map>

#if defined(_MSC_VER) && defined(_M_X64)
#include <immintrin.h>
#include <intrin.h>
#endif

namespace prime {

namespace {

uint64_t addMod(uint64_t a, uint64_t b, uint64_t mod)
{
    return a >= mod - b ? a - (mod - b) : a + b;
}

QString sumDivisors(const std::vector<uint64_t>& divisors)
{
    // Decimal chunks keep the sum exact even when it exceeds uint64_t.
    constexpr uint64_t base = 1000000000;
    uint64_t low = 0;
    uint64_t middle = 0;
    uint64_t high = 0;
    for (const uint64_t divisor : divisors) {
        low += divisor % base;
        middle += (divisor / base) % base + low / base;
        high += divisor / (base * base) + middle / base;
        low %= base;
        middle %= base;
    }
    if (high != 0)
        return QString("%1%2%3").arg(high).arg(middle, 9, 10, QChar('0')).arg(low, 9, 10, QChar('0'));
    if (middle != 0)
        return QString("%1%2").arg(middle).arg(low, 9, 10, QChar('0'));
    return QString::number(low);
}

} // namespace

uint64_t PrimeMath::mulMod(uint64_t a, uint64_t b, uint64_t m) {
    if (m <= 1) return 0;
    a %= m;
    b %= m;
#if defined(_MSC_VER) && defined(_M_X64)
    unsigned __int64 high;
    unsigned __int64 low = _umul128(a, b, &high);
    unsigned __int64 rem;
    _udiv128(high, low, m, &rem);
    return rem;
#elif defined(__SIZEOF_INT128__)
    return static_cast<uint64_t>((static_cast<unsigned __int128>(a) * b) % m);
#else
    uint64_t res = 0;
    a %= m;
    while (b > 0) {
        if (b & 1) res = addMod(res, a, m);
        a = addMod(a, a, m);
        b >>= 1;
    }
    return res;
#endif
}

uint64_t PrimeMath::powerMod(uint64_t base, uint64_t exp, uint64_t mod) {
    if (mod <= 1) return 0;
    uint64_t res = 1;
    base %= mod;
    while (exp > 0) {
        if (exp & 1) res = mulMod(res, base, mod);
        base = mulMod(base, base, mod);
        exp >>= 1;
    }
    return res;
}

bool PrimeMath::isPrime(uint64_t n) {
    if (n < 2) return false;
    if (n == 2 || n == 3 || n == 5 || n == 7) return true;
    if (n % 2 == 0 || n % 3 == 0 || n % 5 == 0 || n % 7 == 0) return false;

    // Small primes list check
    static const uint64_t smallPrimes[] = {
        11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97
    };
    for (uint64_t p : smallPrimes) {
        if (n == p) return true;
        if (n % p == 0) return false;
    }

    if (n < 100) return true;

    // Write n - 1 = 2^s * d with d odd
    uint64_t d = n - 1;
    int s = 0;
    while ((d & 1) == 0) {
        d >>= 1;
        ++s;
    }

    // Deterministic Miller-Rabin bases for 64-bit integers
    static const uint64_t bases[] = {2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37};

    for (uint64_t a : bases) {
        if (n <= a) break;
        uint64_t x = powerMod(a, d, n);
        if (x == 1 || x == n - 1) continue;

        bool composite = true;
        for (int r = 1; r < s; ++r) {
            x = mulMod(x, x, n);
            if (x == n - 1) {
                composite = false;
                break;
            }
        }
        if (composite) return false;
    }

    return true;
}

namespace {

uint64_t pollardRho(uint64_t n) {
    if (n % 2 == 0) return 2;
    if (n % 3 == 0) return 3;
    if (n % 5 == 0) return 5;

    auto* rng = QRandomGenerator::global();
    while (true) {
        uint64_t x = rng->bounded(static_cast<quint64>(n - 2)) + 2;
        uint64_t y = x;
        uint64_t c = rng->bounded(static_cast<quint64>(n - 1)) + 1;
        uint64_t d = 1;

        auto f = [&](uint64_t val) {
            return addMod(PrimeMath::mulMod(val, val, n), c, n);
        };

        while (d == 1) {
            x = f(x);
            y = f(f(y));
            uint64_t diff = (x > y) ? (x - y) : (y - x);
            d = std::gcd(diff, n);
        }

        if (d != n) {
            return d;
        }
    }
}

void factorizeHelper(uint64_t n, std::vector<uint64_t>& factors) {
    if (n <= 1) return;
    if (PrimeMath::isPrime(n)) {
        factors.push_back(n);
        return;
    }
    uint64_t d = pollardRho(n);
    factorizeHelper(d, factors);
    factorizeHelper(n / d, factors);
}

} // namespace

std::vector<uint64_t> PrimeMath::factorize(uint64_t n) {
    std::vector<uint64_t> factors;
    if (n <= 1) return factors;

    // Trial division with small primes
    static const uint64_t trialPrimes[] = {
        2, 3, 5, 7, 11, 13, 17, 19, 23, 29, 31, 37, 41, 43, 47, 53, 59, 61, 67, 71, 73, 79, 83, 89, 97
    };

    for (uint64_t p : trialPrimes) {
        while (n % p == 0) {
            factors.push_back(p);
            n /= p;
        }
    }

    if (n > 1) {
        factorizeHelper(n, factors);
    }

    std::sort(factors.begin(), factors.end());
    return factors;
}

PrimeAnalysisResult PrimeMath::analyze(uint64_t n) {
    QElapsedTimer timer;
    timer.start();

    PrimeAnalysisResult res;
    res.number = n;

    if (n <= 1) {
        res.isSpecial = true;
        res.isPrime = false;
        res.isComposite = false;
        res.statusDescription = (n == 0) ? QStringLiteral("Zero (Neither Prime nor Composite)")
                                         : QStringLiteral("One (Unit, Neither Prime nor Composite)");
        res.factorizationExpression = (n == 0) ? QStringLiteral("0") : QStringLiteral("1");
        res.divisorCount = (n == 1) ? 1 : 0;
        res.divisorSum = QString::number(n);
        if (n == 1) res.allDivisors = {1};
        res.nextPrime = 2;
        res.prevPrime = 0;
        res.calculationTimeMs = timer.nsecsElapsed() / 1e6;
        return res;
    }

    res.isPrime = isPrime(n);
    res.isComposite = !res.isPrime;
    res.statusDescription = res.isPrime ? QStringLiteral("Prime Number (素数 / 质数)")
                                        : QStringLiteral("Composite Number (合数)");

    // Factorize
    const auto rawFactors = factorize(n);

    // Group into prime powers
    std::map<uint64_t, int> counts;
    for (uint64_t f : rawFactors) {
        counts[f]++;
    }

    QStringList exprParts;
    uint64_t divCount = 1;

    for (const auto& [p, exp] : counts) {
        FactorTerm term;
        term.prime = p;
        term.exponent = exp;
        res.primeFactors.push_back(term);

        if (exp == 1) {
            exprParts << QString::number(p);
        } else {
            exprParts << QString("%1^%2").arg(p).arg(exp);
        }

        divCount *= (exp + 1);

    }

    res.factorizationExpression = exprParts.join(" × ");
    res.divisorCount = divCount;

    // Generate all divisors
    std::vector<uint64_t> divisors = {1};
    for (const auto& term : res.primeFactors) {
        const size_t curSize = divisors.size();
        uint64_t pPow = 1;
        for (int e = 1; e <= term.exponent; ++e) {
            pPow *= term.prime;
            for (size_t i = 0; i < curSize; ++i) {
                divisors.push_back(divisors[i] * pPow);
            }
        }
    }
    std::sort(divisors.begin(), divisors.end());
    res.divisorSum = sumDivisors(divisors);

    const size_t maxDisplayDivisors = 2000;
    if (divisors.size() > maxDisplayDivisors) {
        res.allDivisors.assign(divisors.begin(), divisors.begin() + maxDisplayDivisors);
        res.divisorsTruncated = true;
    } else {
        res.allDivisors = divisors;
    }

    // Adjacent primes
    res.prevPrime = findPrevPrime(n);
    res.nextPrime = findNextPrime(n);

    res.calculationTimeMs = timer.nsecsElapsed() / 1e6;
    return res;
}

uint64_t PrimeMath::findNextPrime(uint64_t n) {
    if (n <= 1) return 2;
    if (n == 2) return 3;

    const uint64_t step = (n % 2 == 0) ? 1 : 2;
    if (n > UINT64_MAX - step) return 0;
    uint64_t cur = n + step;
    while (true) {
        if (isPrime(cur)) return cur;
        if (cur > UINT64_MAX - 2) return 0; // Overflow guard
        cur += 2;
    }
}

uint64_t PrimeMath::findPrevPrime(uint64_t n) {
    if (n <= 2) return 0;
    if (n == 3) return 2;

    uint64_t cur = (n % 2 == 0) ? (n - 1) : (n - 2);
    while (true) {
        if (isPrime(cur)) return cur;
        if (cur <= 2) return (cur == 2) ? 2 : 0;
        cur -= 2;
    }
}

} // namespace prime
