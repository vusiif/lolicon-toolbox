#include <QTest>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QPdfWriter>
#include <QPainter>
#include <QImageReader>

#include "PdfImageExtractor.h"

using namespace pdfextract;

namespace {

class TestPdfExtract : public QObject {
    Q_OBJECT

private slots:
    void nonExistentFile() {
        const auto result = PdfImageExtractor::scan(QStringLiteral("non_existent_file_12345.pdf"));
        QVERIFY(!result.success());
        QVERIFY(!result.error.isEmpty());
    }

    void invalidPdfSignature() {
        QTemporaryFile tempFile;
        QVERIFY(tempFile.open());
        tempFile.write("This is a plain text file, definitely not a PDF document.");
        tempFile.flush();

        const QString path = tempFile.fileName();
        QVERIFY(!PdfImageExtractor::isPdfFile(path));

        const auto result = PdfImageExtractor::scan(path);
        QVERIFY(!result.success());
    }

    void cancelScan() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString pdfPath = tempDir.filePath("sample.pdf");
        {
            QPdfWriter writer(pdfPath);
            QPainter p(&writer);
            p.drawText(100, 100, "Cancel test");
            p.end();
        }

        const auto cancelToken = std::make_shared<std::atomic_bool>(true);
        const auto result = PdfImageExtractor::scan(pdfPath, {}, cancelToken);
        QVERIFY(result.cancelled);
    }

    void roundtripPdfImageExtraction() {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        const QString pdfPath = tempDir.filePath("test_document.pdf");

        // 1. Generate a valid PDF with QPdfWriter containing an embedded image
        QImage originalImage(200, 150, QImage::Format_RGB32);
        originalImage.fill(Qt::blue);
        {
            QPainter p(&originalImage);
            p.setPen(Qt::white);
            p.drawRect(10, 10, 180, 130);
            p.drawText(originalImage.rect(), Qt::AlignCenter, "Toolbox PDF Test");
        }

        {
            QPdfWriter writer(pdfPath);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setResolution(72);

            QPainter painter(&writer);
            painter.drawImage(QRect(50, 50, 200, 150), originalImage);
            painter.end();
        }

        QVERIFY(QFile::exists(pdfPath));
        QVERIFY(PdfImageExtractor::isPdfFile(pdfPath));

        // 2. Scan the generated PDF
        ScanOptions options;
        options.minWidth = 10;
        options.minHeight = 10;
        const auto scanRes = PdfImageExtractor::scan(pdfPath, options);

        QVERIFY2(scanRes.success(), qPrintable(scanRes.error));
        QCOMPARE(scanRes.pageCount, 1);
        QVERIFY(scanRes.images.size() >= 1);

        const auto& entry = scanRes.images.first();
        QVERIFY(entry.width > 0);
        QVERIFY(entry.height > 0);
        QVERIFY(!entry.thumbnail.isNull());

        // 3. Extract full image
        const QImage extracted = PdfImageExtractor::extractFullImage(pdfPath, entry.pageNumber, entry.objectIndex);
        QVERIFY(!extracted.isNull());
        QCOMPARE(extracted.width(), entry.width);
        QCOMPARE(extracted.height(), entry.height);

        // 4. Batch export
        const QString exportDir = tempDir.filePath("exported");
        const auto exportRes = PdfImageExtractor::exportImages(pdfPath, scanRes.images, exportDir);
        QVERIFY2(exportRes.success(), qPrintable(exportRes.error));
        QCOMPARE(exportRes.exportedCount, scanRes.images.size());
        QCOMPARE(exportRes.failedCount, 0);

        for (const auto& file : exportRes.exportedPaths) {
            QVERIFY(QFile::exists(file));
            QImageReader reader(file);
            QVERIFY(reader.canRead());
            const QImage diskImg = reader.read();
            QVERIFY(!diskImg.isNull());
        }

        // 5. Safe file write (prevent silent overwrite)
        QString writeError;
        QVERIFY(!PdfImageExtractor::saveNewFile(exportRes.exportedPaths.first(), "dummy", writeError));
        QVERIFY(!writeError.isEmpty());
    }
};

} // namespace

QTEST_MAIN(TestPdfExtract)
#include "TestPdfExtract.moc"
