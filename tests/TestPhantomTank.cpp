#include <QtTest>
#include "PhantomTank.h"

using namespace phantom;

class TestPhantomTank : public QObject {
    Q_OBJECT

private slots:
    void testNullInputs();
    void testGrayscaleAlphaMath();
    void testColorModes();
    void testAlignModes();
    void testBrightnessContrast();
    void testRenderOnBackground();
    void testLuminanceStats();
    void testMirageAutoOptimizer();
    void testColorModesOpaqueAlphaBlack();
    void testColorModesCompositeRecoveryNonHalfAlpha();
};

void TestPhantomTank::testNullInputs() {
    QImage valid(100, 100, QImage::Format_RGB32);
    valid.fill(Qt::white);
    QImage nullImg;

    PhantomOptions opts;
    auto res1 = PhantomTank::generate(nullImg, valid, opts);
    QVERIFY(!res1.success);

    auto res2 = PhantomTank::generate(valid, nullImg, opts);
    QVERIFY(!res2.success);
}

void TestPhantomTank::testGrayscaleAlphaMath() {
    const int w = 64;
    const int h = 64;
    QImage surf(w, h, QImage::Format_RGB32);
    QImage hid(w, h, QImage::Format_RGB32);

    // Fill surface with medium-light gray, hidden with dark gray
    surf.fill(QColor(200, 200, 200));
    hid.fill(QColor(50, 50, 50));

    PhantomOptions opts;
    opts.mode = Mode::Grayscale;
    opts.whiteMin = 128;
    opts.blackMax = 128;

    auto res = PhantomTank::generate(surf, hid, opts);
    QVERIFY(res.success);
    QCOMPARE(res.resultImage.size(), QSize(w, h));
    QCOMPARE(res.resultImage.format(), QImage::Format_ARGB32);

    // Verify mathematical display on white and black
    const QRgb px = res.resultImage.pixel(0, 0);
    const int a = qAlpha(px);
    const int c = qRed(px); // In grayscale, R == G == B

    // Black background display: D_b = c * a / 255
    const double dBlack = (c * a) / 255.0;
    // White background display: D_w = c * a / 255 + 255 * (1 - a / 255)
    const double dWhite = dBlack + 255.0 * (1.0 - a / 255.0);

    // Expected mapped values:
    const double expectedW = 128.0 + (255.0 - 128.0) * (200.0 / 255.0); // ~ 227.5
    const double expectedB = 128.0 * (50.0 / 255.0);                    // ~ 25.1

    // Allow rounding tolerance <= 2
    QVERIFY(std::abs(dWhite - expectedW) <= 2.0);
    QVERIFY(std::abs(dBlack - expectedB) <= 2.0);
}

void TestPhantomTank::testColorModes() {
    QImage surf(80, 80, QImage::Format_RGB32);
    QImage hid(80, 80, QImage::Format_RGB32);
    surf.fill(QColor(240, 100, 50));
    hid.fill(QColor(20, 180, 70));

    PhantomOptions opts;
    for (auto mode : {Mode::ColorSurface, Mode::ColorHidden, Mode::FullColor}) {
        opts.mode = mode;
        auto res = PhantomTank::generate(surf, hid, opts);
        QVERIFY(res.success);
        QCOMPARE(res.resultImage.size(), QSize(80, 80));
        const QRgb px = res.resultImage.pixel(10, 10);
        QVERIFY(qAlpha(px) > 0);
    }
}

void TestPhantomTank::testAlignModes() {
    QImage surf(120, 60, QImage::Format_RGB32); // 2:1 aspect ratio
    QImage hid(60, 120, QImage::Format_RGB32);  // 1:2 aspect ratio
    surf.fill(Qt::white);
    hid.fill(Qt::black);

    PhantomOptions opts;
    opts.sizeMode = SizeMode::CustomSize;
    opts.customSize = QSize(100, 100);

    for (auto align : {AlignMode::KeepAspectRatio, AlignMode::CropCenter, AlignMode::Stretch}) {
        opts.alignMode = align;
        auto res = PhantomTank::generate(surf, hid, opts);
        QVERIFY(res.success);
        QCOMPARE(res.resultImage.size(), QSize(100, 100));
    }
}

void TestPhantomTank::testBrightnessContrast() {
    QImage img(40, 40, QImage::Format_RGB32);
    img.fill(QColor(128, 128, 128));

    // Zero adjustment returns original
    QImage orig = PhantomTank::adjustBrightnessContrast(img, 0, 0);
    QCOMPARE(orig.pixel(0, 0), img.pixel(0, 0));

    // Increase brightness
    QImage brighter = PhantomTank::adjustBrightnessContrast(img, 20, 0);
    QVERIFY(qRed(brighter.pixel(0, 0)) > qRed(img.pixel(0, 0)));

    // Increase contrast
    QImage highContrast = PhantomTank::adjustBrightnessContrast(img, 0, 30);
    QVERIFY(!highContrast.isNull());
}

void TestPhantomTank::testRenderOnBackground() {
    QImage phantomImg(50, 50, QImage::Format_ARGB32);
    phantomImg.fill(qRgba(255, 0, 0, 128)); // Half-transparent red

    QImage onWhite = PhantomTank::renderOnBackground(phantomImg, Qt::white);
    QCOMPARE(onWhite.size(), QSize(50, 50));
    QCOMPARE(onWhite.format(), QImage::Format_RGB32);

    QImage onBlack = PhantomTank::renderOnBackground(phantomImg, Qt::black);
    QCOMPARE(onBlack.size(), QSize(50, 50));

    // Pixel on white should be brighter than on black
    QVERIFY(qRed(onWhite.pixel(0, 0)) >= qRed(onBlack.pixel(0, 0)));
}

void TestPhantomTank::testLuminanceStats() {
    QImage black(50, 50, QImage::Format_RGB32);
    black.fill(Qt::black);
    auto sBlack = PhantomTank::calculateLuminanceStats(black);
    QCOMPARE(sBlack.mean, 0.0f);
    QCOMPARE(sBlack.darkRatio, 1.0f);
    QCOMPARE(sBlack.lightRatio, 0.0f);

    QImage white(50, 50, QImage::Format_RGB32);
    white.fill(Qt::white);
    auto sWhite = PhantomTank::calculateLuminanceStats(white);
    QCOMPARE(sWhite.mean, 255.0f);
    QCOMPARE(sWhite.darkRatio, 0.0f);
    QCOMPARE(sWhite.lightRatio, 1.0f);

    QImage nullImg;
    auto sNull = PhantomTank::calculateLuminanceStats(nullImg);
    QCOMPARE(sNull.mean, 128.0f);
}

void TestPhantomTank::testMirageAutoOptimizer() {
    QImage surf(64, 64, QImage::Format_RGB32);
    surf.fill(QColor(140, 140, 140)); // Medium dark surface -> should be brightened

    QImage hid(64, 64, QImage::Format_RGB32);
    hid.fill(QColor(110, 110, 110)); // Medium light hidden -> should be darkened

    auto tune = PhantomTank::autoOptimize(surf, hid);
    QVERIFY(tune.surfaceBrightness > 0); // Need to boost brightness for surface
    QVERIFY(tune.hiddenBrightness < 0);  // Need to decrease brightness for hidden
    QVERIFY(tune.whiteMin >= 30 && tune.whiteMin <= 220);
    QVERIFY(tune.blackMax >= 30 && tune.blackMax <= 220);

    PhantomOptions opts;
    opts.surfaceBrightness = tune.surfaceBrightness;
    opts.surfaceContrast = tune.surfaceContrast;
    opts.hiddenBrightness = tune.hiddenBrightness;
    opts.hiddenContrast = tune.hiddenContrast;
    opts.whiteMin = tune.whiteMin;
    opts.blackMax = tune.blackMax;

    auto res = PhantomTank::generate(surf, hid, opts);
    QVERIFY(res.success);
    QVERIFY(!res.resultImage.isNull());
}

void TestPhantomTank::testColorModesOpaqueAlphaBlack() {
    // When surface and hidden have equal luminance (both dark/same), delta == 0 -> alpha == 255.
    // Opaque pixel must NOT be averaged with 255.0 on black background.
    QImage surf(16, 16, QImage::Format_RGB32);
    QImage hid(16, 16, QImage::Format_RGB32);
    surf.fill(QColor(0, 0, 0));
    hid.fill(QColor(0, 0, 0));

    PhantomOptions opts;
    opts.mode = Mode::FullColor;
    opts.whiteMin = 10;
    opts.blackMax = 10;

    auto res = PhantomTank::generate(surf, hid, opts);
    QVERIFY(res.success);
    const QRgb px = res.resultImage.pixel(0, 0);
    // rW = 10, rB = 0 -> minDelta = 10 -> alpha = 245
    QCOMPARE(qAlpha(px), 245);

    // With whiteMin = 50, blackMax = 50 and surf = (0,0,0), hid = (255,255,255):
    // rW = 50, rB = 50 -> minDelta = 0 -> alpha = 255, c must be ~50 (NOT (50+255)/2 = 152)!
    hid.fill(QColor(255, 255, 255));
    opts.whiteMin = 50;
    opts.blackMax = 50;
    auto resOpaque = PhantomTank::generate(surf, hid, opts);
    QVERIFY(resOpaque.success);
    const QRgb opPx = resOpaque.resultImage.pixel(0, 0);
    QCOMPARE(qAlpha(opPx), 255);
    QVERIFY(std::abs(qRed(opPx) - 50) <= 1);
    QVERIFY(std::abs(qGreen(opPx) - 50) <= 1);
    QVERIFY(std::abs(qBlue(opPx) - 50) <= 1);
}

void TestPhantomTank::testColorModesCompositeRecoveryNonHalfAlpha() {
    auto verifyComposite = [](int c, int alpha, double expectedWhite, double expectedBlack) {
        const double dBlack = (c * alpha) / 255.0;
        const double dWhite = dBlack + 255.0 * (1.0 - alpha / 255.0);
        QVERIFY2(std::abs(dBlack - expectedBlack) <= 2.0,
                 qPrintable(QString("Black mismatch: got %1 expected %2 (c=%3 a=%4)")
                                .arg(dBlack).arg(expectedBlack).arg(c).arg(alpha)));
        QVERIFY2(std::abs(dWhite - expectedWhite) <= 2.0,
                 qPrintable(QString("White mismatch: got %1 expected %2 (c=%3 a=%4)")
                                .arg(dWhite).arg(expectedWhite).arg(c).arg(alpha)));
    };

    // Test both alpha < 128 (alpha=95: wMin=160, bMax=95) and alpha > 128 (alpha=195: wMin=60, bMax=195).
    // With wMin + bMax == 255, matched input channels have exact delta == wMin -> alpha == 255 - wMin.
    const std::pair<int, int> configs[] = {{160, 95}, {60, 195}};

    for (const auto& [wMin, bMax] : configs) {
        const int expectedAlpha = 255 - wMin;
        QVERIFY(expectedAlpha != 128);

        // 1. FullColor: all 3 RGB channels recover exact white and black composites
        {
            QImage surf(16, 16, QImage::Format_RGB32);
            QImage hid(16, 16, QImage::Format_RGB32);
            surf.fill(QColor(240, 120, 30));
            hid.fill(QColor(240, 120, 30));

            PhantomOptions opts;
            opts.mode = Mode::FullColor;
            opts.whiteMin = wMin;
            opts.blackMax = bMax;
            const auto res = PhantomTank::generate(surf, hid, opts);
            QVERIFY(res.success);

            const QRgb px = res.resultImage.pixel(0, 0);
            QCOMPARE(qAlpha(px), expectedAlpha);
            verifyComposite(qRed(px), qAlpha(px), wMin + (255.0 - wMin) * (240.0 / 255.0), bMax * (240.0 / 255.0));
            verifyComposite(qGreen(px), qAlpha(px), wMin + (255.0 - wMin) * (120.0 / 255.0), bMax * (120.0 / 255.0));
            verifyComposite(qBlue(px), qAlpha(px), wMin + (255.0 - wMin) * (30.0 / 255.0), bMax * (30.0 / 255.0));
        }

        // 2. ColorSurface: blue is min-delta channel (delta == wMin), recovers exact white/black composite
        {
            QImage surf(16, 16, QImage::Format_RGB32);
            QImage hid(16, 16, QImage::Format_RGB32);
            surf.fill(QColor(220, 140, 60));
            hid.fill(QColor(60, 60, 60));

            PhantomOptions opts;
            opts.mode = Mode::ColorSurface;
            opts.whiteMin = wMin;
            opts.blackMax = bMax;
            const auto res = PhantomTank::generate(surf, hid, opts);
            QVERIFY(res.success);

            const QRgb px = res.resultImage.pixel(0, 0);
            QCOMPARE(qAlpha(px), expectedAlpha);
            verifyComposite(qBlue(px), qAlpha(px), wMin + (255.0 - wMin) * (60.0 / 255.0), bMax * (60.0 / 255.0));
        }

        // 3. ColorHidden: red is min-delta channel (delta == wMin), recovers exact white/black composite
        {
            QImage surf(16, 16, QImage::Format_RGB32);
            QImage hid(16, 16, QImage::Format_RGB32);
            surf.fill(QColor(200, 200, 200));
            hid.fill(QColor(200, 120, 40));

            PhantomOptions opts;
            opts.mode = Mode::ColorHidden;
            opts.whiteMin = wMin;
            opts.blackMax = bMax;
            const auto res = PhantomTank::generate(surf, hid, opts);
            QVERIFY(res.success);

            const QRgb px = res.resultImage.pixel(0, 0);
            QCOMPARE(qAlpha(px), expectedAlpha);
            verifyComposite(qRed(px), qAlpha(px), wMin + (255.0 - wMin) * (200.0 / 255.0), bMax * (200.0 / 255.0));
        }
    }
}

QTEST_MAIN(TestPhantomTank)
#include "TestPhantomTank.moc"
