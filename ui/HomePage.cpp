#include "HomePage.h"

#include "UiTheme.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"

#include <ElaFlowLayout.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QCoreApplication>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {

void clearGridLayout(QGridLayout* grid)
{
    if (!grid) return;
    while (QLayoutItem* item = grid->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }
    for (int col = 0; col < 6; ++col) grid->setColumnStretch(col, 0);
}

void clearBoxLayout(QVBoxLayout* layout)
{
    if (!layout) return;
    while (QLayoutItem* item = layout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->hide();
            widget->setParent(nullptr);
            widget->deleteLater();
        }
        delete item;
    }
}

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
    return description.isEmpty() ? QString() : QCoreApplication::translate("ToolDescriptions", description.toUtf8().constData());
}

QColor themeColor(const ElaThemeType::ThemeColor role)
{
    return eTheme->getThemeColor(eTheme->getThemeMode(), role);
}

}  // namespace

class HomePage::ToolCard : public QFrame {
public:
    ToolCard(const ToolEntry& entry, const bool pinned, const QString& objectNamePrefix, QWidget* parent = nullptr)
        : QFrame(parent), m_entry(entry), m_pinned(pinned)
    {
        setObjectName(objectNamePrefix + entry.descriptor.id);
        setProperty("cardKind", QStringLiteral("homeToolCard"));
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setMinimumWidth(0);

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(14, 14, 14, 14);
        layout->setSpacing(8);

        auto* header = new QHBoxLayout;
        header->setSpacing(10);

        m_iconBadge = new QLabel(this);
        m_iconBadge->setFixedSize(34, 34);
        m_iconBadge->setAlignment(Qt::AlignCenter);
        m_iconBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
        header->addWidget(m_iconBadge, 0, Qt::AlignTop);

        m_titleLabel = new QLabel(this);
        m_titleLabel->setTextFormat(Qt::PlainText);
        m_titleLabel->setWordWrap(true);
        m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        QFont titleFont = m_titleLabel->font();
        titleFont.setPointSize(11);
        titleFont.setBold(true);
        m_titleLabel->setFont(titleFont);
        header->addWidget(m_titleLabel, 1, Qt::AlignVCenter);

        m_pinButton = new QToolButton(this);
        if (objectNamePrefix == QLatin1String("homeCard_")) {
            m_pinButton->setObjectName(QStringLiteral("homePin_") + entry.descriptor.id);
        }
        m_pinButton->setFixedSize(26, 26);
        m_pinButton->setAutoRaise(true);
        m_pinButton->setCursor(Qt::PointingHandCursor);
        header->addWidget(m_pinButton, 0, Qt::AlignTop);

        layout->addLayout(header);

        m_descLabel = ui::label({}, 9, ui::Tone::Secondary, this);
        m_descLabel->setTextFormat(Qt::PlainText);
        m_descLabel->setWordWrap(true);
        m_descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(m_descLabel);
        layout->addStretch(1);

        retranslate();
        refreshTheme();
    }

    QToolButton* pinButton() const { return m_pinButton; }
    const QString& toolId() const { return m_entry.descriptor.id; }

    void setPinned(const bool pinned)
    {
        if (m_pinned == pinned) return;
        m_pinned = pinned;
        updatePinVisuals();
    }

    void retranslate()
    {
        m_titleLabel->setText(translatedToolName(m_entry.descriptor.name));
        const QString desc = translatedToolDescription(m_entry.descriptor.description);
        m_descLabel->setText(desc);
        m_descLabel->setVisible(!desc.isEmpty());
        updatePinVisuals();
    }

    void refreshTheme()
    {
        const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
        const QColor bg = themeColor(ElaThemeType::PopupBase);
        const QColor hoverBg = isDark ? QColor(0x33, 0x33, 0x3A) : QColor(0xF9, 0xFA, 0xFC);
        const QColor border = themeColor(ElaThemeType::BasicBorder);
        const QColor accent = themeColor(ElaThemeType::PrimaryNormal);
        const QColor textPrimary = themeColor(ElaThemeType::BasicText);
        const QColor badgeBg = isDark ? QColor(accent.red(), accent.green(), accent.blue(), 38)
                                      : QColor(accent.red(), accent.green(), accent.blue(), 24);

        setStyleSheet(QStringLiteral(
            "QFrame[cardKind=\"homeToolCard\"] { background: %1; border: 1px solid %2; border-radius: 8px; }"
            "QFrame[cardKind=\"homeToolCard\"]:hover { background: %3; border: 1px solid %4; }")
            .arg(bg.name(), border.name(), hoverBg.name(), accent.name()));

        m_iconBadge->setStyleSheet(QStringLiteral("background: rgba(%1, %2, %3, %4); border: none; border-radius: 8px;")
            .arg(badgeBg.red()).arg(badgeBg.green()).arg(badgeBg.blue()).arg(badgeBg.alpha()));
        const auto iconName = m_entry.descriptor.icon == ElaIconType::None ? ElaIconType::Grid2 : m_entry.descriptor.icon;
        m_iconBadge->setPixmap(ElaIcon::getInstance()->getElaIcon(iconName, 16, accent).pixmap(18, 18));

        m_titleLabel->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(textPrimary.name()));
        ui::setTone(m_descLabel, ui::Tone::Secondary);
        m_descLabel->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
        updatePinVisuals();
    }

    std::function<void()> onActivated;

protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton) m_pressed = true;
        QFrame::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        const bool trigger = m_pressed && event->button() == Qt::LeftButton && rect().contains(event->pos());
        m_pressed = false;
        if (trigger && onActivated) onActivated();
        QFrame::mouseReleaseEvent(event);
    }

private:
    void updatePinVisuals()
    {
        const QColor pinColor = m_pinned ? themeColor(ElaThemeType::PrimaryNormal) : themeColor(ElaThemeType::BasicDetailsText);
        m_pinButton->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::Thumbtack, 13, pinColor));
        m_pinButton->setIconSize(QSize(14, 14));
        m_pinButton->setToolTip(m_pinned ? HomePage::tr("Unpin") : HomePage::tr("Pin to top"));
        m_pinButton->setStyleSheet(m_pinned
            ? QStringLiteral("QToolButton { background: rgba(%1, %2, %3, 36); border: none; border-radius: 6px; }"
                             "QToolButton:hover { background: rgba(%1, %2, %3, 56); }")
                  .arg(pinColor.red()).arg(pinColor.green()).arg(pinColor.blue())
            : QStringLiteral("QToolButton { background: transparent; border: none; border-radius: 6px; }"
                             "QToolButton:hover { background: rgba(128, 128, 128, 36); }"));
    }

    ToolEntry m_entry;
    bool m_pinned = false;
    bool m_pressed = false;
    QLabel* m_iconBadge = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_descLabel = nullptr;
    QToolButton* m_pinButton = nullptr;
};

HomePage::HomePage(AppSettings& settings, const ToolRegistry& tools, const NavigationManager& navigationConfig, QWidget* parent)
    : QWidget(parent), m_settings(settings)
{
    setObjectName(QStringLiteral("homePage"));

    for (const auto& section : navigationConfig.sections(tools)) {
        SectionData data;
        data.group = section.group;
        for (const auto& item : section.items) {
            if (!item.visible) continue;
            const auto tool = tools.findTool(item.toolId);
            if (!tool) continue;
            ToolEntry entry{.descriptor = *tool, .groupId = section.group.id, .groupName = section.group.name};
            data.tools.append(entry);
            m_allTools.append(entry);
        }
        if (!data.tools.isEmpty()) m_sections.append(std::move(data));
    }

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    m_scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(m_scroll);
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    outer->addWidget(m_scroll);

    m_content = new QWidget(m_scroll);
    m_content->setAutoFillBackground(false);
    m_scroll->viewport()->setAutoFillBackground(false);
    m_scroll->setWidget(m_content);
    m_scroll->viewport()->installEventFilter(this);

    auto* layout = new QVBoxLayout(m_content);
    layout->setContentsMargins(28, 24, 28, 28);
    layout->setSpacing(16);

    m_titleLabel = ui::label({}, 20, ui::Tone::Primary, m_content);
    m_titleLabel->setWordWrap(true);
    layout->addWidget(m_titleLabel);

    m_subtitleLabel = ui::label({}, 10, ui::Tone::Secondary, m_content);
    m_subtitleLabel->setWordWrap(true);
    layout->addWidget(m_subtitleLabel);

    m_searchEdit = new ElaLineEdit(m_content);
    m_searchEdit->setObjectName(QStringLiteral("homeSearchEdit"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setFixedHeight(38);
    layout->addWidget(m_searchEdit);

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
        m_searchEdit->clear();
        m_selectedCategory = QStringLiteral("all");
        rebuildCategoryPills();
        rebuildQuickAccess();
        rebuildCatalog();
    });
    connect(&m_settings, &AppSettings::recentToolsChanged, this, &HomePage::rebuildQuickAccess);
    connect(&m_settings, &AppSettings::pinnedToolsChanged, this, [this] {
        rebuildQuickAccess();
        for (auto* frame : findChildren<QFrame*>()) {
            if (auto* card = dynamic_cast<ToolCard*>(frame)) {
                card->setPinned(m_settings.isToolPinned(card->toolId()));
            }
        }
    });
    connect(eTheme, &ElaTheme::themeModeChanged, this, &HomePage::refreshThemeStyles);

    m_columns = columnCountForWidth(m_scroll->viewport()->width());
    rebuildCategoryPills();
    retranslate();
}

int HomePage::columnCountForWidth(const int width) const
{
    if (width >= 1160) return 4;
    if (width >= 820) return 3;
    if (width >= 520) return 2;
    return 1;
}

QList<HomePage::ToolEntry> HomePage::matchingTools(const SectionData& section, const QString& query) const
{
    QList<ToolEntry> out;
    if (query.isEmpty()) {
        return section.tools;
    }
    const QString groupTr = translatedGroup(section.group.name);
    for (const auto& entry : section.tools) {
        const QString nameTr = translatedToolName(entry.descriptor.name);
        const QString descTr = translatedToolDescription(entry.descriptor.description);
        if (nameTr.contains(query, Qt::CaseInsensitive)
            || entry.descriptor.name.contains(query, Qt::CaseInsensitive)
            || descTr.contains(query, Qt::CaseInsensitive)
            || entry.descriptor.description.contains(query, Qt::CaseInsensitive)
            || groupTr.contains(query, Qt::CaseInsensitive)
            || entry.groupName.contains(query, Qt::CaseInsensitive)
            || entry.descriptor.id.contains(query, Qt::CaseInsensitive)) {
            out.append(entry);
        }
    }
    return out;
}

HomePage::ToolCard* HomePage::createCard(const ToolEntry& entry, const QString& objectNamePrefix)
{
    auto* card = new ToolCard(entry, m_settings.isToolPinned(entry.descriptor.id), objectNamePrefix, m_content);
    const QString id = entry.descriptor.id;
    card->onActivated = [this, id] { emit toolSelected(id); };
    connect(card->pinButton(), &QToolButton::clicked, this, [this, id] { m_settings.toggleToolPinned(id); });
    return card;
}

void HomePage::populateGrid(QGridLayout* grid, const QList<ToolEntry>& entries, const QString& prefix)
{
    clearGridLayout(grid);
    const int cols = std::max(1, m_columns);
    for (int col = 0; col < cols; ++col) grid->setColumnStretch(col, 1);
    for (int idx = 0; idx < entries.size(); ++idx) {
        grid->addWidget(createCard(entries.at(idx), prefix), idx / cols, idx % cols);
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
            for (auto* candidate : m_categoryButtons) {
                const bool active = candidate->property("categoryId").toString() == m_selectedCategory;
                candidate->setChecked(active);
                ui::styleSegmentedButton(candidate, active);
            }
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
    const bool showQuickAccess = m_searchEdit->text().trimmed().isEmpty() && m_selectedCategory == QLatin1String("all");
    if (!showQuickAccess) {
        clearGridLayout(m_pinnedGrid);
        clearGridLayout(m_recentGrid);
        m_pinnedSection->hide();
        m_recentSection->hide();
        return;
    }

    auto resolveEntries = [this](const QStringList& ids) {
        QList<ToolEntry> out;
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

    const QList<ToolEntry> pinned = resolveEntries(m_settings.pinnedTools());
    if (pinned.isEmpty()) {
        clearGridLayout(m_pinnedGrid);
        m_pinnedSection->hide();
    } else {
        populateGrid(m_pinnedGrid, pinned, QStringLiteral("homePinnedCard_"));
        m_pinnedSection->show();
    }

    const QList<ToolEntry> recent = resolveEntries(m_settings.recentTools());
    if (recent.isEmpty()) {
        clearGridLayout(m_recentGrid);
        m_recentSection->hide();
    } else {
        populateGrid(m_recentGrid, recent, QStringLiteral("homeRecentCard_"));
        m_recentSection->show();
    }
}

void HomePage::rebuildCatalog()
{
    clearBoxLayout(m_catalogLayout);
    m_firstVisibleToolId.clear();

    const QString query = m_searchEdit->text().trimmed();
    int visibleTotal = 0;

    for (const auto& section : m_sections) {
        if (m_selectedCategory != QLatin1String("all") && section.group.id != m_selectedCategory) continue;
        const QList<ToolEntry> matches = matchingTools(section, query);
        if (matches.isEmpty()) continue;

        if (m_firstVisibleToolId.isEmpty()) m_firstVisibleToolId = matches.first().descriptor.id;
        visibleTotal += matches.size();

        auto* sectionBox = new QWidget(m_catalogWidget);
        auto* sectionLayout = new QVBoxLayout(sectionBox);
        sectionLayout->setContentsMargins(0, 0, 0, 0);
        sectionLayout->setSpacing(10);

        auto* heading = ui::label(
            QStringLiteral("%1 (%2)").arg(translatedGroup(section.group.name)).arg(matches.size()),
            12, ui::Tone::Primary, sectionBox);
        heading->setWordWrap(true);
        sectionLayout->addWidget(heading);

        auto* grid = new QGridLayout;
        grid->setContentsMargins(0, 0, 0, 0);
        grid->setSpacing(12);
        populateGrid(grid, matches, QStringLiteral("homeCard_"));
        sectionLayout->addLayout(grid);

        m_catalogLayout->addWidget(sectionBox);
    }

    m_catalogWidget->setVisible(visibleTotal > 0);
    m_emptyWidget->setVisible(visibleTotal == 0);
    updateSubtitle(visibleTotal);
}

void HomePage::refreshThemeStyles()
{
    for (auto* btn : m_categoryButtons) {
        ui::styleSegmentedButton(btn, btn->isChecked());
    }
    for (auto* frame : findChildren<QFrame*>()) {
        if (auto* card = dynamic_cast<ToolCard*>(frame)) {
            card->refreshTheme();
        }
    }
}

void HomePage::updateSubtitle(const int visibleCount)
{
    const int total = m_allTools.size();
    const bool filtered = !m_searchEdit->text().trimmed().isEmpty() || m_selectedCategory != QLatin1String("all");
    m_subtitleLabel->setText(filtered
        ? tr("Showing %1 of %2 tools").arg(visibleCount).arg(total)
        : tr("Search, filter, and launch all %1 local tools.").arg(total));
}

void HomePage::retranslate()
{
    m_titleLabel->setText(tr("Toolbox"));
    m_searchEdit->setPlaceholderText(tr("Search tools by name, category, or function…"));
    m_pinnedHeading->setText(tr("Pinned"));
    m_recentHeading->setText(tr("Recently Used"));
    m_emptyLabel->setText(tr("No matching tools found."));
    ui::setButtonText(m_clearFiltersBtn, tr("Clear filters"));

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
        const int nextCols = columnCountForWidth(resizeEvent->size().width());
        if (nextCols != m_columns) {
            m_columns = nextCols;
            rebuildQuickAccess();
            rebuildCatalog();
        }
    }
    return QWidget::eventFilter(watched, event);
}
