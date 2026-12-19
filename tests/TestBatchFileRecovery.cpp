#include "BatchFileRecovery.h"
#include "EncodingConverter.h"
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
using namespace mojibake;
namespace {
void writeFile(const QString& path, const QByteArray& bytes) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    QCOMPARE(file.write(bytes), bytes.size());
}
QByteArray readFile(const QString& path) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}
const BatchEntry* findEntry(const BatchPlan& plan, const QString& rel) {
    for (const auto& e : plan.entries)
        if (e.relativePath == rel) return &e;
    return nullptr;
}
class TestBatchFileRecovery : public QObject {
    Q_OBJECT
private slots:
    void parseExtensions();
    void scanAndConvertMixedDirectory();
    void extensionFilterAndSkipNonConverted();
    void safetyGuardsAndCancellation();
};

void TestBatchFileRecovery::parseExtensions() {
    QCOMPARE(BatchFileRecovery::parseExtensions(""), QStringList{});
    QCOMPARE(BatchFileRecovery::parseExtensions("  *.TXT, .md ; cpp\th  txt "),
             QStringList({"txt", "md", "cpp", "h"}));
}

void TestBatchFileRecovery::scanAndConvertMixedDirectory() {
    QTemporaryDir dir;
    const QString src = dir.filePath("src");
    QVERIFY(QDir().mkpath(src + "/empty_dir"));
    const QString gbkText = QString::fromUtf8("中文编码转换测试：批量转码应当保持原文内容完整。");
    const auto gbkBytes = EncodingConverter::encode(gbkText, Encoding::Gbk);
    QVERIFY(gbkBytes.has_value());
    writeFile(src + "/sub/gbk.txt", *gbkBytes);

    const QString cleanText = QString::fromUtf8("乱码自动修复测试，所有常见中文句子都可以安全恢复。");
    const auto mojibakeText = EncodingConverter::decode(cleanText.toUtf8(), Encoding::Latin1);
    QVERIFY(mojibakeText.has_value());
    writeFile(src + "/mojibake.txt", mojibakeText->toUtf8());

    const QString bomText = QString::fromUtf8("带 BOM 与 CRLF 换行\r\n第二行测试内容。\r\n");
    writeFile(src + "/bom.txt", ByteEncodingAnalyzer::bom(Encoding::Utf8) + bomText.toUtf8());

    const QByteArray binBytes("\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR\x00\x01\x02\x03", 20);
    writeFile(src + "/image.bin", binBytes);

    const auto progress = std::make_shared<BatchProgress>();
    auto plan = BatchFileRecovery::scan(src, {}, {}, {}, progress);
    QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
    QVERIFY(!plan.cancelled);
    QCOMPARE(progress->processed.load(), plan.entries.size());

    const auto* gbkEntry = findEntry(plan, "sub/gbk.txt");
    const auto* mojiEntry = findEntry(plan, "mojibake.txt");
    const auto* bomEntry = findEntry(plan, "bom.txt");
    const auto* binEntry = findEntry(plan, "image.bin");
    const auto* emptyDir = findEntry(plan, "empty_dir");
    QVERIFY(gbkEntry && mojiEntry && bomEntry && binEntry && emptyDir);

    QCOMPARE(gbkEntry->state, BatchFileState::Ready);
    QVERIFY(gbkEntry->convert);
    QCOMPARE(gbkEntry->currentCandidate()->encoding, Encoding::Gbk);
    QVERIFY(!gbkEntry->hasRepair());
    QCOMPARE(gbkEntry->currentCandidate()->preview, gbkText);

    QCOMPARE(mojiEntry->state, BatchFileState::Ready);
    QVERIFY(mojiEntry->convert);
    QVERIFY(mojiEntry->hasRepair());
    QCOMPARE(mojiEntry->currentCandidate()->preview, cleanText);

    QCOMPARE(bomEntry->state, BatchFileState::Ready);
    QVERIFY(bomEntry->bomEncoding.has_value());
    QCOMPARE(*bomEntry->bomEncoding, Encoding::Utf8);

    QCOMPARE(binEntry->state, BatchFileState::Binary);
    QVERIFY(!binEntry->convert);
    QVERIFY(emptyDir->directory);

    const QString out = dir.filePath("out");
    const BatchExportOptions options{
        .outputEncoding = Encoding::Utf8,
        .bomPolicy = BomPolicy::Strip,
        .newlines = Newlines::LF,
        .copyNonConverted = true,
    };
    const auto res = BatchFileRecovery::exportCopy(plan, out, options);
    QVERIFY2(res.success, qPrintable(res.error));
    QCOMPARE(res.convertedFiles, 3);
    QCOMPARE(res.copiedFiles, 1);
    QCOMPARE(res.skippedFiles, 0);
    QVERIFY(QDir(out + "/empty_dir").exists());
    QCOMPARE(readFile(out + "/sub/gbk.txt"), gbkText.toUtf8());
    QCOMPARE(readFile(out + "/mojibake.txt"), cleanText.toUtf8());
    const QByteArray bomOut = readFile(out + "/bom.txt");
    QVERIFY(!bomOut.startsWith(ByteEncodingAnalyzer::bom(Encoding::Utf8)));
    QCOMPARE(bomOut, QString::fromUtf8("带 BOM 与 CRLF 换行\n第二行测试内容。\n").toUtf8());
    QCOMPARE(readFile(out + "/image.bin"), binBytes);
    // Source files remain untouched.
    QCOMPARE(readFile(src + "/sub/gbk.txt"), *gbkBytes);
}

void TestBatchFileRecovery::extensionFilterAndSkipNonConverted() {
    QTemporaryDir dir;
    const QString src = dir.filePath("src");
    QVERIFY(QDir().mkpath(src + "/unused_dir"));
    const auto gbkBytes = EncodingConverter::encode(QString::fromUtf8("只转 txt 文件的内容。"), Encoding::Gbk);
    QVERIFY(gbkBytes.has_value());
    writeFile(src + "/docs/keep.txt", *gbkBytes);
    writeFile(src + "/docs/ignore.md", QString::fromUtf8("Markdown 不转换").toUtf8());

    const auto plan = BatchFileRecovery::scan(src, {}, {"txt"});
    QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
    const auto* txtEntry = findEntry(plan, "docs/keep.txt");
    const auto* mdEntry = findEntry(plan, "docs/ignore.md");
    QVERIFY(txtEntry && mdEntry);
    QCOMPARE(txtEntry->state, BatchFileState::Ready);
    QVERIFY(txtEntry->convert);
    QCOMPARE(mdEntry->state, BatchFileState::FilteredOut);
    QVERIFY(!mdEntry->convert);

    const QString out = dir.filePath("out_only_txt");
    const auto res = BatchFileRecovery::exportCopy(plan, out, {
        .outputEncoding = Encoding::Utf8,
        .bomPolicy = BomPolicy::PreserveSource,
        .newlines = Newlines::Preserve,
        .copyNonConverted = false,
    });
    QVERIFY2(res.success, qPrintable(res.error));
    QCOMPARE(res.convertedFiles, 1);
    QCOMPARE(res.copiedFiles, 0);
    QCOMPARE(res.skippedFiles, 1);
    QVERIFY(QFileInfo::exists(out + "/docs/keep.txt"));
    QVERIFY(!QFileInfo::exists(out + "/docs/ignore.md"));
    QVERIFY(!QFileInfo::exists(out + "/unused_dir"));
}

void TestBatchFileRecovery::safetyGuardsAndCancellation() {
    QTemporaryDir dir;
    const QString src = dir.filePath("src");
    writeFile(src + "/emoji.txt", QString::fromUtf8("无法用 GBK 无损表示的表情 😀").toUtf8());

    const auto plan = BatchFileRecovery::scan(src);
    QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));

    // Reject BOM with GBK.
    QVERIFY(!BatchFileRecovery::validateExport(plan, {
        .outputEncoding = Encoding::Gbk,
        .bomPolicy = BomPolicy::Write,
    }).isEmpty());

    // Reject destination inside source or already existing.
    QVERIFY(!BatchFileRecovery::exportCopy(plan, src + "/inside", {}).success);
    const QString existing = dir.filePath("existing");
    QVERIFY(QDir().mkdir(existing));
    const auto existRes = BatchFileRecovery::exportCopy(plan, existing, {});
    QVERIFY(!existRes.success);
    QVERIFY(!existRes.outputCreated);

    // Reject unrepresentable output characters without lossy substitution.
    const auto lossyEncRes = BatchFileRecovery::exportCopy(plan, dir.filePath("out_gbk"), {
        .outputEncoding = Encoding::Gbk,
        .bomPolicy = BomPolicy::Strip,
    });
    QVERIFY(!lossyEncRes.success);
    QVERIFY(lossyEncRes.error.contains("emoji.txt"));

    // Detect source modification after scan before creating destination.
    writeFile(src + "/emoji.txt", QString::fromUtf8("modified after scan").toUtf8());
    const auto staleRes = BatchFileRecovery::exportCopy(plan, dir.filePath("out_stale"), {});
    QVERIFY(!staleRes.success);
    QVERIFY(!staleRes.outputCreated);

    // Respect cancellation during scan.
    const auto cancel = std::make_shared<std::atomic_bool>(true);
    const auto cancelledPlan = BatchFileRecovery::scan(src, {}, {}, cancel);
    QVERIFY(cancelledPlan.cancelled);
}
}
QTEST_MAIN(TestBatchFileRecovery)
#include "TestBatchFileRecovery.moc"
