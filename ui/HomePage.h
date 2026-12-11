#pragma once

#include "navigation/NavigationManager.h"
#include "tool/ToolDescriptor.h"

#include <QList>
#include <QString>
#include <QWidget>

class AppSettings;
class ElaFlowLayout;
class ElaLineEdit;
class ElaPushButton;
class ElaScrollArea;
class QGridLayout;
class QLabel;
class QVBoxLayout;
class ToolRegistry;

class HomePage : public QWidget {
    Q_OBJECT

public:
    HomePage(AppSettings& settings, const ToolRegistry& tools, const NavigationManager& navigationConfig, QWidget* parent = nullptr);

signals:
    void toolSelected(const QString& toolId);

protected:
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct ToolEntry {
        ToolDescriptor descriptor;
        QString groupId;
        QString groupName;
    };

    struct SectionData {
        NavigationGroup group;
        QList<ToolEntry> tools;
    };

    class ToolCard;

    int columnCountForWidth(int width) const;
    QList<ToolEntry> matchingTools(const SectionData& section, const QString& query) const;
    ToolCard* createCard(const ToolEntry& entry, const QString& objectNamePrefix);
    void populateGrid(QGridLayout* grid, const QList<ToolEntry>& entries, const QString& prefix);
    void rebuildQuickAccess();
    void rebuildCatalog();
    void rebuildCategoryPills();
    void refreshThemeStyles();
    void retranslate();
    void updateSubtitle(int visibleCount);

    AppSettings& m_settings;
    QList<SectionData> m_sections;
    QList<ToolEntry> m_allTools;
    QString m_selectedCategory = QStringLiteral("all");
    QString m_firstVisibleToolId;
    int m_columns = 2;

    ElaScrollArea* m_scroll = nullptr;
    QWidget* m_content = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    ElaLineEdit* m_searchEdit = nullptr;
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
