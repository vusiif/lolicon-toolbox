#include <ElaApplication.h>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <QApplication>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QTemporaryDir>
#include <QTest>

#include "ThemeStudioPage.h"
#include "UiTheme.h"
#include "services/AppSettings.h"
#include "theme/ThemeColorMath.h"
#include "theme/ThemeManager.h"
#include "theme/ThemePackage.h"

using namespace theme;
using namespace theme_studio;

class TestThemeStudio : public QObject {
    Q_OBJECT

private slots:
    void templateBrandGeneratorAndContrastFix();
    void tryOnPreviewRestoresCleanly();
    void saveExportReimportAndUnsafeQssRejection();
};

void TestThemeStudio::templateBrandGeneratorAndContrastFix()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("studio.ini"));
    ThemeManager mgr(settings.themesDirectory());
    ui::initializeTheme(&mgr, &mgr);

    ThemeStudioPage page(nullptr, &mgr, &settings);
    page.setAttribute(Qt::WA_DontShowOnScreen);
    page.resize(640, 480);
    page.show();
    QCoreApplication::processEvents();

    // Compact layout must not show horizontal scroll bar.
    auto* scroll = page.findChild<QScrollArea*>();
    QVERIFY(scroll);
    QVERIFY(!scroll->horizontalScrollBar()->isVisible());

    // Load Zenith official template -> clones safely with non-builtin custom id.
    auto* tmplCombo = page.findChild<ElaComboBox*>("studioTemplateCombo");
    auto* loadBtn = page.findChild<ElaPushButton*>("studioLoadTemplateBtn");
    QVERIFY(tmplCombo && loadBtn);
    const int zenithIdx = tmplCombo->findData(QStringLiteral("zenith-inset"));
    QVERIFY(zenithIdx >= 0);
    tmplCombo->setCurrentIndex(zenithIdx);
    loadBtn->click();
    QCoreApplication::processEvents();
    QCOMPARE(page.currentDraft().id, QStringLiteral("zenith-inset-custom"));
    QCOMPARE(page.currentDraft().layout.shell, QStringLiteral("inset-canvas"));
    QVERIFY(!page.currentDraft().builtIn);

    // Generate algorithmic palettes from a brand color and verify WCAG AA contrast.
    auto* brandEdit = page.findChild<ElaLineEdit*>("studioBrandHexEdit");
    auto* genBtn = page.findChild<ElaPushButton*>("studioGeneratePaletteBtn");
    QVERIFY(brandEdit && genBtn);
    brandEdit->setText(QStringLiteral("#7C3AED"));
    genBtn->click();
    QCoreApplication::processEvents();
    const auto genDraft = page.currentDraft();
    QVERIFY(ThemeColorMath::contrastRatio(genDraft.light.textPrimary, genDraft.light.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(genDraft.dark.textPrimary, genDraft.dark.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(genDraft.light.primaryText, genDraft.light.primary) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(genDraft.dark.primaryText, genDraft.dark.primary) >= 4.5);

    // Deliberately break contrast, then run Fix Contrast and verify WCAG AA is restored.
    ThemeManifest broken = genDraft;
    broken.light.textPrimary = QColor(QStringLiteral("#E2E2E2"));
    broken.light.surfaceBg = QColor(QStringLiteral("#FFFFFF"));
    broken.dark.textPrimary = QColor(QStringLiteral("#202020"));
    broken.dark.surfaceBg = QColor(QStringLiteral("#181818"));
    page.loadDraft(broken);
    QVERIFY(ThemeColorMath::contrastRatio(page.currentDraft().light.textPrimary, page.currentDraft().light.surfaceBg) < 2.0);
    page.applyContrastFix();
    QVERIFY(ThemeColorMath::contrastRatio(page.currentDraft().light.textPrimary, page.currentDraft().light.surfaceBg) >= 4.5);
    QVERIFY(ThemeColorMath::contrastRatio(page.currentDraft().dark.textPrimary, page.currentDraft().dark.surfaceBg) >= 4.5);

    ui::initializeTheme(qApp, nullptr);
}

void TestThemeStudio::tryOnPreviewRestoresCleanly()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("tryon.ini"));
    ThemeManager mgr(settings.themesDirectory());
    mgr.setActiveTheme(QStringLiteral("classic"));
    ui::initializeTheme(&mgr, &mgr);

    {
        ThemeStudioPage page(nullptr, &mgr, &settings);
        ThemeManifest draft = ThemeManifest::builtinClassic();
        draft.id = QStringLiteral("preview-only-theme");
        draft.layout.shell = QStringLiteral("rail-drawer");
        draft.light.primary = QColor(QStringLiteral("#E11D48"));
        page.loadDraft(draft);

        auto* tryBtn = page.findChild<ElaPushButton*>("studioTryOnBtn");
        QVERIFY(tryBtn);
        tryBtn->click();
        QCoreApplication::processEvents();
        QVERIFY(page.isTryOnActive());
        QVERIFY(mgr.isPreviewActive());
        QCOMPARE(mgr.activeTheme().id, QStringLiteral("preview-only-theme"));
        QCOMPARE(mgr.activeThemeId(), QStringLiteral("classic"));
    }

    // Destroying ThemeStudioPage must cleanly restore saved theme without leaving preview stuck.
    QVERIFY(!mgr.isPreviewActive());
    QCOMPARE(mgr.activeTheme().id, QStringLiteral("classic"));
    ui::initializeTheme(qApp, nullptr);
}

void TestThemeStudio::saveExportReimportAndUnsafeQssRejection()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("roundtrip.ini"));
    ThemeManager mgr(settings.themesDirectory());
    ui::initializeTheme(&mgr, &mgr);

    ThemeStudioPage page(nullptr, &mgr, &settings);
    ThemeManifest draft = ThemeManifest::builtinClassic();
    draft.id = QStringLiteral("aurora-lab");
    draft.name = {{QStringLiteral("en"), QStringLiteral("Aurora Lab")},
                  {QStringLiteral("zh_CN"), QStringLiteral("极光实验室")}};
    draft.author = QStringLiteral("Creator");
    draft.layout.shell = QStringLiteral("top-nav");
    draft.layout.homeLayout = QStringLiteral("bento");
    draft.metrics.typography = QStringLiteral("serif");
    draft.metrics.buttonStyle = QStringLiteral("pill");
    draft.overrideQss = QStringLiteral("QFrame[card=\"true\"] { border-color: {{primary}}; }");
    page.loadDraft(draft);
    auto* typoCombo = page.findChild<ElaComboBox*>("studioTypographyCombo");
    auto* btnStyleCombo = page.findChild<ElaComboBox*>("studioButtonStyleCombo");
    QVERIFY(typoCombo && btnStyleCombo);
    QCOMPARE(typoCombo->currentData().toString(), QStringLiteral("serif"));
    QCOMPARE(btnStyleCombo->currentData().toString(), QStringLiteral("pill"));

    // Unsafe QSS must be blocked on save & export.
    auto* qssEdit = page.findChild<QPlainTextEdit*>("studioQssEdit");
    QVERIFY(qssEdit);
    qssEdit->setPlainText(QStringLiteral("@import url(\"https://evil.example/a.css\");"));
    QCoreApplication::processEvents();
    QString err;
    QVERIFY(!page.saveCurrentTheme(&err));
    QVERIFY(!err.isEmpty());

    // Restore safe QSS -> save to local user themes library.
    qssEdit->setPlainText(QStringLiteral("QFrame[card=\"true\"] { border-color: {{primary}}; }"));
    QCoreApplication::processEvents();
    err.clear();
    QVERIFY2(page.saveCurrentTheme(&err), qPrintable(err));
    QCOMPARE(mgr.activeThemeId(), QStringLiteral("aurora-lab"));
    QCOMPARE(settings.activeThemeId(), QStringLiteral("aurora-lab"));
    QVERIFY(mgr.findTheme(QStringLiteral("aurora-lab")).has_value());

    // Export .tbtheme with NewOnly protection.
    const QString pkgPath = dir.filePath(QStringLiteral("aurora-lab.tbtheme"));
    QVERIFY2(page.exportCurrentThemeToPath(pkgPath, &err), qPrintable(err));
    QVERIFY(QFile::exists(pkgPath));
    // Exporting again to the exact same path must fail safely (NewOnly).
    QVERIFY(!page.exportCurrentThemeToPath(pkgPath, &err));

    // Re-import into a brand-new isolated ThemeManager and verify full round-trip fidelity.
    ThemeManager freshMgr(dir.filePath(QStringLiteral("fresh-themes")));
    const auto imported = freshMgr.importPackage(pkgPath, &err);
    QVERIFY2(imported.has_value(), qPrintable(err));
    QCOMPARE(imported->id, QStringLiteral("aurora-lab"));
    QCOMPARE(imported->layout.shell, QStringLiteral("top-nav"));
    QCOMPARE(imported->layout.homeLayout, QStringLiteral("bento"));
    QCOMPARE(imported->metrics.typography, QStringLiteral("serif"));
    QCOMPARE(imported->metrics.buttonStyle, QStringLiteral("pill"));
    QCOMPARE(imported->localizedName(QStringLiteral("zh_CN")), QStringLiteral("极光实验室"));
    QVERIFY(imported->overrideQss.contains(QStringLiteral("{{primary}}")));

    ui::initializeTheme(qApp, nullptr);
}

int main(int argc, char** argv)
{
    const QApplication app(argc, argv);
    eApp->init();
    ui::initializeTheme(&app);
    TestThemeStudio test;
    return QTest::qExec(&test, argc, argv);
}

#include "TestThemeStudio.moc"
