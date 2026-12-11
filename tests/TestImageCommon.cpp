#include <QtTest>

#include "ImageIoHelpers.h"

#include <QColor>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>

class TestImageCommon : public QObject {
    Q_OBJECT

private slots:
    void loadImageWithCapTest();
    void saveImageNewOnlyTest();
    void loadScaledPreviewTest();
};

void TestImageCommon::loadImageWithCapTest() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QImage sample(40, 30, QImage::Format_RGBA8888);
    sample.fill(QColor(40, 120, 200));
    const QString pngPath = dir.filePath("sample.png");
    QVERIFY(sample.save(pngPath, "PNG"));

    QString err;
    const QImage loaded = image_common::loadImageWithCap(pngPath, &err);
    QVERIFY(!loaded.isNull());
    QVERIFY(err.isEmpty());
    QCOMPARE(loaded.size(), QSize(40, 30));

    err.clear();
    const QImage rejected = image_common::loadImageWithCap(pngPath, &err, 500);
    QVERIFY(rejected.isNull());
    QVERIFY(err.contains("40x30"));

    err.clear();
    const QImage missing = image_common::loadImageWithCap(dir.filePath("missing.png"), &err);
    QVERIFY(missing.isNull());
    QVERIFY(!err.isEmpty());
}

void TestImageCommon::saveImageNewOnlyTest() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QImage sample(16, 16, QImage::Format_RGB32);
    sample.fill(Qt::red);

    const QString pngPath = dir.filePath("out.png");
    QCOMPARE(image_common::saveImageNewOnly(sample, pngPath), image_common::SaveStatus::Saved);
    QVERIFY(QFileInfo::exists(pngPath));

    const QString jpgPath = dir.filePath("out.jpg");
    QCOMPARE(image_common::saveImageNewOnly(sample, jpgPath), image_common::SaveStatus::Saved);
    QVERIFY(QFileInfo::exists(jpgPath));

    QFile pngFile(pngPath);
    QVERIFY(pngFile.open(QIODevice::ReadOnly));
    const QByteArray originalBytes = pngFile.readAll();
    pngFile.close();

    QImage replacement(8, 8, QImage::Format_RGB32);
    replacement.fill(Qt::blue);
    QCOMPARE(image_common::saveImageNewOnly(replacement, pngPath), image_common::SaveStatus::AlreadyExists);

    QVERIFY(pngFile.open(QIODevice::ReadOnly));
    QCOMPARE(pngFile.readAll(), originalBytes);

    QCOMPARE(image_common::saveImageNewOnly(QImage{}, dir.filePath("empty.png")), image_common::SaveStatus::Failed);
}

void TestImageCommon::loadScaledPreviewTest() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    QImage large(400, 200, QImage::Format_RGBA8888);
    large.fill(Qt::green);
    const QString path = dir.filePath("large.png");
    QVERIFY(large.save(path, "PNG"));

    const QPixmap scaled = image_common::loadScaledPreview(path, QSize(100, 100));
    QVERIFY(!scaled.isNull());
    QCOMPARE(scaled.size(), QSize(100, 50));

    QVERIFY(image_common::loadScaledPreview(dir.filePath("nope.png"), QSize(100, 100)).isNull());
    QVERIFY(image_common::loadScaledPreview(path, QSize(0, 100)).isNull());
}

QTEST_MAIN(TestImageCommon)
#include "TestImageCommon.moc"
