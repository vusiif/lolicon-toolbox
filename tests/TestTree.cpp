#include "TreeEngine.h"
#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>
#include <QProcess>
#include <atomic>
#include <memory>

using namespace tree_generator;

class TestTree : public QObject {
    Q_OBJECT
private slots:
    void testFormatSize();
    void testBasicScan();
    void testDepthLimit();
    void testDirectoriesOnly();
    void testCommonIgnores();
    void testGitignore();
    void testGitignoreScopeAndNegation();
    void testCustomPatterns();
    void testOutputFormats();
    void testNonExistentPath();
    void testCancellation();
    void testJunctionSkipped();
    void testGitignoreEdgeCasesAndDriveRoot();
    void testTruncationFlag();
};

void TestTree::testFormatSize()
{
    QCOMPARE(TreeEngine::formatSize(500), QString("500 B"));
    QCOMPARE(TreeEngine::formatSize(1024), QString("1.0 KB"));
    QCOMPARE(TreeEngine::formatSize(1536), QString("1.5 KB"));
    QCOMPARE(TreeEngine::formatSize(1024 * 1024), QString("1.0 MB"));
    QCOMPARE(TreeEngine::formatSize(1024LL * 1024 * 1024 * 2), QString("2.00 GB"));
}

void TestTree::testBasicScan()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkdir("src");
    QDir(root).mkdir("docs");

    QFile f1(root + "/README.md");
    QVERIFY(f1.open(QIODevice::WriteOnly));
    f1.write("Hello World");
    f1.close();

    QFile f2(root + "/src/main.cpp");
    QVERIFY(f2.open(QIODevice::WriteOnly));
    f2.write("int main() { return 0; }");
    f2.close();

    TreeOptions opt;
    opt.ignoreCommon = false;
    TreeResult res = TreeEngine::generate(root, opt);

    QVERIFY(res.success);
    QCOMPARE(res.dirCount, 2);  // src, docs
    QCOMPARE(res.fileCount, 2); // README.md, main.cpp
    QVERIFY(res.totalSize > 0);
    QVERIFY(res.renderedText.contains("README.md"));
    QVERIFY(res.renderedText.contains("src/"));
    QVERIFY(res.renderedText.contains("main.cpp"));
}

void TestTree::testDepthLimit()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkpath("level1/level2/level3");

    QFile f1(root + "/level1/file1.txt");
    f1.open(QIODevice::WriteOnly);
    f1.close();

    QFile f2(root + "/level1/level2/file2.txt");
    f2.open(QIODevice::WriteOnly);
    f2.close();

    QFile f3(root + "/level1/level2/level3/file3.txt");
    f3.open(QIODevice::WriteOnly);
    f3.close();

    // Depth 1: should only scan level1
    TreeOptions opt1;
    opt1.maxDepth = 1;
    TreeResult res1 = TreeEngine::generate(root, opt1);
    QVERIFY(res1.renderedText.contains("level1/"));
    QVERIFY(!res1.renderedText.contains("level2"));
    QVERIFY(!res1.renderedText.contains("file1.txt"));

    // Depth 2: should see level2 and file1
    TreeOptions opt2;
    opt2.maxDepth = 2;
    TreeResult res2 = TreeEngine::generate(root, opt2);
    QVERIFY(res2.renderedText.contains("level2/"));
    QVERIFY(res2.renderedText.contains("file1.txt"));
    QVERIFY(!res2.renderedText.contains("level3"));
}

void TestTree::testDirectoriesOnly()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkdir("folderA");
    QDir(root).mkdir("folderB");

    QFile f1(root + "/folderA/item.txt");
    f1.open(QIODevice::WriteOnly);
    f1.close();

    TreeOptions opt;
    opt.directoriesOnly = true;
    TreeResult res = TreeEngine::generate(root, opt);

    QVERIFY(res.success);
    QCOMPARE(res.dirCount, 2);
    QCOMPARE(res.fileCount, 0);
    QVERIFY(res.renderedText.contains("folderA/"));
    QVERIFY(res.renderedText.contains("folderB/"));
    QVERIFY(!res.renderedText.contains("item.txt"));
}

void TestTree::testCommonIgnores()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkdir(".git");
    QDir(root).mkdir("node_modules");
    QDir(root).mkdir("src");

    TreeOptions opt;
    opt.showHidden = true;
    opt.ignoreCommon = true;
    TreeResult res = TreeEngine::generate(root, opt);

    QVERIFY(res.success);
    QCOMPARE(res.dirCount, 1); // Only src
    QVERIFY(res.renderedText.contains("src/"));
    QVERIFY(!res.renderedText.contains(".git"));
    QVERIFY(!res.renderedText.contains("node_modules"));
}

void TestTree::testGitignore()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkdir("src");
    QDir(root).mkdir("cache");

    QFile gitignore(root + "/.gitignore");
    gitignore.open(QIODevice::WriteOnly);
    gitignore.write("cache/\n*.tmp\n# comment\n");
    gitignore.close();

    QFile f1(root + "/src/main.cpp");
    f1.open(QIODevice::WriteOnly);
    f1.close();

    QFile f2(root + "/src/debug.tmp");
    f2.open(QIODevice::WriteOnly);
    f2.close();

    TreeOptions opt;
    opt.useGitignore = true;
    opt.ignoreCommon = false;
    opt.showHidden = false; // .gitignore itself is hidden
    TreeResult res = TreeEngine::generate(root, opt);

    QVERIFY(res.success);
    QVERIFY(res.renderedText.contains("main.cpp"));
    QVERIFY(!res.renderedText.contains("debug.tmp"));
    QVERIFY(!res.renderedText.contains("cache/"));
}

void TestTree::testGitignoreScopeAndNegation()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir root(tempDir.path());
    for (const auto& dir : {"src", "other", "logs/nested", "blocked"})
        QVERIFY(root.mkpath(dir));

    const auto writeFile = [&root](const QString& relativePath, const QByteArray& data = {}) {
        QFile file(root.filePath(relativePath));
        return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
    };
    QVERIFY(writeFile(".gitignore",
                      "*.tmp\n!keep.tmp\n/root-only.txt\ncache/\nlogs/**/trace.log\nblocked/\n!blocked/still-hidden.txt\n"));
    QVERIFY(writeFile("src/.gitignore", "/src-only.txt\n!local.tmp\n"));
    for (const auto& path : {"root-only.txt", "src/root-only.txt", "src/src-only.txt", "other/src-only.txt",
                            "src/keep.tmp", "src/local.tmp", "other/local.tmp", "other/drop.tmp", "other/cache",
                            "logs/trace.log", "logs/nested/trace.log", "blocked/still-hidden.txt"})
        QVERIFY(writeFile(path));

    TreeOptions options;
    options.ignoreCommon = false;
    const auto result = TreeEngine::generate(root.path(), options);
    QVERIFY(result.success);
    QCOMPARE(result.fileCount, 5);
    QCOMPARE(result.renderedText.count("root-only.txt"), 1);
    QCOMPARE(result.renderedText.count("src-only.txt"), 1);
    QCOMPARE(result.renderedText.count("local.tmp"), 1);
    QVERIFY(result.renderedText.contains("keep.tmp"));
    QVERIFY(result.renderedText.contains("cache"));
    QVERIFY(!result.renderedText.contains("trace.log"));
    QVERIFY(!result.renderedText.contains("still-hidden.txt"));
}

void TestTree::testCustomPatterns()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkdir("src");

    QFile f1(root + "/src/main.cpp");
    f1.open(QIODevice::WriteOnly);
    f1.close();

    QFile f2(root + "/src/main.o");
    f2.open(QIODevice::WriteOnly);
    f2.close();

    // Custom exclude
    TreeOptions optEx;
    optEx.customExcludePatterns = {"*.o"};
    TreeResult resEx = TreeEngine::generate(root, optEx);
    QVERIFY(resEx.renderedText.contains("main.cpp"));
    QVERIFY(!resEx.renderedText.contains("main.o"));

    // Custom include
    TreeOptions optInc;
    optInc.customIncludePatterns = {"*.cpp"};
    TreeResult resInc = TreeEngine::generate(root, optInc);
    QVERIFY(resInc.renderedText.contains("main.cpp"));
    QVERIFY(!resInc.renderedText.contains("main.o"));
}

void TestTree::testOutputFormats()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString root = tempDir.path();
    QDir(root).mkdir("src");

    QFile f1(root + "/src/main.cpp");
    f1.open(QIODevice::WriteOnly);
    f1.close();

    TreeOptions opt;
    opt.format = TreeFormat::AsciiTree;
    TreeResult resAscii = TreeEngine::generate(root, opt);
    QVERIFY(resAscii.renderedText.contains("├── ") || resAscii.renderedText.contains("└── "));

    opt.format = TreeFormat::MarkdownList;
    TreeResult resMd = TreeEngine::generate(root, opt);
    QVERIFY(resMd.renderedText.contains("- **src/**"));
    QVERIFY(resMd.renderedText.contains("`main.cpp`"));

    opt.format = TreeFormat::JsonTree;
    TreeResult resJson = TreeEngine::generate(root, opt);
    QVERIFY(resJson.renderedText.contains("\"children\""));
    QVERIFY(resJson.renderedText.contains("\"type\": \"directory\""));
}

void TestTree::testNonExistentPath()
{
    TreeOptions opt;
    TreeResult res = TreeEngine::generate("C:/NonExistentPathThatDoesNotExist_123456", opt);
    QVERIFY(!res.success);
    QVERIFY(!res.errorMessage.isEmpty());
}

void TestTree::testCancellation()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    QFile f(tempDir.filePath("a.txt"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();

    auto cancelled = std::make_shared<std::atomic_bool>(true);
    TreeResult res = TreeEngine::generate(tempDir.path(), TreeOptions{}, cancelled);
    QVERIFY(!res.success);
    QVERIFY(!res.errorMessage.isEmpty());
}

void TestTree::testJunctionSkipped()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir root(tempDir.path());
    QVERIFY(root.mkdir("real_dir"));
    QFile f(root.filePath("real_dir/item.txt"));
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.close();

#ifdef Q_OS_WIN
    const QString linkPath = QDir::toNativeSeparators(root.filePath("real_dir/loop_junction"));
    const QString targetPath = QDir::toNativeSeparators(root.path());
    QProcess proc;
    proc.start("cmd", {"/d", "/c", "mklink", "/J", linkPath, targetPath});
    if (proc.waitForFinished(3000) && proc.exitCode() == 0) {
        TreeOptions opt;
        opt.ignoreCommon = false;
        const TreeResult res = TreeEngine::generate(root.path(), opt);
        QVERIFY(res.success);
        QCOMPARE(res.dirCount, 1);
        QCOMPARE(res.fileCount, 1);
        QVERIFY(!res.renderedText.contains("loop_junction"));
    }
#endif
}

void TestTree::testGitignoreEdgeCasesAndDriveRoot()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir root(tempDir.path());
    QVERIFY(root.mkpath("sub/deep"));

    // Empty negated class [!], repeated **/ ReDoS pattern, and negated closing bracket [!]]
    QFile gi(root.filePath(".gitignore"));
    QVERIFY(gi.open(QIODevice::WriteOnly));
    gi.write("[!]\n[!]]\n**/**/**/**/dropped.log\n");
    gi.close();

    for (const auto& rel : {"keep.txt", "sub/deep/dropped.log", "sub/deep/kept.txt"}) {
        QFile f(root.filePath(rel));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
    }

    TreeOptions opt;
    opt.ignoreCommon = false;
    opt.useGitignore = true;
    const TreeResult res = TreeEngine::generate(root.path(), opt);
    QVERIFY(res.success);
    QVERIFY(!res.truncated);
    QVERIFY(res.renderedText.contains("keep.txt"));
    QVERIFY(res.renderedText.contains("kept.txt"));
    QVERIFY(!res.renderedText.contains("dropped.log"));

    // Root drive name "C:/" must not render as "C://"
    TreeNode driveRoot;
    driveRoot.name = QStringLiteral("C:/");
    driveRoot.isDir = true;
    TreeOptions renderOpt;
    const QString ascii = TreeEngine::renderAscii(driveRoot, renderOpt);
    const QString md = TreeEngine::renderMarkdown(driveRoot, renderOpt);
    QCOMPARE(ascii, QStringLiteral("C:/"));
    QVERIFY(!ascii.contains(QStringLiteral("C://")));
    QCOMPARE(md, QStringLiteral("- **C:/**"));
    QVERIFY(!md.contains(QStringLiteral("C://")));
}

void TestTree::testTruncationFlag()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QDir root(tempDir.path());
    for (int i = 0; i < 5; ++i) {
        QFile f(root.filePath(QString("file_%1.txt").arg(i)));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
    }

    TreeOptions exactOpt;
    exactOpt.ignoreCommon = false;
    exactOpt.maxEntries = 5;
    const TreeResult exactRes = TreeEngine::generate(root.path(), exactOpt);
    QVERIFY(exactRes.success);
    QVERIFY(!exactRes.truncated);
    QCOMPARE(exactRes.fileCount, 5);

    TreeOptions truncOpt;
    truncOpt.ignoreCommon = false;
    truncOpt.maxEntries = 3;
    const TreeResult truncRes = TreeEngine::generate(root.path(), truncOpt);
    QVERIFY(truncRes.success);
    QVERIFY(truncRes.truncated);
    QCOMPARE(truncRes.fileCount, 3);
}

QTEST_MAIN(TestTree)
#include "TestTree.moc"
