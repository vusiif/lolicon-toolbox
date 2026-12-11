#include <QtTest>
#include "PrismTank.h"

using namespace prism;

class TestPrismTank : public QObject {
    Q_OBJECT

private slots:
    void testNullInputs();
    void testCheckerboardInterleaving();
    void testStripeInterleaving();
    void testHighLowFrequency();
    void testGratingMask();
    void testAlignModes();
    void testContrastRevealer();
};

void TestPrismTank::testNullInputs() {
    QImage valid(50, 50, QImage::Format_RGB32);
    valid.fill(Qt::white);
    QImage nullImg;

    PrismOptions opts;
    auto res1 = PrismTank::generate(nullImg, valid, opts);
    QVERIFY(!res1.success);

    auto res2 = PrismTank::generate(valid, nullImg, opts);
    QVERIFY(!res2.success);
}

void TestPrismTank::testCheckerboardInterleaving() {
    const int w = 32;
    const int h = 32;
    QImage imgA(w, h, QImage::Format_RGB32);
    QImage imgB(w, h, QImage::Format_RGB32);
    imgA.fill(Qt::red);
    imgB.fill(Qt::blue);

    PrismOptions opts;
    opts.mode = SynthesisMode::Checkerboard;
    opts.pitch = 1;

    auto res = PrismTank::generate(imgA, imgB, opts);
    QVERIFY(res.success);
    QCOMPARE(res.resultImage.size(), QSize(w, h));

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const QRgb px = res.resultImage.pixel(x, y);
            if ((x + y) % 2 == 0) {
                QCOMPARE(px, qRgb(255, 0, 0)); // Image A (Red)
            } else {
                QCOMPARE(px, qRgb(0, 0, 255)); // Image B (Blue)
            }
        }
    }
}

void TestPrismTank::testStripeInterleaving() {
    const int w = 20;
    const int h = 20;
    QImage imgA(w, h, QImage::Format_RGB32);
    QImage imgB(w, h, QImage::Format_RGB32);
    imgA.fill(Qt::white);
    imgB.fill(Qt::black);

    // Vertical stripes pitch = 2
    PrismOptions opts;
    opts.mode = SynthesisMode::VerticalStripes;
    opts.pitch = 2;

    auto resV = PrismTank::generate(imgA, imgB, opts);
    QVERIFY(resV.success);
    for (int x = 0; x < w; ++x) {
        const QRgb px = resV.resultImage.pixel(x, 0);
        if ((x / 2) % 2 == 0) {
            QCOMPARE(px, qRgb(255, 255, 255));
        } else {
            QCOMPARE(px, qRgb(0, 0, 0));
        }
    }

    // Horizontal stripes pitch = 1
    opts.mode = SynthesisMode::HorizontalStripes;
    opts.pitch = 1;
    auto resH = PrismTank::generate(imgA, imgB, opts);
    QVERIFY(resH.success);
    for (int y = 0; y < h; ++y) {
        const QRgb px = resH.resultImage.pixel(0, y);
        if (y % 2 == 0) {
            QCOMPARE(px, qRgb(255, 255, 255));
        } else {
            QCOMPARE(px, qRgb(0, 0, 0));
        }
    }
}

void TestPrismTank::testHighLowFrequency() {
    const int w = 64;
    const int h = 64;
    QImage imgA(w, h, QImage::Format_RGB32);
    QImage imgB(w, h, QImage::Format_RGB32);
    imgA.fill(QColor(100, 150, 200));
    imgB.fill(QColor(200, 100, 50));

    // Test Gaussian blur
    QImage blurred = PrismTank::gaussianBlur(imgA, 4);
    QCOMPARE(blurred.size(), QSize(w, h));

    // Solid white image must not drift down to 254 due to truncation in boxBlur
    QImage white(32, 32, QImage::Format_RGB32);
    white.fill(Qt::white);
    QImage blurredWhite = PrismTank::gaussianBlur(white, 3);
    QCOMPARE(blurredWhite.pixel(16, 16), qRgb(255, 255, 255));

    // Test High pass
    QImage hp = PrismTank::highPass(imgB, 4, 1.2);
    QCOMPARE(hp.size(), QSize(w, h));

    // Test generation
    PrismOptions opts;
    opts.mode = SynthesisMode::HighLowFrequency;
    opts.blurRadius = 4;
    opts.blendWeight = 0.5;

    auto res = PrismTank::generate(imgA, imgB, opts);
    QVERIFY(res.success);
    QCOMPARE(res.resultImage.size(), QSize(w, h));
}

void TestPrismTank::testGratingMask() {
    const int w = 16;
    const int h = 16;
    QImage img(w, h, QImage::Format_RGB32);
    img.fill(Qt::white);

    GratingOverlayConfig cfg;
    cfg.enabled = true;
    cfg.gratingType = SynthesisMode::Checkerboard;
    cfg.pitch = 1;
    cfg.offset = 0;
    cfg.maskColor = Qt::black;

    QImage masked = PrismTank::applyGratingMask(img, cfg);
    QCOMPARE(masked.pixel(0, 0), qRgb(0, 0, 0));     // (0+0)%2 == 0 -> masked
    QCOMPARE(masked.pixel(1, 0), qRgb(255, 255, 255)); // (1+0)%2 == 1 -> kept

    // Now shift offset by 1
    cfg.offset = 1;
    QImage shifted = PrismTank::applyGratingMask(img, cfg);
    QCOMPARE(shifted.pixel(0, 0), qRgb(255, 255, 255)); // (0+1)%2 == 1 -> kept
    QCOMPARE(shifted.pixel(1, 0), qRgb(0, 0, 0));       // (1+1)%2 == 0 -> masked
}

void TestPrismTank::testAlignModes() {
    QImage imgA(100, 50, QImage::Format_RGB32);
    QImage imgB(50, 100, QImage::Format_RGB32);
    imgA.fill(Qt::red);
    imgB.fill(Qt::blue);

    PrismOptions opts;
    opts.sizeMode = SizeMode::CustomSize;
    opts.customSize = QSize(80, 80);

    for (auto align : {AlignMode::KeepAspectRatio, AlignMode::CropCenter, AlignMode::Stretch}) {
        opts.alignMode = align;
        auto res = PrismTank::generate(imgA, imgB, opts);
        QVERIFY(res.success);
        QCOMPARE(res.resultImage.size(), QSize(80, 80));
    }
}

void TestPrismTank::testContrastRevealer() {
    QImage img(20, 20, QImage::Format_RGB32);
    // Dark pixel that needs gamma amplification
    img.fill(QColor(5, 5, 5));

    ContrastRevealerConfig cfg;
    cfg.enabled = true;
    cfg.gamma = 3.0; // Heavy gamma stretch
    cfg.contrast = 50;

    QImage revealed = PrismTank::applyContrastRevealer(img, cfg);
    QVERIFY(!revealed.isNull());
    // Value should be amplified significantly from 5
    QVERIFY(qRed(revealed.pixel(0, 0)) > 30);

    // Invert
    cfg.invert = true;
    QImage inverted = PrismTank::applyContrastRevealer(img, cfg);
    QVERIFY(qRed(inverted.pixel(0, 0)) < 225);
}

QTEST_MAIN(TestPrismTank)
#include "TestPrismTank.moc"
