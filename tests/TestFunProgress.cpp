#include <QTest>
#include <QImage>
#include <QPainter>
#include <QSet>
#include <QTemporaryDir>
#include <ElaTheme.h>

#include "UiTheme.h"
#include "fun_progress/FunProgressBar.h"
#include "fun_progress/FunProgressCatalog.h"
#include "fun_progress/FunProgressHelpers.h"
#include "services/AppSettings.h"

namespace {

bool imageHasNonBackgroundPixels(const QImage& img, const QColor& bg)
{
    for (int y = 0; y < img.height(); y += 2) {
        for (int x = 0; x < img.width(); x += 2) {
            if (img.pixelColor(x, y) != bg) return true;
        }
    }
    return false;
}

class TestFunProgress : public QObject {
    Q_OBJECT
private slots:
    void catalogHasAll32UniqueStyles();
    void all32RenderersTickPaintAndInteract();
    void inlineDeterminateAndClassicToggle();
    void appSettingsPersistsProgressBarStyle();
};

void TestFunProgress::catalogHasAll32UniqueStyles()
{
    const auto& styles = ui::allFunProgressStyles();
    QCOMPARE(styles.size(), 32);

    QSet<QString> ids;
    QSet<int> indices;
    for (const auto& info : styles) {
        QVERIFY(info.index >= 1 && info.index <= 32);
        QVERIFY(!info.id.isEmpty());
        QVERIFY(!ids.contains(info.id));
        QVERIFY(!indices.contains(info.index));
        QVERIFY(ui::findFunProgressStyle(info.id) == &info);
        QVERIFY(!ui::localizedFunProgressName(info).isEmpty());
        QVERIFY(!ui::localizedFunProgressSubtitle(info).isEmpty());
        ids.insert(info.id);
        indices.insert(info.index);
    }
}

void TestFunProgress::all32RenderersTickPaintAndInteract()
{
    const auto prevMode = eTheme->getThemeMode();
    const auto restore = qScopeGuard([prevMode] { eTheme->setThemeMode(prevMode); });

    const auto& styles = ui::allFunProgressStyles();
    for (const bool dark : {false, true}) {
        eTheme->setThemeMode(dark ? ElaThemeType::Dark : ElaThemeType::Light);
        const ui::FunProgressPalette pal = ui::fun::paletteFromUiTheme();
        const QColor sentinelBg = dark ? QColor("#010203") : QColor("#FDFEFF");

        for (const auto& info : styles) {
            auto renderer = ui::createFunProgressRenderer(info.id);
            QVERIFY2(renderer != nullptr, qPrintable(info.id));
            QCOMPARE(renderer->id(), info.id);
            renderer->reset();

            for (const bool compact : {false, true}) {
                const QSize sz = compact ? QSize(320, 52) : QSize(360, 180);
                const QRectF rect(0.0, 0.0, sz.width(), sz.height());
                ui::FunProgressInput in;
                in.compact = compact;
                in.realProgress = compact ? 0.42 : -1.0;

                // Advance ~3.5 seconds across frames to exercise multiple animation phases
                for (int f = 0; f < 70; ++f) {
                    renderer->tick(0.05, in);
                }

                // Exercise pointer and action hooks safely
                renderer->onPointerHover(true, rect.center(), rect);
                renderer->onPointerPress(rect.center(), rect);
                renderer->onPointerMove(rect.center() + QPointF(18.0, -6.0), rect);
                renderer->onPointerRelease(rect.center() + QPointF(18.0, -6.0), rect);
                renderer->onPointerHover(false, QPointF(-1.0, -1.0), rect);
                if (renderer->isActionHold()) {
                    renderer->setActionHeld(true);
                    renderer->tick(0.05, in);
                    renderer->setActionHeld(false);
                } else if (!renderer->actionLabel().isEmpty()) {
                    renderer->onActionClick();
                }

                QImage canvas(sz, QImage::Format_ARGB32_Premultiplied);
                canvas.fill(sentinelBg);
                QPainter p(&canvas);
                p.setRenderHint(QPainter::Antialiasing, true);
                renderer->paint(p, rect, pal, in);
                p.end();

                QVERIFY2(imageHasNonBackgroundPixels(canvas, sentinelBg),
                         qPrintable(QStringLiteral("%1 (%2, dark=%3)")
                                        .arg(info.id)
                                        .arg(compact ? "compact" : "stage")
                                        .arg(dark)));
            }
        }
    }
}

void TestFunProgress::inlineDeterminateAndClassicToggle()
{
    const QString prevStyle = ui::progressBarStyle();
    const auto restore = qScopeGuard([prevStyle] { ui::setProgressBarStyle(prevStyle); });

    ui::setProgressBarStyle(QStringLiteral("zeno"));
    ui::FunProgressBar bar(nullptr, ui::FunProgressBar::DisplayMode::Inline);
    bar.setAttribute(Qt::WA_DontShowOnScreen);
    bar.resize(360, 56);
    bar.setRange(0, 100);
    bar.setValue(65);
    bar.show();

    QCOMPARE(bar.activeStyleId(), QStringLiteral("zeno"));
    QVERIFY(!bar.isClassicMode());
    QCOMPARE(bar.height(), 56);

    bar.stepForTest(0.05);
    const QPixmap snap = bar.grab();
    QVERIFY(!snap.isNull());

    ui::setProgressBarStyle(QStringLiteral("classic"));
    QVERIFY(bar.isClassicMode());
    QCOMPARE(bar.height(), 10);

    ui::setProgressBarStyle(QStringLiteral("random"));
    QVERIFY(!bar.isClassicMode());
    QVERIFY(ui::findFunProgressStyle(bar.activeStyleId()) != nullptr);
    bar.randomizeNow();
    QVERIFY(ui::findFunProgressStyle(bar.activeStyleId()) != nullptr);
}

void TestFunProgress::appSettingsPersistsProgressBarStyle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString ini = dir.filePath(QStringLiteral("fun-progress.ini"));
    {
        AppSettings settings(ini);
        QCOMPARE(settings.progressBarStyle(), QStringLiteral("random"));
        settings.setProgressBarStyle(QStringLiteral("balloon"));
        QCOMPARE(settings.progressBarStyle(), QStringLiteral("balloon"));
        settings.sync();
    }
    {
        AppSettings reloaded(ini);
        QCOMPARE(reloaded.progressBarStyle(), QStringLiteral("balloon"));
    }
}

} // namespace

QTEST_MAIN(TestFunProgress)
#include "TestFunProgress.moc"
