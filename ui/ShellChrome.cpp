#include "ShellChrome.h"

#include "UiTheme.h"
#include "theme/ThemeColorMath.h"
#include "tool/ToolRegistry.h"

#include <ElaIcon.h>
#include <ElaTheme.h>

#include <QCoreApplication>
#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {

QString trGroup(const QString& name)
{
    return QCoreApplication::translate("Navigation", name.toUtf8().constData());
}

QString trTool(const QString& name)
{
    return QCoreApplication::translate("Tools", name.toUtf8().constData());
}

QFont monoFont(int pointSize, bool bold = false)
{
    QFont f(QStringLiteral("Consolas"));
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(pointSize);
    f.setBold(bold);
    return f;
}

}  // namespace

RailDrawerBar::RailDrawerBar(const ToolRegistry& tools, const NavigationManager& navigation, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("shellRailDrawer"));

    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // 56px fixed icon rail
    m_rail = new QFrame(this);
    m_rail->setObjectName(QStringLiteral("shellRail"));
    m_rail->setFixedWidth(56);
    auto* railLayout = new QVBoxLayout(m_rail);
    railLayout->setContentsMargins(6, 10, 6, 10);
    railLayout->setSpacing(6);

    m_homeBtn = new QToolButton(m_rail);
    m_homeBtn->setObjectName(QStringLiteral("railBtn_home"));
    m_homeBtn->setFixedSize(42, 38);
    m_homeBtn->setCheckable(true);
    m_homeBtn->setAutoRaise(false);
    m_homeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_homeBtn, &QToolButton::clicked, this, [this] { emit pageSelected(QStringLiteral("home")); });
    railLayout->addWidget(m_homeBtn, 0, Qt::AlignHCenter);

    m_railScroll = new QScrollArea(m_rail);
    m_railScroll->setFrameShape(QFrame::NoFrame);
    m_railScroll->setWidgetResizable(true);
    m_railScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_railScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_railScroll->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    m_railGroupsHost = new QWidget(m_railScroll);
    m_railGroupsHost->setStyleSheet(QStringLiteral("background: transparent;"));
    m_railGroupsLayout = new QVBoxLayout(m_railGroupsHost);
    m_railGroupsLayout->setContentsMargins(0, 4, 0, 4);
    m_railGroupsLayout->setSpacing(6);
    m_railGroupsLayout->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
    m_railScroll->setWidget(m_railGroupsHost);
    railLayout->addWidget(m_railScroll, 1);

    m_drawerToggleBtn = new QToolButton(m_rail);
    m_drawerToggleBtn->setObjectName(QStringLiteral("railDrawerToggle"));
    m_drawerToggleBtn->setFixedSize(42, 32);
    m_drawerToggleBtn->setCursor(Qt::PointingHandCursor);
    connect(m_drawerToggleBtn, &QToolButton::clicked, this, [this] { setDrawerExpanded(!m_drawerExpanded); });
    railLayout->addWidget(m_drawerToggleBtn, 0, Qt::AlignHCenter);

    m_settingsBtn = new QToolButton(m_rail);
    m_settingsBtn->setObjectName(QStringLiteral("railBtn_settings"));
    m_settingsBtn->setFixedSize(42, 38);
    m_settingsBtn->setCheckable(true);
    m_settingsBtn->setCursor(Qt::PointingHandCursor);
    connect(m_settingsBtn, &QToolButton::clicked, this, [this] { emit pageSelected(QStringLiteral("settings")); });
    railLayout->addWidget(m_settingsBtn, 0, Qt::AlignHCenter);

    root->addWidget(m_rail);

    // 216px collapsible category drawer
    m_drawer = new QFrame(this);
    m_drawer->setObjectName(QStringLiteral("shellDrawer"));
    m_drawer->setFixedWidth(216);
    auto* drawerLayout = new QVBoxLayout(m_drawer);
    drawerLayout->setContentsMargins(10, 12, 10, 10);
    drawerLayout->setSpacing(8);

    auto* headerRow = new QHBoxLayout;
    headerRow->setContentsMargins(2, 0, 2, 4);
    headerRow->setSpacing(6);
    m_drawerTitle = new QLabel(m_drawer);
    m_drawerTitle->setObjectName(QStringLiteral("shellDrawerTitle"));
    QFont titleFont = m_drawerTitle->font();
    titleFont.setPointSize(9);
    titleFont.setBold(true);
    m_drawerTitle->setFont(titleFont);
    m_drawerTitle->setWordWrap(false);
    headerRow->addWidget(m_drawerTitle, 1);

    m_drawerCount = new QLabel(m_drawer);
    m_drawerCount->setFont(monoFont(8, true));
    m_drawerCount->setAlignment(Qt::AlignCenter);
    m_drawerCount->setFixedHeight(20);
    headerRow->addWidget(m_drawerCount, 0);
    drawerLayout->addLayout(headerRow);

    m_drawerScroll = new QScrollArea(m_drawer);
    m_drawerScroll->setFrameShape(QFrame::NoFrame);
    m_drawerScroll->setWidgetResizable(true);
    m_drawerScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_drawerScroll->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    m_drawerItemsHost = new QWidget(m_drawerScroll);
    m_drawerItemsHost->setStyleSheet(QStringLiteral("background: transparent;"));
    m_drawerItemsLayout = new QVBoxLayout(m_drawerItemsHost);
    m_drawerItemsLayout->setContentsMargins(0, 0, 0, 0);
    m_drawerItemsLayout->setSpacing(4);
    m_drawerItemsLayout->setAlignment(Qt::AlignTop);
    m_drawerScroll->setWidget(m_drawerItemsHost);
    drawerLayout->addWidget(m_drawerScroll, 1);

    root->addWidget(m_drawer);

    ui::onThemeChanged(this, [this] { refreshTheme(); });
    reloadNavigation(tools, navigation);
}

void RailDrawerBar::reloadNavigation(const ToolRegistry& tools, const NavigationManager& navigation)
{
    m_groups.clear();
    m_toolToGroup.clear();

    int globalIdx = 1;
    for (const auto& sec : navigation.sections(tools)) {
        GroupEntry entry;
        entry.group = sec.group;
        for (const auto& item : sec.items) {
            if (!item.visible) continue;
            const auto tool = tools.findTool(item.toolId);
            if (!tool) continue;
            entry.tools.append({*tool, globalIdx++});
            m_toolToGroup.insert(tool->id, sec.group.id);
        }
        if (!entry.tools.isEmpty()) {
            m_groups.append(std::move(entry));
        }
    }

    if (m_activeGroupId.isEmpty() || !std::any_of(m_groups.cbegin(), m_groups.cend(), [this](const GroupEntry& g) {
            return g.group.id == m_activeGroupId;
        })) {
        m_activeGroupId = m_groups.isEmpty() ? QString{} : m_groups.first().group.id;
    }

    rebuildRailButtons();
    rebuildDrawerItems();
    retranslate();
    refreshTheme();
}

void RailDrawerBar::setCurrentPage(const QString& pageId)
{
    m_currentPageId = pageId;
    if (const QString grp = m_toolToGroup.value(pageId); !grp.isEmpty() && grp != m_activeGroupId) {
        m_activeGroupId = grp;
        rebuildDrawerItems();
    }
    updateSelectionVisuals();
}

void RailDrawerBar::setDrawerExpanded(const bool expanded)
{
    m_drawerExpanded = expanded;
    m_drawer->setVisible(m_drawerExpanded);
    refreshTheme();
}

bool RailDrawerBar::isDrawerExpanded() const
{
    return m_drawerExpanded;
}

void RailDrawerBar::rebuildRailButtons()
{
    while (QLayoutItem* item = m_railGroupsLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    m_groupButtons.clear();

    for (const auto& entry : m_groups) {
        auto* btn = new QToolButton(m_railGroupsHost);
        const QString gid = entry.group.id;
        btn->setObjectName(QStringLiteral("railBtn_") + gid);
        btn->setFixedSize(42, 38);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        connect(btn, &QToolButton::clicked, this, [this, gid] { selectGroup(gid, true); });
        m_railGroupsLayout->addWidget(btn, 0, Qt::AlignHCenter);
        m_groupButtons.insert(gid, btn);
    }
}

void RailDrawerBar::rebuildDrawerItems()
{
    while (QLayoutItem* item = m_drawerItemsLayout->takeAt(0)) {
        if (QWidget* w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    m_toolButtons.clear();

    const GroupEntry* active = nullptr;
    for (const auto& entry : m_groups) {
        if (entry.group.id == m_activeGroupId) {
            active = &entry;
            break;
        }
    }
    if (!active) {
        m_drawerTitle->clear();
        m_drawerCount->clear();
        return;
    }

    m_drawerTitle->setText(trGroup(active->group.name).toUpper());
    m_drawerCount->setText(QStringLiteral("%1").arg(active->tools.size(), 2, 10, QLatin1Char('0')));

    int localIdx = 1;
    for (const auto& item : active->tools) {
        auto* btn = new QPushButton(m_drawerItemsHost);
        const QString tid = item.descriptor.id;
        btn->setObjectName(QStringLiteral("drawerBtn_") + tid);
        btn->setCheckable(true);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setMinimumHeight(34);
        btn->setText(QStringLiteral("%1  %2").arg(localIdx++, 2, 10, QLatin1Char('0')).arg(trTool(item.descriptor.name)));
        btn->setToolTip(trTool(item.descriptor.name));
        connect(btn, &QPushButton::clicked, this, [this, tid] { emit pageSelected(tid); });
        m_drawerItemsLayout->addWidget(btn);
        m_toolButtons.insert(tid, btn);
    }
    m_drawerItemsLayout->addStretch(1);
    updateSelectionVisuals();
}

void RailDrawerBar::selectGroup(const QString& groupId, const bool ensureExpanded)
{
    if (m_activeGroupId != groupId) {
        m_activeGroupId = groupId;
        rebuildDrawerItems();
    }
    if (ensureExpanded && !m_drawerExpanded) {
        setDrawerExpanded(true);
    }
    updateSelectionVisuals();
}

void RailDrawerBar::retranslate()
{
    m_homeBtn->setToolTip(tr("Home"));
    m_settingsBtn->setToolTip(tr("Settings"));
    m_drawerToggleBtn->setToolTip(m_drawerExpanded ? tr("Collapse drawer") : tr("Expand drawer"));
    for (const auto& entry : m_groups) {
        if (auto* btn = m_groupButtons.value(entry.group.id, nullptr)) {
            btn->setToolTip(trGroup(entry.group.name));
        }
    }
    rebuildDrawerItems();
}

void RailDrawerBar::updateSelectionVisuals()
{
    const bool onHome = (m_currentPageId == QLatin1String("home"));
    const bool onSettings = (m_currentPageId == QLatin1String("settings"));
    m_homeBtn->setChecked(onHome);
    m_settingsBtn->setChecked(onSettings);
    for (auto it = m_groupButtons.cbegin(); it != m_groupButtons.cend(); ++it) {
        it.value()->setChecked(!onHome && !onSettings && it.key() == m_activeGroupId);
    }
    for (auto it = m_toolButtons.cbegin(); it != m_toolButtons.cend(); ++it) {
        it.value()->setChecked(it.key() == m_currentPageId);
    }
    refreshTheme();
}

void RailDrawerBar::refreshTheme()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const QColor hoverBg = theme::ThemeColorMath::blend(p.shellBg, p.textPrimary, 0.08);
    const QColor drawerHover = theme::ThemeColorMath::blend(p.wellBg, p.textPrimary, 0.07);

    m_rail->setStyleSheet(QStringLiteral(
        "QFrame#shellRail { background: %1; border: none; border-right: %2px solid %3; }")
        .arg(p.shellBg.name())
        .arg(m.borderWidth)
        .arg(p.border.name()));

    m_drawer->setStyleSheet(QStringLiteral(
        "QFrame#shellDrawer { background: %1; border: none; border-right: %2px solid %3; }")
        .arg(p.wellBg.name())
        .arg(m.borderWidth)
        .arg(p.border.name()));

    const QString railBtnQss = QStringLiteral(
        "QToolButton { background: transparent; border: %1px solid transparent; border-radius: %2px; }"
        "QToolButton:hover { background: %3; }"
        "QToolButton:checked { background: %4; border: %1px solid %5; }")
        .arg(m.borderWidth)
        .arg(m.radiusSm)
        .arg(hoverBg.name())
        .arg(p.primary.name())
        .arg(p.primary.name());

    auto styleRailBtn = [&](QToolButton* btn, ElaIconType::IconName icon) {
        if (!btn) return;
        btn->setStyleSheet(railBtnQss);
        const QColor fg = btn->isChecked() ? p.primaryText : p.textSecondary;
        btn->setIcon(ElaIcon::getInstance()->getElaIcon(icon, 16, fg));
        btn->setIconSize(QSize(18, 18));
    };

    styleRailBtn(m_homeBtn, ElaIconType::House);
    styleRailBtn(m_settingsBtn, ElaIconType::Gear);
    m_drawerToggleBtn->setStyleSheet(railBtnQss);
    m_drawerToggleBtn->setIcon(ElaIcon::getInstance()->getElaIcon(
        m_drawerExpanded ? ElaIconType::AnglesLeft : ElaIconType::AnglesRight, 13, p.textMuted));
    m_drawerToggleBtn->setIconSize(QSize(14, 14));
    m_drawerToggleBtn->setToolTip(m_drawerExpanded ? tr("Collapse drawer") : tr("Expand drawer"));

    for (const auto& entry : m_groups) {
        const auto icon = entry.group.icon == ElaIconType::None ? ElaIconType::Grid2 : entry.group.icon;
        styleRailBtn(m_groupButtons.value(entry.group.id, nullptr), icon);
    }

    m_drawerTitle->setStyleSheet(QStringLiteral("background: transparent; color: %1; letter-spacing: 0.6px;").arg(p.textMuted.name()));
    m_drawerCount->setStyleSheet(QStringLiteral(
        "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 5px;")
        .arg(p.surfaceBg.name(), p.textSecondary.name())
        .arg(m.borderWidth)
        .arg(p.border.name())
        .arg(m.radiusSm));

    const QString itemQss = QStringLiteral(
        "QPushButton { text-align: left; padding: 6px 10px; background: transparent; color: %1; "
        "border: %2px solid transparent; border-radius: %3px; font-size: 12px; }"
        "QPushButton:hover { background: %4; color: %5; }"
        "QPushButton:checked { background: %6; color: %7; border-left: 3px solid %8; font-weight: 600; }")
        .arg(p.textSecondary.name())
        .arg(m.borderWidth)
        .arg(m.radiusSm)
        .arg(drawerHover.name(), p.textPrimary.name(), p.primaryTint.name(), p.primaryTintText.name(), p.primary.name());

    for (auto* btn : m_toolButtons) {
        if (btn) btn->setStyleSheet(itemQss);
    }
}

// ============================================================================
// ShellTopBar
// ============================================================================

ShellTopBar::ShellTopBar(QWidget* parent)
    : QFrame(parent)
{
    setObjectName(QStringLiteral("shellTopBar"));
    setFixedHeight(40);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 4, 16, 4);
    layout->setSpacing(6);

    m_industrialTag = new QLabel(this);
    m_industrialTag->setObjectName(QStringLiteral("shellIndustrialTag"));
    m_industrialTag->setFont(monoFont(8, true));
    m_industrialTag->hide();
    layout->addWidget(m_industrialTag);

    m_crumbHomeBtn = new QToolButton(this);
    m_crumbHomeBtn->setObjectName(QStringLiteral("shellCrumbHome"));
    m_crumbHomeBtn->setAutoRaise(true);
    m_crumbHomeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_crumbHomeBtn, &QToolButton::clicked, this, &ShellTopBar::homeRequested);
    layout->addWidget(m_crumbHomeBtn);

    m_crumbSep1 = new QLabel(QStringLiteral("/"), this);
    layout->addWidget(m_crumbSep1);

    m_crumbGroupLabel = new QLabel(this);
    layout->addWidget(m_crumbGroupLabel);

    m_crumbSep2 = new QLabel(QStringLiteral("/"), this);
    layout->addWidget(m_crumbSep2);

    m_crumbPageLabel = new QLabel(this);
    m_crumbPageLabel->setObjectName(QStringLiteral("shellCrumbCurrent"));
    QFont pageFont = m_crumbPageLabel->font();
    pageFont.setBold(true);
    m_crumbPageLabel->setFont(pageFont);
    layout->addWidget(m_crumbPageLabel);

    layout->addStretch(1);

    m_accentContainer = new QWidget(this);
    m_accentContainer->setObjectName(QStringLiteral("shellAccentDots"));
    m_accentLayout = new QHBoxLayout(m_accentContainer);
    m_accentLayout->setContentsMargins(0, 0, 6, 0);
    m_accentLayout->setSpacing(6);
    layout->addWidget(m_accentContainer);

    m_cmdBtn = new QPushButton(this);
    m_cmdBtn->setObjectName(QStringLiteral("shellCmdPaletteBtn"));
    m_cmdBtn->setCursor(Qt::PointingHandCursor);
    m_cmdBtn->setFixedHeight(26);
    connect(m_cmdBtn, &QPushButton::clicked, this, &ShellTopBar::commandPaletteRequested);
    layout->addWidget(m_cmdBtn);

    ui::onThemeChanged(this, [this] { refreshTheme(); });
    retranslate();
    refreshTheme();
}

void ShellTopBar::setShellMode(const QString& shell, const theme::ThemeManifest& manifest, const QString& activeAccentId)
{
    m_shell = shell;
    m_manifest = manifest;
    m_activeAccentId = activeAccentId;
    setVisible(m_shell != QLatin1String("classic"));
    rebuildAccentDots();
    updateBreadcrumbVisuals();
    refreshTheme();
}

void ShellTopBar::setBreadcrumb(const QString& pageId, const QString& groupTitle, const QString& pageTitle)
{
    m_pageId = pageId;
    m_groupTitle = groupTitle;
    m_pageTitle = pageTitle;
    updateBreadcrumbVisuals();
}

void ShellTopBar::setToolCount(const int count)
{
    m_toolCount = count;
    updateBreadcrumbVisuals();
}

void ShellTopBar::rebuildAccentDots()
{
    for (auto* btn : m_accentButtons) {
        m_accentLayout->removeWidget(btn);
        btn->hide();
        btn->deleteLater();
    }
    m_accentButtons.clear();

    const bool showDots = (m_shell != QLatin1String("classic")) && (m_manifest.accents.size() >= 2);
    m_accentContainer->setVisible(showDots);
    if (!showDots) return;

    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    const QString effectiveAccent = m_activeAccentId.isEmpty() ? m_manifest.accents.first().id : m_activeAccentId;

    for (const auto& preset : m_manifest.accents) {
        auto* dot = new QToolButton(m_accentContainer);
        dot->setObjectName(QStringLiteral("shellAccentDot_") + preset.id);
        dot->setFixedSize(16, 16);
        dot->setCursor(Qt::PointingHandCursor);
        dot->setToolTip(preset.name.isEmpty() ? preset.id : preset.name);
        dot->setProperty("accentId", preset.id);
        dot->setProperty("accentColor", (isDark ? preset.dark : preset.light).name());
        dot->setProperty("accentActive", preset.id == effectiveAccent);
        const QString aid = preset.id;
        connect(dot, &QToolButton::clicked, this, [this, aid] { emit accentSelected(aid); });
        m_accentLayout->addWidget(dot);
        m_accentButtons.append(dot);
    }
}

void ShellTopBar::updateBreadcrumbVisuals()
{
    const bool isRail = (m_shell == QLatin1String("rail-drawer"));
    m_industrialTag->setVisible(isRail);
    if (isRail) {
        m_industrialTag->setText(QStringLiteral("TOOLBOX // LOCAL · %1 MODULES")
            .arg(m_toolCount, 2, 10, QLatin1Char('0')));
    }

    const bool onHome = (m_pageId == QLatin1String("home") || m_pageId.isEmpty());
    const bool hasGroup = !m_groupTitle.isEmpty();

    m_crumbHomeBtn->setText(tr("Home"));
    m_crumbHomeBtn->setVisible(!isRail || !onHome);
    m_crumbSep1->setVisible(!onHome);
    m_crumbGroupLabel->setVisible(!onHome && hasGroup);
    m_crumbGroupLabel->setText(m_groupTitle);
    m_crumbSep2->setVisible(!onHome && hasGroup);
    m_crumbPageLabel->setVisible(!onHome);
    m_crumbPageLabel->setText(m_pageTitle);
}

void ShellTopBar::retranslate()
{
    m_crumbHomeBtn->setText(tr("Home"));
    m_cmdBtn->setText(tr("Search…  Ctrl+K"));
    m_cmdBtn->setToolTip(tr("Open Command Palette (Ctrl+K)"));
    updateBreadcrumbVisuals();
}

void ShellTopBar::refreshTheme()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    const QColor barBg = (m_shell == QLatin1String("inset-canvas")) ? p.canvasBg : p.surfaceBg;
    const QColor hoverBg = theme::ThemeColorMath::blend(barBg, p.textPrimary, 0.06);

    setStyleSheet(QStringLiteral(
        "QFrame#shellTopBar { background: %1; border: none; border-bottom: %2px solid %3; }")
        .arg(barBg.name())
        .arg(m.borderWidth)
        .arg(p.border.name()));

    m_industrialTag->setStyleSheet(QStringLiteral(
        "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 2px 7px;")
        .arg(p.wellBg.name(), p.textSecondary.name())
        .arg(m.borderWidth)
        .arg(p.border.name())
        .arg(m.radiusSm));

    m_crumbHomeBtn->setStyleSheet(QStringLiteral(
        "QToolButton { background: transparent; color: %1; border: none; border-radius: %2px; padding: 3px 6px; font-weight: 500; }"
        "QToolButton:hover { background: %3; color: %4; }")
        .arg(p.textSecondary.name())
        .arg(m.radiusSm)
        .arg(hoverBg.name(), p.textPrimary.name()));

    const QString sepStyle = QStringLiteral("background: transparent; color: %1;").arg(p.textMuted.name());
    m_crumbSep1->setStyleSheet(sepStyle);
    m_crumbSep2->setStyleSheet(sepStyle);
    m_crumbGroupLabel->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.textSecondary.name()));
    m_crumbPageLabel->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.textPrimary.name()));

    m_cmdBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 10px; font-size: 12px; }"
        "QPushButton:hover { background: %6; color: %7; border-color: %8; }")
        .arg(p.wellBg.name(), p.textSecondary.name())
        .arg(m.borderWidth)
        .arg(p.border.name())
        .arg(m.radiusMd)
        .arg(hoverBg.name(), p.textPrimary.name(), p.primary.name()));
    m_cmdBtn->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::MagnifyingGlass, 12, p.textSecondary));
    m_cmdBtn->setIconSize(QSize(13, 13));

    const QString effectiveAccent = m_activeAccentId.isEmpty() && !m_manifest.accents.isEmpty()
        ? m_manifest.accents.first().id
        : m_activeAccentId;
    for (int i = 0; i < m_accentButtons.size() && i < m_manifest.accents.size(); ++i) {
        auto* dot = m_accentButtons.at(i);
        const auto& preset = m_manifest.accents.at(i);
        const QColor fill = isDark ? preset.dark : preset.light;
        const bool active = (preset.id == effectiveAccent);
        dot->setStyleSheet(QStringLiteral(
            "QToolButton { background: %1; border: %2px solid %3; border-radius: 8px; }"
            "QToolButton:hover { border: 2px solid %4; }")
            .arg(fill.name())
            .arg(active ? 2 : 1)
            .arg(active ? p.textPrimary.name() : p.border.name(), p.textPrimary.name()));
    }
}
