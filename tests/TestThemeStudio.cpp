#include <ElaApplication.h>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <QApplication>
#include <QHideEvent>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWidget>

#include "ThemeStudioAudit.h"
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
    void tryOnLifecycleMinimizePageSwitchAndAtomicSave();
    void auditAll16PairsAndChineseAccentSlugDeduplication();
    void compact640x480LayoutFit();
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

void TestThemeStudio::tryOnLifecycleMinimizePageSwitchAndAtomicSave()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("tryon-lifecycle.ini"));
    ThemeManager mgr(settings.themesDirectory());
    mgr.setActiveTheme(QStringLiteral("classic"));
    ui::initializeTheme(&mgr, &mgr);

    QWidget host;
    host.setAttribute(Qt::WA_DontShowOnScreen);
    host.resize(1000, 760);
    auto* page = new ThemeStudioPage(&host, &mgr, &settings);
    page->resize(1000, 760);
    host.show();
    page->show();
    QCoreApplication::processEvents();

    ThemeManifest draft = ThemeManifest::builtinClassic();
    draft.id = QStringLiteral("lifecycle-theme");
    draft.overrideQss = QStringLiteral("QFrame[card=\"true\"] { border-color: {{primary}}; }");
    page->loadDraft(draft);

    auto* tryBtn = page->findChild<ElaPushButton*>("studioTryOnBtn");
    auto* qssEdit = page->findChild<QPlainTextEdit*>("studioQssEdit");
    auto* qssStatus = page->findChild<QLabel*>("studioQssStatus");
    QVERIFY(tryBtn && qssEdit && qssStatus);

    // 1. Toggle try-on ON then OFF cancels preview cleanly.
    tryBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(page->isTryOnActive());
    QVERIFY(mgr.isPreviewActive());
    QCOMPARE(mgr.activeTheme().id, QStringLiteral("lifecycle-theme"));
    tryBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!page->isTryOnActive());
    QVERIFY(!mgr.isPreviewActive());
    QCOMPARE(mgr.activeTheme().id, QStringLiteral("classic"));

    // 2. Window minimize must NOT kill try-on.
    tryBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(page->isTryOnActive());
    host.setWindowState(Qt::WindowMinimized);
    QHideEvent hideEvt;
    QApplication::sendEvent(page, &hideEvt);
    QCoreApplication::processEvents();
    QVERIFY2(page->isTryOnActive(), "Minimizing the host window must not stop try-on preview");
    QVERIFY(mgr.isPreviewActive());
    host.setWindowState(Qt::WindowNoState);

    // 3. Page switch / hide MUST revert preview.
    page->hide();
    QCoreApplication::processEvents();
    QVERIFY(!page->isTryOnActive());
    QVERIFY(!tryBtn->isChecked());
    QVERIFY(!mgr.isPreviewActive());
    QCOMPARE(mgr.activeTheme().id, QStringLiteral("classic"));

    // 4. Unsafe QSS during try-on is stripped and must not leak stale QSS to ThemeManager.
    page->show();
    tryBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(mgr.effectiveOverrideQss(false).contains(QStringLiteral("border-color")));
    qssEdit->setPlainText(QStringLiteral("@import url(\"https://evil.example/leak.css\");"));
    QTRY_VERIFY_WITH_TIMEOUT(!mgr.effectiveOverrideQss(false).contains(QStringLiteral("border-color")), 1000);
    QVERIFY(!mgr.effectiveOverrideQss(false).contains(QStringLiteral("@import")));
    QVERIFY(!mgr.effectiveOverrideQss(false).contains(QStringLiteral("evil.example")));
    QVERIFY(!mgr.activeTheme().overrideQss.contains(QStringLiteral("@import")));
    QVERIFY(!qssStatus->text().isEmpty());

    // 5. Save atomically stops try-on without double-flash or reverting to classic.
    qssEdit->setPlainText(QStringLiteral("QFrame[card=\"true\"] { border-color: {{primary}}; }"));
    QTRY_VERIFY_WITH_TIMEOUT(mgr.effectiveOverrideQss(false).contains(QStringLiteral("border-color")), 1000);
    QStringList observedThemeIds;
    QObject::connect(&mgr, &ThemeManager::activeThemeChanged, &mgr, [&] {
        observedThemeIds.append(mgr.activeTheme().id);
    });
    QSignalSpy spy(&mgr, &ThemeManager::activeThemeChanged);
    QString err;
    QVERIFY2(page->saveCurrentTheme(&err), qPrintable(err));
    QCOMPARE(spy.count(), 1);
    QCOMPARE(observedThemeIds, QStringList{QStringLiteral("lifecycle-theme")});
    QVERIFY(!page->isTryOnActive());
    QVERIFY(!tryBtn->isChecked());
    QVERIFY(!mgr.isPreviewActive());
    QCOMPARE(mgr.activeThemeId(), QStringLiteral("lifecycle-theme"));
    QCOMPARE(settings.activeThemeId(), QStringLiteral("lifecycle-theme"));

    ui::initializeTheme(qApp, nullptr);
}

void TestThemeStudio::auditAll16PairsAndChineseAccentSlugDeduplication()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("audit-slugs.ini"));
    ThemeManager mgr(settings.themesDirectory());
    ui::initializeTheme(&mgr, &mgr);

    ThemeStudioPage page(nullptr, &mgr, &settings);
    const auto base = ThemeManifest::builtinClassic();
    const auto report = ThemeStudioAudit::auditManifest(base);
    QCOMPARE(report.totalPairs, 16);
    QCOMPARE(report.results.size(), 16);

    auto* summary = page.findChild<QLabel*>("studioContrastSummary");
    QVERIFY(summary);
    ThemeManifest good = base;
    ThemeStudioAudit::fixPaletteContrast(good.light);
    ThemeStudioAudit::fixPaletteContrast(good.dark);
    page.loadDraft(good);
    QVERIFY(summary->text().contains(QStringLiteral("[AA PASS]")));
    QVERIFY(summary->text().contains(QStringLiteral("16/16")));

    ThemeManifest bad = good;
    bad.light.textPrimary = QColor(QStringLiteral("#F0F0F0"));
    bad.light.surfaceBg = QColor(QStringLiteral("#FFFFFF"));
    page.loadDraft(bad);
    QVERIFY(summary->text().contains(QStringLiteral("[AA FAIL]")));

    // Chinese accent names fall back to valid, deduplicated ASCII slugs.
    auto* nameEdit = page.findChild<ElaLineEdit*>("studioAccentNameEdit");
    auto* lightEdit = page.findChild<ElaLineEdit*>("studioAccentLightEdit");
    auto* darkEdit = page.findChild<ElaLineEdit*>("studioAccentDarkEdit");
    auto* addBtn = page.findChild<ElaPushButton*>("studioAddAccentBtn");
    auto* accList = page.findChild<QListWidget*>("studioAccentList");
    QVERIFY(nameEdit && lightEdit && darkEdit && addBtn && accList);

    const int initialCount = page.currentDraft().accents.size();
    for (const QString& label : {QStringLiteral("翡翠绿"), QStringLiteral("翡翠绿"), QStringLiteral("琥珀色")}) {
        nameEdit->setText(label);
        lightEdit->setText(QStringLiteral("#0A7B6D"));
        darkEdit->setText(QStringLiteral("#14B8A6"));
        addBtn->click();
        QCoreApplication::processEvents();
    }
    const auto accents = page.currentDraft().accents;
    QCOMPARE(accents.size(), initialCount + 3);
    QCOMPARE(accList->count(), initialCount + 3);
    QSet<QString> ids;
    for (const auto& acc : accents) {
        QVERIFY2(ThemeManifest::isValidId(acc.id), qPrintable(acc.id));
        QVERIFY2(!ids.contains(acc.id), qPrintable(QStringLiteral("Duplicate accent slug: %1").arg(acc.id)));
        ids.insert(acc.id);
    }

    ui::initializeTheme(qApp, nullptr);
}

void TestThemeStudio::compact640x480LayoutFit()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("compact-studio.ini"));
    ThemeManager mgr(settings.themesDirectory());
    ui::initializeTheme(&mgr, &mgr);

    ThemeStudioPage page(nullptr, &mgr, &settings);
    page.setAttribute(Qt::WA_DontShowOnScreen);
    page.resize(640, 480);
    page.show();
    QCoreApplication::processEvents();

    auto* scroll = page.findChild<QScrollArea*>();
    QVERIFY(scroll);
    for (const char* tabBtnName : {"studioTabIdentity", "studioTabColors", "studioTabQss"}) {
        auto* tabBtn = page.findChild<ElaPushButton*>(tabBtnName);
        QVERIFY(tabBtn);
        tabBtn->click();
        QCoreApplication::processEvents();
        QVERIFY2(!scroll->horizontalScrollBar()->isVisible(), tabBtnName);
        QCOMPARE(scroll->horizontalScrollBar()->maximum(), 0);
        const QRect vp = scroll->viewport()->rect();
        for (auto* child : scroll->viewport()->findChildren<QWidget*>()) {
            if (!child->isVisibleTo(scroll->viewport()) || child->width() <= 0) continue;
            const QString obj = child->objectName();
            const bool check = child->property("tbCard").toBool()
                || obj == QLatin1String("studioPreviewLight")
                || obj == QLatin1String("studioPreviewDark");
            if (!check) continue;
            const QRect r(child->mapTo(scroll->viewport(), QPoint(0, 0)), child->size());
            QVERIFY2(r.right() <= vp.right() + 1,
                     qPrintable(QStringLiteral("%1/%2 right=%3 > vp=%4")
                                    .arg(QString::fromLatin1(tabBtnName), obj.isEmpty() ? child->metaObject()->className() : obj)
                                    .arg(r.right()).arg(vp.right())));
        }
    }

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
