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
#include <ElaTheme.h>
#include <QAbstractButton>
#include <QAbstractScrollArea>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QScrollBar>
#include <QSettings>
#include <QScopeGuard>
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
// its widget, and widgets that end outside the window.
QJsonArray inspect(QWidget* window, QWidget* page)
{
    QJsonArray issues;
    const auto add = [&issues](const QString& kind, const QWidget* widget, const QString& detail) {
        issues.append(QJsonObject{{"kind", kind}, {"widget", describe(widget)}, {"detail", detail}});
    };
    for (auto* area : page->findChildren<QAbstractScrollArea*>()) {
        if (!area->isVisibleTo(window)) continue;
        if (area->horizontalScrollBar()->isVisible())
            add("horizontal-scroll", area, QString("content %1 > view %2").arg(area->horizontalScrollBar()->maximum() + area->viewport()->width()).arg(area->viewport()->width()));
    }
    for (auto* label : page->findChildren<QLabel*>()) {
        if (!label->isVisibleTo(window) || label->wordWrap() || label->text().isEmpty() || label->textFormat() == Qt::RichText) continue;
        const int need = label->fontMetrics().horizontalAdvance(label->text().split('\n').first());
        if (need > label->contentsRect().width() + 1)
            add("clipped-label", label, QString("\"%1\" needs %2 px, has %3").arg(label->text().left(40)).arg(need).arg(label->contentsRect().width()));
    }
    for (auto* button : page->findChildren<QAbstractButton*>()) {
        if (!button->isVisibleTo(window) || button->text().isEmpty()) continue;
        if (button->sizeHint().width() > button->width() + 1)
            add("clipped-button", button, QString("\"%1\" wants %2 px, has %3").arg(button->text().left(40)).arg(button->sizeHint().width()).arg(button->width()));
    }
    const QRect bounds = window->rect();
    for (auto* child : page->findChildren<QWidget*>()) {
        if (!child->isVisibleTo(window) || child->width() <= 0) continue;
        // Inside a scroll area being cut off is expected; only direct overflow counts.
        bool scrolled = false;
        for (auto* p = child->parentWidget(); p && p != page; p = p->parentWidget())
            if (qobject_cast<QAbstractScrollArea*>(p) || p->objectName() == "qt_scrollarea_viewport") { scrolled = true; break; }
        if (scrolled) continue;
        const QRect r(child->mapTo(window, QPoint(0, 0)), child->size());
        if (r.right() > bounds.right() + 1 || r.bottom() > bounds.bottom() + 1)
            add("outside-window", child, QString("%1,%2 %3x%4 in %5x%6").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()).arg(bounds.width()).arg(bounds.height()));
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
    QDir out(args.size() > 1 ? args.at(1) : "ui-gallery");
    out.mkpath(".");
    MainWindow* window = nullptr;
    for (auto* widget : QApplication::topLevelWidgets()) if ((window = qobject_cast<MainWindow*>(widget))) break;
    if (!window) { qCritical("UiGallery: main window not found"); return 1; }
    window->hide();
    window->setAttribute(Qt::WA_DontShowOnScreen);
    window->show();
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
