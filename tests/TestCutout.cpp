#include <QTest>
#include <QPainter>
#include "CutoutEngine.h"
#include "CutoutTypes.h"

using namespace cutout;

class TestCutout : public QObject {
    Q_OBJECT

private slots:
    void testColorDistance();
    void testGlobalChromaCutout();
    void testConnectedFloodFillProtection();
    void testFeathering();
    void testReplacementColor();
    void testReplacementUsesSourceAlpha();
    void testInvertMask();
    void testAllMetricsAndPixelCap();
};

void TestCutout::testColorDistance() {
    QColor c1 = Qt::white;
    QColor c2 = Qt::white;
    double d0 = CutoutEngine::colorDistance(c1, c2, ColorMetric::CieLab);
    QVERIFY(d0 < 1e-4);

    QColor black = Qt::black;
    double dMax = CutoutEngine::colorDistance(c1, black, ColorMetric::CieLab);
    QVERIFY(dMax > 95.0 && dMax < 105.0); // ~100 in CIELAB
}

void TestCutout::testGlobalChromaCutout() {
    // 100x100 image: green background with a 20x20 red square in center
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(QColor(0, 255, 0));
    {
        QPainter p(&img);
        p.fillRect(40, 40, 20, 20, QColor(255, 0, 0));
    }

    CutoutOptions opts;
    opts.keyColor = QColor(0, 255, 0);
    opts.mode = CutoutMode::GlobalChroma;
    opts.tolerance = 20;
    opts.featherRadius = 0;

    auto res = CutoutEngine::process(img, opts);

    QCOMPARE(res.totalPixels, 10000);
    QCOMPARE(res.removedPixels, 10000 - 400); // 9600

    // Top-left background pixel must be transparent
    QCOMPARE(qAlpha(res.resultImage.pixel(0, 0)), 0);

    // Center pixel must be fully opaque red
    QRgb centerPixel = res.resultImage.pixel(50, 50);
    QCOMPARE(qAlpha(centerPixel), 255);
    QCOMPARE(qRed(centerPixel), 255);
    QCOMPARE(qGreen(centerPixel), 0);
}

void TestCutout::testConnectedFloodFillProtection() {
    // 100x100 white image with black barrier (20..80) and white dot inside (45..55)
    QImage img(100, 100, QImage::Format_ARGB32);
    img.fill(Qt::white);
    {
        QPainter p(&img);
        p.fillRect(20, 20, 60, 60, Qt::black);
        p.fillRect(45, 45, 10, 10, Qt::white);
    }

    CutoutOptions opts;
    opts.keyColor = Qt::white;
    opts.mode = CutoutMode::ConnectedFloodFill;
    opts.seedPoint = QPoint(0, 0);
    opts.tolerance = 20;
    opts.featherRadius = 0;

    auto res = CutoutEngine::process(img, opts);

    // Outer background pixel (0, 0) is white and connected -> transparent
    QCOMPARE(qAlpha(res.resultImage.pixel(0, 0)), 0);

    // Barrier pixel (25, 25) is black -> opaque
    QCOMPARE(qAlpha(res.resultImage.pixel(25, 25)), 255);

    // Inner pixel (50, 50) is white, but shielded by the black barrier -> MUST REMAIN OPAQUE!
    QRgb innerPixel = res.resultImage.pixel(50, 50);
    QCOMPARE(qAlpha(innerPixel), 255);
    QCOMPARE(qRed(innerPixel), 255);
    QCOMPARE(qGreen(innerPixel), 255);
    QCOMPARE(qBlue(innerPixel), 255);
}

void TestCutout::testFeathering() {
    QImage img(60, 60, QImage::Format_ARGB32);
    img.fill(Qt::white);
    {
        QPainter p(&img);
        p.fillRect(20, 20, 20, 20, Qt::black);
    }

    CutoutOptions opts;
    opts.keyColor = Qt::white;
    opts.mode = CutoutMode::GlobalChroma;
    opts.tolerance = 20;
    opts.featherRadius = 3; // 3-pixel feathering

    auto res = CutoutEngine::process(img, opts);

    // Deep background is transparent
    QCOMPARE(qAlpha(res.resultImage.pixel(0, 0)), 0);

    // Deep inside black box is opaque
    QCOMPARE(qAlpha(res.resultImage.pixel(30, 30)), 255);

    // Boundary pixel has smooth intermediate alpha
    int edgeAlpha = qAlpha(res.resultImage.pixel(20, 30));
    QVERIFY(edgeAlpha > 0 && edgeAlpha < 255);
}

void TestCutout::testReplacementColor() {
    QImage img(40, 40, QImage::Format_ARGB32);
    img.fill(Qt::white);
    {
        QPainter p(&img);
        p.fillRect(15, 15, 10, 10, Qt::black);
    }

    CutoutOptions opts;
    opts.keyColor = Qt::white;
    opts.mode = CutoutMode::GlobalChroma;
    opts.tolerance = 20;
    opts.featherRadius = 0;
    opts.replacementBgColor = QColor(67, 142, 219); // ID photo blue

    auto res = CutoutEngine::process(img, opts);

    // Background pixel has replaced color
    QRgb bgPix = res.resultImage.pixel(0, 0);
    QCOMPARE(qAlpha(bgPix), 255);
    QCOMPARE(qRed(bgPix), 67);
    QCOMPARE(qGreen(bgPix), 142);
    QCOMPARE(qBlue(bgPix), 219);

    // Center pixel remains black
    QRgb centerPix = res.resultImage.pixel(20, 20);
    QCOMPARE(qAlpha(centerPix), 255);
    QCOMPARE(qRed(centerPix), 0);
}

void TestCutout::testReplacementUsesSourceAlpha() {
    QImage img(3, 1, QImage::Format_ARGB32);
    img.setPixel(0, 0, qRgb(255, 255, 255));
    img.setPixel(1, 0, qRgba(255, 0, 0, 0));
    img.setPixel(2, 0, qRgba(255, 0, 0, 128));

    CutoutOptions opts;
    opts.mode = CutoutMode::GlobalChroma;
    opts.featherRadius = 0;
    opts.replacementBgColor = Qt::blue;

    const auto res = CutoutEngine::process(img, opts);
    QCOMPARE(res.resultImage.pixel(0, 0), qRgb(0, 0, 255));
    QCOMPARE(res.resultImage.pixel(1, 0), qRgb(0, 0, 255));
    QCOMPARE(res.resultImage.pixel(2, 0), qRgb(128, 0, 127));
}

void TestCutout::testInvertMask() {
    QImage img(50, 50, QImage::Format_ARGB32);
    img.fill(Qt::white);
    {
        QPainter p(&img);
        p.fillRect(20, 20, 10, 10, Qt::black);
    }

    CutoutOptions opts;
    opts.keyColor = Qt::white;
    opts.mode = CutoutMode::GlobalChroma;
    opts.tolerance = 20;
    opts.featherRadius = 0;
    opts.invert = true; // Invert: keep white, remove black

    auto res = CutoutEngine::process(img, opts);

    // White should remain opaque
    QCOMPARE(qAlpha(res.resultImage.pixel(0, 0)), 255);

    // Black square should be removed (transparent)
    QCOMPARE(qAlpha(res.resultImage.pixel(25, 25)), 0);
}

void TestCutout::testAllMetricsAndPixelCap() {
    QImage img(32, 32, QImage::Format_ARGB32);
    img.fill(QColor(0, 200, 0));
    {
        QPainter p(&img);
        p.fillRect(10, 10, 12, 12, QColor(200, 0, 0));
    }

    for (auto metric : {ColorMetric::CieLab, ColorMetric::PerceptualRgb, ColorMetric::EuclideanRgb}) {
        CutoutOptions opts;
        opts.keyColor = QColor(0, 200, 0);
        opts.mode = CutoutMode::ConnectedFloodFill;
        opts.metric = metric;
        opts.tolerance = 15;
        opts.featherRadius = 0;

        auto res = CutoutEngine::process(img, opts);
        QCOMPARE(res.totalPixels, 1024);
        QCOMPARE(qAlpha(res.resultImage.pixel(0, 0)), 0);
        QCOMPARE(qAlpha(res.resultImage.pixel(16, 16)), 255);
    }

    // Empty image handled safely
    QImage nullImg;
    auto emptyRes = CutoutEngine::process(nullImg, CutoutOptions{});
    QVERIFY(emptyRes.resultImage.isNull());
    QCOMPARE(emptyRes.totalPixels, 0);
}

QTEST_MAIN(TestCutout)
#include "TestCutout.moc"
