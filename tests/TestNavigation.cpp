#include <QTest>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <climits>
#include "navigation/NavigationManager.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"

namespace {
class TestNavigation : public QObject {
    Q_OBJECT
private slots:
    void reorderAndVisibility();
    void jsonPersistenceAndForwardCompat();
    void appSettingsPersistence();
    void edgeCasesAndValidation();
};

ToolRegistry makeSampleTools()
{
    ToolRegistry reg;
    for (const auto* id : {"encoding.base64", "encoding.mojibake", "encoding.url",
                           "dev.regex", "dev.tree", "math.matrix"}) {
        ToolDescriptor d;
        d.id = QString::fromLatin1(id);
        d.name = d.id;
        d.factory = [](QWidget*) -> ToolPage* { return nullptr; };
        const bool ok = reg.registerTool(d);
        Q_ASSERT(ok);
        Q_UNUSED(ok);
    }
    return reg;
}

NavigationManager makeSampleNav()
{
    NavigationManager nav;
    nav.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10, .visible = true, .icon = ElaIconType::Language});
    nav.addGroup({.id = "dev", .name = "Developer & Logic", .order = 20, .visible = true, .icon = ElaIconType::Code});
    nav.addGroup({.id = "math", .name = "Mathematics & Computing", .order = 30, .visible = true, .icon = ElaIconType::Function});
    nav.addItem({.toolId = "encoding.base64", .groupId = "encoding", .order = 10, .visible = true});
    nav.addItem({.toolId = "encoding.mojibake", .groupId = "encoding", .order = 20, .visible = true});
    nav.addItem({.toolId = "encoding.url", .groupId = "encoding", .order = 30, .visible = true});
    nav.addItem({.toolId = "dev.regex", .groupId = "dev", .order = 10, .visible = true});
    nav.addItem({.toolId = "dev.tree", .groupId = "dev", .order = 20, .visible = true});
    nav.addItem({.toolId = "math.matrix", .groupId = "math", .order = 10, .visible = true});
    return nav;
}

void TestNavigation::reorderAndVisibility()
{
    const auto tools = makeSampleTools();
    auto nav = makeSampleNav();

    // Move group "math" up twice so it becomes first.
    QVERIFY(nav.moveGroup("math", -1));
    QVERIFY(nav.moveGroup("math", -1));
    QVERIFY(!nav.moveGroup("math", -1));
    auto secs = nav.sections(tools);
    QCOMPARE(secs.size(), 3);
    QCOMPARE(secs[0].group.id, QString("math"));
    QCOMPARE(secs[1].group.id, QString("encoding"));
    QCOMPARE(secs[2].group.id, QString("dev"));

    // Hide a group: omitted from sections() but preserved in allSections().
    QVERIFY(nav.setGroupVisible("dev", false));
    secs = nav.sections(tools);
    QCOMPARE(secs.size(), 2);
    QCOMPARE(nav.allSections(tools).size(), 3);

    // Move item inside group and hide another.
    QVERIFY(nav.moveItem("encoding.url", -1));
    QVERIFY(nav.moveItem("encoding.url", -1));
    QVERIFY(nav.setItemVisible("encoding.base64", false));
    secs = nav.sections(tools);
    QCOMPARE(secs[1].items.size(), 2);
    QCOMPARE(secs[1].items[0].toolId, QString("encoding.url"));
    QCOMPARE(secs[1].items[1].toolId, QString("encoding.mojibake"));
}

void TestNavigation::jsonPersistenceAndForwardCompat()
{
    auto tools = makeSampleTools();
    auto original = makeSampleNav();
    QVERIFY(original.moveGroup("dev", -1));
    QVERIFY(original.setGroupVisible("math", false));
    QVERIFY(original.moveItem("encoding.mojibake", -1));
    QVERIFY(original.setItemVisible("encoding.url", false));

    const QJsonObject saved = original.toJson();
    QCOMPARE(saved.value("schema_version").toInt(), NavigationManager::SchemaVersion);

    // Simulate an upgraded app with a brand new tool + brand new group, while one old tool is removed.
    ToolDescriptor newTool;
    newTool.id = "utility.theme_studio";
    newTool.name = "Theme Studio";
    newTool.factory = [](QWidget*) -> ToolPage* { return nullptr; };
    QVERIFY(tools.registerTool(newTool));
    ToolDescriptor newEncodingTool;
    newEncodingTool.id = "encoding.new_tool";
    newEncodingTool.name = "New Encoding Tool";
    newEncodingTool.factory = [](QWidget*) -> ToolPage* { return nullptr; };
    QVERIFY(tools.registerTool(newEncodingTool));

    auto upgraded = makeSampleNav();
    upgraded.addGroup({.id = "utility", .name = "Utility & Tools", .order = 40, .visible = true});
    upgraded.addItem({.toolId = "utility.theme_studio", .groupId = "utility", .order = 10, .visible = true});
    upgraded.addItem({.toolId = "encoding.new_tool", .groupId = "encoding", .order = 40, .visible = true});

    // Apply old saved JSON: saved ordering & visibility must apply, and newly added group/tools must appear visibly.
    QVERIFY(upgraded.applyJson(saved));
    const auto secs = upgraded.sections(tools);
    QCOMPARE(secs.size(), 3); // dev, encoding, utility (math stays hidden)
    QCOMPARE(secs[0].group.id, QString("dev"));
    QCOMPARE(secs[1].group.id, QString("encoding"));
    QCOMPARE(secs[2].group.id, QString("utility"));

    // Inside encoding: mojibake moved first, base64 second, url hidden, new_tool appended visibly.
    QCOMPARE(secs[1].items.size(), 3);
    QCOMPARE(secs[1].items[0].toolId, QString("encoding.mojibake"));
    QCOMPARE(secs[1].items[1].toolId, QString("encoding.base64"));
    QCOMPARE(secs[1].items[2].toolId, QString("encoding.new_tool"));

    // Invalid schema version is rejected cleanly.
    QJsonObject bad = saved;
    bad["schema_version"] = 999;
    QVERIFY(!upgraded.applyJson(bad));
}

void TestNavigation::appSettingsPersistence()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto iniPath = dir.filePath("nav.ini");
    const auto sample = makeSampleNav();
    auto modified = sample;
    modified.setGroupVisible("math", false);
    modified.moveGroup("dev", -1);

    {
        AppSettings s(iniPath);
        QVERIFY(!s.hasNavigationConfig());
        QVERIFY(s.setNavigationConfigJson(modified.toJson()));
        QVERIFY(s.hasNavigationConfig());
        s.sync();
    }
    {
        AppSettings restored(iniPath);
        QVERIFY(restored.hasNavigationConfig());
        const auto obj = restored.navigationConfigJson();
        QCOMPARE(obj.value("schema_version").toInt(), 1);
        auto fresh = makeSampleNav();
        QVERIFY(fresh.applyJson(obj));
        const auto secs = fresh.sections(makeSampleTools());
        QCOMPARE(secs.size(), 2);
        QCOMPARE(secs[0].group.id, QString("dev"));
        restored.clearNavigationConfig();
        QVERIFY(!restored.hasNavigationConfig());
    }
}

void TestNavigation::edgeCasesAndValidation()
{
    auto tools = makeSampleTools();
    ToolDescriptor extra;
    extra.id = "encoding.extra";
    extra.name = "Extra";
    extra.factory = [](QWidget*) -> ToolPage* { return nullptr; };
    QVERIFY(tools.registerTool(extra));

    // Order clamping (INT_MAX / INT_MIN) and negative-order new item placement.
    auto nav = makeSampleNav();
    nav.addItem({.toolId = "encoding.extra", .groupId = "encoding", .order = 40, .visible = true});
    const QJsonObject extremeJson{
        {QStringLiteral("schema_version"), 1},
        {QStringLiteral("groups"), QJsonArray{
            QJsonObject{{QStringLiteral("id"), "encoding"}, {QStringLiteral("order"), INT_MAX}, {QStringLiteral("visible"), true}},
            QJsonObject{{QStringLiteral("id"), "dev"}, {QStringLiteral("order"), INT_MIN}, {QStringLiteral("visible"), true}},
        }},
        {QStringLiteral("items"), QJsonArray{
            QJsonObject{{QStringLiteral("id"), "encoding.base64"}, {QStringLiteral("order"), -20}, {QStringLiteral("visible"), true}},
            QJsonObject{{QStringLiteral("id"), "encoding.mojibake"}, {QStringLiteral("order"), -10}, {QStringLiteral("visible"), true}},
        }},
    };
    QVERIFY(nav.applyJson(extremeJson));
    const auto secs = nav.sections(tools);
    QCOMPARE(secs[0].group.id, QString("dev"));
    QCOMPARE(secs[1].group.id, QString("encoding"));
    QCOMPARE(secs[2].group.id, QString("math"));
    // Saved negative items come first (-20, -10), then new items (url, extra) appended in order.
    QCOMPARE(secs[1].items.size(), 4);
    QCOMPARE(secs[1].items[0].toolId, QString("encoding.base64"));
    QCOMPARE(secs[1].items[1].toolId, QString("encoding.mojibake"));
    QVERIFY(secs[1].items[2].order < secs[1].items[3].order);

    // moveGroup and moveItem with |delta| > 1 use move-insert rather than swap.
    auto moveNav = makeSampleNav();
    QVERIFY(moveNav.moveItem("encoding.url", -2));
    auto movedItems = moveNav.sections(tools)[0].items;
    QCOMPARE(movedItems[0].toolId, QString("encoding.url"));
    QCOMPARE(movedItems[1].toolId, QString("encoding.base64"));
    QCOMPARE(movedItems[2].toolId, QString("encoding.mojibake"));

    QVERIFY(moveNav.moveGroup("math", -2));
    auto movedGroups = moveNav.sections(tools);
    QCOMPARE(movedGroups[0].group.id, QString("math"));
    QCOMPARE(movedGroups[1].group.id, QString("encoding"));
    QCOMPARE(movedGroups[2].group.id, QString("dev"));

    // Corrupt and oversized navigation.json must return empty without crashing.
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto iniPath = dir.filePath("edge.ini");
    {
        AppSettings s(iniPath);
        QVERIFY(s.workbenchSidebarVisible());
        QVERIFY(s.railDrawerExpanded());
        s.setWorkbenchSidebarVisible(false);
        s.setRailDrawerExpanded(false);
        s.sync();
        QVERIFY(s.setNavigationConfigJson(moveNav.toJson()));
        s.sync();
    }
    {
        AppSettings reopened(iniPath);
        QVERIFY(!reopened.workbenchSidebarVisible());
        QVERIFY(!reopened.railDrawerExpanded());
    }
    {
        QFile corrupt(dir.filePath("navigation.json"));
        QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate));
        corrupt.write("{not valid json");
        corrupt.close();
        AppSettings s(iniPath);
        QVERIFY(s.navigationConfigJson().isEmpty());
    }
    {
        QFile big(dir.filePath("navigation.json"));
        QVERIFY(big.open(QIODevice::WriteOnly | QIODevice::Truncate));
        big.write(QByteArray(AppSettings::MaxNavigationBytes + 16, ' '));
        big.close();
        AppSettings s(iniPath);
        QVERIFY(s.navigationConfigJson().isEmpty());
    }
}
}  // namespace

QTEST_GUILESS_MAIN(TestNavigation)
#include "TestNavigation.moc"
