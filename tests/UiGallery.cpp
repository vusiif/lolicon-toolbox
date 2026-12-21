// Manual: renders every page of the real main window to PNG, at several window
// sizes and in both themes, and lists simple layout problems it can measure.
// Usage: UiGallery [output-dir]   (default: ui-gallery)
// The app keeps its settings in the registry (QSettings("Toolbox", "Toolbox")),
// and switching themes or closing the window writes there. The tool snapshots
// those settings first and puts them back on exit, so the user's own theme,
// window geometry and last page are unchanged.
#include "Application.h"
#include "MainWindow.h"
#include "LazyToolPage.h"
#include "UiTheme.h"
#include "theme/ThemeManager.h"
#include <ElaTheme.h>
#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFrame>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSettings>
#include <QScopeGuard>
#include <QTabWidget>
#include <QThread>

namespace {
void settle(const int ms)
{
    QElapsedTimer timer; timer.start();
    while (timer.elapsed() < ms) { QCoreApplication::processEvents(QEventLoop::AllEvents, 20); QThread::msleep(5); }
}
QString describe(const QWidget* widget)
{
    QString name = widget->metaObject()->className();
    if (!widget->objectName().isEmpty()) name += "#" + widget->objectName();
    return name;
}
// Problems visible without judging taste: horizontal scrolling, text wider than
// its widget, viewport right-edge clipping, and chrome/page overflow outside window.
QJsonArray inspect(QWidget* window, QWidget* page)
{
    QJsonArray issues;
    const auto add = [&issues](const QString& kind, const QWidget* widget, const QString& detail) {
        issues.append(QJsonObject{{"kind", kind}, {"widget", describe(widget)}, {"detail", detail}});
    };
    const auto inspectSubtree = [&](QWidget* root, const bool checkViewportChildren) {
        for (auto* area : root->findChildren<QAbstractScrollArea*>()) {
            if (!area->isVisibleTo(window)) continue;
            if (area->horizontalScrollBar()->isVisible())
                add("horizontal-scroll", area, QString("content %1 > view %2")
                    .arg(area->horizontalScrollBar()->maximum() + area->viewport()->width())
                    .arg(area->viewport()->width()));
            if (!checkViewportChildren || qobject_cast<QAbstractItemView*>(area)) continue;
            const QRect vp = area->viewport()->rect();
            for (auto* child : area->viewport()->findChildren<QWidget*>()) {
                if (!child->isVisibleTo(area->viewport()) || child->width() <= 0 || child->height() <= 0) continue;
                const QString obj = child->objectName();
                const bool isCardOrHero = obj.startsWith(QLatin1String("themeCard_"))
                    || obj == QLatin1String("homeBentoHero")
                    || obj == QLatin1String("homeWorkbenchStrip")
                    || child->property("tbCard").toBool()
                    || child->property("tbThemeCard").toBool();
                const bool isControl = qobject_cast<QAbstractButton*>(child)
                    || qobject_cast<QComboBox*>(child)
                    || qobject_cast<QLineEdit*>(child)
                    || qobject_cast<QPlainTextEdit*>(child)
                    || qobject_cast<QTabWidget*>(child);
                if (!isCardOrHero && !isControl) continue;
                const QRect r(child->mapTo(area->viewport(), QPoint(0, 0)), child->size());
                if (r.right() > vp.right() + 1)
                    add("clipped-in-viewport", child, QString("right %1 > view %2").arg(r.right()).arg(vp.right()));
            }
        }
        for (auto* label : root->findChildren<QLabel*>()) {
            if (!label->isVisibleTo(window) || label->wordWrap() || label->text().isEmpty() || label->textFormat() == Qt::RichText) continue;
            const int need = label->fontMetrics().horizontalAdvance(label->text().split('\n').first());
            if (need > label->contentsRect().width() + 1)
                add("clipped-label", label, QString("\"%1\" needs %2 px, has %3").arg(label->text().left(40)).arg(need).arg(label->contentsRect().width()));
        }
        for (auto* button : root->findChildren<QAbstractButton*>()) {
            if (!button->isVisibleTo(window) || button->text().isEmpty()) continue;
            // Avoid false positives on compact icon/digit Ela buttons whose sizeHint() is inflated.
            const bool isElaBtn = button->inherits("ElaPushButton") || button->inherits("ElaIconButton");
            if (isElaBtn) {
                const int textNeed = button->fontMetrics().horizontalAdvance(button->text());
                const int iconPad = button->icon().isNull() ? 0 : (button->iconSize().width() + 6);
                if (textNeed + iconPad + 12 <= button->width() + 1) continue;
            }
            if (button->sizeHint().width() > button->width() + 1)
                add("clipped-button", button, QString("\"%1\" wants %2 px, has %3").arg(button->text().left(40)).arg(button->sizeHint().width()).arg(button->width()));
        }
        const QRect bounds = window->rect();
        for (auto* child : root->findChildren<QWidget*>()) {
            if (!child->isVisibleTo(window) || child->width() <= 0) continue;
            // Inside a scroll area being cut off vertically is expected; viewport clipping is checked above.
            bool scrolled = false;
            for (auto* p = child->parentWidget(); p && p != root; p = p->parentWidget())
                if (qobject_cast<QAbstractScrollArea*>(p) || p->objectName() == "qt_scrollarea_viewport") { scrolled = true; break; }
            if (scrolled) continue;
            const QRect r(child->mapTo(window, QPoint(0, 0)), child->size());
            if (r.right() > bounds.right() + 1 || r.bottom() > bounds.bottom() + 1)
                add("outside-window", child, QString("%1,%2 %3x%4 in %5x%6").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(bounds.width()).arg(bounds.height()));
        }
    };

    inspectSubtree(page, true);

    // Also inspect visible outer shell chrome widgets.
    for (const char* chromeName : {"shellTopNavBar", "shellRailDrawer", "shellWorkbenchSidebar", "shellTopBar", "shellStatusBar"}) {
        auto* chrome = window->findChild<QWidget*>(QString::fromLatin1(chromeName));
        if (!chrome || !chrome->isVisibleTo(window) || page->isAncestorOf(chrome)) continue;
        const QRect bounds = window->rect();
        const QRect cr(chrome->mapTo(window, QPoint(0, 0)), chrome->size());
        if (cr.right() > bounds.right() + 1 || cr.bottom() > bounds.bottom() + 1)
            add("outside-window", chrome, QString("%1,%2 %3x%4 in %5x%6").arg(cr.x()).arg(cr.y()).arg(cr.width()).arg(cr.height()).arg(bounds.width()).arg(bounds.height()));
        inspectSubtree(chrome, false);
    }
    return issues;
}
}

int main(int argc, char* argv[])
{
    QMap<QString, QVariant> saved;
    {
        const QSettings store("Toolbox", "Toolbox");
        for (const auto& key : store.allKeys()) saved.insert(key, store.value(key));
    }
    const auto restore = qScopeGuard([&saved] {
        QSettings store("Toolbox", "Toolbox");
        store.clear();
        for (auto it = saved.cbegin(); it != saved.cend(); ++it) store.setValue(it.key(), it.value());
        store.sync();
    });
    Application app(argc, argv);
    const auto args = QCoreApplication::arguments();
    const bool themesMode = args.contains(QStringLiteral("--themes"));
    QString outPath = QStringLiteral("ui-gallery");
    for (int i = 1; i < args.size(); ++i) {
        if (!args.at(i).startsWith(QLatin1String("--"))) {
            outPath = args.at(i);
            break;
        }
    }
    QDir out(outPath);
    out.mkpath(".");
    MainWindow* window = nullptr;
    for (auto* widget : QApplication::topLevelWidgets()) if ((window = qobject_cast<MainWindow*>(widget))) break;
    if (!window) { qCritical("UiGallery: main window not found"); return 1; }
    window->hide();
    window->setAttribute(Qt::WA_DontShowOnScreen);
    window->show();

    if (themesMode) {
        auto* mgr = ui::themeManager();
        if (!mgr) { qCritical("UiGallery: ThemeManager not found"); return 1; }
        const QStringList themeIds{
            QStringLiteral("classic"),
            QStringLiteral("obsidian-workbench"),
            QStringLiteral("editorial-paper"),
            QStringLiteral("braun-instrument"),
            QStringLiteral("zenith-inset")
        };
        const QStringList pages{QStringLiteral("home"), QStringLiteral("settings")};
        const QList<QSize> sizes{{1280, 800}, {640, 480}};
        QJsonArray report;
        for (const QString& tid : themeIds) {
            mgr->setActiveTheme(tid, {});
            settle(200);
            for (const auto mode : {ElaThemeType::Light, ElaThemeType::Dark}) {
                eTheme->setThemeMode(mode);
                settle(320);
                const QString modeStr = mode == ElaThemeType::Light ? QStringLiteral("light") : QStringLiteral("dark");
                for (const auto& size : sizes) {
                    window->resize(size);
                    settle(160);
                    for (const QString& pid : pages) {
                        window->navigation(window->pageKey(pid));
                        settle(220);
                        const QString file = QStringLiteral("%1-%2-%3x%4-%5.png")
                            .arg(tid, modeStr).arg(size.width()).arg(size.height()).arg(pid);
                        window->grab().save(out.filePath(file));
                        QWidget* page = nullptr;
                        for (auto* candidate : window->findChildren<QWidget*>()) {
                            if (candidate->property("ElaPageKey").toString() == window->pageKey(pid)) {
                                page = candidate;
                                break;
                            }
                        }
                        report.append(QJsonObject{
                            {"themeId", tid},
                            {"mode", modeStr},
                            {"size", QStringLiteral("%1x%2").arg(size.width()).arg(size.height())},
                            {"page", pid},
                            {"file", file},
                            {"issues", page ? inspect(window, page) : QJsonArray{}}
                        });
                    }
                }
            }
        }
        QFile json(out.filePath("themes-report.json"));
        if (!json.open(QIODevice::WriteOnly)) return 1;
        json.write(QJsonDocument(report).toJson(QJsonDocument::Indented));
        window->close();
        return 0;
    }
    QStringList ids{"home"};
    for (const auto* page : window->findChildren<LazyToolPage*>()) ids << page->objectName();
    ids << "settings";
    const QList<QSize> sizes{{1000, 700}, {640, 480}, {1400, 900}};
    QJsonArray report;
    for (const auto mode : {ElaThemeType::Light, ElaThemeType::Dark}) {
        eTheme->setThemeMode(mode);
        settle(400);
        const QString theme = mode == ElaThemeType::Light ? "light" : "dark";
        for (const auto& size : sizes) {
            window->resize(size);
            settle(200);
            for (const auto& id : ids) {
                window->navigation(window->pageKey(id));
                settle(250);
                const auto file = QString("%1-%2x%3-%4.png").arg(theme).arg(size.width()).arg(size.height()).arg(id);
                window->grab().save(out.filePath(file));
                QWidget* page = nullptr;
                for (auto* candidate : window->findChildren<QWidget*>(id)) if (candidate->isVisibleTo(window)) { page = candidate; break; }
                if (!page) for (auto* candidate : window->findChildren<QWidget*>()) if (candidate->property("ElaPageKey").toString() == window->pageKey(id)) { page = candidate; break; }
                report.append(QJsonObject{{"theme", theme}, {"size", QString("%1x%2").arg(size.width()).arg(size.height())},
                                          {"page", id}, {"file", file}, {"issues", page ? inspect(window, page) : QJsonArray{}}});
            }
        }
    }
    QFile json(out.filePath("report.json"));
    if (!json.open(QIODevice::WriteOnly)) return 1;
    json.write(QJsonDocument(report).toJson());
    window->close();
    return 0;
}
