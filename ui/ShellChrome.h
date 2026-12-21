#pragma once

#include "navigation/NavigationManager.h"
#include "theme/ThemeManifest.h"
#include "tool/ToolDescriptor.h"

#include <QFrame>
#include <QList>
#include <QMap>
#include <QString>
#include <QWidget>

class QLabel;
class QPushButton;
class QScrollArea;
class QToolButton;
class QHBoxLayout;
class QVBoxLayout;
class ToolRegistry;

class RailDrawerBar : public QWidget {
    Q_OBJECT

public:
    RailDrawerBar(const ToolRegistry& tools, const NavigationManager& navigation, QWidget* parent = nullptr);

    void reloadNavigation(const ToolRegistry& tools, const NavigationManager& navigation);
    void setCurrentPage(const QString& pageId);
    void setDrawerExpanded(bool expanded);
    bool isDrawerExpanded() const;
    void retranslate();
    void refreshTheme();

signals:
    void pageSelected(const QString& pageId);

private:
    struct ToolItem {
        ToolDescriptor descriptor;
        int globalIndex = 0;
    };

    struct GroupEntry {
        NavigationGroup group;
        QList<ToolItem> tools;
    };

    void rebuildRailButtons();
    void rebuildDrawerItems();
    void selectGroup(const QString& groupId, bool ensureExpanded);
    void updateSelectionVisuals();

    QList<GroupEntry> m_groups;
    QMap<QString, QString> m_toolToGroup;
    QString m_activeGroupId;
    QString m_currentPageId = QStringLiteral("home");
    bool m_drawerExpanded = true;

    QFrame* m_rail = nullptr;
    QToolButton* m_homeBtn = nullptr;
    QScrollArea* m_railScroll = nullptr;
    QWidget* m_railGroupsHost = nullptr;
    QVBoxLayout* m_railGroupsLayout = nullptr;
    QMap<QString, QToolButton*> m_groupButtons;
    QToolButton* m_drawerToggleBtn = nullptr;
    QToolButton* m_settingsBtn = nullptr;

    QFrame* m_drawer = nullptr;
    QLabel* m_drawerTitle = nullptr;
    QLabel* m_drawerCount = nullptr;
    QScrollArea* m_drawerScroll = nullptr;
    QWidget* m_drawerItemsHost = nullptr;
    QVBoxLayout* m_drawerItemsLayout = nullptr;
    QMap<QString, QPushButton*> m_toolButtons;
};

class ShellTopBar : public QFrame {
    Q_OBJECT

public:
    explicit ShellTopBar(QWidget* parent = nullptr);

    void setShellMode(const QString& shell, const theme::ThemeManifest& manifest, const QString& activeAccentId);
    void setBreadcrumb(const QString& pageId, const QString& groupTitle, const QString& pageTitle);
    void setToolCount(int count);
    void retranslate();
    void refreshTheme();

signals:
    void homeRequested();
    void commandPaletteRequested();
    void accentSelected(const QString& accentId);

private:
    void rebuildAccentDots();
    void updateBreadcrumbVisuals();

    QString m_shell = QStringLiteral("classic");
    theme::ThemeManifest m_manifest;
    QString m_activeAccentId;
    QString m_pageId = QStringLiteral("home");
    QString m_groupTitle;
    QString m_pageTitle;
    int m_toolCount = 0;

    QToolButton* m_crumbHomeBtn = nullptr;
    QLabel* m_crumbSep1 = nullptr;
    QLabel* m_crumbGroupLabel = nullptr;
    QLabel* m_crumbSep2 = nullptr;
    QLabel* m_crumbPageLabel = nullptr;
    QLabel* m_industrialTag = nullptr;

    QWidget* m_accentContainer = nullptr;
    QHBoxLayout* m_accentLayout = nullptr;
    QList<QToolButton*> m_accentButtons;
    QPushButton* m_cmdBtn = nullptr;
};
