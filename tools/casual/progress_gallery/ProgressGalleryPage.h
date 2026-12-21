#pragma once

#include "fun_progress/FunProgressTypes.h"
#include "tool/ToolPage.h"

#include <QList>
#include <QString>

class AppSettings;
class ElaLineEdit;
class ElaPushButton;
class ElaScrollArea;
class QFrame;
class QGridLayout;
class QLabel;

namespace ui {
class FunProgressBar;
}

namespace progress_gallery {

class ProgressGalleryPage : public ToolPage {
    Q_OBJECT
public:
    explicit ProgressGalleryPage(QWidget* parent = nullptr, AppSettings* settings = nullptr);

protected:
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    struct CardEntry {
        ui::FunProgressInfo info;
        QFrame* card = nullptr;
        QLabel* badge = nullptr;
        QLabel* title = nullptr;
        QLabel* subtitle = nullptr;
        QLabel* hint = nullptr;
        ElaPushButton* actionBtn = nullptr;
        ElaPushButton* replayBtn = nullptr;
        ElaPushButton* useBtn = nullptr;
        ui::FunProgressBar* bar = nullptr;
        QLabel* statusLabel = nullptr;
        QLabel* pctLabel = nullptr;
        bool filteredIn = true;
    };

    void buildCards();
    void applyFilters();
    void relayoutGrid();
    void updateViewportCulling();
    void syncUseButtons();
    void syncCategoryButtons();
    void retranslate();

    AppSettings* m_settings = nullptr;
    ElaScrollArea* m_scroll = nullptr;
    QLabel* m_heading = nullptr;
    QLabel* m_intro = nullptr;
    QLabel* m_countLabel = nullptr;
    ElaLineEdit* m_search = nullptr;
    ElaPushButton* m_pauseAllBtn = nullptr;
    ElaPushButton* m_replayAllBtn = nullptr;
    ElaPushButton* m_randomDefaultBtn = nullptr;

    QList<ElaPushButton*> m_catButtons;
    int m_selectedCategory = -1; // -1 = All
    bool m_allPaused = false;
    int m_lastColumns = 0;

    QWidget* m_gridHost = nullptr;
    QGridLayout* m_grid = nullptr;
    QList<CardEntry> m_cards;
};

} // namespace progress_gallery
