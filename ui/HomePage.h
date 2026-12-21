#pragma once

#include "navigation/NavigationManager.h"
#include "tool/ToolDescriptor.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QWidget>
#include <memory>

class AppSettings;
class ElaFlowLayout;
class ElaLineEdit;
class ElaPushButton;
class ElaScrollArea;
class QFrame;
class QGridLayout;
class QLabel;
class QPushButton;
class QToolButton;
class QVBoxLayout;
class ToolRegistry;

class HomePage : public QWidget {
    Q_OBJECT

public:
    HomePage(AppSettings& settings, const ToolRegistry& tools, const NavigationManager& navigationConfig, QWidget* parent = nullptr);
    ~HomePage() override;
    void reloadNavigation(const ToolRegistry& tools, const NavigationManager& navigationConfig);
    void setLayoutMode(const QString& mode);
    QString layoutMode() const;

signals:
    void toolSelected(const QString& toolId);
    void openThemeStudioRequested();
    void commandPaletteRequested();

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct ToolEntry {
        ToolDescriptor descriptor;
        QString groupId;
        QString groupName;
        int globalIndex = 0;
    };

    struct SectionData {
        NavigationGroup group;
        QList<ToolEntry> tools;
    };

    class ToolCard;

    struct CatalogSection {
        QWidget* box = nullptr;
        QLabel* heading = nullptr;
        QFrame* rule = nullptr;
        QGridLayout* grid = nullptr;
        QList<ToolCard*> cards;
        QList<ToolCard*> lastVisible;
        int lastColumns = 0;
    };

    int columnCountForWidth(int width) const;
    void updateContentMarginsForMode();
    void updateModeHeaderChrome();
    ToolCard* createCard(const ToolEntry& entry, bool pinned, const QString& objectNamePrefix, QWidget* parent);
    void populateGrid(QGridLayout* grid, const QList<ToolEntry>& entries, const QString& prefix, const QSet<QString>& pinnedSet);
    void initCatalogSections();
    void rebuildQuickAccess();
    void rebuildQuickAccess(const QStringList& pinnedIds, const QSet<QString>& pinnedSet);
    void rebuildCatalog();
    void rebuildCategoryPills();
    void updateCategoryPillSelection();
    void updateViewButtons();
    void refreshThemeStyles();
    void retranslate();
    void updateSubtitle(int visibleCount);

    AppSettings& m_settings;
    QList<SectionData> m_sections;
    QList<ToolEntry> m_allTools;
    QString m_selectedCategory = QStringLiteral("all");
    QString m_layoutMode = QStringLiteral("cards");
    QString m_firstVisibleToolId;
    int m_columns = 2;

    std::unique_ptr<QWidget> m_cardPool;
    QList<CatalogSection> m_catalogSections;
    QList<ToolCard*> m_catalogCards;

    ElaScrollArea* m_scroll = nullptr;
    QWidget* m_content = nullptr;
    QVBoxLayout* m_contentLayout = nullptr;

    // Mode-specific hero / telemetry headers
    QFrame* m_bentoHero = nullptr;
    QLabel* m_heroIcon = nullptr;
    QLabel* m_heroTitle = nullptr;
    QLabel* m_heroSubtitle = nullptr;
    QLabel* m_heroBadge = nullptr;
    QPushButton* m_heroCmdBtn = nullptr;
    QPushButton* m_heroStudioBtn = nullptr;

    QFrame* m_workbenchStrip = nullptr;
    QLabel* m_wbDot = nullptr;
    QLabel* m_wbTitle = nullptr;
    QLabel* m_wbStats = nullptr;
    QPushButton* m_wbCmdBtn = nullptr;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QFrame* m_editorialRule = nullptr;

    ElaLineEdit* m_searchEdit = nullptr;
    QList<QToolButton*> m_viewButtons;
    QWidget* m_pillContainer = nullptr;
    ElaFlowLayout* m_pillLayout = nullptr;
    QList<ElaPushButton*> m_categoryButtons;

    QWidget* m_pinnedSection = nullptr;
    QLabel* m_pinnedHeading = nullptr;
    QGridLayout* m_pinnedGrid = nullptr;

    QWidget* m_recentSection = nullptr;
    QLabel* m_recentHeading = nullptr;
    QGridLayout* m_recentGrid = nullptr;

    QWidget* m_catalogWidget = nullptr;
    QVBoxLayout* m_catalogLayout = nullptr;

    QWidget* m_emptyWidget = nullptr;
    QLabel* m_emptyLabel = nullptr;
    ElaPushButton* m_clearFiltersBtn = nullptr;
};
