#include <QTest>
#include <QBuffer>
#include <QFile>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QPdfWriter>
#include <QPainter>
#include <QImageReader>

#include "PdfImageExtractor.h"

using namespace pdfextract;

namespace {

QByteArray pdfStream(const QByteArray& entries, const QByteArray& bytes) {
    return "<< " + entries + " /Length " + QByteArray::number(bytes.size()) +
        " >>\nstream\n" + bytes + "\nendstream";
}

QByteArray testPdf(const QList<QByteArray>& objects) {
    QByteArray pdf = "%PDF-1.4\n";
    QByteArray xref = "xref\n0 " + QByteArray::number(objects.size() + 1) + "\n0000000000 65535 f \n";
    for (qsizetype i = 0; i < objects.size(); ++i) {
        xref += QByteArray::number(pdf.size()).rightJustified(10, '0') + " 00000 n \n";
        pdf += QByteArray::number(i + 1) + " 0 obj\n" + objects[i] + "\nendobj\n";
    }
    const auto xrefOffset = pdf.size();
    pdf += xref + "trailer\n<< /Root 1 0 R /Size " + QByteArray::number(objects.size() + 1) +
        " >>\nstartxref\n" + QByteArray::number(xrefOffset) + "\n%%EOF\n";
    return pdf;
}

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

    void nestedFormWithFilteredJpeg() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QImage image(24, 20, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QByteArray jpeg;
        QBuffer jpegBuffer(&jpeg);
        QVERIFY(jpegBuffer.open(QIODevice::WriteOnly));
        QVERIFY(image.save(&jpegBuffer, "JPEG"));

        const QByteArray pdf = testPdf({
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 24 20] /Contents 4 0 R "
            "/Resources << /XObject << /Outer 5 0 R /SameOuter 5 0 R >> >> >>",
            pdfStream({}, "/Outer Do /SameOuter Do"),
            pdfStream("/Type /XObject /Subtype /Form /BBox [0 0 24 20] "
                      "/Resources << /XObject << /Inner 6 0 R >> >>", "/Inner Do"),
            pdfStream("/Type /XObject /Subtype /Form /BBox [0 0 24 20] "
                      "/Resources << /XObject << /Picture 7 0 R >> >>", "q 24 0 0 20 0 0 cm /Picture Do Q"),
            pdfStream("/Type /XObject /Subtype /Image /Width 24 /Height 20 /ColorSpace /DeviceRGB "
                      "/BitsPerComponent 8 /Filter [/ASCIIHexDecode /DCTDecode]", jpeg.toHex() + '>')
        });
        QFile file(dir.filePath("nested.pdf"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(pdf), pdf.size());
        file.close();

        const auto scan = PdfImageExtractor::scan(file.fileName());
        QVERIFY2(scan.success(), qPrintable(scan.error));
        QCOMPARE(scan.images.size(), 1);
        const auto& entry = scan.images.first();
        QVERIFY(!entry.thumbnail.isNull());
        QCOMPARE(PdfImageExtractor::extractFullImage(file.fileName(), entry.pageNumber, entry.objectIndex).size(),
                 image.size());

        QString extension;
        const auto bytes = PdfImageExtractor::extractImageBytes(file.fileName(), entry.pageNumber,
                                                                entry.objectIndex, extension);
        QCOMPARE(extension, QStringLiteral("png"));
        QCOMPARE(QImage::fromData(bytes, "PNG").size(), image.size());
    }

    void rejectsOversizedImageDimensions() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QByteArray pdf = testPdf({
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100] /Contents 4 0 R "
            "/Resources << /XObject << /Huge 5 0 R >> >> >>",
            pdfStream({}, "/Huge Do"),
            pdfStream("/Type /XObject /Subtype /Image /Width 20000 /Height 20000 /ColorSpace /DeviceRGB "
                      "/BitsPerComponent 8 /Filter /DCTDecode", QByteArray("\xFF\xD8\xFF\xD9", 4))
        });

        QFile file(dir.filePath("oversized.pdf"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(pdf), pdf.size());
        file.close();

        const auto scanRes = PdfImageExtractor::scan(file.fileName());
        QVERIFY2(scanRes.success(), qPrintable(scanRes.error));
        QVERIFY(scanRes.images.isEmpty());

        QVERIFY(PdfImageExtractor::extractFullImage(file.fileName(), 1, 0).isNull());
        QString ext;
        QVERIFY(PdfImageExtractor::extractImageBytes(file.fileName(), 1, 0, ext).isEmpty());
    }

    void exportMultipleImagesAcrossPagesAndSelection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString pdfPath = dir.filePath("multi.pdf");

        {
            QPdfWriter writer(pdfPath);
            writer.setPageSize(QPageSize(QPageSize::A4));
            writer.setResolution(72);
            QPainter painter(&writer);

            QImage img1(64, 64, QImage::Format_ARGB32_Premultiplied);
            img1.fill(QColor(255, 0, 0, 128));
            QImage img2(64, 64, QImage::Format_RGB32);
            img2.fill(Qt::green);
            painter.drawImage(QPoint(20, 20), img1);
            painter.drawImage(QPoint(120, 20), img2);

            writer.newPage();
            QImage img3(64, 64, QImage::Format_RGB32);
            img3.fill(Qt::blue);
            painter.drawImage(QPoint(20, 20), img3);
            painter.end();
        }

        ScanOptions opts;
        opts.minWidth = 10;
        opts.minHeight = 10;
        auto scanRes = PdfImageExtractor::scan(pdfPath, opts);
        QVERIFY2(scanRes.success(), qPrintable(scanRes.error));
        QVERIFY(scanRes.images.size() >= 3);

        // Deselect one entry and verify only selected entries are exported
        scanRes.images[0].selected = false;
        const int expectedCount = scanRes.images.size() - 1;

        int progressCalls = 0;
        const QString exportDir = dir.filePath("out");
        const auto exportRes = PdfImageExtractor::exportImages(
            pdfPath, scanRes.images, exportDir, {},
            [&](int current, int total, const QString&) {
                ++progressCalls;
                QVERIFY(current >= 1 && current <= total);
                QCOMPARE(total, expectedCount);
            });

        QVERIFY2(exportRes.success(), qPrintable(exportRes.error));
        QCOMPARE(exportRes.exportedCount, expectedCount);
        QCOMPARE(progressCalls, expectedCount);
    }

    void exportSurvivesOversizedThenInvalidObject() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        QImage validImg(16, 16, QImage::Format_RGB32);
        validImg.fill(Qt::red);
        QByteArray jpeg;
        QBuffer jpegBuf(&jpeg);
        QVERIFY(jpegBuf.open(QIODevice::WriteOnly));
        QVERIFY(validImg.save(&jpegBuf, "JPEG"));

        // Page 1 has 3 image XObjects:
        // 0: oversized 20000x20000 DCTDecode (hits loadDirectJpeg dimension guard)
        // 1: non-stream DCTDecode dictionary (triggers MuPDF fz_throw in pdf_load_raw_stream / pdf_load_image)
        // 2: valid 16x16 JPEG stream
        const QByteArray pdf = testPdf({
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100] /Contents 4 0 R "
            "/Resources << /XObject << /A 5 0 R /B 6 0 R /C 7 0 R >> >> >>",
            pdfStream({}, "/A Do /B Do /C Do"),
            pdfStream("/Type /XObject /Subtype /Image /Width 20000 /Height 20000 /ColorSpace /DeviceRGB "
                      "/BitsPerComponent 8 /Filter /DCTDecode", QByteArray("\xFF\xD8\xFF\xD9", 4)),
            "<< /Type /XObject /Subtype /Image /Width 16 /Height 16 /ColorSpace /DeviceRGB "
            "/BitsPerComponent 8 /Filter /DCTDecode >>",
            pdfStream("/Type /XObject /Subtype /Image /Width 16 /Height 16 /ColorSpace /DeviceRGB "
                      "/BitsPerComponent 8 /Filter /DCTDecode", jpeg)
        });

        QFile file(dir.filePath("fz_try_safety.pdf"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(pdf), pdf.size());
        file.close();

        QList<ImageEntry> entries;
        for (int i = 0; i < 3; ++i) {
            ImageEntry e;
            e.id = i + 1;
            e.pageNumber = 1;
            e.objectIndex = i;
            e.selected = true;
            entries.append(e);
        }
        // Out-of-range page to also trigger fz_throw in pdf_load_page on the same fz_context
        ImageEntry badPage;
        badPage.id = 4;
        badPage.pageNumber = 99;
        badPage.objectIndex = 0;
        badPage.selected = true;
        entries.append(badPage);

        const QString exportDir = dir.filePath("out_fz");
        const auto exportRes = PdfImageExtractor::exportImages(file.fileName(), entries, exportDir);
        QCOMPARE(exportRes.exportedCount, 1);
        QCOMPARE(exportRes.failedCount, 3);
        QCOMPARE(exportRes.exportedPaths.size(), 1);

        const QImage exported(exportRes.exportedPaths.first());
        QVERIFY(!exported.isNull());
        QCOMPARE(exported.size(), QSize(16, 16));
    }

    void scanTruncatesAtConfiguredImageLimit() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        QImage img(20, 20, QImage::Format_RGB32);
        img.fill(Qt::green);
        QByteArray jpeg;
        QBuffer jpegBuf(&jpeg);
        QVERIFY(jpegBuf.open(QIODevice::WriteOnly));
        QVERIFY(img.save(&jpegBuf, "JPEG"));

        const QByteArray pdf = testPdf({
            "<< /Type /Catalog /Pages 2 0 R >>",
            "<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
            "<< /Type /Page /Parent 2 0 R /MediaBox [0 0 100 100] /Contents 4 0 R "
            "/Resources << /XObject << /A 5 0 R /B 6 0 R >> >> >>",
            pdfStream({}, "/A Do /B Do"),
            pdfStream("/Type /XObject /Subtype /Image /Width 20 /Height 20 /ColorSpace /DeviceRGB "
                      "/BitsPerComponent 8 /Filter /DCTDecode", jpeg),
            pdfStream("/Type /XObject /Subtype /Image /Width 20 /Height 20 /ColorSpace /DeviceRGB "
                      "/BitsPerComponent 8 /Filter /DCTDecode", jpeg)
        });

        QFile file(dir.filePath("two_images.pdf"));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(pdf), pdf.size());
        file.close();

        ScanOptions capped;
        capped.minWidth = 10;
        capped.minHeight = 10;
        capped.maxImages = 1;
        const auto res1 = PdfImageExtractor::scan(file.fileName(), capped);
        QVERIFY2(res1.success(), qPrintable(res1.error));
        QCOMPARE(res1.images.size(), 1);
        QVERIFY(res1.truncated);
        QVERIFY(!res1.warning.isEmpty());

        capped.maxImages = 2;
        const auto res2 = PdfImageExtractor::scan(file.fileName(), capped);
        QVERIFY2(res2.success(), qPrintable(res2.error));
        QCOMPARE(res2.images.size(), 2);
        QVERIFY(!res2.truncated);
    }
};

} // namespace

QTEST_MAIN(TestPdfExtract)
#include "TestPdfExtract.moc"
