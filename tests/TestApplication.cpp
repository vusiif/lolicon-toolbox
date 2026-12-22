#include <QTest>
#include <QTemporaryDir>
#include <QSet>
#include <ElaTheme.h>
#include "Application.h"
#include "MainWindow.h"
#include "LazyToolPage.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"

namespace {
class TestApplication : public QObject {
    Q_OBJECT
public:
    explicit TestApplication(Application& app) : m_app(app) {}
private slots:
    void registersAllToolsAndOpensPages();
private:
    Application& m_app;
};

void TestApplication::registersAllToolsAndOpensPages() {
    auto* window = m_app.window();
    auto* tools = m_app.tools();
    auto* settings = m_app.settings();
    QVERIFY(window && tools && settings);
    QVERIFY(settings->followsSystemTheme());
    QCOMPARE(settings->themePreference(), QStringLiteral("system"));
    QCOMPARE(eTheme->getThemeMode(), settings->themeMode());
    const auto homeKey = window->pageKey(QStringLiteral("home"));
    QVERIFY(!homeKey.isEmpty());
    QCOMPARE(window->getCurrentNavigationPageKey(), homeKey);

    const auto all = tools->allTools();
#ifdef Q_OS_WIN
    QCOMPARE(all.size(), 30);
#else
    QCOMPARE(all.size(), 29);
#endif

    QSet<QString> ids;
    for (const auto& descriptor : all) {
        QVERIFY(!descriptor.id.isEmpty());
        QVERIFY(!descriptor.description.isEmpty());
        QVERIFY(!ids.contains(descriptor.id));
        ids.insert(descriptor.id);
        QVERIFY(static_cast<bool>(descriptor.factory));
        QVERIFY(!window->pageKey(descriptor.id).isEmpty());
    }

    const auto lazyPages = window->findChildren<LazyToolPage*>();
    QCOMPARE(lazyPages.size(), all.size());

    for (const auto& id : {QStringLiteral("encoding.mojibake"),
                           QStringLiteral("text.style_converter"),
                           QStringLiteral("speech.voice_designer"),
                           QStringLiteral("casual.progress_gallery"),
                           QStringLiteral("math.note_calc"),
                           QStringLiteral("utility.theme_studio"),
                           QStringLiteral("settings")}) {
        const auto key = window->pageKey(id);
        QVERIFY(!key.isEmpty());
        window->navigation(key);
        QTRY_COMPARE(window->getCurrentNavigationPageKey(), key);
    }

    QVERIFY(window->close());
}
}  // namespace

int main(int argc, char* argv[]) {
    QTemporaryDir dir;
    if (!dir.isValid()) return 1;
    Application app(argc, argv, dir.filePath("app.ini"), true);
    TestApplication test(app);
    return QTest::qExec(&test, argc, argv);
}
#include "TestApplication.moc"
