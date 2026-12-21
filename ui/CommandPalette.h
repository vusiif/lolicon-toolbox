#pragma once
#include <QFrame>
#include <QList>
#include <QString>
#include <QStringList>

class ElaLineEdit;
class NavigationManager;
class QLabel;
class QListWidget;
class ToolRegistry;

// Lightweight Ctrl+K command palette overlay inside the main window.
class CommandPalette : public QFrame
{
    Q_OBJECT
public:
    CommandPalette(const ToolRegistry& tools, const NavigationManager& navigation, QWidget* parent = nullptr);

    void openWithRecent(const QStringList& recentToolIds);

signals:
    void pageActivated(const QString& pageId);
    void toggleThemeRequested();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct Entry {
        QString id;        // "home", "settings", "action.toggle_theme", or toolId
        QString title;
        QString subtitle;
        QString searchBlob;
        int priority = 0;
    };

    void rebuildEntries(const QStringList& recentToolIds);
    void filterEntries(const QString& query);
    void activateCurrent();
    void repositionInParent();
    void applyPaletteStyle();

    const ToolRegistry& m_tools;
    const NavigationManager& m_navigation;
    QList<Entry> m_entries;
    ElaLineEdit* m_input = nullptr;
    QListWidget* m_list = nullptr;
    QLabel* m_hint = nullptr;
};
