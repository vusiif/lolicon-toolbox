#include "HomePage.h"

#include "UiTheme.h"
#include "services/AppSettings.h"
#include "theme/ThemeColorMath.h"
#include "tool/ToolRegistry.h"

#include <ElaFlowLayout.h>
#include <ElaIcon.h>
#include <ElaLineEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QSignalBlocker>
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
    ToolCard(const ToolEntry& entry, const bool pinned, const QString& objectNamePrefix,
             const QString& viewMode, QWidget* parent = nullptr)
        : QFrame(parent), m_entry(entry), m_pinned(pinned), m_viewMode(viewMode)
    {
        setObjectName(objectNamePrefix + entry.descriptor.id);
        setProperty("cardKind", QStringLiteral("homeToolCard"));
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setMinimumWidth(0);

        m_layout = new QVBoxLayout(this);
        m_layout->setContentsMargins(14, 14, 14, 14);
        m_layout->setSpacing(8);

        auto* header = new QHBoxLayout;
        header->setSpacing(10);

        m_iconBadge = new QLabel(this);
        m_iconBadge->setFixedSize(34, 34);
        m_iconBadge->setAlignment(Qt::AlignCenter);
        m_iconBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
        header->addWidget(m_iconBadge, 0, Qt::AlignTop);

        m_indexBadge = new QLabel(this);
        m_indexBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_indexBadge->setAlignment(Qt::AlignCenter);
        m_indexBadge->setFont(ui::monoFont(8, true));
        m_indexBadge->setText(QStringLiteral("%1").arg(m_entry.globalIndex, 2, 10, QLatin1Char('0')));
        m_indexBadge->setFixedHeight(22);
        header->addWidget(m_indexBadge, 0, Qt::AlignVCenter);

        m_titleLabel = new QLabel(this);
        m_titleLabel->setTextFormat(Qt::PlainText);
        m_titleLabel->setWordWrap(true);
        m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        header->addWidget(m_titleLabel, 1, Qt::AlignVCenter);

        m_pinButton = new QToolButton(this);
        if (objectNamePrefix == QLatin1String("homeCard_")) {
            m_pinButton->setObjectName(QStringLiteral("homePin_") + entry.descriptor.id);
        }
        m_pinButton->setFixedSize(26, 26);
        m_pinButton->setAutoRaise(true);
        m_pinButton->setCursor(Qt::PointingHandCursor);
        header->addWidget(m_pinButton, 0, Qt::AlignTop);

        m_layout->addLayout(header);

        m_descLabel = ui::label({}, 9, ui::Tone::Secondary, this);
        m_descLabel->setTextFormat(Qt::PlainText);
        m_descLabel->setWordWrap(true);
        m_descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_layout->addWidget(m_descLabel);
        m_layout->addStretch(1);

        retranslate();
        applyViewModeLayout();
        refreshTheme();
    }

    QToolButton* pinButton() const { return m_pinButton; }
    const QString& toolId() const { return m_entry.descriptor.id; }

    void setViewMode(const QString& mode)
    {
        if (m_viewMode == mode) return;
        m_viewMode = mode;
        applyViewModeLayout();
        refreshTheme();
    }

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
        const auto p = ui::activePalette();
        const auto m = ui::activeMetrics();
        const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
        const bool isMatrix = (m_viewMode == QLatin1String("matrix"));
        const bool isChapters = (m_viewMode == QLatin1String("chapters"));
        const bool isWorkbench = (m_viewMode == QLatin1String("workbench"));
        const bool isBento = (m_viewMode == QLatin1String("bento"));

        const QColor bg = p.surfaceBg;
        const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.textPrimary, isDark ? 0.06 : 0.03);
        const QColor border = isMatrix ? p.borderStrong : p.border;
        const QColor accent = p.primary;
        const QColor textPrimary = p.textPrimary;
        const QColor badgeBg = isDark ? QColor(accent.red(), accent.green(), accent.blue(), 38)
                                      : QColor(accent.red(), accent.green(), accent.blue(), 24);
        const int bw = std::max(1, m.borderWidth);
        const int radius = isMatrix ? std::min(m.radiusSm, 2)
            : (isBento ? std::max(12, m.radiusLg)
            : (isWorkbench ? std::min(m.radiusMd, 5) : m.radiusLg));
        const int iconRadius = isMatrix ? std::min(m.radiusSm, 2)
            : (isBento ? std::max(9, m.radiusMd) : m.radiusMd);

        if (isChapters) {
            setStyleSheet(QStringLiteral(
                "QFrame[cardKind=\"homeToolCard\"] { background: %1; border: %5px solid %2; "
                "border-left: 3px solid %6; border-radius: %7px; }"
                "QFrame[cardKind=\"homeToolCard\"]:hover { background: %3; border: %5px solid %4; border-left: 3px solid %4; }")
                .arg(bg.name(), border.name(), hoverBg.name(), accent.name())
                .arg(bw)
                .arg(p.borderStrong.name())
                .arg(radius));
        } else {
            setStyleSheet(QStringLiteral(
                "QFrame[cardKind=\"homeToolCard\"] { background: %1; border: %5px solid %2; border-radius: %6px; }"
                "QFrame[cardKind=\"homeToolCard\"]:hover { background: %3; border: %5px solid %4; }")
                .arg(bg.name(), border.name(), hoverBg.name(), accent.name())
                .arg(bw)
                .arg(radius));
        }

        m_iconBadge->setStyleSheet(QStringLiteral("background: rgba(%1, %2, %3, %4); border: none; border-radius: %5px;")
            .arg(badgeBg.red()).arg(badgeBg.green()).arg(badgeBg.blue()).arg(badgeBg.alpha()).arg(iconRadius));
        const auto iconName = m_entry.descriptor.icon == ElaIconType::None ? ElaIconType::Grid2 : m_entry.descriptor.icon;
        const int iconPx = (m_viewMode == QLatin1String("list") || isWorkbench) ? 14 : 16;
        m_iconBadge->setPixmap(ElaIcon::getInstance()->getElaIcon(iconName, iconPx, accent).pixmap(iconPx + 2, iconPx + 2));

        if (isMatrix) {
            m_indexBadge->setText(QStringLiteral("%1").arg(m_entry.globalIndex, 2, 10, QLatin1Char('0')));
            m_indexBadge->setStyleSheet(QStringLiteral(
                "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 5px;")
                .arg(p.primaryTint.name(), p.primaryTintText.name())
                .arg(bw)
                .arg(p.primary.name())
                .arg(std::min(m.radiusSm, 2)));
        } else if (isWorkbench) {
            m_indexBadge->setText(QStringLiteral("#%1").arg(m_entry.globalIndex, 2, 10, QLatin1Char('0')));
            m_indexBadge->setStyleSheet(QStringLiteral(
                "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 4px;")
                .arg(p.wellBg.name(), p.textMuted.name())
                .arg(bw)
                .arg(p.border.name())
                .arg(std::min(m.radiusSm, 3)));
        }

        if (isChapters) {
            m_titleLabel->setFont(ui::headingFont(11, true));
        } else if (isWorkbench) {
            m_titleLabel->setFont(ui::monoFont(10, true));
        } else {
            QFont tf = qApp ? qApp->font() : QFont();
            tf.setPointSize(isBento ? 11 : 10);
            tf.setBold(true);
            m_titleLabel->setFont(tf);
        }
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
        QFrame::mouseReleaseEvent(event);
        if (trigger && onActivated) {
            const auto callback = onActivated;
            const QPointer<ToolCard> guard(this);
            callback();
            Q_UNUSED(guard);
        }
    }

private:
    void applyViewModeLayout()
    {
        const bool isList = (m_viewMode == QLatin1String("list"));
        const bool isMatrix = (m_viewMode == QLatin1String("matrix"));
        const bool isChapters = (m_viewMode == QLatin1String("chapters"));
        const bool isWorkbench = (m_viewMode == QLatin1String("workbench"));
        const bool isBento = (m_viewMode == QLatin1String("bento"));

        if (isList) {
            m_layout->setContentsMargins(12, 8, 12, 8);
            m_layout->setSpacing(3);
            m_iconBadge->setFixedSize(26, 26);
        } else if (isWorkbench) {
            m_layout->setContentsMargins(11, 10, 11, 10);
            m_layout->setSpacing(5);
            m_iconBadge->setFixedSize(28, 28);
        } else if (isChapters) {
            m_layout->setContentsMargins(18, 16, 18, 16);
            m_layout->setSpacing(9);
            m_iconBadge->setFixedSize(34, 34);
        } else if (isBento) {
            m_layout->setContentsMargins(16, 16, 16, 16);
            m_layout->setSpacing(9);
            m_iconBadge->setFixedSize(36, 36);
        } else if (isMatrix) {
            m_layout->setContentsMargins(11, 11, 11, 11);
            m_layout->setSpacing(6);
            m_iconBadge->setFixedSize(28, 28);
        } else {
            m_layout->setContentsMargins(14, 14, 14, 14);
            m_layout->setSpacing(8);
            m_iconBadge->setFixedSize(34, 34);
        }
        m_indexBadge->setVisible((isMatrix || isWorkbench) && m_entry.globalIndex > 0);
    }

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
    QString m_viewMode = QStringLiteral("cards");
    QVBoxLayout* m_layout = nullptr;
    QLabel* m_iconBadge = nullptr;
    QLabel* m_indexBadge = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_descLabel = nullptr;
    QToolButton* m_pinButton = nullptr;
};

HomePage::HomePage(AppSettings& settings, const ToolRegistry& tools, const NavigationManager& navigationConfig, QWidget* parent)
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
            ToolEntry entry{.descriptor = *tool, .groupId = section.group.id, .groupName = section.group.name, .globalIndex = globalIdx++};
            data.tools.append(entry);
            m_allTools.append(entry);
        }
        if (!data.tools.isEmpty()) m_sections.append(std::move(data));
    }

    auto [scroll, content, layout] = ui::makeToolPageScroll(this, {28, 24, 28, 28}, 16);
    m_scroll = scroll;
    m_content = content;
    m_contentLayout = layout;
    m_scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_scroll->viewport()->installEventFilter(this);

    // 1. Bento Hero Banner (shown in "bento" home layout)
    m_bentoHero = new QFrame(m_content);
    m_bentoHero->setObjectName(QStringLiteral("homeBentoHero"));
    auto* heroOuter = new QVBoxLayout(m_bentoHero);
    heroOuter->setContentsMargins(20, 18, 20, 18);
    heroOuter->setSpacing(12);

    auto* heroTop = new QHBoxLayout;
    heroTop->setSpacing(14);
    m_heroIcon = new QLabel(m_bentoHero);
    m_heroIcon->setFixedSize(44, 44);
    m_heroIcon->setAlignment(Qt::AlignCenter);
    heroTop->addWidget(m_heroIcon, 0, Qt::AlignVCenter);

    auto* heroTextCol = new QVBoxLayout;
    heroTextCol->setSpacing(3);
    m_heroTitle = new QLabel(m_bentoHero);
    m_heroTitle->setWordWrap(true);
    m_heroSubtitle = new QLabel(m_bentoHero);
    m_heroSubtitle->setWordWrap(true);
    heroTextCol->addWidget(m_heroTitle);
    heroTextCol->addWidget(m_heroSubtitle);
    heroTop->addLayout(heroTextCol, 1);

    m_heroBadge = new QLabel(m_bentoHero);
    m_heroBadge->setFont(ui::monoFont(8, true));
    m_heroBadge->setFixedHeight(24);
    m_heroBadge->setAlignment(Qt::AlignCenter);
    heroTop->addWidget(m_heroBadge, 0, Qt::AlignTop);
    heroOuter->addLayout(heroTop);

    auto* heroActionHost = new QWidget(m_bentoHero);
    heroActionHost->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* heroActions = new ElaFlowLayout(heroActionHost, 0, 8, 8);
    heroActions->setContentsMargins(0, 0, 0, 0);
    m_heroCmdBtn = new QPushButton(heroActionHost);
    m_heroCmdBtn->setObjectName(QStringLiteral("homeHeroCmdBtn"));
    m_heroCmdBtn->setFixedHeight(30);
    m_heroCmdBtn->setCursor(Qt::PointingHandCursor);
    connect(m_heroCmdBtn, &QPushButton::clicked, this, &HomePage::commandPaletteRequested);
    m_heroStudioBtn = new QPushButton(heroActionHost);
    m_heroStudioBtn->setObjectName(QStringLiteral("homeHeroStudioBtn"));
    m_heroStudioBtn->setFixedHeight(30);
    m_heroStudioBtn->setCursor(Qt::PointingHandCursor);
    connect(m_heroStudioBtn, &QPushButton::clicked, this, &HomePage::openThemeStudioRequested);
    heroActions->addWidget(m_heroCmdBtn);
    heroActions->addWidget(m_heroStudioBtn);
    heroOuter->addWidget(heroActionHost);
    m_bentoHero->hide();
    layout->addWidget(m_bentoHero);

    // 2. Workbench Telemetry Strip (shown in "workbench" home layout)
    m_workbenchStrip = new QFrame(m_content);
    m_workbenchStrip->setObjectName(QStringLiteral("homeWorkbenchStrip"));
    auto* wbRow = new QHBoxLayout(m_workbenchStrip);
    wbRow->setContentsMargins(12, 8, 12, 8);
    wbRow->setSpacing(10);
    m_wbDot = new QLabel(QStringLiteral("●"), m_workbenchStrip);
    m_wbDot->setFont(ui::monoFont(9, true));
    wbRow->addWidget(m_wbDot, 0);
    m_wbTitle = new QLabel(m_workbenchStrip);
    m_wbTitle->setFont(ui::monoFont(9, true));
    wbRow->addWidget(m_wbTitle, 0);
    m_wbStats = new QLabel(m_workbenchStrip);
    m_wbStats->setFont(ui::monoFont(8, false));
    m_wbStats->setWordWrap(true);
    wbRow->addWidget(m_wbStats, 1);
    m_wbCmdBtn = new QPushButton(m_workbenchStrip);
    m_wbCmdBtn->setObjectName(QStringLiteral("homeWbCmdBtn"));
    m_wbCmdBtn->setFont(ui::monoFont(8, true));
    m_wbCmdBtn->setFixedHeight(24);
    m_wbCmdBtn->setCursor(Qt::PointingHandCursor);
    connect(m_wbCmdBtn, &QPushButton::clicked, this, &HomePage::commandPaletteRequested);
    wbRow->addWidget(m_wbCmdBtn, 0);
    m_workbenchStrip->hide();
    layout->addWidget(m_workbenchStrip);

    // 3. Standard / Editorial Masthead Title + Subtitle
    m_titleLabel = ui::label({}, 20, ui::Tone::Primary, m_content);
    m_titleLabel->setWordWrap(true);
    layout->addWidget(m_titleLabel);

    m_subtitleLabel = ui::label({}, 10, ui::Tone::Secondary, m_content);
    m_subtitleLabel->setWordWrap(true);
    layout->addWidget(m_subtitleLabel);

    m_editorialRule = new QFrame(m_content);
    m_editorialRule->setFixedHeight(1);
    m_editorialRule->hide();
    layout->addWidget(m_editorialRule);

    auto* searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(0, 0, 0, 0);
    searchRow->setSpacing(6);

    m_searchEdit = new ElaLineEdit(m_content);
    m_searchEdit->setObjectName(QStringLiteral("homeSearchEdit"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setFixedHeight(38);
    searchRow->addWidget(m_searchEdit, 1);

    auto makeViewBtn = [this](const QString& mode, const QString& objName, ElaIconType::IconName icon) {
        auto* btn = new QToolButton(m_content);
        btn->setObjectName(objName);
        btn->setProperty("viewMode", mode);
        btn->setProperty("viewIcon", static_cast<int>(icon));
        btn->setCheckable(true);
        btn->setFixedSize(32, 32);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QToolButton::clicked, this, [this, mode] { setLayoutMode(mode); });
        m_viewButtons.append(btn);
        return btn;
    };
    searchRow->addWidget(makeViewBtn(QStringLiteral("cards"), QStringLiteral("homeViewCards"), ElaIconType::Grid2));
    searchRow->addWidget(makeViewBtn(QStringLiteral("workbench"), QStringLiteral("homeViewWorkbench"), ElaIconType::Terminal));
    searchRow->addWidget(makeViewBtn(QStringLiteral("chapters"), QStringLiteral("homeViewChapters"), ElaIconType::BookOpen));
    searchRow->addWidget(makeViewBtn(QStringLiteral("matrix"), QStringLiteral("homeViewMatrix"), ElaIconType::TableCells));
    searchRow->addWidget(makeViewBtn(QStringLiteral("bento"), QStringLiteral("homeViewBento"), ElaIconType::WindowRestore));
    searchRow->addWidget(makeViewBtn(QStringLiteral("list"), QStringLiteral("homeViewList"), ElaIconType::List));
    layout->addLayout(searchRow);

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
    connect(eTheme, &ElaTheme::themeModeChanged, this, &HomePage::refreshThemeStyles);
    ui::onThemeChanged(this, [this] { refreshThemeStyles(); });

    m_columns = columnCountForWidth(m_scroll->viewport()->width());
    initCatalogSections();
    updateModeHeaderChrome();
    retranslate();
    refreshThemeStyles();
}

HomePage::~HomePage() = default;

void HomePage::reloadNavigation(const ToolRegistry& tools, const NavigationManager& navigationConfig)
{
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
            ToolEntry entry{.descriptor = *tool, .groupId = section.group.id, .groupName = section.group.name, .globalIndex = globalIdx++};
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
    updateModeHeaderChrome();
    updateContentMarginsForMode();
    if (!changed) return;

    for (auto* card : m_catalogCards) {
        card->setViewMode(m_layoutMode);
    }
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

void HomePage::updateContentMarginsForMode()
{
    if (!m_contentLayout || !m_scroll) return;
    const int vpW = m_scroll->viewport()->width();
    if (m_layoutMode == QLatin1String("chapters")) {
        // Editorial reading measure: center content cleanly up to ~1040px on wide screens.
        const int maxMeasure = 1040;
        const int side = (vpW > maxMeasure + 56) ? (vpW - maxMeasure) / 2 : (vpW < 680 ? 18 : 32);
        m_contentLayout->setContentsMargins(side, 24, side, 32);
        m_contentLayout->setSpacing(18);
    } else if (m_layoutMode == QLatin1String("workbench")) {
        m_contentLayout->setContentsMargins(20, 16, 20, 20);
        m_contentLayout->setSpacing(12);
    } else if (m_layoutMode == QLatin1String("bento")) {
        m_contentLayout->setContentsMargins(26, 20, 26, 28);
        m_contentLayout->setSpacing(16);
    } else {
        m_contentLayout->setContentsMargins(28, 24, 28, 28);
        m_contentLayout->setSpacing(16);
    }
}

void HomePage::updateModeHeaderChrome()
{
    const bool isBento = (m_layoutMode == QLatin1String("bento"));
    const bool isWorkbench = (m_layoutMode == QLatin1String("workbench"));
    const bool isChapters = (m_layoutMode == QLatin1String("chapters"));

    if (m_bentoHero) m_bentoHero->setVisible(isBento);
    if (m_workbenchStrip) m_workbenchStrip->setVisible(isWorkbench);
    if (m_titleLabel) m_titleLabel->setVisible(!isBento && !isWorkbench);
    if (m_subtitleLabel) m_subtitleLabel->setVisible(!isBento && !isWorkbench);
    if (m_editorialRule) m_editorialRule->setVisible(isChapters);
}

int HomePage::columnCountForWidth(const int width) const
{
    if (m_layoutMode == QLatin1String("list")) return 1;
    if (m_layoutMode == QLatin1String("chapters")) {
        const int effective = std::min(width, 1040);
        if (effective >= 740) return 2;
        return 1;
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

HomePage::ToolCard* HomePage::createCard(const ToolEntry& entry, const bool pinned, const QString& objectNamePrefix, QWidget* parent)
{
    auto* card = new ToolCard(entry, pinned, objectNamePrefix, m_layoutMode, parent);
    const QString id = entry.descriptor.id;
    card->onActivated = [this, id] { emit toolSelected(id); };
    connect(card->pinButton(), &QToolButton::clicked, this, [this, id] { m_settings.toggleToolPinned(id); });
    return card;
}

void HomePage::populateGrid(QGridLayout* grid, const QList<ToolEntry>& entries, const QString& prefix, const QSet<QString>& pinnedSet)
{
    clearGridLayout(grid);
    const int cols = std::max(1, m_columns);
    for (int col = 0; col < cols; ++col) grid->setColumnStretch(col, 1);
    for (int idx = 0; idx < entries.size(); ++idx) {
        const auto& entry = entries.at(idx);
        grid->addWidget(createCard(entry, pinnedSet.contains(entry.descriptor.id), prefix, m_content), idx / cols, idx % cols);
    }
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
            auto* card = createCard(entry, pinnedSet.contains(entry.descriptor.id), QStringLiteral("homeCard_"), m_cardPool.get());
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

    const QList<ToolEntry> pinned = resolveEntries(pinnedIds);
    if (pinned.isEmpty()) {
        clearGridLayout(m_pinnedGrid);
        m_pinnedSection->hide();
    } else {
        populateGrid(m_pinnedGrid, pinned, QStringLiteral("homePinnedCard_"), pinnedSet);
        m_pinnedSection->show();
    }

    const QList<ToolEntry> recent = resolveEntries(m_settings.recentTools());
    if (recent.isEmpty()) {
        clearGridLayout(m_recentGrid);
        m_recentSection->hide();
    } else {
        populateGrid(m_recentGrid, recent, QStringLiteral("homeRecentCard_"), pinnedSet);
        m_recentSection->show();
    }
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

        QList<ToolCard*> visibleCards;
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

            const QSet<ToolCard*> visibleSet(visibleCards.cbegin(), visibleCards.cend());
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
    updateSubtitle(visibleTotal);
}

void HomePage::updateViewButtons()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.textPrimary, 0.06);
    const int bw = std::max(1, m.borderWidth);
    for (auto* btn : m_viewButtons) {
        const QString mode = btn->property("viewMode").toString();
        const bool active = (mode == m_layoutMode);
        btn->setChecked(active);
        const auto icon = static_cast<ElaIconType::IconName>(btn->property("viewIcon").toInt());
        btn->setIcon(ElaIcon::getInstance()->getElaIcon(icon, 13, active ? p.primaryText : p.textSecondary));
        btn->setIconSize(QSize(14, 14));
        btn->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: %2px solid %3; border-radius: %4px; }"
            "QToolButton:hover { background: %5; border-color: %6; }")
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
    const auto m = ui::activeMetrics();
    const int bw = std::max(1, m.borderWidth);

    // Bento Hero styling
    if (m_bentoHero) {
        const QColor heroBg = theme::ThemeColorMath::blend(p.surfaceBg, p.primaryTint, 0.72);
        const QColor heroBorder = theme::ThemeColorMath::blend(p.border, p.primary, 0.35);
        const int heroR = std::max(12, m.radiusLg);
        m_bentoHero->setStyleSheet(QStringLiteral(
            "QFrame#homeBentoHero { background: %1; border: %2px solid %3; border-radius: %4px; }")
            .arg(heroBg.name()).arg(bw).arg(heroBorder.name()).arg(heroR));
        m_heroIcon->setPixmap(ui::appIcon().pixmap(40, 40));
        m_heroTitle->setFont(ui::headingFont(18, true));
        m_heroTitle->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(p.textPrimary.name()));
        m_heroSubtitle->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(p.textSecondary.name()));
        m_heroBadge->setStyleSheet(QStringLiteral(
            "background: %1; color: %2; border: 1px solid %3; border-radius: 12px; padding: 0 10px;")
            .arg(p.surfaceBg.name(), p.primaryTintText.name(), heroBorder.name()));

        const int pillR = (m.buttonStyle == QLatin1String("pill")) ? 15 : m.radiusMd;
        m_heroCmdBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: %2; border: none; border-radius: %3px; padding: 0 14px; font-weight: 600; }"
            "QPushButton:hover { background: %4; }")
            .arg(p.primary.name(), p.primaryText.name()).arg(pillR).arg(p.primaryHover.name()));
        m_heroStudioBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: %4px; padding: 0 14px; }"
            "QPushButton:hover { border-color: %5; color: %5; }")
            .arg(p.surfaceBg.name(), p.textPrimary.name(), p.borderStrong.name()).arg(pillR).arg(p.primary.name()));
    }

    // Workbench telemetry strip styling
    if (m_workbenchStrip) {
        m_workbenchStrip->setStyleSheet(QStringLiteral(
            "QFrame#homeWorkbenchStrip { background: %1; border: %2px solid %3; border-radius: %4px; }")
            .arg(p.wellBg.name()).arg(bw).arg(p.border.name()).arg(m.radiusSm));
        m_wbDot->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.primary.name()));
        m_wbTitle->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.textPrimary.name()));
        m_wbStats->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.textMuted.name()));
        m_wbCmdBtn->setStyleSheet(QStringLiteral(
            "QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: %4px; padding: 0 9px; }"
            "QPushButton:hover { background: %5; color: %6; border-color: %5; }")
            .arg(p.surfaceBg.name(), p.textSecondary.name(), p.borderStrong.name()).arg(m.radiusSm)
            .arg(p.primary.name(), p.primaryText.name()));
    }

    // Editorial masthead + rules
    if (m_titleLabel) {
        const bool isChapters = (m_layoutMode == QLatin1String("chapters"));
        m_titleLabel->setFont(ui::headingFont(isChapters ? 24 : 20, true));
    }
    if (m_editorialRule) {
        m_editorialRule->setStyleSheet(QStringLiteral("background: %1; border: none;").arg(p.borderStrong.name()));
    }
    for (const auto& sec : m_catalogSections) {
        if (sec.rule) {
            sec.rule->setStyleSheet(QStringLiteral("background: %1; border: none;").arg(p.border.name()));
        }
    }

    updateViewButtons();
    for (auto* btn : m_categoryButtons) {
        ui::styleSegmentedButton(btn, btn->isChecked());
    }
    for (auto* card : m_catalogCards) {
        card->refreshTheme();
    }
    for (auto* section : {m_pinnedSection, m_recentSection}) {
        for (auto* frame : section->findChildren<QFrame*>()) {
            if (auto* card = dynamic_cast<ToolCard*>(frame)) {
                card->refreshTheme();
            }
        }
    }
}

void HomePage::updateSubtitle(const int visibleCount)
{
    const int total = m_allTools.size();
    const bool filtered = !m_searchEdit->text().trimmed().isEmpty() || m_selectedCategory != QLatin1String("all");
    const QString text = filtered
        ? tr("Showing %1 of %2 tools").arg(visibleCount).arg(total)
        : tr("Search, filter, and launch all %1 local tools.").arg(total);
    m_subtitleLabel->setText(text);
    if (m_heroSubtitle) m_heroSubtitle->setText(text);
    if (m_heroBadge) m_heroBadge->setText(tr("%1 TOOLS · %2 GROUPS").arg(total).arg(m_sections.size()));
    if (m_wbStats) {
        m_wbStats->setText(QStringLiteral("%1 MODULES · %2 CATEGORIES · LOCAL OFFLINE")
            .arg(total, 2, 10, QLatin1Char('0')).arg(m_sections.size()));
    }
}

void HomePage::retranslate()
{
    m_titleLabel->setText(tr("Toolbox"));
    if (m_heroTitle) m_heroTitle->setText(tr("Toolbox"));
    if (m_heroCmdBtn) m_heroCmdBtn->setText(tr("Quick Search (Ctrl+K)"));
    if (m_heroStudioBtn) m_heroStudioBtn->setText(tr("Theme Studio"));
    if (m_wbTitle) m_wbTitle->setText(QStringLiteral("TOOLBOX // WORKBENCH"));
    if (m_wbCmdBtn) m_wbCmdBtn->setText(QStringLiteral("Ctrl+K"));

    m_searchEdit->setPlaceholderText(tr("Search tools by name, category, or function…"));
    m_pinnedHeading->setText(tr("Pinned"));
    m_recentHeading->setText(tr("Recently Used"));
    m_emptyLabel->setText(tr("No matching tools found."));
    ui::setButtonText(m_clearFiltersBtn, tr("Clear filters"));

    for (auto* btn : m_viewButtons) {
        const QString mode = btn->property("viewMode").toString();
        if (mode == QLatin1String("cards")) btn->setToolTip(tr("Cards view"));
        else if (mode == QLatin1String("workbench")) btn->setToolTip(tr("Workbench view"));
        else if (mode == QLatin1String("chapters")) btn->setToolTip(tr("Chapters view"));
        else if (mode == QLatin1String("matrix")) btn->setToolTip(tr("Numbered matrix view"));
        else if (mode == QLatin1String("bento")) btn->setToolTip(tr("Bento dashboard view"));
        else if (mode == QLatin1String("list")) btn->setToolTip(tr("Compact list view"));
    }
    updateViewButtons();

    for (auto* card : m_catalogCards) {
        card->retranslate();
    }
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
        updateContentMarginsForMode();
        const int nextCols = columnCountForWidth(resizeEvent->size().width());
        if (nextCols != m_columns) {
            m_columns = nextCols;
            rebuildQuickAccess();
            rebuildCatalog();
        }
    }
    return QWidget::eventFilter(watched, event);
}
