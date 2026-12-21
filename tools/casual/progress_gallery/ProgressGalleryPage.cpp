#include "ProgressGalleryPage.h"

#include "UiTheme.h"
#include "fun_progress/FunProgressBar.h"
#include "fun_progress/FunProgressCatalog.h"
#include "services/AppSettings.h"

#include <ElaFlowLayout.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>

#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QScrollBar>
#include <QVBoxLayout>
#include <algorithm>
#include <array>

namespace progress_gallery {

namespace {
constexpr std::array<ui::FunProgressCategory, 7> kCategories = {{
    ui::FunProgressCategory::ClassicGag,
    ui::FunProgressCategory::Physics,
    ui::FunProgressCategory::FourthWall,
    ui::FunProgressCategory::Workplace,
    ui::FunProgressCategory::Arcade,
    ui::FunProgressCategory::Meta,
    ui::FunProgressCategory::Optical,
}};
} // namespace

ProgressGalleryPage::ProgressGalleryPage(QWidget* parent, AppSettings* settings)
    : ToolPage(parent),
      m_settings(settings)
{
    setObjectName(QStringLiteral("progressGalleryPage"));
    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {22, 20, 22, 24}, 14);
    m_scroll = scroll;
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(this);
    content->setMinimumWidth(0);

    // Header
    m_heading = ui::label({}, 18, ui::Tone::Primary, content);
    m_heading->setFont(ui::headingFont(18, true));
    m_intro = ui::label({}, 10, ui::Tone::Secondary, content);
    layout->addWidget(m_heading);
    layout->addWidget(m_intro);

    // Toolbar card (Search + Global Actions)
    auto* toolbarCard = ui::makeCard(content);
    auto* toolbarBox = new QVBoxLayout(toolbarCard);
    toolbarBox->setContentsMargins(14, 12, 14, 12);
    toolbarBox->setSpacing(10);

    auto* topRow = new QHBoxLayout;
    topRow->setSpacing(8);
    m_search = new ElaLineEdit(toolbarCard);
    m_search->setObjectName(QStringLiteral("progressGallerySearch"));
    m_search->setMinimumWidth(140);
    m_search->setClearButtonEnabled(true);
    topRow->addWidget(m_search, 1);

    m_countLabel = ui::label({}, 9, ui::Tone::Secondary, toolbarCard);
    m_countLabel->setWordWrap(false);
    topRow->addWidget(m_countLabel, 0);
    toolbarBox->addLayout(topRow);

    auto* actionHost = new QWidget(toolbarCard);
    auto* actionFlow = new ElaFlowLayout(actionHost, 0, 8, 8);
    actionFlow->setContentsMargins(0, 0, 0, 0);
    m_pauseAllBtn = new ElaPushButton(actionHost);
    m_pauseAllBtn->setObjectName(QStringLiteral("progressGalleryPauseAll"));
    m_replayAllBtn = new ElaPushButton(actionHost);
    m_replayAllBtn->setObjectName(QStringLiteral("progressGalleryReplayAll"));
    m_randomDefaultBtn = new ElaPushButton(actionHost);
    m_randomDefaultBtn->setObjectName(QStringLiteral("progressGalleryRandomDefault"));
    actionFlow->addWidget(m_pauseAllBtn);
    actionFlow->addWidget(m_replayAllBtn);
    actionFlow->addWidget(m_randomDefaultBtn);
    toolbarBox->addWidget(actionHost);

    // Category filter flow
    auto* catHost = new QWidget(toolbarCard);
    auto* catFlow = new ElaFlowLayout(catHost, 0, 6, 6);
    catFlow->setContentsMargins(0, 2, 0, 0);

    auto addCatButton = [&](int catVal) {
        auto* btn = new ElaPushButton(catHost);
        btn->setProperty("funCat", catVal);
        connect(btn, &ElaPushButton::clicked, this, [this, catVal] {
            m_selectedCategory = catVal;
            syncCategoryButtons();
            applyFilters();
        });
        catFlow->addWidget(btn);
        m_catButtons.append(btn);
    };
    addCatButton(-1);
    for (int i = 0; i < static_cast<int>(kCategories.size()); ++i) {
        addCatButton(i);
    }
    toolbarBox->addWidget(catHost);
    layout->addWidget(toolbarCard);

    // Cards Grid
    m_gridHost = new QWidget(content);
    m_gridHost->setMinimumWidth(0);
    m_grid = new QGridLayout(m_gridHost);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setHorizontalSpacing(14);
    m_grid->setVerticalSpacing(14);
    layout->addWidget(m_gridHost);
    layout->addStretch(1);

    buildCards();

    connect(m_search, &QLineEdit::textChanged, this, &ProgressGalleryPage::applyFilters);
    connect(m_pauseAllBtn, &ElaPushButton::clicked, this, [this] {
        m_allPaused = !m_allPaused;
        for (auto& entry : m_cards) {
            if (entry.bar) entry.bar->setPaused(m_allPaused);
        }
        retranslate();
    });
    connect(m_replayAllBtn, &ElaPushButton::clicked, this, [this] {
        for (auto& entry : m_cards) {
            if (entry.bar) entry.bar->replay();
        }
    });
    connect(m_randomDefaultBtn, &ElaPushButton::clicked, this, [this] {
        if (m_settings) {
            m_settings->setProgressBarStyle(QStringLiteral("random"));
        } else {
            ui::setProgressBarStyle(QStringLiteral("random"));
        }
        syncUseButtons();
    });

    if (m_scroll && m_scroll->verticalScrollBar()) {
        connect(m_scroll->verticalScrollBar(), &QScrollBar::valueChanged,
                this, &ProgressGalleryPage::updateViewportCulling);
    }
    ui::onProgressBarStyleChanged(this, [this] { syncUseButtons(); });
    ui::onThemeChanged(this, [this] {
        syncCategoryButtons();
        syncUseButtons();
    });

    retranslate();
    syncCategoryButtons();
    syncUseButtons();
    applyFilters();
}

void ProgressGalleryPage::buildCards()
{
    const auto& styles = ui::allFunProgressStyles();
    m_cards.reserve(styles.size());

    for (const auto& info : styles) {
        CardEntry entry;
        entry.info = info;
        entry.card = ui::makeCard(m_gridHost);
        entry.card->setObjectName(QStringLiteral("funCard_%1").arg(info.id));
        entry.card->setMinimumWidth(0);
        entry.card->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        auto* box = new QVBoxLayout(entry.card);
        box->setContentsMargins(14, 12, 14, 12);
        box->setSpacing(8);

        // Top row: Index badge + Title + Hint
        auto* headRow = new QHBoxLayout;
        headRow->setSpacing(8);
        entry.badge = ui::label(QStringLiteral("%1").arg(info.index, 2, 10, QLatin1Char('0')),
                                9, ui::Tone::Secondary, entry.card);
        entry.badge->setFont(ui::monoFont(9, true));
        entry.badge->setWordWrap(false);
        headRow->addWidget(entry.badge, 0);

        entry.title = ui::label({}, 11, ui::Tone::Primary, entry.card);
        entry.title->setFont(ui::headingFont(11, true));
        headRow->addWidget(entry.title, 1);

        if (info.interactionHint && info.interactionHint[0]) {
            entry.hint = ui::label({}, 8, ui::Tone::Secondary, entry.card);
            entry.hint->setFont(ui::monoFont(8, false));
            entry.hint->setWordWrap(false);
            headRow->addWidget(entry.hint, 0);
        }
        box->addLayout(headRow);

        entry.subtitle = ui::label({}, 9, ui::Tone::Secondary, entry.card);
        box->addWidget(entry.subtitle);

        // Interactive Stage
        entry.bar = new ui::FunProgressBar(entry.card, ui::FunProgressBar::DisplayMode::Stage);
        entry.bar->setObjectName(QStringLiteral("funStage_%1").arg(info.id));
        entry.bar->setStyleOverride(info.id);
        entry.bar->setMinimumHeight(info.tallStage ? 186 : 164);
        entry.bar->setMaximumHeight(info.tallStage ? 196 : 172);
        box->addWidget(entry.bar);

        // Status & Pct Row
        auto* statusRow = new QHBoxLayout;
        statusRow->setSpacing(8);
        entry.statusLabel = ui::label({}, 9, ui::Tone::Secondary, entry.card);
        entry.statusLabel->setWordWrap(true);
        entry.pctLabel = ui::label({}, 9, ui::Tone::Primary, entry.card);
        entry.pctLabel->setFont(ui::monoFont(9, true));
        entry.pctLabel->setWordWrap(false);
        entry.pctLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        statusRow->addWidget(entry.statusLabel, 1);
        statusRow->addWidget(entry.pctLabel, 0);
        box->addLayout(statusRow);

        // Controls row
        auto* ctrlHost = new QWidget(entry.card);
        auto* ctrlFlow = new ElaFlowLayout(ctrlHost, 0, 6, 6);
        ctrlFlow->setContentsMargins(0, 2, 0, 0);

        const QString actLbl = entry.bar->actionLabel();
        if (!actLbl.isEmpty()) {
            entry.actionBtn = new ElaPushButton(ctrlHost);
            ui::primaryButton(entry.actionBtn);
            if (entry.bar->isActionHold()) {
                connect(entry.actionBtn, &ElaPushButton::pressed, entry.bar, [bar = entry.bar] {
                    bar->setActionHeld(true);
                });
                connect(entry.actionBtn, &ElaPushButton::released, entry.bar, [bar = entry.bar] {
                    bar->setActionHeld(false);
                });
            } else {
                connect(entry.actionBtn, &ElaPushButton::clicked, entry.bar, &ui::FunProgressBar::triggerAction);
            }
            ctrlFlow->addWidget(entry.actionBtn);
        }

        entry.replayBtn = new ElaPushButton(ctrlHost);
        connect(entry.replayBtn, &ElaPushButton::clicked, entry.bar, &ui::FunProgressBar::replay);
        ctrlFlow->addWidget(entry.replayBtn);

        entry.useBtn = new ElaPushButton(ctrlHost);
        const QString styleId = info.id;
        connect(entry.useBtn, &ElaPushButton::clicked, this, [this, styleId] {
            if (m_settings) {
                m_settings->setProgressBarStyle(styleId);
            } else {
                ui::setProgressBarStyle(styleId);
            }
            syncUseButtons();
        });
        ctrlFlow->addWidget(entry.useBtn);
        box->addWidget(ctrlHost);

        connect(entry.bar, &ui::FunProgressBar::statusUpdated, this,
                [st = entry.statusLabel, pc = entry.pctLabel, bar = entry.bar] {
                    const QString s = bar->statusText();
                    if (st->text() != s) st->setText(s);
                    const QString p = bar->pctText();
                    if (pc->text() != p) pc->setText(p);
                });

        entry.statusLabel->setText(entry.bar->statusText());
        entry.pctLabel->setText(entry.bar->pctText());
        m_cards.append(entry);
    }
}

void ProgressGalleryPage::applyFilters()
{
    const QString query = m_search ? m_search->text().trimmed().toLower() : QString();
    int visibleCount = 0;

    for (auto& entry : m_cards) {
        bool ok = true;
        if (m_selectedCategory >= 0 && m_selectedCategory < static_cast<int>(kCategories.size())) {
            ok = (entry.info.category == kCategories[m_selectedCategory]);
        }
        if (ok && !query.isEmpty()) {
            const QString hay = (entry.info.id + QLatin1Char(' ')
                + ui::localizedFunProgressName(entry.info) + QLatin1Char(' ')
                + ui::localizedFunProgressSubtitle(entry.info) + QLatin1Char(' ')
                + QString::number(entry.info.index)).toLower();
            ok = hay.contains(query);
        }
        entry.filteredIn = ok;
        if (entry.card) entry.card->setVisible(ok);
        if (ok) ++visibleCount;
    }

    if (m_countLabel) {
        m_countLabel->setText(tr("%1 / %2").arg(visibleCount).arg(m_cards.size()));
    }
    m_lastColumns = 0; // force relayout
    relayoutGrid();
    updateViewportCulling();
}

void ProgressGalleryPage::relayoutGrid()
{
    if (!m_grid) return;
    const int availW = (m_scroll && m_scroll->viewport() && m_scroll->viewport()->width() > 0)
        ? m_scroll->viewport()->width() - 44
        : width() - 44;
    const int cols = (availW >= 740) ? 2 : 1;
    if (cols == m_lastColumns && m_grid->count() > 0) return;
    m_lastColumns = cols;

    while (auto* item = m_grid->takeAt(0)) {
        delete item;
    }
    int slot = 0;
    for (auto& entry : m_cards) {
        if (!entry.filteredIn || !entry.card) continue;
        m_grid->addWidget(entry.card, slot / cols, slot % cols);
        ++slot;
    }
    for (int c = 0; c < 2; ++c) {
        m_grid->setColumnStretch(c, c < cols ? 1 : 0);
    }
}

void ProgressGalleryPage::updateViewportCulling()
{
    if (!m_scroll || !m_scroll->viewport()) return;
    const QRect vpRect(QPoint(0, 0), m_scroll->viewport()->size());
    const QRect expanded = vpRect.adjusted(0, -180, 0, 180);
    const bool pageVisible = isVisible();

    for (auto& entry : m_cards) {
        if (!entry.bar || !entry.card) continue;
        if (!pageVisible || !entry.filteredIn) {
            entry.bar->setViewportVisible(false);
            continue;
        }
        const QPoint topLeft = entry.card->mapTo(m_scroll->viewport(), QPoint(0, 0));
        const QRect cardRect(topLeft, entry.card->size());
        entry.bar->setViewportVisible(cardRect.intersects(expanded));
    }
}

void ProgressGalleryPage::syncUseButtons()
{
    const QString active = ui::progressBarStyle();
    for (auto& entry : m_cards) {
        if (!entry.useBtn) continue;
        const bool isPinned = (active == entry.info.id);
        ui::setButtonText(entry.useBtn, isPinned ? tr("Active Global Style") : tr("Use Globally"));
        ui::styleSegmentedButton(entry.useBtn, isPinned);
    }
    if (m_randomDefaultBtn) {
        ui::styleSegmentedButton(m_randomDefaultBtn, active == QLatin1String("random"));
    }
}

void ProgressGalleryPage::syncCategoryButtons()
{
    for (auto* btn : m_catButtons) {
        if (!btn) continue;
        const int catVal = btn->property("funCat").toInt();
        ui::styleSegmentedButton(btn, catVal == m_selectedCategory);
    }
}

void ProgressGalleryPage::retranslate()
{
    m_heading->setText(tr("Fun Progress Gallery"));
    m_intro->setText(tr("32 interactive, playfully chaotic native progress bars. Click, drag, or set any style as your global Toolbox waiting bar."));
    m_search->setPlaceholderText(tr("Search 32 styles by name, number, or gag..."));
    ui::setButtonText(m_pauseAllBtn, m_allPaused ? tr("Resume All") : tr("Pause All"));
    ui::setButtonText(m_replayAllBtn, tr("Replay All"));
    ui::setButtonText(m_randomDefaultBtn, tr("Use Random Globally"));

    for (auto* btn : m_catButtons) {
        if (!btn) continue;
        const int catVal = btn->property("funCat").toInt();
        if (catVal < 0) {
            ui::setButtonText(btn, tr("All (32)"));
        } else if (catVal < static_cast<int>(kCategories.size())) {
            ui::setButtonText(btn, ui::localizedFunCategoryName(kCategories[catVal]));
        }
    }

    for (auto& entry : m_cards) {
        if (entry.title) entry.title->setText(ui::localizedFunProgressName(entry.info));
        if (entry.subtitle) entry.subtitle->setText(ui::localizedFunProgressSubtitle(entry.info));
        if (entry.hint) entry.hint->setText(ui::localizedFunProgressHint(entry.info));
        if (entry.actionBtn && entry.bar) ui::setButtonText(entry.actionBtn, entry.bar->actionLabel());
        if (entry.replayBtn) ui::setButtonText(entry.replayBtn, tr("Replay"));
    }
    syncUseButtons();
}

void ProgressGalleryPage::changeEvent(QEvent* event)
{
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}

void ProgressGalleryPage::showEvent(QShowEvent* event)
{
    ToolPage::showEvent(event);
    relayoutGrid();
    updateViewportCulling();
}

void ProgressGalleryPage::hideEvent(QHideEvent* event)
{
    ToolPage::hideEvent(event);
    updateViewportCulling();
}

bool ProgressGalleryPage::eventFilter(QObject* watched, QEvent* event)
{
    if (m_scroll && watched == m_scroll->viewport() && event->type() == QEvent::Resize) {
        relayoutGrid();
        updateViewportCulling();
    }
    return ToolPage::eventFilter(watched, event);
}

} // namespace progress_gallery
