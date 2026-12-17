#include "RenameEngine.h"
#include <QTest>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>

using namespace batch_rename;

class TestRename : public QObject {
    Q_OBJECT
private slots:
    void testFileNameValidation();
    void testCaseTransform();
    void testReplaceMode();
    void testRegexMode();
    void testInsertMode();
    void testNumberingMode();
    void testPreviewAndCollisionDetection();
    void testSafeExecutionAndRollback();
    void testCaseOnlyRenameAndBlockedRollback();
};

void TestRename::testFileNameValidation()
{
    // Valid file names
    QVERIFY(RenameEngine::isValidFileName("document.txt"));
    QVERIFY(RenameEngine::isValidFileName("image_001.png"));
    QVERIFY(RenameEngine::isValidFileName("中文文件名-test.pdf"));
    QVERIFY(RenameEngine::isValidFileName("My File (2026).tar.gz"));

    // Invalid file names (empty or whitespace only)
    QVERIFY(!RenameEngine::isValidFileName(""));
    QVERIFY(!RenameEngine::isValidFileName("   "));

    // Invalid characters on Windows (\ / : * ? " < > |)
    QVERIFY(!RenameEngine::isValidFileName("invalid/name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid\\name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid:name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid*name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid?name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid\"name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid<name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid>name.txt"));
    QVERIFY(!RenameEngine::isValidFileName("invalid|name.txt"));

    // Invalid Windows device names (reserved words)
    QVERIFY(!RenameEngine::isValidFileName("CON"));
    QVERIFY(!RenameEngine::isValidFileName("con.txt"));
    QVERIFY(!RenameEngine::isValidFileName("PRN.pdf"));
    QVERIFY(!RenameEngine::isValidFileName("aux"));
    QVERIFY(!RenameEngine::isValidFileName("NUL.dat"));
    QVERIFY(!RenameEngine::isValidFileName("COM1.log"));
    QVERIFY(!RenameEngine::isValidFileName("LPT9.txt"));

    // Names ending with a dot or space are prohibited by Windows file system
    QVERIFY(!RenameEngine::isValidFileName("badname."));
    QVERIFY(!RenameEngine::isValidFileName("badname "));

    // Extended Windows device names, trailing space before '.', length limit, and UTF-16 validity
    QVERIFY(!RenameEngine::isValidFileName("CON .txt"));
    QVERIFY(!RenameEngine::isValidFileName("CONIN$"));
    QVERIFY(!RenameEngine::isValidFileName("conout$.log"));
    QVERIFY(!RenameEngine::isValidFileName(QStringLiteral("COM\u00B9")));
    QVERIFY(!RenameEngine::isValidFileName(QStringLiteral("COM\u00B2.txt")));
    QVERIFY(!RenameEngine::isValidFileName(QStringLiteral("LPT\u00B3.log")));
    QVERIFY(RenameEngine::isValidFileName(QString(255, u'a')));
    QVERIFY(!RenameEngine::isValidFileName(QString(256, u'a')));
    QVERIFY(!RenameEngine::isValidFileName(QString(1, QChar(0xD800))));

    // Unicode Bidi control characters must be rejected to prevent filename spoofing
    for (const char16_t bidi : {u'\u202A', u'\u202E', u'\u2066', u'\u2069', u'\u200E', u'\u200F'}) {
        QVERIFY(!RenameEngine::isValidFileName(QStringLiteral("safe_") + QChar(bidi) + QStringLiteral("gpj.exe")));
    }
}

void TestRename::testCaseTransform()
{
    // Lower
    QCOMPARE(RenameEngine::transformCase("Hello WORLD_test", CaseTransformType::Lower), QString("hello world_test"));

    // Upper
    QCOMPARE(RenameEngine::transformCase("Hello world", CaseTransformType::Upper), QString("HELLO WORLD"));

    // Title
    QCOMPARE(RenameEngine::transformCase("hello world-foo", CaseTransformType::Title), QString("Hello World-Foo"));

    // Camel
    QCOMPARE(RenameEngine::transformCase("hello_world_test", CaseTransformType::Camel), QString("helloWorldTest"));
    QCOMPARE(RenameEngine::transformCase("Hello-World", CaseTransformType::Camel), QString("helloWorld"));

    // Snake
    QCOMPARE(RenameEngine::transformCase("helloWorldTest", CaseTransformType::Snake), QString("hello_world_test"));
    QCOMPARE(RenameEngine::transformCase("Hello World", CaseTransformType::Snake), QString("hello_world"));

    // Kebab
    QCOMPARE(RenameEngine::transformCase("helloWorldTest", CaseTransformType::Kebab), QString("hello-world-test"));
    QCOMPARE(RenameEngine::transformCase("Hello_World", CaseTransformType::Kebab), QString("hello-world"));
}

void TestRename::testReplaceMode()
{
    RenameRule rule;
    rule.mode = RenameMode::Replace;
    rule.findText = "draft";
    rule.replaceText = "final";
    rule.caseSensitive = false;
    rule.applyToExtension = false;

    // Basic case-insensitive replacement
    QCOMPARE(RenameEngine::computeNewName("DRAFT_report_v1.docx", 0, rule), QString("final_report_v1.docx"));

    // Case-sensitive replacement
    rule.caseSensitive = true;
    QCOMPARE(RenameEngine::computeNewName("DRAFT_report_v1.docx", 0, rule), QString("DRAFT_report_v1.docx"));

    // Apply to extension
    rule.findText = "jpeg";
    rule.replaceText = "jpg";
    rule.applyToExtension = true;
    QCOMPARE(RenameEngine::computeNewName("photo_jpeg.jpeg", 0, rule), QString("photo_jpg.jpg"));

    rule.applyToExtension = false;
    QCOMPARE(RenameEngine::computeNewName("photo_jpeg.jpeg", 0, rule), QString("photo_jpg.jpeg"));
}

void TestRename::testRegexMode()
{
    RenameRule rule;
    rule.mode = RenameMode::Regex;
    rule.findText = R"(IMG_(\d{4})_(\w+))";
    rule.replaceText = R"(Photo_$2_$1)";
    rule.isRegex = true;
    rule.applyToExtension = false;

    QCOMPARE(RenameEngine::computeNewName("IMG_1024_vacation.jpg", 0, rule), QString("Photo_vacation_1024.jpg"));
    QCOMPARE(RenameEngine::computeNewName("IMG_9999_portrait.png", 0, rule), QString("Photo_portrait_9999.png"));

    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());
    const QString p1 = tempDir.filePath("IMG_1024_vacation.jpg");
    const QString p2 = tempDir.filePath("IMG_9999_portrait.png");
    for (const QString& p : {p1, p2}) {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
    }
    const auto preview = RenameEngine::generatePreview({p1, p2}, rule);
    QCOMPARE(preview.size(), 2);
    QCOMPARE(preview[0].newName, QString("Photo_vacation_1024.jpg"));
    QCOMPARE(preview[1].newName, QString("Photo_portrait_9999.png"));
    QCOMPARE(preview[0].status, RenameItemStatus::Ready);
    QCOMPARE(preview[1].status, RenameItemStatus::Ready);

    // $10 two-digit capture group, $0 full match, and $$ literal dollar escaping
    RenameRule tenGroupsRule;
    tenGroupsRule.mode = RenameMode::Regex;
    tenGroupsRule.isRegex = true;
    tenGroupsRule.findText = QStringLiteral("(a)(b)(c)(d)(e)(f)(g)(h)(i)(j)");
    tenGroupsRule.replaceText = QStringLiteral("$10_$1_$0_$$10");
    QCOMPARE(RenameEngine::computeNewName(QStringLiteral("abcdefghij.txt"), 0, tenGroupsRule),
             QStringLiteral("j_a_abcdefghij_$10.txt"));
}

void TestRename::testInsertMode()
{
    RenameRule rule;
    rule.mode = RenameMode::Insert;
    rule.prefix = "BACKUP_";
    rule.suffix = "_v2";

    QCOMPARE(RenameEngine::computeNewName("data.csv", 0, rule), QString("BACKUP_data_v2.csv"));
    QCOMPARE(RenameEngine::computeNewName("archive", 0, rule), QString("BACKUP_archive_v2"));
}

void TestRename::testNumberingMode()
{
    RenameRule rule;
    rule.mode = RenameMode::Numbering;
    rule.startNumber = 10;
    rule.step = 5;
    rule.paddingDigits = 4;
    rule.separator = "-";

    // Suffix position
    rule.numberPosition = NumberPosition::Suffix;
    QCOMPARE(RenameEngine::computeNewName("report.pdf", 0, rule), QString("report-0010.pdf"));
    QCOMPARE(RenameEngine::computeNewName("report.pdf", 1, rule), QString("report-0015.pdf"));

    // Prefix position
    rule.numberPosition = NumberPosition::Prefix;
    QCOMPARE(RenameEngine::computeNewName("report.pdf", 0, rule), QString("0010-report.pdf"));

    // Replace name position
    rule.numberPosition = NumberPosition::ReplaceName;
    QCOMPARE(RenameEngine::computeNewName("report.pdf", 0, rule), QString("0010.pdf"));
}

void TestRename::testPreviewAndCollisionDetection()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QString fileA = tempDir.filePath("fileA.txt");
    QString fileB = tempDir.filePath("fileB.txt");
    {
        QFile fA(fileA);
        QVERIFY(fA.open(QIODevice::WriteOnly));
        fA.write("A");
        fA.close();

        QFile fB(fileB);
        QVERIFY(fB.open(QIODevice::WriteOnly));
        fB.write("B");
        fB.close();
    }

    // Rule that would cause collision (both renamed to "common.txt")
    RenameRule collideRule;
    collideRule.mode = RenameMode::Replace;
    collideRule.findText = "fileA";
    collideRule.replaceText = "common";

    // Only fileA renames to common.txt, fileB remains fileB.txt -> no collision
    auto items = RenameEngine::generatePreview({fileA, fileB}, collideRule);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items[0].status, RenameItemStatus::Ready);
    QCOMPARE(items[0].newName, QString("common.txt"));
    QCOMPARE(items[1].status, RenameItemStatus::Ready);
    QCOMPARE(items[1].newName, QString("fileB.txt"));

    // Rule where both files map to identical name (Batch internal collision)
    RenameRule numberReplaceRule;
    numberReplaceRule.mode = RenameMode::Numbering;
    numberReplaceRule.numberPosition = NumberPosition::ReplaceName;
    numberReplaceRule.startNumber = 1;
    numberReplaceRule.step = 0; // All get 001.txt
    numberReplaceRule.paddingDigits = 3;

    auto collideItems = RenameEngine::generatePreview({fileA, fileB}, numberReplaceRule);
    QCOMPARE(collideItems.size(), 2);
    QCOMPARE(collideItems[0].status, RenameItemStatus::Conflict);
    QCOMPARE(collideItems[1].status, RenameItemStatus::Conflict);
}

void TestRename::testSafeExecutionAndRollback()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    // Create cyclic rename scenario: file1 -> file2, and file2 -> file1
    QString path1 = tempDir.filePath("item1.txt");
    QString path2 = tempDir.filePath("item2.txt");

    {
        QFile f1(path1);
        QVERIFY(f1.open(QIODevice::WriteOnly));
        f1.write("Content of Item 1");
        f1.close();

        QFile f2(path2);
        QVERIFY(f2.open(QIODevice::WriteOnly));
        f2.write("Content of Item 2");
        f2.close();
    }

    QList<FileRenameItem> items;

    FileRenameItem itemA;
    itemA.originalPath = path1;
    itemA.originalDir = tempDir.path();
    itemA.originalName = "item1.txt";
    itemA.baseName = "item1";
    itemA.extension = "txt";
    itemA.newName = "item2.txt";
    itemA.targetPath = path2;
    itemA.status = RenameItemStatus::Ready;
    items.append(itemA);

    FileRenameItem itemB;
    itemB.originalPath = path2;
    itemB.originalDir = tempDir.path();
    itemB.originalName = "item2.txt";
    itemB.baseName = "item2";
    itemB.extension = "txt";
    itemB.newName = "item1.txt";
    itemB.targetPath = path1;
    itemB.status = RenameItemStatus::Ready;
    items.append(itemB);

    // Execute circular rename
    auto result = RenameEngine::execute(items);
    QCOMPARE(result.successCount, 2);
    QCOMPARE(result.failCount, 0);

    // Verify swapped contents
    {
        QFile f1(path1);
        QVERIFY(f1.open(QIODevice::ReadOnly));
        QCOMPARE(f1.readAll(), QByteArray("Content of Item 2"));
        f1.close();

        QFile f2(path2);
        QVERIFY(f2.open(QIODevice::ReadOnly));
        QCOMPARE(f2.readAll(), QByteArray("Content of Item 1"));
        f2.close();
    }

    // Rollback
    const auto reverted = RenameEngine::rollback(result.history);
    QCOMPARE(reverted.restoredCount, 2);
    QVERIFY(reverted.pending.isEmpty());

    // Verify restored original contents
    {
        QFile f1(path1);
        QVERIFY(f1.open(QIODevice::ReadOnly));
        QCOMPARE(f1.readAll(), QByteArray("Content of Item 1"));
        f1.close();

        QFile f2(path2);
        QVERIFY(f2.open(QIODevice::ReadOnly));
        QCOMPARE(f2.readAll(), QByteArray("Content of Item 2"));
        f2.close();
    }
}

void TestRename::testCaseOnlyRenameAndBlockedRollback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString mixedPath = dir.filePath("Photo.txt");
    QFile file(mixedPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("original"), 8);
    file.close();

    RenameRule rule;
    rule.mode = RenameMode::ChangeCase;
    rule.caseTransform = CaseTransformType::Lower;
    auto items = RenameEngine::generatePreview({mixedPath}, rule);
    QCOMPARE(items.first().status, RenameItemStatus::Ready);
    const auto renamed = RenameEngine::execute(items);
    QCOMPARE(renamed.successCount, 1);
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{"photo.txt"});

    const auto restored = RenameEngine::rollback(renamed.history);
    QCOMPARE(restored.restoredCount, 1);
    QCOMPARE(QDir(dir.path()).entryList(QDir::Files), QStringList{"Photo.txt"});

    const QString movedPath = dir.filePath("moved.txt");
    QVERIFY(QFile::rename(mixedPath, movedPath));
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write("replacement"), 11);
    file.close();

    const auto blocked = RenameEngine::rollback({{mixedPath, movedPath}});
    QCOMPARE(blocked.restoredCount, 0);
    QCOMPARE(blocked.pending.size(), 1);
    QCOMPARE(blocked.pending.first().newPath, movedPath);
    const QStringList entries = QDir(dir.path()).entryList(QDir::Files | QDir::Hidden);
    QCOMPARE(entries.size(), 2);
    QVERIFY(entries.contains("moved.txt"));
    QVERIFY(entries.contains("Photo.txt"));
    QVERIFY(file.remove());

    const auto retried = RenameEngine::rollback(blocked.pending);
    QCOMPARE(retried.restoredCount, 1);
    QVERIFY(retried.pending.isEmpty());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), QByteArray("original"));
}

QTEST_MAIN(TestRename)
#include "TestRename.moc"
