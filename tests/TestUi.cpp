#include "TestUi.h"

#include <QTest>
#include <ElaApplication.h>
#include <ElaTheme.h>
#include <ElaAppBar.h>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaNavigationBar.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaToolButton.h>
#include <QApplication>
#include <QCoreApplication>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMap>
#include <QPushButton>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSettings>
#include <QShortcut>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QToolButton>
#include <QTreeView>

#include "MainWindow.h"
#include "CommandPalette.h"
#include "LazyToolPage.h"
#include "HomePage.h"
#include "SettingsPage.h"
#include "ShellChrome.h"
#include "UiTheme.h"
#include "Base64Page.h"
#include "services/AppSettings.h"
#include "theme/ThemeManager.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"
#include <QListWidget>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

void TestUi::systemDefaults()
{
    QCOMPARE(AppSettings::localeForUiLanguages({"zh-Hans-CN"}), QString("zh_CN"));
    QCOMPARE(AppSettings::localeForUiLanguages({"zh-Hant-TW"}), QString("zh_TW"));
    QCOMPARE(AppSettings::localeForUiLanguages({"zh-HK"}), QString("zh_TW"));
    QCOMPARE(AppSettings::localeForUiLanguages({"zh-SG"}), QString("zh_CN"));
    QCOMPARE(AppSettings::localeForUiLanguages({"fr-FR", "zh-Hant-HK", "en-US"}), QString("zh_TW"));
    QCOMPARE(AppSettings::localeForUiLanguages({"en-US", "zh-CN"}), QString("en"));
    QCOMPARE(AppSettings::localeForUiLanguages({"ja-JP"}), QString("en"));
    QTemporaryDir dir;
    const auto file = dir.filePath("automatic.ini");
    auto* hints = QGuiApplication::styleHints();
    hints->setColorScheme(Qt::ColorScheme::Light);
    QCoreApplication::processEvents();
    AppSettings settings(file);
    QVERIFY(settings.followsSystemTheme());
    QCOMPARE(settings.themeMode(), ElaThemeType::Light);
    QCOMPARE(settings.localePreference(), QString("system"));
    QCOMPARE(settings.locale(), AppSettings::localeForUiLanguages(QLocale::system().uiLanguages()));
    SettingsPage page(settings);
    auto* themeCombo = page.findChild<ElaComboBox*>("themeCombo");
    auto* language = page.findChild<ElaComboBox*>("languageCombo");
    QVERIFY(themeCombo && language);
    QCOMPARE(themeCombo->currentData().toString(), QString("system"));
    QCOMPARE(language->currentData().toString(), QString("system"));
    ToolRegistry tools;
    NavigationManager navigationConfig;
    MainWindow window(settings, tools, navigationConfig);
    eTheme->setThemeMode(settings.themeMode());
    hints->setColorScheme(Qt::ColorScheme::Dark);
    QCoreApplication::processEvents();
    QCOMPARE(settings.themeMode(), ElaThemeType::Dark);
    QCOMPARE(eTheme->getThemeMode(), ElaThemeType::Dark);
    QVERIFY(settings.followsSystemTheme());
    {
        MainWindow darkWindow(settings, tools, navigationConfig);
        auto* toggle = darkWindow.findChild<ElaToolButton*>("themeToggle");
        QVERIFY(toggle);
        QCOMPARE(toggle->property("ElaIconType").toChar(), QChar(static_cast<ushort>(ElaIconType::SunBright)));
    }
    settings.sync();
    QSettings saved(file, QSettings::IniFormat);
    QVERIFY(!saved.contains("Appearance/theme"));
    QVERIFY(!saved.contains("Appearance/locale"));
    settings.setThemeMode(ElaThemeType::Light);
    QVERIFY(!settings.followsSystemTheme());
    QCOMPARE(themeCombo->currentData().toString(), QString("light"));
    hints->setColorScheme(Qt::ColorScheme::Light);
    hints->setColorScheme(Qt::ColorScheme::Dark);
    QCOMPARE(settings.themeMode(), ElaThemeType::Light);
    themeCombo->setCurrentIndex(themeCombo->findData("system"));
    QVERIFY(settings.followsSystemTheme());
    QCOMPARE(settings.themePreference(), QString("system"));
    QCOMPARE(settings.themeMode(), ElaThemeType::Dark);
    QVERIFY(settings.setLocale("en"));
    QCOMPARE(language->currentData().toString(), QString("en"));
    language->setCurrentIndex(language->findData("system"));
    QCOMPARE(settings.localePreference(), QString("system"));
    QCOMPARE(settings.locale(), AppSettings::localeForUiLanguages(QLocale::system().uiLanguages()));
    hints->unsetColorScheme();
}
void TestUi::settingsPersistence()
{
    const QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto file = dir.filePath("settings.ini");
    {
        AppSettings settings(file);
        settings.setThemeMode(ElaThemeType::Light);
        QVERIFY(settings.setLocale("zh_TW"));
        QVERIFY(!settings.setLocale("invalid"));
        QCOMPARE(settings.locale(), QString("zh_TW"));
        settings.setLastPage("settings");
        settings.setNavigationExpanded(false);
        settings.setWindowGeometry("geometry");
        settings.sync();
    }
    AppSettings restored(file);
    QCOMPARE(restored.themeMode(), ElaThemeType::Light);
    QCOMPARE(restored.locale(), QString("zh_TW"));
    QCOMPARE(restored.lastPage(), QString("settings"));
    QVERIFY(!restored.navigationExpanded());
    QCOMPARE(restored.windowGeometry(), QByteArray("geometry"));
    QVERIFY(restored.setLocale("en"));
}
void TestUi::groupedNavigation()
{
    ToolRegistry tools;
    int loads = 0;
    for (const auto& id : {"a", "b", "c", "hidden"}) {
        ToolDescriptor tool;
        tool.id = id;
        tool.name = id;
        tool.factory = [&loads](QWidget* parent) { ++loads; return new Base64Page(parent); };
        QVERIFY(tools.registerTool(tool));
    }
    NavigationManager config;
    QVERIFY(config.addGroup({.id = "later", .name = "Later", .order = 20}));
    QVERIFY(config.addGroup({.id = "first", .name = "First", .order = 10}));
    QVERIFY(config.addGroup({.id = "empty", .name = "Empty", .order = 0}));
    QVERIFY(!config.addGroup({.id = "first", .name = "Duplicate", .order = 0}));
    QVERIFY(!config.addGroup({.id = "", .name = "Invalid", .order = 0}));
    QVERIFY(!config.addItem({.toolId = "a", .groupId = "missing", .order = 0}));
    QVERIFY(config.addItem({.toolId = "a", .groupId = "later", .order = 0}));
    QVERIFY(!config.addItem({.toolId = "a", .groupId = "first", .order = 0}));
    QVERIFY(config.addItem({.toolId = "b", .groupId = "first", .order = 20}));
    QVERIFY(config.addItem({.toolId = "c", .groupId = "first", .order = 10}));
    QVERIFY(config.addItem({.toolId = "hidden", .groupId = "first", .order = 0, .visible = false}));
    QVERIFY(config.addItem({.toolId = "unregistered", .groupId = "empty", .order = 0}));
    const auto sections = config.sections(tools);
    QCOMPARE(sections.size(), 2);
    QCOMPARE(sections[0].group.id, QString("first"));
    QCOMPARE(sections[0].items.size(), 2);
    QCOMPARE(sections[0].items[0].toolId, QString("c"));
    QCOMPARE(sections[0].items[1].toolId, QString("b"));
    QCOMPARE(sections[1].group.id, QString("later"));
    QCOMPARE(sections[1].items[0].toolId, QString("a"));
    // Equal priorities have deterministic ID ordering, independent of insertion.
    NavigationManager ties;
    QVERIFY(ties.addGroup({.id = "z", .name = "Z", .order = 0}));
    QVERIFY(ties.addGroup({.id = "a", .name = "A", .order = 0}));
    QVERIFY(ties.addItem({.toolId = "c", .groupId = "a", .order = 0}));
    QVERIFY(ties.addItem({.toolId = "b", .groupId = "a", .order = 0}));
    QVERIFY(ties.addItem({.toolId = "a", .groupId = "z", .order = 0}));
    QCOMPARE(ties.sections(tools)[0].group.id, QString("a"));
    QCOMPARE(ties.sections(tools)[0].items[0].toolId, QString("b"));
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("groups.ini"));
    settings.setLastPage("hidden");
    MainWindow window(settings, tools, config);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    QVERIFY(window.pageKey("hidden").isEmpty());
    QVERIFY(window.groupKey("empty").isEmpty());
    QCOMPARE(loads, 0);
    window.show();
    QTest::qWait(100);
    QCOMPARE(window.getCurrentNavigationPageKey(), window.pageKey("home"));
    QCOMPARE(settings.lastPage(), QString("home"));
    QCOMPARE(loads, 0);
    window.navigation(window.pageKey("c"));
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("c"));
    QCOMPARE(loads, 1);
    window.close();
    // Close during group animations and process events in the next window.
    // Also restore compact mode without opening a group popup on startup.
    settings.setNavigationExpanded(false);
    MainWindow compact(settings, tools, config);
    compact.setAttribute(Qt::WA_DontShowOnScreen);
    compact.show();
    QTest::qWait(100);
    QVERIFY(!QApplication::activePopupWidget());
    QCOMPARE(compact.findChild<ElaNavigationBar*>()->getDisplayMode(), ElaNavigationType::Compact);
    compact.close();
}
void TestUi::loadsOnlyVisiblePages()
{
    const auto originalName = QApplication::applicationName();
    const auto restoreName = qScopeGuard([originalName] { QApplication::setApplicationName(originalName); });
    QApplication::setApplicationName("Toolbox");

    QTemporaryDir dir;
    AppSettings settings(dir.filePath("lazy-navigation.ini"));
    settings.setLastPage("second");
    ToolRegistry tools;
    NavigationManager config;
    QVERIFY(config.addGroup({.id = "tools", .name = "Tools"}));
    QMap<QString, int> loads;
    int order = 0;
    for (const QString id : {QString("first"), QString("second"), QString("third")}) {
        ToolDescriptor descriptor;
        descriptor.id = id;
        descriptor.name = id;
        descriptor.factory = [&loads, id](QWidget* parent) {
            ++loads[id];
            return new Base64Page(parent);
        };
        QVERIFY(tools.registerTool(descriptor));
        QVERIFY(config.addItem({.toolId = id, .groupId = "tools", .order = order++}));
    }

    MainWindow window(settings, tools, config);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("second"));
    QTRY_COMPARE(loads.value("second"), 1);
    // Include the old startup warm-up window so this catches eager background loading.
    QTest::qWait(650);
    QCOMPARE(loads.size(), 1);

    window.navigation(window.pageKey("first"));
    QTRY_COMPARE(loads.value("first"), 1);
    window.navigation(window.pageKey("second"));
    window.navigation(window.pageKey("first"));
    QCOMPARE(loads.value("first"), 1);
    QCOMPARE(loads.value("second"), 1);
    QCOMPARE(loads.value("third"), 0);
}
void TestUi::homePageWorkflow()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("home.ini"));
    QVERIFY(settings.setLocale("en"));
    ToolRegistry tools;
    int base64Loads = 0, regexLoads = 0;
    QVERIFY(tools.registerTool({
        .id = "encoding.base64",
        .name = "Base64",
        .icon = ElaIconType::Code,
        .description = "Encode and decode Base64 text locally.",
        .factory = [&base64Loads](QWidget* parent) { ++base64Loads; return new Base64Page(parent); }
    }));
    QVERIFY(tools.registerTool({
        .id = "dev.regex",
        .name = "Regex Assistant",
        .icon = ElaIconType::PuzzlePiece,
        .description = "Test regular expressions, inspect captures, and explain patterns.",
        .factory = [&regexLoads](QWidget* parent) { ++regexLoads; return new Base64Page(parent); }
    }));
    NavigationManager navigation;
    QVERIFY(navigation.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10}));
    QVERIFY(navigation.addGroup({.id = "dev", .name = "Developer & Logic", .order = 20}));
    QVERIFY(navigation.addItem({.toolId = "encoding.base64", .groupId = "encoding", .order = 10}));
    QVERIFY(navigation.addItem({.toolId = "dev.regex", .groupId = "dev", .order = 10}));

    MainWindow window(settings, tools, navigation);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1100, 750);
    window.show();
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("home"));
    QCOMPARE(base64Loads, 0);
    QCOMPARE(regexLoads, 0);

    auto* home = window.findChild<HomePage*>();
    auto* search = home->findChild<ElaLineEdit*>("homeSearchEdit");
    auto* allPill = home->findChild<ElaPushButton*>("homeCategory_all");
    auto* devPill = home->findChild<ElaPushButton*>("homeCategory_dev");
    auto* clearBtn = home->findChild<ElaPushButton*>("homeClearFilters");
    QVERIFY(home && search && allPill && devPill && clearBtn);

    auto* base64Card = home->findChild<QFrame*>("homeCard_encoding.base64");
    auto* regexCard = home->findChild<QFrame*>("homeCard_dev.regex");
    QVERIFY(base64Card && regexCard);

    // Pinning updates settings and stays on the Home page without loading the tool.
    auto* regexPin = home->findChild<QToolButton*>("homePin_dev.regex");
    QVERIFY(regexPin);
    regexPin->click();
    QCOMPARE(settings.pinnedTools(), QStringList{"dev.regex"});
    QVERIFY(home->findChild<QFrame*>("homePinnedCard_dev.regex"));
    QCOMPARE(window.getCurrentNavigationPageKey(), window.pageKey("home"));
    QCOMPARE(regexLoads, 0);

    // Search filters by description/name and clears cleanly on empty-state reset.
    search->setText("captures");
    QCoreApplication::processEvents();
    QVERIFY(!home->findChild<QFrame*>("homeCard_encoding.base64"));
    QVERIFY(home->findChild<QFrame*>("homeCard_dev.regex"));
    search->setText("no-such-tool-xyz");
    QCoreApplication::processEvents();
    QVERIFY(clearBtn->isVisibleTo(&window));
    clearBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(search->text().isEmpty());
    QVERIFY(home->findChild<QFrame*>("homeCard_encoding.base64"));

    // Category pill filtering isolates matching group; clicking card launches tool and records recent history.
    devPill->click();
    QCoreApplication::processEvents();
    QVERIFY(!home->findChild<QFrame*>("homeCard_encoding.base64"));
    QVERIFY(home->findChild<QFrame*>("homeCard_dev.regex"));
    allPill->click();
    QCoreApplication::processEvents();

    base64Card = home->findChild<QFrame*>("homeCard_encoding.base64");
    QVERIFY(base64Card);
    QTest::mouseClick(base64Card, Qt::LeftButton);
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("encoding.base64"));
    QTRY_COMPARE(base64Loads, 1);
    QCOMPARE(settings.recentTools(), QStringList{"encoding.base64"});

    // Returning to Home shows Recently Used and supports Enter-to-launch from search.
    window.navigation(window.pageKey("home"));
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("home"));
    QVERIFY(home->findChild<QFrame*>("homeRecentCard_encoding.base64"));
    search->setText("Regex");
    QTest::keyClick(search, Qt::Key_Return);
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("dev.regex"));
    QTRY_COMPARE(regexLoads, 1);
    QCOMPARE(settings.recentTools(), (QStringList{"dev.regex", "encoding.base64"}));

    // Layout & dynamic i18n check at compact width.
    window.navigation(window.pageKey("home"));
    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents();
    QCOMPARE(window.getNavigationNodeTitle(window.pageKey("home")), QString::fromUtf8("主页"));
    window.resize(640, 480);
    QCoreApplication::processEvents();
    auto* scroll = home->findChild<QScrollArea*>();
    QVERIFY(scroll);
    QVERIFY(!scroll->horizontalScrollBar()->isVisible());
    window.close();
}

void TestUi::windowWorkflow()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("settings.ini"));
    settings.setThemeMode(ElaThemeType::Dark);
    settings.setLastPage("encoding.base64");
    QVERIFY(settings.setLocale("en"));
    eTheme->setThemeMode(settings.themeMode());
    ToolRegistry tools;
    int firstLoads = 0, secondLoads = 0;
    ToolDescriptor tool;
    tool.id = "encoding.base64"; tool.name = "Base64"; tool.icon = ElaIconType::Code;
    tool.factory = [&firstLoads](QWidget* parent) { ++firstLoads; return new Base64Page(parent); };
    QVERIFY(tools.registerTool(tool));
    tool.id = "test.second"; tool.name = "Second";
    tool.factory = [&secondLoads](QWidget* parent) { ++secondLoads; return new Base64Page(parent); };
    QVERIFY(tools.registerTool(tool));
    NavigationManager navigationConfig;
    QVERIFY(navigationConfig.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10}));
    QVERIFY(navigationConfig.addGroup({.id = "test", .name = "Test Tools", .order = 20}));
    QVERIFY(navigationConfig.addItem({.toolId = "encoding.base64", .groupId = "encoding", .order = 10}));
    QVERIFY(navigationConfig.addItem({.toolId = "test.second", .groupId = "test", .order = 10}));
    MainWindow window(settings, tools, navigationConfig);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    QCOMPARE(firstLoads, 0);
    QCOMPARE(secondLoads, 0);
    QVERIFY(!window.groupKey("encoding").isEmpty());
    QCOMPARE(window.getNavigationNodeTitle(window.groupKey("encoding")), QString("Text and Encoding"));
    QVERIFY(window.getNavigationNodeIsExpanded(window.groupKey("encoding")));
    window.show();
    QTest::qWait(100);
    QCOMPARE(firstLoads, 1);
    QCOMPARE(secondLoads, 0);
    window.collapseNavigationNode(window.groupKey("encoding"));
    QVERIFY(!window.getNavigationNodeIsExpanded(window.groupKey("encoding")));
    QTest::qWait(350);
    window.expandNavigationNode(window.groupKey("encoding"));
    QTest::qWait(350);
    auto* page = window.findChild<LazyToolPage*>("encoding.base64");
    QVERIFY(page && page->page());
    auto* input = page->findChild<ElaPlainTextEdit*>("inputText");
    auto* output = page->findChild<ElaPlainTextEdit*>("outputText");
    auto* encode = page->findChild<ElaPushButton*>("encodeButton");
    QVERIFY(input && output && encode);
    const auto initialSize = window.size();
    for (const auto size : {QSize(640, 480), QSize(800, 600), QSize(1400, 900)}) {
        window.resize(size);
        QCoreApplication::processEvents();
        QVERIFY(input->height() > 0 && output->height() > 0);
        QVERIFY(encode->isVisible());
        const auto inputBounds = QRect(input->mapTo(page, QPoint()), input->size());
        const auto outputBounds = QRect(output->mapTo(page, QPoint()), output->size());
        const auto buttonBounds = QRect(encode->mapTo(page, QPoint()), encode->size());
        QVERIFY(!inputBounds.intersects(buttonBounds));
        QVERIFY(!outputBounds.intersects(buttonBounds));
        auto* scroll = page->findChild<QScrollArea*>();
        QVERIFY(scroll);
        scroll->ensureWidgetVisible(encode);
        const auto center = encode->mapTo(scroll->viewport(), encode->rect().center());
        QVERIFY(scroll->viewport()->rect().contains(center));
    }
    window.resize(initialSize);
    page->findChild<ElaPushButton*>("clearButton")->click();
    QVERIFY(input->toPlainText().isEmpty() && output->toPlainText().isEmpty());
    encode->click();
    QCOMPARE(page->findChild<QLabel*>("statusLabel")->text(), QString("Input is empty"));
    input->setPlainText(QString::fromUtf8("Hello 世界"));
    encode->click();
    QCOMPARE(output->toPlainText(), QString("SGVsbG8g5LiW55WM"));
    const auto result = output->toPlainText();
    auto* tree = window.findChild<QTreeView*>("ElaNavigationView");
    QVERIFY(tree);
    const auto groupIndex = tree->model()->index(1, 0);
    const auto childIndex = tree->model()->index(0, 0, groupIndex);
    QVERIFY(groupIndex.isValid() && childIndex.isValid());
    // Mouse clicks must commit visibility immediately, even during an earlier
    // arrow/fade animation, without reloading or navigating away from the page.
    for (int i = 0; i < 12; ++i) {
        const bool expanded = tree->isExpanded(groupIndex);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualRect(groupIndex).center());
        QCOMPARE(tree->isExpanded(groupIndex), !expanded);
        QCOMPARE(tree->visualRect(childIndex).isEmpty(), expanded);
        QCOMPARE(window.getCurrentNavigationPageKey(), window.pageKey("encoding.base64"));
        QCOMPARE(settings.lastPage(), QString("encoding.base64"));
        QCOMPARE(firstLoads, 1);
        QCOMPARE(input->toPlainText(), QString::fromUtf8("Hello 世界"));
        QCOMPARE(output->toPlainText(), result);
        QTest::qWait(10);
    }
    auto* bar = window.findChild<ElaAppBar*>();
    QVERIFY(bar);
    auto* hamburger = bar->findChild<ElaToolButton*>("sidebarToggle");
    auto* theme = bar->findChild<ElaToolButton*>("themeToggle");
    auto* pin = bar->findChild<ElaToolButton*>("alwaysOnTopToggle");
    auto* minimize = bar->findChild<ElaToolButton*>("minimizeButton");
    auto* maximize = bar->findChild<ElaToolButton*>("maximizeButton");
    QVERIFY(hamburger && theme && pin && minimize && maximize);
    QVERIFY(hamburger->isVisible());
    QCOMPARE(hamburger->mapTo(bar, QPoint()).x(), 0);
    QVERIFY(theme->mapTo(bar, QPoint()).x() < pin->mapTo(bar, QPoint()).x());
    QVERIFY(pin->mapTo(bar, QPoint()).x() < minimize->mapTo(bar, QPoint()).x());
    QCOMPARE(theme->mapTo(bar, QPoint()).y(), minimize->mapTo(bar, QPoint()).y());
    auto* navigation = window.findChild<ElaNavigationBar*>();
    QVERIFY(navigation);
    hamburger->click();
    QTest::qWait(350);
    QCOMPARE(navigation->getDisplayMode(), ElaNavigationType::Compact);
    theme->click();
    QTest::qWait(300);
    QCOMPARE(eTheme->getThemeMode(), ElaThemeType::Light);
    QCOMPARE(settings.themeMode(), ElaThemeType::Light);
    QCOMPARE(input->toPlainText(), QString::fromUtf8("Hello 世界"));
    QCOMPARE(output->toPlainText(), result);
    pin->click();
    QVERIFY(window.getIsStayTop());
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == "windows")
        QVERIFY(GetWindowLongPtrW(reinterpret_cast<HWND>(window.winId()), GWL_EXSTYLE) & WS_EX_TOPMOST);
#endif
    pin->click();
    QVERIFY(!window.getIsStayTop());
    window.navigation(window.pageKey("test.second"));
    QTest::qWait(100);
    QCOMPARE(secondLoads, 1);
    window.navigation(window.pageKey("settings"));
    QTest::qWait(100);
    QCOMPARE(window.getCurrentNavigationPageKey(), window.pageKey("settings"));
    auto* settingsPage = window.findChild<SettingsPage*>();
    auto* themeCombo = settingsPage->findChild<ElaComboBox*>("themeCombo");
    QVERIFY(themeCombo);
    QCOMPARE(themeCombo->currentData().toString(), QString("light"));
    theme->click();
    QTest::qWait(300);
    QCOMPARE(eTheme->getThemeMode(), ElaThemeType::Dark);
    QCOMPARE(themeCombo->currentData().toString(), QString("dark"));
#ifdef Q_OS_WIN
    if (QGuiApplication::platformName() == "windows") {
        const auto hwnd = reinterpret_cast<HWND>(window.winId());
        const QSize beforeSize = window.size();
        QVERIFY(!window.isMaximized());
        SendMessageW(hwnd, WM_NCLBUTTONDBLCLK, HTCAPTION, 0);
        QTRY_VERIFY(window.isMaximized() || IsZoomed(hwnd));
        QCOMPARE(maximize->property("ElaIconType").toChar(), QChar(static_cast<ushort>(ElaIconType::WindowRestore)));
        SendMessageW(hwnd, WM_NCLBUTTONDBLCLK, HTCAPTION, 0);
        QTRY_VERIFY(!window.isMaximized() && !IsZoomed(hwnd));
        QCOMPARE(window.size(), beforeSize);
        QCOMPARE(maximize->property("ElaIconType").toChar(), QChar(static_cast<ushort>(ElaIconType::Square)));
    }
#endif
    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents();
    QCOMPARE(window.getNavigationNodeTitle(window.pageKey("settings")), QString::fromUtf8("设置"));
    QCOMPARE(window.getNavigationNodeTitle(window.groupKey("encoding")), QString::fromUtf8("文本与编码"));
    QCOMPARE(encode->text(), QString::fromUtf8("编码"));
    QVERIFY(settings.setLocale("zh_TW"));
    QCoreApplication::processEvents();
    QCOMPARE(encode->text(), QString::fromUtf8("編碼"));
    QCOMPARE(window.getNavigationNodeTitle(window.groupKey("encoding")), QString::fromUtf8("文字與編碼"));
    QVERIFY(settings.setLocale("en"));
    QCoreApplication::processEvents();
    QCOMPARE(encode->text(), QString("Encode"));
    window.navigation(window.pageKey("encoding.base64"));
    QTest::qWait(100);
    QCOMPARE(firstLoads, 1);
    QCOMPARE(input->toPlainText(), QString::fromUtf8("Hello 世界"));
    QCOMPARE(output->toPlainText(), result);
    input->setPlainText("invalid!");
    page->findChild<ElaPushButton*>("decodeButton")->click();
    QVERIFY(output->toPlainText().isEmpty());
    QCOMPARE(page->findChild<QLabel*>("statusLabel")->text(), QString("Invalid Base64 input"));
    input->setPlainText("SGVsbG8=");
    page->findChild<ElaPushButton*>("decodeButton")->click();
    QCOMPARE(output->toPlainText(), QString("Hello"));
    hamburger->click();
    QTest::qWait(350);
    window.removeNavigationNode(window.groupKey("test"));
    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents();
    QVERIFY(testui::saveUiShot(&window, "rebuilt-dark.png"));
    settings.setThemeMode(ElaThemeType::Light);
    QCoreApplication::processEvents();
    QVERIFY(testui::saveUiShot(&window, "rebuilt-light.png"));
    window.navigation(window.pageKey("settings"));
    QTest::qWait(100);
    QVERIFY(testui::saveUiShot(&window, "rebuilt-settings.png"));
    window.close();
    QVERIFY(!settings.windowGeometry().isEmpty());
    QCOMPARE(settings.lastPage(), QString("settings"));
    QVERIFY(settings.navigationExpanded());
    AppSettings restored(dir.filePath("settings.ini"));
    MainWindow reopened(restored, tools, navigationConfig);
    reopened.setAttribute(Qt::WA_DontShowOnScreen);
    reopened.show();
    QTest::qWait(100);
    QCOMPARE(reopened.getCurrentNavigationPageKey(), reopened.pageKey("settings"));
    QCOMPARE(reopened.size(), window.size());
    QCOMPARE(restored.themeMode(), ElaThemeType::Light);
    reopened.close();
}

void TestUi::themeAndNavigationWorkflow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("theme-nav.ini"));
    QVERIFY(settings.setLocale("en"));
    settings.setThemeMode(ElaThemeType::Dark);
    eTheme->setThemeMode(ElaThemeType::Dark);

    theme::ThemeManager themeMgr(settings.themesDirectory());
    QVERIFY(themeMgr.findTheme(QStringLiteral("classic")).has_value());
    QVERIFY(themeMgr.findTheme(QStringLiteral("obsidian-workbench")).has_value());
    QVERIFY(themeMgr.findTheme(QStringLiteral("editorial-paper")).has_value());
    ui::initializeTheme(&themeMgr, &themeMgr);
    const auto cleanupTheme = qScopeGuard([] { ui::initializeTheme(qApp, nullptr); });

    ToolRegistry tools;
    for (const auto& [id, name] : QList<std::pair<QString, QString>>{
             {"encoding.base64", "Base64"},
             {"encoding.url", "URL Repair & Codec"},
             {"dev.regex", "Regex Assistant"}}) {
        ToolDescriptor d;
        d.id = id;
        d.name = name;
        d.description = name;
        d.factory = [](QWidget* parent) { return new Base64Page(parent); };
        QVERIFY(tools.registerTool(d));
    }
    NavigationManager nav;
    QVERIFY(nav.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10, .visible = true, .icon = ElaIconType::Language}));
    QVERIFY(nav.addGroup({.id = "dev", .name = "Developer & Logic", .order = 20, .visible = true, .icon = ElaIconType::Code}));
    QVERIFY(nav.addItem({.toolId = "encoding.base64", .groupId = "encoding", .order = 10, .visible = true}));
    QVERIFY(nav.addItem({.toolId = "encoding.url", .groupId = "encoding", .order = 20, .visible = true}));
    QVERIFY(nav.addItem({.toolId = "dev.regex", .groupId = "dev", .order = 10, .visible = true}));

    MainWindow window(settings, tools, nav, nullptr, &themeMgr);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show();
    QTest::qWait(80);

    // 1. Switch theme package in SettingsPage and verify ElaTheme PrimaryNormal updates live.
    window.navigation(window.pageKey("settings"));
    QCoreApplication::processEvents();
    auto* settingsPage = window.findChild<SettingsPage*>();
    QVERIFY(settingsPage);
    auto* uiThemeCombo = settingsPage->findChild<ElaComboBox*>("uiThemeCombo");
    QVERIFY(uiThemeCombo);
    const int obsIdx = uiThemeCombo->findData(QStringLiteral("obsidian-workbench"));
    QVERIFY(obsIdx >= 0);
    uiThemeCombo->setCurrentIndex(obsIdx);
    QCoreApplication::processEvents();
    QCOMPARE(themeMgr.activeThemeId(), QStringLiteral("obsidian-workbench"));
    QCOMPARE(settings.activeThemeId(), QStringLiteral("obsidian-workbench"));
    QCOMPARE(eTheme->getThemeColor(ElaThemeType::Dark, ElaThemeType::PrimaryNormal), QColor(QStringLiteral("#2DD4BF")));

    // 2. Customize navigation: hide encoding.url and verify live sync to sidebar & HomePage.
    auto* navTabBtn = settingsPage->findChild<ElaPushButton*>("settingsTabNavigation");
    QVERIFY(navTabBtn);
    navTabBtn->click();
    QCoreApplication::processEvents();
    auto* groupList = settingsPage->findChild<QListWidget*>("navGroupList");
    auto* toolList = settingsPage->findChild<QListWidget*>("navToolList");
    auto* toolToggle = settingsPage->findChild<ElaPushButton*>("navToolToggleBtn");
    auto* resetBtn = settingsPage->findChild<ElaPushButton*>("navResetButton");
    QVERIFY(groupList && toolList && toolToggle && resetBtn);
    QCOMPARE(groupList->count(), 2);
    groupList->setCurrentRow(0); // encoding
    QCoreApplication::processEvents();
    QCOMPARE(toolList->count(), 2);
    toolList->setCurrentRow(1); // encoding.url
    toolToggle->click();
    QCoreApplication::processEvents();

    QVERIFY(window.pageKey("encoding.url").isEmpty());
    QVERIFY(!window.pageKey("encoding.base64").isEmpty());
    auto* home = window.findChild<HomePage*>();
    QVERIFY(home);
    QVERIFY(!home->findChild<QFrame*>("homeCard_encoding.url"));
    QVERIFY(home->findChild<QFrame*>("homeCard_encoding.base64"));
    QVERIFY(settings.hasNavigationConfig());

    // 3. Reset navigation defaults restores hidden tool immediately.
    resetBtn->click();
    QCoreApplication::processEvents();
    QVERIFY(!window.pageKey("encoding.url").isEmpty());
    QVERIFY(home->findChild<QFrame*>("homeCard_encoding.url"));
    QVERIFY(!settings.hasNavigationConfig());

    // 4. Command palette launches tool cleanly via keyboard.
    window.openCommandPalette();
    QCoreApplication::processEvents();
    auto* palette = window.findChild<CommandPalette*>("commandPaletteDialog");
    QVERIFY(palette && palette->isVisible());
    auto* palInput = palette->findChild<ElaLineEdit*>("commandPaletteInput");
    QVERIFY(palInput);
    palInput->setText("Regex");
    QCoreApplication::processEvents();
    auto* palList = palette->findChild<QListWidget*>("commandPaletteList");
    QVERIFY(palList);
    QCOMPARE(palList->count(), 1);
    QCOMPARE(palList->currentItem()->data(Qt::UserRole).toString(), QStringLiteral("dev.regex"));
    QTest::keyClick(palInput, Qt::Key_Return);
    QCoreApplication::processEvents();
    QVERIFY2(!palette->isVisible(), "CommandPalette did not hide after Return key");
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("dev.regex"));

    window.close();
}

void TestUi::multiShellAndHomeViewsWorkflow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("multishell.ini"));
    QVERIFY(settings.setLocale("en"));
    settings.setThemeMode(ElaThemeType::Dark);
    eTheme->setThemeMode(ElaThemeType::Dark);

    theme::ThemeManager themeMgr(settings.themesDirectory());
    const auto allThemes = themeMgr.themes();
    QVERIFY(allThemes.size() >= 5);
    QCOMPARE(allThemes[0].id, QStringLiteral("classic"));
    QCOMPARE(allThemes[1].id, QStringLiteral("obsidian-workbench"));
    QCOMPARE(allThemes[2].id, QStringLiteral("editorial-paper"));
    QCOMPARE(allThemes[3].id, QStringLiteral("braun-instrument"));
    QCOMPARE(allThemes[4].id, QStringLiteral("zenith-inset"));

    ui::initializeTheme(&themeMgr, &themeMgr);
    const auto cleanupTheme = qScopeGuard([] { ui::initializeTheme(qApp, nullptr); });

    ToolRegistry tools;
    for (const auto& [id, name] : QList<std::pair<QString, QString>>{
             {"encoding.base64", "Base64"},
             {"encoding.url", "URL Repair & Codec"},
             {"dev.regex", "Regex Assistant"}}) {
        ToolDescriptor d;
        d.id = id;
        d.name = name;
        d.description = name;
        d.factory = [](QWidget* parent) { return new Base64Page(parent); };
        QVERIFY(tools.registerTool(d));
    }
    NavigationManager nav;
    QVERIFY(nav.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10, .visible = true, .icon = ElaIconType::Language}));
    QVERIFY(nav.addGroup({.id = "dev", .name = "Developer & Logic", .order = 20, .visible = true, .icon = ElaIconType::Code}));
    QVERIFY(nav.addItem({.toolId = "encoding.base64", .groupId = "encoding", .order = 10, .visible = true}));
    QVERIFY(nav.addItem({.toolId = "encoding.url", .groupId = "encoding", .order = 20, .visible = true}));
    QVERIFY(nav.addItem({.toolId = "dev.regex", .groupId = "dev", .order = 10, .visible = true}));

    MainWindow window(settings, tools, nav, nullptr, &themeMgr);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1000, 700);
    window.show();
    QTest::qWait(60);

    auto* elaNav = window.findChild<ElaNavigationBar*>();
    auto* railDrawer = window.findChild<RailDrawerBar*>("shellRailDrawer");
    auto* wbSidebar = window.findChild<WorkbenchSidebar*>("shellWorkbenchSidebar");
    auto* topBar = window.findChild<ShellTopBar*>("shellTopBar");
    auto* topNav = window.findChild<TopNavBar*>("shellTopNavBar");
    auto* statusBar = window.findChild<ShellStatusBar*>("shellStatusBar");
    auto* bar = window.findChild<ElaAppBar*>();
    auto* hamburger = bar ? bar->findChild<ElaToolButton*>("sidebarToggle") : nullptr;
    auto* home = window.findChild<HomePage*>();
    auto* settingsPage = window.findChild<SettingsPage*>();
    QVERIFY(elaNav && railDrawer && wbSidebar && topBar && topNav && statusBar && hamburger && home && settingsPage);

    // 1. Classic shell: ElaNavigationBar visible, all custom chrome hidden.
    QVERIFY(elaNav->isVisibleTo(&window));
    QVERIFY(!railDrawer->isVisibleTo(&window));
    QVERIFY(!wbSidebar->isVisibleTo(&window));
    QVERIFY(!topBar->isVisibleTo(&window));
    QVERIFY(!topNav->isVisibleTo(&window));
    QVERIFY(!statusBar->isVisibleTo(&window));
    QVERIFY(hamburger->isVisibleTo(&window));
    QVERIFY(!window.windowIcon().isNull());

    // 2. Obsidian Workbench shell: WorkbenchSidebar (236px) + ShellStatusBar + workbench home strip.
    themeMgr.setActiveTheme(QStringLiteral("obsidian-workbench"));
    QCoreApplication::processEvents();
    QVERIFY(!elaNav->isVisibleTo(&window));
    QVERIFY(wbSidebar->isVisibleTo(&window));
    QCOMPARE(wbSidebar->width(), 236);
    QVERIFY(statusBar->isVisibleTo(&window));
    QVERIFY(topBar->isVisibleTo(&window));
    QVERIFY(!topNav->isVisibleTo(&window));
    QCOMPARE(home->layoutMode(), QStringLiteral("workbench"));
    auto* wbStrip = home->findChild<QFrame*>("homeWorkbenchStrip");
    QVERIFY(wbStrip && wbStrip->isVisibleTo(&window));
    auto* wbFilter = wbSidebar->findChild<QLineEdit*>("workbenchFilterEdit");
    auto* wbRegexBtn = wbSidebar->findChild<QPushButton*>("workbenchBtn_dev.regex");
    auto* wbBase64Btn = wbSidebar->findChild<QPushButton*>("workbenchBtn_encoding.base64");
    QVERIFY(wbFilter && wbRegexBtn && wbBase64Btn);
    wbFilter->setText(QStringLiteral("Regex"));
    QCoreApplication::processEvents();
    QVERIFY(wbRegexBtn->isVisibleTo(wbSidebar));
    QVERIFY(!wbBase64Btn->isVisibleTo(wbSidebar));
    wbFilter->clear();
    QCoreApplication::processEvents();

    // 3. Warm Editorial Paper shell: TopNavBar with ZERO left sidebars and hidden sidebarToggle.
    themeMgr.setActiveTheme(QStringLiteral("editorial-paper"));
    QCoreApplication::processEvents();
    QVERIFY(!elaNav->isVisibleTo(&window));
    QVERIFY(!railDrawer->isVisibleTo(&window));
    QVERIFY(!wbSidebar->isVisibleTo(&window));
    QVERIFY(!statusBar->isVisibleTo(&window));
    QVERIFY(!topBar->isVisibleTo(&window));
    QVERIFY(topNav->isVisibleTo(&window));
    QVERIFY(!hamburger->isVisibleTo(&window));
    QCOMPARE(home->layoutMode(), QStringLiteral("chapters"));

    // 4. Zenith Inset Canvas shell: ElaNavigationBar + inset-canvas + bento hero + live accent dots.
    themeMgr.setActiveTheme(QStringLiteral("zenith-inset"));
    QCoreApplication::processEvents();
    QVERIFY(elaNav->isVisibleTo(&window));
    QVERIFY(!railDrawer->isVisibleTo(&window));
    QVERIFY(!topNav->isVisibleTo(&window));
    QVERIFY(topBar->isVisibleTo(&window));
    QVERIFY(hamburger->isVisibleTo(&window));
    QCOMPARE(home->layoutMode(), QStringLiteral("bento"));
    auto* bentoHero = home->findChild<QFrame*>("homeBentoHero");
    QVERIFY(bentoHero && bentoHero->isVisibleTo(&window));

    auto* roseDot = topBar->findChild<QToolButton*>("shellAccentDot_rose");
    QVERIFY(roseDot);
    roseDot->click();
    QCoreApplication::processEvents();
    QCOMPARE(themeMgr.activeAccentId(), QStringLiteral("rose"));
    QCOMPARE(settings.activeAccentId(), QStringLiteral("rose"));
    QCOMPARE(eTheme->getThemeColor(ElaThemeType::Dark, ElaThemeType::PrimaryNormal), QColor(QStringLiteral("#FB7185")));

    // 5. Switch directly from Zenith -> Braun Instrument (rail-drawer + matrix):
    //    verify locked 272px width (P0-1), live ElaPushButton color refresh (P0-3), and sidebarToggle linkage (P0-4).
    themeMgr.setActiveTheme(QStringLiteral("braun-instrument"));
    QCoreApplication::processEvents();
    QVERIFY(!elaNav->isVisibleTo(&window));
    QVERIFY(railDrawer->isVisibleTo(&window));
    QCOMPARE(railDrawer->width(), 272);
    QVERIFY(topBar->isVisibleTo(&window));
    QVERIFY(!statusBar->isVisibleTo(&window));
    QVERIFY(hamburger->isVisibleTo(&window));
    QCOMPARE(home->layoutMode(), QStringLiteral("matrix"));

    auto* importBtn = settingsPage->findChild<ElaPushButton*>("importThemeButton");
    QVERIFY(importBtn);
    QCOMPARE(importBtn->getDarkDefaultColor(), QColor(QStringLiteral("#212220")));

    // Navigate via RailDrawerBar: select 'dev' group icon, click drawer button for dev.regex.
    auto* devRailBtn = railDrawer->findChild<QToolButton*>("railBtn_dev");
    QVERIFY(devRailBtn);
    devRailBtn->click();
    QCoreApplication::processEvents();
    auto* regexDrawerBtn = railDrawer->findChild<QPushButton*>("drawerBtn_dev.regex");
    QVERIFY(regexDrawerBtn);
    regexDrawerBtn->click();
    QCoreApplication::processEvents();
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("dev.regex"));

    // Toggle drawer collapse/expand via both railDrawerToggle and title-bar sidebarToggle.
    auto* drawerToggle = railDrawer->findChild<QToolButton*>("railDrawerToggle");
    QVERIFY(drawerToggle);
    QVERIFY(railDrawer->isDrawerExpanded());
    drawerToggle->click();
    QCoreApplication::processEvents();
    QVERIFY(!railDrawer->isDrawerExpanded());
    QCOMPARE(railDrawer->width(), 56);
    hamburger->click();
    QCoreApplication::processEvents();
    QVERIFY(railDrawer->isDrawerExpanded());
    QCOMPARE(railDrawer->width(), 272);

    // 6. SettingsPage visual theme card click & 640x480 zero horizontal scroll check (P0-2).
    window.navigation(window.pageKey("settings"));
    window.resize(640, 480);
    QCoreApplication::processEvents();
    auto* settingsScroll = settingsPage->findChild<QScrollArea*>();
    QVERIFY(settingsScroll);
    QVERIFY(!settingsScroll->horizontalScrollBar()->isVisible());
    auto* zenithCard = settingsPage->findChild<QFrame*>("themeCard_zenith-inset");
    QVERIFY(zenithCard);
    QTest::mouseClick(zenithCard, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(themeMgr.activeThemeId(), QStringLiteral("zenith-inset"));

    // 7. Return to Home via ShellTopBar breadcrumb button and verify all 6 Home views at compact 640x480.
    auto* crumbHome = topBar->findChild<QToolButton*>("shellCrumbHome");
    QVERIFY(crumbHome);
    crumbHome->click();
    QTRY_COMPARE(window.getCurrentNavigationPageKey(), window.pageKey("home"));

    auto* scroll = home->findChild<QScrollArea*>();
    QVERIFY(scroll);
    for (const auto& [btnName, mode] : QList<std::pair<QString, QString>>{
             {"homeViewWorkbench", "workbench"},
             {"homeViewChapters", "chapters"},
             {"homeViewMatrix", "matrix"},
             {"homeViewBento", "bento"},
             {"homeViewList", "list"},
             {"homeViewCards", "cards"}}) {
        auto* btn = home->findChild<QToolButton*>(btnName);
        QVERIFY(btn);
        btn->click();
        QCoreApplication::processEvents();
        QCOMPARE(home->layoutMode(), mode);
        QVERIFY(!scroll->horizontalScrollBar()->isVisible());
    }

    // Switching back to classic restores hidden chrome and ElaNavigationBar.
    themeMgr.setActiveTheme(QStringLiteral("classic"));
    QCoreApplication::processEvents();
    QVERIFY(elaNav->isVisibleTo(&window));
    QVERIFY(!railDrawer->isVisibleTo(&window));
    QVERIFY(!wbSidebar->isVisibleTo(&window));
    QVERIFY(!topBar->isVisibleTo(&window));
    QVERIFY(!topNav->isVisibleTo(&window));
    QVERIFY(!statusBar->isVisibleTo(&window));

    window.close();
}

void TestUi::shellGeometryAndOverflowGate()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("shell-gate.ini"));
    QVERIFY(settings.setLocale("en"));
    settings.setThemeMode(ElaThemeType::Dark);
    eTheme->setThemeMode(ElaThemeType::Dark);

    theme::ThemeManager themeMgr(settings.themesDirectory());
    ui::initializeTheme(&themeMgr, &themeMgr);
    const auto cleanupTheme = qScopeGuard([] { ui::initializeTheme(qApp, nullptr); });

    // Populate 6 distinct groups so TopNavBar genuinely overflows at 640x480.
    ToolRegistry tools;
    NavigationManager nav;
    const QList<std::pair<QString, QString>> groupSpecs{
        {"encoding", "Text and Encoding"},
        {"image", "Image & Media"},
        {"dev", "Developer & Logic"},
        {"math", "Math & Science"},
        {"security", "Security Tools"},
        {"utility", "Utilities"},
    };
    int order = 10;
    for (const auto& [gid, gname] : groupSpecs) {
        QVERIFY(nav.addGroup({.id = gid, .name = gname, .order = order, .visible = true, .icon = ElaIconType::Code}));
        const QString tid = gid + QStringLiteral(".tool");
        ToolDescriptor d;
        d.id = tid;
        d.name = gname + QStringLiteral(" Tool");
        d.description = d.name;
        d.factory = [](QWidget* parent) { return new Base64Page(parent); };
        QVERIFY(tools.registerTool(d));
        QVERIFY(nav.addItem({.toolId = tid, .groupId = gid, .order = order, .visible = true}));
        order += 10;
    }

    MainWindow window(settings, tools, nav, nullptr, &themeMgr);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1280, 800);
    window.show();
    QTest::qWait(80);

    auto* railDrawer = window.findChild<RailDrawerBar*>("shellRailDrawer");
    auto* wbSidebar = window.findChild<WorkbenchSidebar*>("shellWorkbenchSidebar");
    auto* topNav = window.findChild<TopNavBar*>("shellTopNavBar");
    auto* topBar = window.findChild<ShellTopBar*>("shellTopBar");
    auto* bar = window.findChild<ElaAppBar*>();
    auto* hamburger = bar ? bar->findChild<ElaToolButton*>("sidebarToggle") : nullptr;
    auto* home = window.findChild<HomePage*>();
    auto* settingsPage = window.findChild<SettingsPage*>();
    QVERIFY(railDrawer && wbSidebar && topNav && topBar && hamburger && home && settingsPage);

    auto verifyNoRightEdgeClipping = [&window](QWidget* page, const QString& label) {
        auto* scroll = page->findChild<QScrollArea*>();
        QVERIFY2(scroll, qPrintable(label + " missing scroll area"));
        QVERIFY2(!scroll->horizontalScrollBar()->isVisible(), qPrintable(label + " horizontal scrollbar visible"));
        QVERIFY2(scroll->horizontalScrollBar()->maximum() == 0, qPrintable(label + " horizontal overflow"));
        const QRect vpRect = scroll->viewport()->rect();
        for (auto* child : scroll->viewport()->findChildren<QWidget*>()) {
            if (!child->isVisibleTo(scroll->viewport()) || child->width() <= 0 || child->height() <= 0) continue;
            const QString obj = child->objectName();
            const bool isCardOrHero = obj.startsWith(QLatin1String("themeCard_"))
                || obj == QLatin1String("homeBentoHero")
                || obj == QLatin1String("homeWorkbenchStrip")
                || child->property("tbCard").toBool()
                || child->property("tbThemeCard").toBool();
            const bool isViewBtn = obj.startsWith(QLatin1String("homeView"));
            if (!isCardOrHero && !isViewBtn) continue;
            const QRect r(child->mapTo(scroll->viewport(), QPoint(0, 0)), child->size());
            QVERIFY2(r.right() <= vpRect.right() + 1,
                     qPrintable(QStringLiteral("%1: %2 right=%3 > viewport=%4")
                                    .arg(label, obj.isEmpty() ? child->metaObject()->className() : obj)
                                    .arg(r.right()).arg(vpRect.right())));
            if (isViewBtn || obj == QLatin1String("homeBentoHero")) {
                const QRect wr(child->mapTo(&window, QPoint(0, 0)), child->size());
                QVERIFY2(wr.right() <= window.rect().right() + 1,
                         qPrintable(QStringLiteral("%1: %2 right=%3 > window=%4")
                                        .arg(label, obj).arg(wr.right()).arg(window.rect().right())));
            }
        }
    };

    const QStringList officialThemes{
        QStringLiteral("classic"),
        QStringLiteral("obsidian-workbench"),
        QStringLiteral("editorial-paper"),
        QStringLiteral("braun-instrument"),
        QStringLiteral("zenith-inset"),
    };

    for (const QString& themeId : officialThemes) {
        QVERIFY(themeMgr.setActiveTheme(themeId, {}));
        QCoreApplication::processEvents();

        for (const QSize& sz : {QSize(1280, 800), QSize(1000, 700), QSize(640, 480)}) {
            window.resize(sz);
            QCoreApplication::processEvents();

            if (themeId == QLatin1String("braun-instrument")) {
                if (sz.width() >= 1000) {
                    QVERIFY2(railDrawer->isDrawerExpanded(), "braun drawer should expand at >= 1000px");
                    QCOMPARE(railDrawer->width(), 272);
                } else {
                    QVERIFY2(!railDrawer->isDrawerExpanded(), "braun drawer should auto-collapse at 640x480");
                    QCOMPARE(railDrawer->width(), 56);
                }
            }

            window.navigation(window.pageKey("home"));
            QCoreApplication::processEvents();
            if (sz == QSize(640, 480)) {
                verifyNoRightEdgeClipping(home, themeId + "@640x480/home");
                if (themeId == QLatin1String("zenith-inset")) {
                    auto* hero = home->findChild<QFrame*>("homeBentoHero");
                    QVERIFY(hero && hero->isVisibleTo(&window));
                    for (const auto& btnName : {"homeViewCards", "homeViewWorkbench", "homeViewChapters",
                                                "homeViewMatrix", "homeViewBento", "homeViewList"}) {
                        auto* btn = home->findChild<QToolButton*>(btnName);
                        QVERIFY(btn && btn->isVisibleTo(&window));
                    }
                }
                if (themeId == QLatin1String("editorial-paper")) {
                    auto* moreBtn = topNav->findChild<QToolButton*>("topNavMoreBtn");
                    QVERIFY(moreBtn && moreBtn->isVisibleTo(topNav));
                    // Visible group buttons must follow a strict prefix of NavigationManager order.
                    bool sawHidden = false;
                    int visibleCount = 0;
                    for (const auto& [gid, gname] : groupSpecs) {
                        Q_UNUSED(gname);
                        auto* gBtn = topNav->findChild<QPushButton*>(QStringLiteral("topNavGroup_") + gid);
                        QVERIFY(gBtn);
                        const bool isVis = gBtn->isVisibleTo(topNav);
                        if (isVis) {
                            QVERIFY2(!sawHidden, qPrintable(QStringLiteral("TopNavBar skipped a middle group before %1").arg(gid)));
                            ++visibleCount;
                        } else {
                            sawHidden = true;
                        }
                    }
                    QVERIFY2(sawHidden, "Expected at least one overflowed group at 640x480");
                    QVERIFY(visibleCount >= 0);
                }
            }

            window.navigation(window.pageKey("settings"));
            QCoreApplication::processEvents();
            if (sz == QSize(640, 480)) {
                verifyNoRightEdgeClipping(settingsPage, themeId + "@640x480/settings");
            }
        }
    }

    // Obsidian Workbench: collapsed sidebar must persist across accent and dark/light switches,
    // and filter must show zero-match empty state and clear cleanly on Escape.
    window.resize(1000, 700);
    QVERIFY(themeMgr.setActiveTheme(QStringLiteral("obsidian-workbench"), {}));
    QCoreApplication::processEvents();
    QVERIFY(wbSidebar->isVisibleTo(&window));
    hamburger->click();
    QCoreApplication::processEvents();
    QVERIFY(!wbSidebar->isVisibleTo(&window));
    const auto obsTheme = themeMgr.findTheme(QStringLiteral("obsidian-workbench"));
    QVERIFY(obsTheme.has_value());
    if (!obsTheme->accents.isEmpty()) {
        QVERIFY(themeMgr.setActiveAccent(obsTheme->accents.last().id));
        QCoreApplication::processEvents();
        QVERIFY2(!wbSidebar->isVisibleTo(&window), "WorkbenchSidebar re-opened after accent switch");
    }
    eTheme->setThemeMode(ElaThemeType::Light);
    QCoreApplication::processEvents();
    QVERIFY2(!wbSidebar->isVisibleTo(&window), "WorkbenchSidebar re-opened after theme mode switch");
    eTheme->setThemeMode(ElaThemeType::Dark);
    QCoreApplication::processEvents();
    QVERIFY2(!wbSidebar->isVisibleTo(&window), "WorkbenchSidebar re-opened after dark mode switch");

    hamburger->click();
    QCoreApplication::processEvents();
    QVERIFY(wbSidebar->isVisibleTo(&window));
    auto* wbFilter = wbSidebar->findChild<QLineEdit*>("workbenchFilterEdit");
    auto* wbEmpty = wbSidebar->findChild<QLabel*>("workbenchEmptyLabel");
    auto* wbFirstBtn = wbSidebar->findChild<QPushButton*>("workbenchBtn_encoding.tool");
    auto* wbFirstHeader = wbSidebar->findChild<QLabel*>("workbenchGroup_encoding");
    QVERIFY(wbFilter && wbEmpty && wbFirstBtn && wbFirstHeader);
    wbFilter->setText(QStringLiteral("no-such-tool-zzz"));
    QCoreApplication::processEvents();
    QVERIFY(wbEmpty->isVisibleTo(wbSidebar));
    QVERIFY(!wbFirstBtn->isVisibleTo(wbSidebar));
    QVERIFY(!wbFirstHeader->isVisibleTo(wbSidebar));
    QTest::keyClick(wbFilter, Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(wbFilter->text().isEmpty());
    QVERIFY(!wbEmpty->isVisibleTo(wbSidebar));
    QVERIFY(wbFirstBtn->isVisibleTo(wbSidebar));
    QVERIFY(wbFirstHeader->isVisibleTo(wbSidebar));

    window.close();
}

void TestUi::commandPaletteAndChromeI18nWorkflow()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    AppSettings settings(dir.filePath("cmd-i18n.ini"));
    QVERIFY(settings.setLocale("en"));
    settings.setThemeMode(ElaThemeType::Dark);
    eTheme->setThemeMode(ElaThemeType::Dark);

    theme::ThemeManager themeMgr(settings.themesDirectory());
    ui::initializeTheme(&themeMgr, &themeMgr);
    const auto cleanupTheme = qScopeGuard([] { ui::initializeTheme(qApp, nullptr); });

    ToolRegistry tools;
    NavigationManager nav;
    QVERIFY(nav.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10, .visible = true, .icon = ElaIconType::Language}));
    QVERIFY(nav.addGroup({.id = "dev", .name = "Developer & Logic", .order = 20, .visible = true, .icon = ElaIconType::Code}));
    for (const auto& [id, name, gid] : QList<std::tuple<QString, QString, QString>>{
             {"encoding.base64", "Base64", "encoding"},
             {"dev.regex", "Regex Assistant", "dev"}}) {
        ToolDescriptor d;
        d.id = id;
        d.name = name;
        d.description = name;
        d.factory = [](QWidget* parent) { return new Base64Page(parent); };
        QVERIFY(tools.registerTool(d));
        QVERIFY(nav.addItem({.toolId = id, .groupId = gid, .order = 10, .visible = true}));
    }

    MainWindow window(settings, tools, nav, nullptr, &themeMgr);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(1100, 720);
    window.show();
    QTest::qWait(60);

    // 1. CommandPalette Down / Up / Escape focus restoration & Ctrl+K / toggle behavior.
    auto* home = window.findChild<HomePage*>();
    auto* searchEdit = home ? home->findChild<ElaLineEdit*>("homeSearchEdit") : nullptr;
    QVERIFY(searchEdit);
    QApplication::setActiveWindow(&window);
    searchEdit->setFocus(Qt::OtherFocusReason);
    QCoreApplication::processEvents();
    QCOMPARE(window.focusWidget(), searchEdit);

    window.openCommandPalette();
    QCoreApplication::processEvents();
    auto* palette = window.findChild<CommandPalette*>("commandPaletteDialog");
    auto* palInput = palette ? palette->findChild<ElaLineEdit*>("commandPaletteInput") : nullptr;
    auto* palList = palette ? palette->findChild<QListWidget*>("commandPaletteList") : nullptr;
    QVERIFY(palette && palInput && palList && palette->isVisible());
    QVERIFY(palList->count() >= 3);
    QCOMPARE(palList->currentRow(), 0);
    QTest::keyClick(palInput, Qt::Key_Down);
    QCOMPARE(palList->currentRow(), 1);
    QTest::keyClick(palInput, Qt::Key_Up);
    QCOMPARE(palList->currentRow(), 0);
    // Wrapping from row 0 up goes to the last entry.
    QTest::keyClick(palInput, Qt::Key_Up);
    QCOMPARE(palList->currentRow(), palList->count() - 1);
    QTest::keyClick(palInput, Qt::Key_Escape);
    QCoreApplication::processEvents();
    QVERIFY(!palette->isVisible());
    QCOMPARE(window.focusWidget(), searchEdit);

    // Re-open and verify toggle closes it and restores focus; verify Ctrl+K shortcut is bound.
    bool hasCtrlK = false;
    for (auto* sc : window.findChildren<QShortcut*>()) {
        if (sc->key() == QKeySequence(QStringLiteral("Ctrl+K"))) { hasCtrlK = true; break; }
    }
    QVERIFY2(hasCtrlK, "Missing Ctrl+K QShortcut on MainWindow");
    window.openCommandPalette();
    QCoreApplication::processEvents();
    QVERIFY(palette->isVisible());
    window.openCommandPalette();
    QCoreApplication::processEvents();
    QVERIFY(!palette->isVisible());
    QCOMPARE(window.focusWidget(), searchEdit);

    // 2. Dynamic en / zh_CN / zh_TW switching on WorkbenchSidebar, ShellStatusBar, and Settings theme cards.
    QVERIFY(themeMgr.setActiveTheme(QStringLiteral("obsidian-workbench"), {}));
    QCoreApplication::processEvents();
    auto* wbSidebar = window.findChild<WorkbenchSidebar*>("shellWorkbenchSidebar");
    auto* statusBar = window.findChild<ShellStatusBar*>("shellStatusBar");
    auto* settingsPage = window.findChild<SettingsPage*>();
    QVERIFY(wbSidebar && statusBar && settingsPage);

    auto* wbHome = wbSidebar->findChild<QPushButton*>("workbenchBtn_home");
    auto* wbSettings = wbSidebar->findChild<QPushButton*>("workbenchBtn_settings");
    auto* wbFilter = wbSidebar->findChild<QLineEdit*>("workbenchFilterEdit");
    auto* wbEmpty = wbSidebar->findChild<QLabel*>("workbenchEmptyLabel");
    auto* statusRoute = statusBar->findChild<QLabel*>("statusBarRoute");
    QVERIFY(wbHome && wbSettings && wbFilter && wbEmpty && statusRoute);

    window.navigation(window.pageKey("settings"));
    QCoreApplication::processEvents();
    const QString enWbHome = wbHome->text();
    const QString enWbSettings = wbSettings->text();
    const QString enWbPlaceholder = wbFilter->placeholderText();
    const QString enWbEmpty = wbEmpty->text();
    const QString enRoute = statusRoute->text();
    QCOMPARE(enWbHome, QStringLiteral("Home"));
    QCOMPARE(enWbSettings, QStringLiteral("Settings"));
    QCOMPARE(enRoute, QStringLiteral("Settings"));

    auto* zenithCard = settingsPage->findChild<QFrame*>("themeCard_zenith-inset");
    QVERIFY(zenithCard);
    const QString enCardName = zenithCard->accessibleName();

    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents();
    const QString cnWbHome = wbHome->text();
    const QString cnWbSettings = wbSettings->text();
    const QString cnWbPlaceholder = wbFilter->placeholderText();
    const QString cnWbEmpty = wbEmpty->text();
    QVERIFY(!cnWbHome.isEmpty() && cnWbHome != enWbHome);
    QVERIFY(!cnWbSettings.isEmpty() && cnWbSettings != enWbSettings);
    QVERIFY(!cnWbPlaceholder.isEmpty() && cnWbPlaceholder != enWbPlaceholder);
    QVERIFY(!cnWbEmpty.isEmpty() && cnWbEmpty != enWbEmpty);
    QVERIFY(statusRoute->text() != enRoute);
    zenithCard = settingsPage->findChild<QFrame*>("themeCard_zenith-inset");
    QVERIFY(zenithCard);
    const QString cnCardName = zenithCard->accessibleName();
    QVERIFY(!cnCardName.isEmpty() && cnCardName != enCardName);

    QVERIFY(settings.setLocale("zh_TW"));
    QCoreApplication::processEvents();
    QVERIFY(!wbHome->text().isEmpty() && wbHome->text() != enWbHome && wbHome->text() != cnWbHome);
    QVERIFY(!wbSettings->text().isEmpty() && wbSettings->text() != enWbSettings && wbSettings->text() != cnWbSettings);
    QVERIFY(!wbFilter->placeholderText().isEmpty() && wbFilter->placeholderText() != enWbPlaceholder);
    QVERIFY(!wbEmpty->text().isEmpty() && wbEmpty->text() != enWbEmpty);
    zenithCard = settingsPage->findChild<QFrame*>("themeCard_zenith-inset");
    QVERIFY(zenithCard);
    QVERIFY(!zenithCard->accessibleName().isEmpty() && zenithCard->accessibleName() != enCardName);

    // 3. Dynamic en / zh_CN / zh_TW switching on TopNavBar.
    QVERIFY(settings.setLocale("en"));
    QVERIFY(themeMgr.setActiveTheme(QStringLiteral("editorial-paper"), {}));
    QCoreApplication::processEvents();
    auto* topNav = window.findChild<TopNavBar*>("shellTopNavBar");
    QVERIFY(topNav);
    auto* tnHome = topNav->findChild<QPushButton*>("topNavHomeBtn");
    auto* tnMore = topNav->findChild<QToolButton*>("topNavMoreBtn");
    auto* tnGroup = topNav->findChild<QPushButton*>("topNavGroup_encoding");
    QVERIFY(tnHome && tnMore && tnGroup);
    const QString enTnHome = tnHome->text();
    const QString enTnMore = tnMore->text();
    const QString enTnGroup = tnGroup->text();

    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents();
    const QString cnTnHome = tnHome->text();
    QVERIFY(cnTnHome != enTnHome);
    QVERIFY(tnMore->text() != enTnMore);
    QVERIFY(tnGroup->text() != enTnGroup);

    QVERIFY(settings.setLocale("zh_TW"));
    QCoreApplication::processEvents();
    QVERIFY(tnHome->text() != enTnHome && tnHome->text() != cnTnHome);
    QVERIFY(tnMore->text() != enTnMore);
    QVERIFY(tnGroup->text() != enTnGroup);

    window.close();
}

int main(int argc, char** argv)
{
    const QApplication app(argc, argv);
    eApp->init();
    ui::initializeTheme(&app);
    TestUi test;
    return QTest::qExec(&test, argc, argv);
}
