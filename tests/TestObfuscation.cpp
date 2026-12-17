#include <QtTest>
#include "ImageObfuscator.h"
#include <limits>
#include <set>
#include <vector>

using namespace obfuscation;

class TestObfuscation : public QObject {
    Q_OBJECT

private slots:
    void testNullInput();
    void testGilbertCurveBijectivity();
    void testOffsetCalculation();
    void testLosslessRoundTrip();
    void testCustomKeys();
    void testOddDimensions();
    void testAllAlgorithmsRoundTrip();
    void testAllAlgorithmsOddDimensions();
    void testKeySensitivity();
    void testMd5ShuffleDeterminism();
    void testLcgSeedDeterminism();
    void testImageMetrics();
    void testPixelCapGuard();
    void testLargeKeyOffsetAndLongLcgSeed();
};

void TestObfuscation::testNullInput() {
    QImage nullImg;
    auto res1 = ImageObfuscator::obfuscate(nullImg);
    QVERIFY(!res1.success);

    auto res2 = ImageObfuscator::deobfuscate(nullImg);
    QVERIFY(!res2.success);

    ScrambleOptions opt;
    opt.algorithm = ScrambleAlgorithm::LcgShuffle;
    opt.stringKey = "test";
    auto res3 = ImageObfuscator::obfuscate(nullImg, opt);
    QVERIFY(!res3.success);
}

void TestObfuscation::testGilbertCurveBijectivity() {
    const std::vector<std::pair<int, int>> testSizes = {
        {1, 1},
        {4, 4},
        {5, 7},
        {16, 9},
        {33, 21}
    };

    for (const auto& [w, h] : testSizes) {
        const auto curve = ImageObfuscator::generateGilbertCurve(w, h);
        QCOMPARE(static_cast<int>(curve.size()), w * h);

        std::set<std::pair<int, int>> uniquePts;
        for (const auto& pt : curve) {
            QVERIFY(pt.x() >= 0 && pt.x() < w);
            QVERIFY(pt.y() >= 0 && pt.y() < h);
            uniquePts.insert({pt.x(), pt.y()});
        }
        // Bijective: every coordinate must appear exactly once
        QCOMPARE(static_cast<int>(uniquePts.size()), w * h);
    }
}

void TestObfuscation::testOffsetCalculation() {
    // 10x10 = 100 pixels: round(0.6180339887... * 100) = 62
    QCOMPARE(ImageObfuscator::calculateOffset(10, 10, 1.0), 62);

    // 100x100 = 10000 pixels: round(0.6180339887... * 10000) = 6180
    QCOMPARE(ImageObfuscator::calculateOffset(100, 100, 1.0), 6180);
}

void TestObfuscation::testLosslessRoundTrip() {
    const int w = 48;
    const int h = 36;
    QImage orig(w, h, QImage::Format_ARGB32);

    // Fill with distinct color gradient
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            orig.setPixel(x, y, qRgba((x * 5) % 256, (y * 7) % 256, (x * y) % 256, 255));
        }
    }

    // Step 1: Obfuscate
    const auto obfRes = ImageObfuscator::obfuscate(orig, 1.0);
    QVERIFY(obfRes.success);
    QCOMPARE(obfRes.resultImage.size(), QSize(w, h));

    // Verify it is actually scrambled (not equal to original)
    bool isDifferent = false;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (orig.pixel(x, y) != obfRes.resultImage.pixel(x, y)) {
                isDifferent = true;
                break;
            }
        }
        if (isDifferent) break;
    }
    QVERIFY(isDifferent);

    // Step 2: De-obfuscate / Restore
    const auto deobfRes = ImageObfuscator::deobfuscate(obfRes.resultImage, 1.0);
    QVERIFY(deobfRes.success);
    QCOMPARE(deobfRes.resultImage.size(), QSize(w, h));

    // Step 3: Verify 100% pixel-exact lossless restoration
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            QCOMPARE(deobfRes.resultImage.pixel(x, y), orig.pixel(x, y));
        }
    }
}

void TestObfuscation::testCustomKeys() {
    const int w = 32;
    const int h = 32;
    QImage orig(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            orig.setPixel(x, y, qRgb(x * 8, y * 8, (x + y) * 4));
        }
    }

    const double key1 = 1.0;
    const double key2 = 2.5;

    const auto obf1 = ImageObfuscator::obfuscate(orig, key1);
    const auto obf2 = ImageObfuscator::obfuscate(orig, key2);

    QVERIFY(obf1.success && obf2.success);
    // Different keys should yield different offsets
    QVERIFY(obf1.offset != obf2.offset);

    // Restoring key2 with key2 succeeds
    const auto restored2 = ImageObfuscator::deobfuscate(obf2.resultImage, key2);
    QVERIFY(restored2.success);
    QCOMPARE(restored2.resultImage.pixel(5, 5), orig.pixel(5, 5));

    // Restoring key2 with key1 fails to match original
    const auto wrongRestore = ImageObfuscator::deobfuscate(obf2.resultImage, key1);
    QVERIFY(wrongRestore.success);
    QVERIFY(wrongRestore.resultImage.pixel(5, 5) != orig.pixel(5, 5));
}

void TestObfuscation::testOddDimensions() {
    // Test prime/odd dimensions (71 x 53)
    const int w = 71;
    const int h = 53;
    QImage orig(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            orig.setPixel(x, y, qRgba((x * 3) % 255, (y * 5) % 255, 100, 255));
        }
    }

    const auto obf = ImageObfuscator::obfuscate(orig, 1.0);
    QVERIFY(obf.success);

    const auto restored = ImageObfuscator::deobfuscate(obf.resultImage, 1.0);
    QVERIFY(restored.success);

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            QCOMPARE(restored.resultImage.pixel(x, y), orig.pixel(x, y));
        }
    }
}

void TestObfuscation::testAllAlgorithmsRoundTrip() {
    const int w = 64;
    const int h = 64; // Use 64x64 so all algorithms including Block (32x32 grid) maintain exact dimensions
    QImage orig(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            orig.setPixel(x, y, qRgba((x * 7) % 256, (y * 11) % 256, ((x + 1) * (y + 1)) % 256, 255));
        }
    }

    const std::vector<ScrambleAlgorithm> algorithms = {
        ScrambleAlgorithm::Tomato,
        ScrambleAlgorithm::Block,
        ScrambleAlgorithm::RowPixel,
        ScrambleAlgorithm::PerPixel,
        ScrambleAlgorithm::PicEncryptRow,
        ScrambleAlgorithm::PicEncryptRowColumn,
        ScrambleAlgorithm::LcgShuffle
    };

    for (auto algo : algorithms) {
        ScrambleOptions opts;
        opts.algorithm = algo;
        opts.doubleKey = (algo == ScrambleAlgorithm::Tomato) ? 1.0 : 0.666;
        opts.stringKey = "TestSecret2026";
        opts.blockCount = 32;

        const auto obf = ImageObfuscator::obfuscate(orig, opts);
        QVERIFY2(obf.success, QString("Algorithm %1 failed to obfuscate").arg(static_cast<int>(algo)).toUtf8());
        QCOMPARE(obf.resultImage.size(), QSize(w, h));

        // Ensure pixels are actually altered
        bool different = false;
        for (int y = 0; y < h && !different; ++y) {
            for (int x = 0; x < w; ++x) {
                if (orig.pixel(x, y) != obf.resultImage.pixel(x, y)) {
                    different = true;
                    break;
                }
            }
        }
        QVERIFY2(different, QString("Algorithm %1 did not scramble pixels").arg(static_cast<int>(algo)).toUtf8());

        // Restore
        const auto restored = ImageObfuscator::deobfuscate(obf.resultImage, opts);
        QVERIFY2(restored.success, QString("Algorithm %1 failed to deobfuscate").arg(static_cast<int>(algo)).toUtf8());
        QCOMPARE(restored.resultImage.size(), QSize(w, h));

        // Exact 100% lossless pixel restoration check
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                QCOMPARE(restored.resultImage.pixel(x, y), orig.pixel(x, y));
            }
        }
    }
}

void TestObfuscation::testAllAlgorithmsOddDimensions() {
    // Test odd and non-32 divisible dimensions (71 x 53)
    const int w = 71;
    const int h = 53;
    QImage orig(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            orig.setPixel(x, y, qRgba((x * 9) % 256, (y * 13) % 256, (x + y * 2) % 256, 255));
        }
    }

    const std::vector<ScrambleAlgorithm> algorithms = {
        ScrambleAlgorithm::Tomato,
        ScrambleAlgorithm::Block,
        ScrambleAlgorithm::RowPixel,
        ScrambleAlgorithm::PerPixel,
        ScrambleAlgorithm::PicEncryptRow,
        ScrambleAlgorithm::PicEncryptRowColumn,
        ScrambleAlgorithm::LcgShuffle
    };

    for (auto algo : algorithms) {
        ScrambleOptions opts;
        opts.algorithm = algo;
        opts.doubleKey = (algo == ScrambleAlgorithm::Tomato) ? 1.0 : 0.666;
        opts.stringKey = "OddSizePass123";
        opts.blockCount = 32;

        const auto obf = ImageObfuscator::obfuscate(orig, opts);
        QVERIFY2(obf.success, QString("Odd dims: algo %1 failed obfuscation").arg(static_cast<int>(algo)).toUtf8());

        if (algo == ScrambleAlgorithm::Block) {
            // BlockScramble pads to nearest multiple of 32 (71->96, 53->64)
            QCOMPARE(obf.resultImage.size(), QSize(96, 64));
            const auto restored = ImageObfuscator::deobfuscate(obf.resultImage, opts);
            QVERIFY2(restored.success, "Odd dims: Block failed deobfuscation");
            QCOMPARE(restored.resultImage.size(), QSize(96, 64));
            // Original w x h region must be 100% perfectly preserved
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    QCOMPARE(restored.resultImage.pixel(x, y), orig.pixel(x, y));
                }
            }
        } else {
            // Non-block algorithms strictly preserve exact w x h dimensions
            QCOMPARE(obf.resultImage.size(), QSize(w, h));
            const auto restored = ImageObfuscator::deobfuscate(obf.resultImage, opts);
            QVERIFY2(restored.success, QString("Odd dims: algo %1 failed deobfuscation").arg(static_cast<int>(algo)).toUtf8());
            QCOMPARE(restored.resultImage.size(), QSize(w, h));

            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    QCOMPARE(restored.resultImage.pixel(x, y), orig.pixel(x, y));
                }
            }
        }
    }
}

void TestObfuscation::testKeySensitivity() {
    const int w = 32;
    const int h = 32;
    QImage orig(w, h, QImage::Format_ARGB32);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            orig.setPixel(x, y, qRgb((x * 17) % 256, (y * 23) % 256, (x * y) % 256));
        }
    }

    // String key algorithm: LcgShuffle
    {
        ScrambleOptions optAlpha;
        optAlpha.algorithm = ScrambleAlgorithm::LcgShuffle;
        optAlpha.stringKey = "PasswordAlpha";

        ScrambleOptions optBeta;
        optBeta.algorithm = ScrambleAlgorithm::LcgShuffle;
        optBeta.stringKey = "PasswordBeta";

        const auto obf = ImageObfuscator::obfuscate(orig, optAlpha);
        QVERIFY(obf.success);

        // Deobfuscate with wrong key (Beta)
        const auto wrongRestore = ImageObfuscator::deobfuscate(obf.resultImage, optBeta);
        QVERIFY(wrongRestore.success);
        bool matchWrong = true;
        for (int y = 0; y < h && matchWrong; ++y) {
            for (int x = 0; x < w; ++x) {
                if (wrongRestore.resultImage.pixel(x, y) != orig.pixel(x, y)) {
                    matchWrong = false;
                    break;
                }
            }
        }
        QVERIFY(!matchWrong);

        // Deobfuscate with correct key (Alpha)
        const auto correctRestore = ImageObfuscator::deobfuscate(obf.resultImage, optAlpha);
        QVERIFY(correctRestore.success);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                QCOMPARE(correctRestore.resultImage.pixel(x, y), orig.pixel(x, y));
            }
        }
    }

    // Double key algorithm: PicEncryptRow
    {
        ScrambleOptions optAlpha;
        optAlpha.algorithm = ScrambleAlgorithm::PicEncryptRow;
        optAlpha.doubleKey = 0.555;

        ScrambleOptions optBeta;
        optBeta.algorithm = ScrambleAlgorithm::PicEncryptRow;
        optBeta.doubleKey = 0.777;

        const auto obf = ImageObfuscator::obfuscate(orig, optAlpha);
        QVERIFY(obf.success);

        // Deobfuscate with wrong key
        const auto wrongRestore = ImageObfuscator::deobfuscate(obf.resultImage, optBeta);
        QVERIFY(wrongRestore.success);
        bool matchWrong = true;
        for (int y = 0; y < h && matchWrong; ++y) {
            for (int x = 0; x < w; ++x) {
                if (wrongRestore.resultImage.pixel(x, y) != orig.pixel(x, y)) {
                    matchWrong = false;
                    break;
                }
            }
        }
        QVERIFY(!matchWrong);

        // Deobfuscate with correct key
        const auto correctRestore = ImageObfuscator::deobfuscate(obf.resultImage, optAlpha);
        QVERIFY(correctRestore.success);
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                QCOMPARE(correctRestore.resultImage.pixel(x, y), orig.pixel(x, y));
            }
        }
    }
}

void TestObfuscation::testMd5ShuffleDeterminism() {
    const QString key = "MyDeterministicKey2026";
    const int count = 50;

    auto perm1 = ImageObfuscator::shuffleMd5(key, count);
    auto perm2 = ImageObfuscator::shuffleMd5(key, count);

    QCOMPARE(static_cast<int>(perm1.size()), count);
    QCOMPARE(perm1, perm2);

    // Verify it's a valid permutation of [0, count)
    std::set<int32_t> elements(perm1.begin(), perm1.end());
    QCOMPARE(static_cast<int>(elements.size()), count);
    for (int i = 0; i < count; ++i) {
        QVERIFY(elements.find(i) != elements.end());
    }
}

void TestObfuscation::testLcgSeedDeterminism() {
    // Numeric string should parse directly as integer
    int64_t numSeed1 = ImageObfuscator::stringToLcgSeed("987654321");
    int64_t numSeed2 = ImageObfuscator::stringToLcgSeed("987654321");
    QCOMPARE(numSeed1, 987654321LL);
    QCOMPARE(numSeed1, numSeed2);

    // Text string uses polynomial hash
    int64_t textSeed1 = ImageObfuscator::stringToLcgSeed("Password123");
    int64_t textSeed2 = ImageObfuscator::stringToLcgSeed("Password123");
    QVERIFY(textSeed1 != 0);
    QCOMPARE(textSeed1, textSeed2);
}

void TestObfuscation::testImageMetrics() {
    // 1. Solid color image: all pixels identical (perfect correlation, 0 entropy, 0 score)
    QImage solid(32, 32, QImage::Format_RGB32);
    solid.fill(QColor(100, 100, 100));
    auto mSolid = ImageObfuscator::calculateMetrics(solid);
    QCOMPARE(mSolid.entropy, 0.0);
    QCOMPARE(mSolid.scrambleScore, 0.0f);
    QCOMPARE(mSolid.correlation, 1.0);

    // 2. Gradient image (high spatial correlation)
    QImage grad(64, 64, QImage::Format_RGB32);
    for (int y = 0; y < 64; ++y) {
        for (int x = 0; x < 64; ++x) {
            grad.setPixel(x, y, qRgb(x * 4, y * 4, (x + y) * 2));
        }
    }
    auto mGrad = ImageObfuscator::calculateMetrics(grad);
    QVERIFY(mGrad.correlation > 0.85); // Very strong correlation between neighbors
    QVERIFY(mGrad.entropy > 4.0);

    // 3. Scrambled image (LcgShuffle)
    ScrambleOptions opts;
    opts.algorithm = ScrambleAlgorithm::LcgShuffle;
    opts.stringKey = "EntropyTestKey2026";
    auto obf = ImageObfuscator::obfuscate(grad, opts);
    QVERIFY(obf.success);

    // Check embedded metrics
    QVERIFY(obf.metrics.entropy > 5.0);
    QVERIFY(obf.metrics.correlation < 0.20); // Neighbor correlation destroyed
    QVERIFY(obf.metrics.scrambleScore > 70.0f); // High scramble rating
}

void TestObfuscation::testPixelCapGuard() {
    // 5001 x 5001 = 25,010,001 > 25M pixel limit; Format_Mono uses minimal memory for test
    QImage oversized(5001, 5001, QImage::Format_Mono);
    oversized.fill(0);
    auto obf = ImageObfuscator::obfuscate(oversized, 1.0);
    QVERIFY(!obf.success);
    auto deobf = ImageObfuscator::deobfuscate(oversized, 1.0);
    QVERIFY(!deobf.success);
    QVERIFY(ImageObfuscator::generateGilbertCurve(5001, 5001).empty());
}

void TestObfuscation::testLargeKeyOffsetAndLongLcgSeed() {
    // Large keys and large dimensions must remain bounded without signed int overflow UB
    const int offLarge = ImageObfuscator::calculateOffset(10000, 10000, 1e12);
    QVERIFY(offLarge >= 0 && offLarge < 100'000'000);

    const int offNeg = ImageObfuscator::calculateOffset(100, 100, -1e9);
    QVERIFY(offNeg >= 0 && offNeg < 10000);

    QCOMPARE(ImageObfuscator::calculateOffset(100, 100, std::numeric_limits<double>::quiet_NaN()), 0);
    QCOMPARE(ImageObfuscator::calculateOffset(100, 100, std::numeric_limits<double>::infinity()), 0);

    // Lossless Tomato round-trip with large and negative keys
    QImage img(24, 24, QImage::Format_ARGB32);
    for (int y = 0; y < 24; ++y) {
        for (int x = 0; x < 24; ++x) {
            img.setPixel(x, y, qRgb(x * 10, y * 10, (x + y) * 5));
        }
    }
    for (const double key : {1e7, -3.75}) {
        const auto obf = ImageObfuscator::obfuscate(img, key);
        QVERIFY(obf.success);
        const auto restored = ImageObfuscator::deobfuscate(obf.resultImage, key);
        QVERIFY(restored.success);
        QCOMPARE(restored.resultImage, img);
    }

    // Long non-numeric password hashes cleanly without signed overflow UB
    const QString longKey(200, QLatin1Char('K'));
    const int64_t seed1 = ImageObfuscator::stringToLcgSeed(longKey);
    const int64_t seed2 = ImageObfuscator::stringToLcgSeed(longKey);
    QCOMPARE(seed1, seed2);
}

QTEST_MAIN(TestObfuscation)
#include "TestObfuscation.moc"
