#pragma once

#include "HomeToolCard.h"
#include "navigation/NavigationManager.h"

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
class HomeHeaderChrome;
class QBoxLayout;
class QFrame;
class QGridLayout;
class QLabel;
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
    struct SectionData {
        NavigationGroup group;
        QList<HomeToolEntry> tools;
    };

    struct CatalogSection {
        QWidget* box = nullptr;
        QLabel* heading = nullptr;
        QFrame* rule = nullptr;
        QGridLayout* grid = nullptr;
        QList<HomeToolCard*> cards;
        QList<HomeToolCard*> lastVisible;
        int lastColumns = 0;
    };

    int columnCountForWidth(int width) const;
    void updateResponsiveLayout(int viewportWidth);
    void updateContentMarginsForMode();
    HomeToolCard* createCard(const HomeToolEntry& entry, bool pinned, const QString& objectNamePrefix, QWidget* parent);
    void syncQuickAccessGrid(QGridLayout* grid, QList<HomeToolCard*>& pool,
                             const QList<HomeToolEntry>& entries, const QString& prefix,
                             const QSet<QString>& pinnedSet);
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
    QList<HomeToolEntry> m_allTools;
    QString m_selectedCategory = QStringLiteral("all");
    QString m_layoutMode = QStringLiteral("cards");
    QString m_firstVisibleToolId;
    int m_columns = 2;
    int m_lastVisibleCount = 0;
    bool m_compactViewport = false;

    std::unique_ptr<QWidget> m_cardPool;
    QList<CatalogSection> m_catalogSections;
    QList<HomeToolCard*> m_catalogCards;
    QList<HomeToolCard*> m_pinnedCards;
    QList<HomeToolCard*> m_recentCards;

    ElaScrollArea* m_scroll = nullptr;
    QWidget* m_content = nullptr;
    QVBoxLayout* m_contentLayout = nullptr;
    HomeHeaderChrome* m_headerChrome = nullptr;

    QBoxLayout* m_searchRow = nullptr;
    ElaLineEdit* m_searchEdit = nullptr;
    QWidget* m_viewBtnHost = nullptr;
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
