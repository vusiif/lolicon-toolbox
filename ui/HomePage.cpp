#include "HomePage.h"

#include "HomeHeaderChrome.h"
#include "UiTheme.h"
#include "services/AppSettings.h"
#include "theme/ThemeColorMath.h"
#include "tool/ToolRegistry.h"

#include <ElaFlowLayout.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>

#include <QBoxLayout>
#include <QCoreApplication>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {

constexpr int kCompactBreakpoint = 760;

QString translatedGroup(const QString& name)
{
    return QCoreApplication::translate("Navigation", name.toUtf8().constData());
}

QString translatedToolName(const QString& name)
{
    return QCoreApplication::translate("Tools", name.toUtf8().constData());
}

QString translatedToolDescription(const QString& description)
{
    return description.isEmpty()
        ? QString()
        : QCoreApplication::translate("ToolDescriptions", description.toUtf8().constData());
}

}  // namespace

HomePage::HomePage(AppSettings& settings, const ToolRegistry& tools,
                   const NavigationManager& navigationConfig, QWidget* parent)
    : QWidget(parent), m_settings(settings), m_cardPool(std::make_unique<QWidget>())
{
    setObjectName(QStringLiteral("homePage"));

    int globalIdx = 1;
    for (const auto& section : navigationConfig.sections(tools)) {
        SectionData data;
        data.group = section.group;
        for (const auto& item : section.items) {
            if (!item.visible) continue;
            const auto tool = tools.findTool(item.toolId);
            if (!tool) continue;
            HomeToolEntry entry{
                .descriptor = *tool,
                .groupId = section.group.id,
                .groupName = section.group.name,
                .globalIndex = globalIdx++
            };
            data.tools.append(entry);
            m_allTools.append(entry);
        }
        if (!data.tools.isEmpty()) m_sections.append(std::move(data));
    }

    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {28, 24, 28, 28}, 16);
    m_scroll = scroll;
    m_content = content;
    m_contentLayout = layout;
    m_content->setMinimumWidth(0);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(this);

    m_headerChrome = new HomeHeaderChrome(m_content);
    connect(m_headerChrome, &HomeHeaderChrome::openThemeStudioRequested,
            this, &HomePage::openThemeStudioRequested);
    layout->addWidget(m_headerChrome);

    // Responsive search bar + view switcher row (wraps cleanly below search on < 760px)
    m_searchRow = new QBoxLayout(QBoxLayout::LeftToRight);
    m_searchRow->setContentsMargins(0, 0, 0, 0);
    m_searchRow->setSpacing(6);

    m_searchEdit = new ElaLineEdit(m_content);
    m_searchEdit->setObjectName(QStringLiteral("homeSearchEdit"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMinimumWidth(0);
    m_searchEdit->setFixedHeight(38);
    m_searchEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_searchRow->addWidget(m_searchEdit, 1);

    m_viewBtnHost = new QWidget(m_content);
    m_viewBtnHost->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* viewBtnRow = new QHBoxLayout(m_viewBtnHost);
    viewBtnRow->setContentsMargins(0, 0, 0, 0);
    viewBtnRow->setSpacing(6);
    auto makeViewBtn = [this](const QString& mode, const QString& objName, ElaIconType::IconName icon) {
        auto* btn = new QToolButton(m_viewBtnHost);
        btn->setObjectName(objName);
        btn->setProperty("viewMode", mode);
        btn->setProperty("viewIcon", static_cast<int>(icon));
        btn->setCheckable(true);
        btn->setFixedSize(32, 32);
        btn->setFocusPolicy(Qt::StrongFocus);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QToolButton::clicked, this, [this, mode] { setLayoutMode(mode); });
        m_viewButtons.append(btn);
        return btn;
    };
    viewBtnRow->addWidget(makeViewBtn(QStringLiteral("cards"), QStringLiteral("homeViewCards"), ElaIconType::Grid2));
    viewBtnRow->addWidget(makeViewBtn(QStringLiteral("workbench"), QStringLiteral("homeViewWorkbench"), ElaIconType::Terminal));
    viewBtnRow->addWidget(makeViewBtn(QStringLiteral("chapters"), QStringLiteral("homeViewChapters"), ElaIconType::BookOpen));
    viewBtnRow->addWidget(makeViewBtn(QStringLiteral("matrix"), QStringLiteral("homeViewMatrix"), ElaIconType::TableCells));
    viewBtnRow->addWidget(makeViewBtn(QStringLiteral("bento"), QStringLiteral("homeViewBento"), ElaIconType::WindowRestore));
    viewBtnRow->addWidget(makeViewBtn(QStringLiteral("list"), QStringLiteral("homeViewList"), ElaIconType::List));
    viewBtnRow->addStretch(1);
    m_searchRow->addWidget(m_viewBtnHost, 0);
    layout->addLayout(m_searchRow);

    m_pillContainer = new QWidget(m_content);
    m_pillLayout = new ElaFlowLayout(m_pillContainer, 0, 8, 8);
    m_pillLayout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_pillContainer);

    m_pinnedSection = new QWidget(m_content);
    auto* pinnedLayout = new QVBoxLayout(m_pinnedSection);
    pinnedLayout->setContentsMargins(0, 4, 0, 4);
    pinnedLayout->setSpacing(10);
    m_pinnedHeading = ui::label({}, 12, ui::Tone::Primary, m_pinnedSection);
    m_pinnedHeading->setWordWrap(true);
    pinnedLayout->addWidget(m_pinnedHeading);
    m_pinnedGrid = new QGridLayout;
    m_pinnedGrid->setContentsMargins(0, 0, 0, 0);
    m_pinnedGrid->setSpacing(12);
    pinnedLayout->addLayout(m_pinnedGrid);
    layout->addWidget(m_pinnedSection);

    m_recentSection = new QWidget(m_content);
    auto* recentLayout = new QVBoxLayout(m_recentSection);
    recentLayout->setContentsMargins(0, 4, 0, 4);
    recentLayout->setSpacing(10);
    m_recentHeading = ui::label({}, 12, ui::Tone::Primary, m_recentSection);
    m_recentHeading->setWordWrap(true);
    recentLayout->addWidget(m_recentHeading);
    m_recentGrid = new QGridLayout;
    m_recentGrid->setContentsMargins(0, 0, 0, 0);
    m_recentGrid->setSpacing(12);
    recentLayout->addLayout(m_recentGrid);
    layout->addWidget(m_recentSection);

    m_catalogWidget = new QWidget(m_content);
    m_catalogLayout = new QVBoxLayout(m_catalogWidget);
    m_catalogLayout->setContentsMargins(0, 4, 0, 0);
    m_catalogLayout->setSpacing(18);
    layout->addWidget(m_catalogWidget);

    m_emptyWidget = new QWidget(m_content);
    auto* emptyLayout = new QVBoxLayout(m_emptyWidget);
    emptyLayout->setContentsMargins(0, 24, 0, 24);
    emptyLayout->setSpacing(12);
    emptyLayout->setAlignment(Qt::AlignHCenter);
    m_emptyLabel = ui::label({}, 11, ui::Tone::Secondary, m_emptyWidget);
    m_emptyLabel->setAlignment(Qt::AlignCenter);
    emptyLayout->addWidget(m_emptyLabel);
    m_clearFiltersBtn = new ElaPushButton(m_emptyWidget);
    m_clearFiltersBtn->setObjectName(QStringLiteral("homeClearFilters"));
    emptyLayout->addWidget(m_clearFiltersBtn, 0, Qt::AlignCenter);
    layout->addWidget(m_emptyWidget);

    layout->addStretch(1);

    connect(m_searchEdit, &QLineEdit::textChanged, this, [this] {
        rebuildQuickAccess();
        rebuildCatalog();
    });
    connect(m_searchEdit, &QLineEdit::returnPressed, this, [this] {
        if (!m_firstVisibleToolId.isEmpty()) emit toolSelected(m_firstVisibleToolId);
    });
    connect(m_clearFiltersBtn, &ElaPushButton::clicked, this, [this] {
        {
            const QSignalBlocker blocker(m_searchEdit);
            m_searchEdit->clear();
        }
        m_selectedCategory = QStringLiteral("all");
        updateCategoryPillSelection();
        rebuildQuickAccess();
        rebuildCatalog();
        m_searchEdit->setFocus(Qt::OtherFocusReason);
    });
    connect(&m_settings, &AppSettings::recentToolsChanged, this, [this] { rebuildQuickAccess(); });
    connect(&m_settings, &AppSettings::pinnedToolsChanged, this, [this] {
        const QStringList pinnedIds = m_settings.pinnedTools();
        const QSet<QString> pinnedSet(pinnedIds.cbegin(), pinnedIds.cend());
        rebuildQuickAccess(pinnedIds, pinnedSet);
        for (auto* card : m_catalogCards) {
            card->setPinned(pinnedSet.contains(card->toolId()));
        }
    });
    ui::onThemeChanged(this, [this] { refreshThemeStyles(); });

    const int initWidth = m_scroll->viewport()->width();
    updateResponsiveLayout(initWidth);
    m_columns = columnCountForWidth(initWidth);
    initCatalogSections();
    m_headerChrome->setLayoutMode(m_layoutMode);
    retranslate();
    refreshThemeStyles();
}

HomePage::~HomePage()
{
    qDeleteAll(m_pinnedCards);
    m_pinnedCards.clear();
    qDeleteAll(m_recentCards);
    m_recentCards.clear();
}

void HomePage::reloadNavigation(const ToolRegistry& tools, const NavigationManager& navigationConfig)
{
    while (QLayoutItem* item = m_pinnedGrid->takeAt(0)) delete item;
    while (QLayoutItem* item = m_recentGrid->takeAt(0)) delete item;
    for (auto* card : m_pinnedCards) {
        card->hide();
        card->setParent(nullptr);
        card->deleteLater();
    }
    m_pinnedCards.clear();
    for (auto* card : m_recentCards) {
        card->hide();
        card->setParent(nullptr);
        card->deleteLater();
    }
    m_recentCards.clear();

    for (auto& sec : m_catalogSections) {
        if (sec.grid) {
            while (QLayoutItem* item = sec.grid->takeAt(0)) delete item;
        }
        for (auto* card : sec.cards) {
            card->hide();
            card->setParent(nullptr);
            card->deleteLater();
        }
        if (sec.box) {
            m_catalogLayout->removeWidget(sec.box);
            sec.box->hide();
            sec.box->setParent(nullptr);
            sec.box->deleteLater();
        }
    }
    m_catalogSections.clear();
    m_catalogCards.clear();
    m_sections.clear();
    m_allTools.clear();

    int globalIdx = 1;
    for (const auto& section : navigationConfig.sections(tools)) {
        SectionData data;
        data.group = section.group;
        for (const auto& item : section.items) {
            if (!item.visible) continue;
            const auto tool = tools.findTool(item.toolId);
            if (!tool) continue;
            HomeToolEntry entry{
                .descriptor = *tool,
                .groupId = section.group.id,
                .groupName = section.group.name,
                .globalIndex = globalIdx++
            };
            data.tools.append(entry);
            m_allTools.append(entry);
        }
        if (!data.tools.isEmpty()) m_sections.append(std::move(data));
    }

    if (m_selectedCategory != QLatin1String("all")) {
        const bool stillExists = std::ranges::any_of(m_sections, [this](const SectionData& s) {
            return s.group.id == m_selectedCategory;
        });
        if (!stillExists) m_selectedCategory = QStringLiteral("all");
    }

    initCatalogSections();
    retranslate();
    refreshThemeStyles();
}

void HomePage::setLayoutMode(const QString& mode)
{
    QString normalized = mode.trimmed().toLower();
    if (normalized != QLatin1String("cards") && normalized != QLatin1String("workbench")
        && normalized != QLatin1String("chapters") && normalized != QLatin1String("matrix")
        && normalized != QLatin1String("bento") && normalized != QLatin1String("list")) {
        normalized = QStringLiteral("cards");
    }
    const bool changed = (m_layoutMode != normalized);
    m_layoutMode = normalized;
    updateViewButtons();
    m_headerChrome->setLayoutMode(m_layoutMode);
    updateContentMarginsForMode();
    if (!changed) return;

    for (auto* card : m_catalogCards) card->setViewMode(m_layoutMode);
    for (auto* card : m_pinnedCards) card->setViewMode(m_layoutMode);
    for (auto* card : m_recentCards) card->setViewMode(m_layoutMode);

    const int gridSpacing = (m_layoutMode == QLatin1String("list")) ? 6
        : (m_layoutMode == QLatin1String("workbench") || m_layoutMode == QLatin1String("matrix")) ? 9
        : (m_layoutMode == QLatin1String("chapters") || m_layoutMode == QLatin1String("bento")) ? 16 : 12;
    m_pinnedGrid->setSpacing(gridSpacing);
    m_recentGrid->setSpacing(gridSpacing);
    for (auto& sec : m_catalogSections) {
        if (sec.grid) sec.grid->setSpacing(gridSpacing);
        sec.lastColumns = 0;
    }

    m_columns = columnCountForWidth(m_scroll->viewport()->width());
    rebuildQuickAccess();
    rebuildCatalog();
    refreshThemeStyles();
}

QString HomePage::layoutMode() const
{
    return m_layoutMode;
}

void HomePage::updateResponsiveLayout(const int viewportWidth)
{
    m_compactViewport = (viewportWidth > 0 && viewportWidth < kCompactBreakpoint);
    if (m_searchRow) {
        m_searchRow->setDirection(m_compactViewport ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
    }
    updateContentMarginsForMode();
    updateSubtitle(m_lastVisibleCount);
}

void HomePage::updateContentMarginsForMode()
{
    if (!m_contentLayout || !m_scroll) return;
    const int vpW = m_scroll->viewport()->width();
    const bool compact = (vpW > 0 && vpW < kCompactBreakpoint);
    if (m_layoutMode == QLatin1String("chapters")) {
        const int maxMeasure = 1040;
        const int side = (vpW > maxMeasure + 56) ? (vpW - maxMeasure) / 2 : (compact ? 16 : 32);
        m_contentLayout->setContentsMargins(side, 22, side, 28);
        m_contentLayout->setSpacing(18);
    } else if (m_layoutMode == QLatin1String("workbench")) {
        const int side = compact ? 14 : 20;
        m_contentLayout->setContentsMargins(side, 16, side, 20);
        m_contentLayout->setSpacing(12);
    } else if (m_layoutMode == QLatin1String("bento")) {
        const int side = compact ? 14 : 26;
        m_contentLayout->setContentsMargins(side, 18, side, 24);
        m_contentLayout->setSpacing(14);
    } else {
        const int side = compact ? 14 : 28;
        m_contentLayout->setContentsMargins(side, 20, side, 24);
        m_contentLayout->setSpacing(16);
    }
}

int HomePage::columnCountForWidth(const int width) const
{
    if (m_layoutMode == QLatin1String("list")) return 1;
    if (m_layoutMode == QLatin1String("chapters")) {
        const int side = (width > 1096) ? (width - 1040) / 2 : (width < kCompactBreakpoint ? 16 : 32);
        const int effective = std::min(width - side * 2, 1040);
        return effective >= 700 ? 2 : 1;
    }
    if (m_layoutMode == QLatin1String("workbench")) {
        if (width >= 1060) return 3;
        if (width >= 500) return 2;
        return 1;
    }
    if (m_layoutMode == QLatin1String("matrix")) {
        if (width >= 1100) return 4;
        if (width >= 760) return 3;
        if (width >= 480) return 2;
        return 1;
    }
    if (m_layoutMode == QLatin1String("bento")) {
        if (width >= 1120) return 3;
        if (width >= 540) return 2;
        return 1;
    }
    if (width >= 1160) return 4;
    if (width >= 820) return 3;
    if (width >= 520) return 2;
    return 1;
}

HomeToolCard* HomePage::createCard(const HomeToolEntry& entry, const bool pinned,
                                   const QString& objectNamePrefix, QWidget* parent)
{
    auto* card = new HomeToolCard(entry, pinned, objectNamePrefix, m_layoutMode, parent);
    const QString id = entry.descriptor.id;
    card->onActivated = [this, id] { emit toolSelected(id); };
    connect(card->pinButton(), &QToolButton::clicked, this, [this, id] { m_settings.toggleToolPinned(id); });
    return card;
}

void HomePage::syncQuickAccessGrid(QGridLayout* grid, QList<HomeToolCard*>& pool,
                                   const QList<HomeToolEntry>& entries, const QString& prefix,
                                   const QSet<QString>& pinnedSet)
{
    while (QLayoutItem* item = grid->takeAt(0)) delete item;
    for (int col = 0; col < 6; ++col) grid->setColumnStretch(col, 0);

    const int cols = std::max(1, m_columns);
    for (int col = 0; col < cols; ++col) grid->setColumnStretch(col, 1);

    QList<HomeToolCard*> nextPool;
    nextPool.reserve(entries.size());

    for (int idx = 0; idx < entries.size(); ++idx) {
        const auto& entry = entries.at(idx);
        HomeToolCard* reused = nullptr;
        for (int pIdx = 0; pIdx < pool.size(); ++pIdx) {
            if (pool[pIdx]->toolId() == entry.descriptor.id) {
                reused = pool.takeAt(pIdx);
                break;
            }
        }
        if (!reused) {
            reused = createCard(entry, pinnedSet.contains(entry.descriptor.id), prefix, m_content);
        } else {
            reused->setPinned(pinnedSet.contains(entry.descriptor.id));
            reused->setViewMode(m_layoutMode);
            if (reused->parentWidget() != m_content) reused->setParent(m_content);
        }
        grid->addWidget(reused, idx / cols, idx % cols);
        reused->show();
        nextPool.append(reused);
    }

    // Defer deletion so a clicked pin button is never destroyed mid-handler.
    for (auto* stale : pool) {
        stale->hide();
        stale->setParent(m_cardPool.get());
        QTimer::singleShot(0, stale, [stale] { stale->deleteLater(); });
    }
    pool = std::move(nextPool);
}

void HomePage::initCatalogSections()
{
    const QStringList pinnedIds = m_settings.pinnedTools();
    const QSet<QString> pinnedSet(pinnedIds.cbegin(), pinnedIds.cend());

    m_catalogSections.reserve(m_sections.size());
    for (const auto& section : m_sections) {
        CatalogSection uiSection;
        uiSection.box = new QWidget(m_catalogWidget);
        auto* sectionLayout = new QVBoxLayout(uiSection.box);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        sectionLayout->setSpacing(10);

        uiSection.heading = ui::label({}, 12, ui::Tone::Primary, uiSection.box);
        uiSection.heading->setWordWrap(true);
        sectionLayout->addWidget(uiSection.heading);

        uiSection.rule = new QFrame(uiSection.box);
        uiSection.rule->setFixedHeight(1);
        uiSection.rule->hide();
        sectionLayout->addWidget(uiSection.rule);

        uiSection.grid = new QGridLayout;
        uiSection.grid->setContentsMargins(0, 0, 0, 0);
        uiSection.grid->setSpacing(12);
        sectionLayout->addLayout(uiSection.grid);

        uiSection.cards.reserve(section.tools.size());
        for (const auto& entry : section.tools) {
            auto* card = createCard(entry, pinnedSet.contains(entry.descriptor.id),
                                    QStringLiteral("homeCard_"), m_cardPool.get());
            card->hide();
            uiSection.cards.append(card);
            m_catalogCards.append(card);
        }

        uiSection.box->hide();
        m_catalogLayout->addWidget(uiSection.box);
        m_catalogSections.append(std::move(uiSection));
    }
}

void HomePage::updateCategoryPillSelection()
{
    for (auto* candidate : m_categoryButtons) {
        const bool active = candidate->property("categoryId").toString() == m_selectedCategory;
        candidate->setChecked(active);
        ui::styleSegmentedButton(candidate, active);
    }
}

void HomePage::rebuildCategoryPills()
{
    for (auto* btn : m_categoryButtons) {
        m_pillLayout->removeWidget(btn);
        btn->hide();
        btn->setParent(nullptr);
        btn->deleteLater();
    }
    m_categoryButtons.clear();

    auto makePill = [this](const QString& categoryId, const QString& labelText) {
        auto* btn = new ElaPushButton(m_pillContainer);
        btn->setObjectName(QStringLiteral("homeCategory_") + categoryId);
        btn->setProperty("categoryId", categoryId);
        btn->setCheckable(true);
        const bool selected = (m_selectedCategory == categoryId);
        btn->setChecked(selected);
        ui::setButtonText(btn, labelText);
        ui::styleSegmentedButton(btn, selected);
        connect(btn, &ElaPushButton::clicked, this, [this, categoryId] {
            if (m_selectedCategory == categoryId) {
                for (auto* candidate : m_categoryButtons) {
                    candidate->setChecked(candidate->property("categoryId").toString() == m_selectedCategory);
                }
                return;
            }
            m_selectedCategory = categoryId;
            updateCategoryPillSelection();
            rebuildQuickAccess();
            rebuildCatalog();
        });
        m_pillLayout->addWidget(btn);
        m_categoryButtons.append(btn);
    };

    makePill(QStringLiteral("all"), tr("All (%1)").arg(m_allTools.size()));
    for (const auto& section : m_sections) {
        makePill(section.group.id, QStringLiteral("%1 (%2)").arg(translatedGroup(section.group.name)).arg(section.tools.size()));
    }
}

void HomePage::rebuildQuickAccess()
{
    const QStringList pinnedIds = m_settings.pinnedTools();
    const QSet<QString> pinnedSet(pinnedIds.cbegin(), pinnedIds.cend());
    rebuildQuickAccess(pinnedIds, pinnedSet);
}

void HomePage::rebuildQuickAccess(const QStringList& pinnedIds, const QSet<QString>& pinnedSet)
{
    const bool showQuickAccess = m_searchEdit->text().trimmed().isEmpty() && m_selectedCategory == QLatin1String("all");
    if (!showQuickAccess) {
        syncQuickAccessGrid(m_pinnedGrid, m_pinnedCards, {}, QStringLiteral("homePinnedCard_"), pinnedSet);
        syncQuickAccessGrid(m_recentGrid, m_recentCards, {}, QStringLiteral("homeRecentCard_"), pinnedSet);
        m_pinnedSection->hide();
        m_recentSection->hide();
        return;
    }

    auto resolveEntries = [this](const QStringList& ids) {
        QList<HomeToolEntry> out;
        for (const auto& id : ids) {
            for (const auto& entry : m_allTools) {
                if (entry.descriptor.id == id) {
                    out.append(entry);
                    break;
                }
            }
        }
        return out;
    };

    const QList<HomeToolEntry> pinned = resolveEntries(pinnedIds);
    syncQuickAccessGrid(m_pinnedGrid, m_pinnedCards, pinned, QStringLiteral("homePinnedCard_"), pinnedSet);
    m_pinnedSection->setVisible(!pinned.isEmpty());

    const QList<HomeToolEntry> recent = resolveEntries(m_settings.recentTools());
    syncQuickAccessGrid(m_recentGrid, m_recentCards, recent, QStringLiteral("homeRecentCard_"), pinnedSet);
    m_recentSection->setVisible(!recent.isEmpty());
}

void HomePage::rebuildCatalog()
{
    m_firstVisibleToolId.clear();

    const QString query = m_searchEdit->text().trimmed();
    const int cols = std::max(1, m_columns);
    int visibleTotal = 0;

    const bool updatesWereEnabled = m_catalogWidget->updatesEnabled();
    m_catalogWidget->setUpdatesEnabled(false);
    for (int i = 0; i < m_sections.size(); ++i) {
        const auto& section = m_sections.at(i);
        auto& uiSection = m_catalogSections[i];

        QList<HomeToolCard*> visibleCards;
        if (m_selectedCategory == QLatin1String("all") || section.group.id == m_selectedCategory) {
            if (query.isEmpty()) {
                visibleCards = uiSection.cards;
            } else {
                const QString groupTr = translatedGroup(section.group.name);
                for (int j = 0; j < section.tools.size(); ++j) {
                    const auto& entry = section.tools.at(j);
                    const QString nameTr = translatedToolName(entry.descriptor.name);
                    const QString descTr = translatedToolDescription(entry.descriptor.description);
                    if (nameTr.contains(query, Qt::CaseInsensitive)
                        || entry.descriptor.name.contains(query, Qt::CaseInsensitive)
                        || descTr.contains(query, Qt::CaseInsensitive)
                        || entry.descriptor.description.contains(query, Qt::CaseInsensitive)
                        || groupTr.contains(query, Qt::CaseInsensitive)
                        || entry.groupName.contains(query, Qt::CaseInsensitive)
                        || entry.descriptor.id.contains(query, Qt::CaseInsensitive)) {
                        visibleCards.append(uiSection.cards.at(j));
                    }
                }
            }
        }

        if (visibleCards.isEmpty()) {
            if (!uiSection.lastVisible.isEmpty() || !uiSection.box->isHidden()) {
                while (QLayoutItem* item = uiSection.grid->takeAt(0)) delete item;
                for (auto* card : uiSection.cards) {
                    if (card->parentWidget() != m_cardPool.get()) {
                        card->hide();
                        card->setParent(m_cardPool.get());
                    }
                }
                uiSection.lastVisible.clear();
                uiSection.lastColumns = 0;
                uiSection.box->hide();
            }
            continue;
        }

        if (m_firstVisibleToolId.isEmpty()) m_firstVisibleToolId = visibleCards.first()->toolId();
        visibleTotal += visibleCards.size();

        const QString grpTitle = translatedGroup(section.group.name);
        if (m_layoutMode == QLatin1String("chapters")) {
            uiSection.heading->setText(QStringLiteral("%1 — %2  (%3)")
                .arg(i + 1, 2, 10, QLatin1Char('0'))
                .arg(grpTitle)
                .arg(visibleCards.size()));
            uiSection.heading->setFont(ui::headingFont(14, true));
            if (uiSection.rule) uiSection.rule->show();
        } else if (m_layoutMode == QLatin1String("matrix")) {
            uiSection.heading->setText(QStringLiteral("%1 // %2  [%3]")
                .arg(i + 1, 2, 10, QLatin1Char('0'))
                .arg(grpTitle.toUpper())
                .arg(visibleCards.size(), 2, 10, QLatin1Char('0')));
            uiSection.heading->setFont(ui::monoFont(10, true));
            if (uiSection.rule) uiSection.rule->show();
        } else if (m_layoutMode == QLatin1String("workbench")) {
            uiSection.heading->setText(QStringLiteral("%1  (%2)").arg(grpTitle.toUpper()).arg(visibleCards.size()));
            uiSection.heading->setFont(ui::monoFont(10, true));
            if (uiSection.rule) uiSection.rule->hide();
        } else {
            uiSection.heading->setText(QStringLiteral("%1 (%2)").arg(grpTitle).arg(visibleCards.size()));
            uiSection.heading->setFont(ui::headingFont(12, true));
            if (uiSection.rule) uiSection.rule->hide();
        }

        if (uiSection.lastVisible != visibleCards || uiSection.lastColumns != cols) {
            while (QLayoutItem* item = uiSection.grid->takeAt(0)) delete item;
            for (int col = 0; col < 6; ++col) uiSection.grid->setColumnStretch(col, col < cols ? 1 : 0);

            const QSet<HomeToolCard*> visibleSet(visibleCards.cbegin(), visibleCards.cend());
            for (auto* card : uiSection.cards) {
                if (!visibleSet.contains(card) && card->parentWidget() != m_cardPool.get()) {
                    card->hide();
                    card->setParent(m_cardPool.get());
                }
            }
            for (int idx = 0; idx < visibleCards.size(); ++idx) {
                auto* card = visibleCards.at(idx);
                uiSection.grid->addWidget(card, idx / cols, idx % cols);
                card->show();
            }
            uiSection.lastVisible = visibleCards;
            uiSection.lastColumns = cols;
        }
        uiSection.box->show();
    }
    m_catalogWidget->setUpdatesEnabled(updatesWereEnabled);

    m_catalogWidget->setVisible(visibleTotal > 0);
    m_emptyWidget->setVisible(visibleTotal == 0);
    m_lastVisibleCount = visibleTotal;
    updateSubtitle(visibleTotal);
}

void HomePage::updateViewButtons()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.textPrimary, 0.06);
    const int bw = std::max(1, m.borderWidth);
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    for (auto* btn : m_viewButtons) {
        const QString mode = btn->property("viewMode").toString();
        const bool active = (mode == m_layoutMode);
        btn->setChecked(active);
        const auto icon = static_cast<ElaIconType::IconName>(btn->property("viewIcon").toInt());
        btn->setIcon(ElaIcon::getInstance()->getElaIcon(icon, 13, active ? p.primaryText : p.textSecondary).pixmap(QSize(14, 14), dpr));
        btn->setIconSize(QSize(14, 14));
        btn->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: %2px solid %3; border-radius: %4px; }"
            "QToolButton:hover { background: %5; border-color: %6; }"
            "QToolButton:focus { border: 2px solid %6; }")
            .arg(active ? p.primary.name() : p.surfaceBg.name())
            .arg(bw)
            .arg(active ? p.primary.name() : p.border.name())
            .arg(m.radiusMd)
            .arg(active ? p.primaryHover.name() : hoverBg.name(), p.primary.name()));
    }
}

void HomePage::refreshThemeStyles()
{
    const auto p = ui::activePalette();
    m_headerChrome->refreshThemeStyles();
    for (const auto& sec : m_catalogSections) {
        if (sec.rule) {
            sec.rule->setStyleSheet(QStringLiteral("background: %1; border: none;").arg(p.border.name()));
        }
    }
    updateViewButtons();
    for (auto* btn : m_categoryButtons) ui::styleSegmentedButton(btn, btn->isChecked());
    for (auto* card : m_catalogCards) card->refreshTheme();
    for (auto* card : m_pinnedCards) card->refreshTheme();
    for (auto* card : m_recentCards) card->refreshTheme();
}

void HomePage::updateSubtitle(const int visibleCount)
{
    const bool filtered = !m_searchEdit->text().trimmed().isEmpty() || m_selectedCategory != QLatin1String("all");
    m_headerChrome->setSubtitleCounts(visibleCount, m_allTools.size(), m_sections.size(), filtered, m_compactViewport);
}

void HomePage::retranslate()
{
    m_headerChrome->retranslate();
    m_searchEdit->setPlaceholderText(tr("Search tools by name, category, or function…"));
    m_pinnedHeading->setText(tr("Pinned"));
    m_recentHeading->setText(tr("Recently Used"));
    m_emptyLabel->setText(tr("No matching tools found."));
    ui::setButtonText(m_clearFiltersBtn, tr("Clear filters"));

    for (auto* btn : m_viewButtons) {
        const QString mode = btn->property("viewMode").toString();
        QString tip;
        if (mode == QLatin1String("cards")) tip = tr("Cards view");
        else if (mode == QLatin1String("workbench")) tip = tr("Workbench view");
        else if (mode == QLatin1String("chapters")) tip = tr("Chapters view");
        else if (mode == QLatin1String("matrix")) tip = tr("Numbered matrix view");
        else if (mode == QLatin1String("bento")) tip = tr("Bento dashboard view");
        else if (mode == QLatin1String("list")) tip = tr("Compact list view");
        btn->setToolTip(tip);
        btn->setAccessibleName(tip);
    }
    updateViewButtons();

    for (auto* card : m_catalogCards) card->retranslate();
    for (auto* card : m_pinnedCards) card->retranslate();
    for (auto* card : m_recentCards) card->retranslate();
    rebuildCategoryPills();
    rebuildQuickAccess();
    rebuildCatalog();
}

void HomePage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) retranslate();
}

bool HomePage::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_scroll->viewport() && event->type() == QEvent::Resize) {
        const auto* resizeEvent = static_cast<QResizeEvent*>(event);
        const int w = resizeEvent->size().width();
        updateResponsiveLayout(w);
        const int nextCols = columnCountForWidth(w);
        if (nextCols != m_columns) {
            m_columns = nextCols;
            rebuildQuickAccess();
            rebuildCatalog();
        }
    }
    return QWidget::eventFilter(watched, event);
}
