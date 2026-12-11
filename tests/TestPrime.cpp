#include <QTest>
#include "PrimeMath.h"
#include "PrimeTypes.h"

using namespace prime;

class TestPrime : public QObject {
    Q_OBJECT

private slots:
    void testSmallPrimesAndComposites();
    void testLargePrimes();
    void testCarmichaelNumbers();
    void testFactorizationSmall();
    void testFactorization75600();
    void testLargeSemiprimeFactorization();
    void testAdjacentPrimes();
    void testDivisorSumAndCount();
    void testMulModUnreducedInputs();
};

void TestPrime::testSmallPrimesAndComposites() {
    QVERIFY(!PrimeMath::isPrime(0));
    QVERIFY(!PrimeMath::isPrime(1));
    QVERIFY(PrimeMath::isPrime(2));
    QVERIFY(PrimeMath::isPrime(3));
    QVERIFY(!PrimeMath::isPrime(4));
    QVERIFY(PrimeMath::isPrime(5));
    QVERIFY(!PrimeMath::isPrime(6));
    QVERIFY(PrimeMath::isPrime(7));
    QVERIFY(!PrimeMath::isPrime(8));
    QVERIFY(!PrimeMath::isPrime(9));
    QVERIFY(PrimeMath::isPrime(97));
    QVERIFY(!PrimeMath::isPrime(100));
}

void TestPrime::testLargePrimes() {
    // 2^31 - 1
    QVERIFY(PrimeMath::isPrime(2147483647ULL));
    // 10^9 + 7
    QVERIFY(PrimeMath::isPrime(1000000007ULL));
    // 10^9 + 9
    QVERIFY(PrimeMath::isPrime(1000000009ULL));
    // Mersenne Prime 2^61 - 1
    QVERIFY(PrimeMath::isPrime(2305843009213693951ULL));
}

void TestPrime::testCarmichaelNumbers() {
    // Carmichael numbers pass naive Fermat primality test, Miller-Rabin must detect them as composite
    QVERIFY(!PrimeMath::isPrime(561ULL));   // 3 * 11 * 17
    QVERIFY(!PrimeMath::isPrime(1105ULL));  // 5 * 13 * 17
    QVERIFY(!PrimeMath::isPrime(1729ULL));  // 7 * 13 * 19
    QVERIFY(!PrimeMath::isPrime(2465ULL));  // 5 * 17 * 29
    QVERIFY(!PrimeMath::isPrime(2821ULL));  // 7 * 13 * 31
    QVERIFY(!PrimeMath::isPrime(6601ULL));  // 7 * 23 * 41
}

void TestPrime::testFactorizationSmall() {
    auto f12 = PrimeMath::factorize(12);
    QCOMPARE(f12, (std::vector<uint64_t>{2, 2, 3}));

    auto f97 = PrimeMath::factorize(97);
    QCOMPARE(f97, (std::vector<uint64_t>{97}));

    auto f100 = PrimeMath::factorize(100);
    QCOMPARE(f100, (std::vector<uint64_t>{2, 2, 5, 5}));
}

void TestPrime::testFactorization75600() {
    // 75600 = 2^4 * 3^3 * 5^2 * 7
    auto res = PrimeMath::analyze(75600);
    QCOMPARE(res.isPrime, false);
    QCOMPARE(res.isComposite, true);
    QCOMPARE(res.factorizationExpression, QStringLiteral("2^4 × 3^3 × 5^2 × 7"));

    // tau(75600) = (4+1)*(3+1)*(2+1)*(1+1) = 5 * 4 * 3 * 2 = 120
    QCOMPARE(res.divisorCount, 120ULL);
    QCOMPARE(res.allDivisors.size(), 120);

    QCOMPARE(res.allDivisors.front(), 1ULL);
    QCOMPARE(res.allDivisors.back(), 75600ULL);

    // Verify all divisors actually divide 75600
    for (uint64_t d : res.allDivisors) {
        QVERIFY(75600 % d == 0);
    }
}

void TestPrime::testLargeSemiprimeFactorization() {
    // Product of two distinct primes: 1000003 * 1000033 = 1000036000099
    uint64_t p1 = 1000003ULL;
    uint64_t p2 = 1000033ULL;
    uint64_t n = p1 * p2;

    auto res = PrimeMath::analyze(n);
    QCOMPARE(res.isPrime, false);
    QCOMPARE(res.primeFactors.size(), 2);
    QCOMPARE(res.primeFactors[0].prime, p1);
    QCOMPARE(res.primeFactors[1].prime, p2);
}

void TestPrime::testAdjacentPrimes() {
    QCOMPARE(PrimeMath::findNextPrime(10), 11ULL);
    QCOMPARE(PrimeMath::findNextPrime(11), 13ULL);
    QCOMPARE(PrimeMath::findNextPrime(1), 2ULL);
    QCOMPARE(PrimeMath::findNextPrime(2), 3ULL);

    QCOMPARE(PrimeMath::findPrevPrime(10), 7ULL);
    QCOMPARE(PrimeMath::findPrevPrime(11), 7ULL);
    QCOMPARE(PrimeMath::findPrevPrime(3), 2ULL);
    QCOMPARE(PrimeMath::findPrevPrime(2), 0ULL);
}

void TestPrime::testDivisorSumAndCount() {
    // 28 is a perfect number: sigma(28) - 28 = 28 -> sigma(28) = 56
    auto res28 = PrimeMath::analyze(28);
    QCOMPARE(res28.divisorCount, 6ULL); // 1, 2, 4, 7, 14, 28
    QCOMPARE(res28.divisorSum, QStringLiteral("56"));
    QCOMPARE(PrimeMath::analyze(13835058055282163712ULL).divisorSum,
             QStringLiteral("36893488147419103228"));
    QCOMPARE(PrimeMath::findNextPrime(UINT64_MAX), 0ULL);
}

void TestPrime::testMulModUnreducedInputs() {
    QCOMPARE(PrimeMath::mulMod(UINT64_MAX, UINT64_MAX, 1000000007ULL),
             ((UINT64_MAX % 1000000007ULL) * (UINT64_MAX % 1000000007ULL)) % 1000000007ULL);
    QCOMPARE(PrimeMath::mulMod(UINT64_MAX, 123456789ULL, 3ULL), 0ULL);
    QCOMPARE(PrimeMath::mulMod(100ULL, 200ULL, 1ULL), 0ULL);
    QCOMPARE(PrimeMath::mulMod(100ULL, 200ULL, 0ULL), 0ULL);
    // Large modulus (> 2^63) with a >= m and b >= m
    const uint64_t mod = (1ULL << 63) + 29ULL;
    const uint64_t a = mod + 7ULL;
    const uint64_t b = mod + 11ULL;
    QCOMPARE(PrimeMath::mulMod(a, b, mod), 77ULL);
}

QTEST_MAIN(TestPrime)
#include "TestPrime.moc"
