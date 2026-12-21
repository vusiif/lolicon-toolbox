#include "CommandPalette.h"
#include "UiTheme.h"
#include "navigation/NavigationManager.h"
#include "tool/ToolRegistry.h"
#include <ElaLineEdit.h>
#include <ElaTheme.h>
#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QVBoxLayout>
#include <algorithm>

CommandPalette::CommandPalette(const ToolRegistry& tools, const NavigationManager& navigation, QWidget* parent)
    : QFrame(parent), m_tools(tools), m_navigation(navigation)
{
    setObjectName(QStringLiteral("commandPaletteDialog"));
    setFrameShape(QFrame::NoFrame);
    setFixedWidth(520);
    hide();

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 14, 14, 12);
    layout->setSpacing(10);

    m_input = new ElaLineEdit(this);
    m_input->setObjectName(QStringLiteral("commandPaletteInput"));
    m_input->setFixedHeight(36);
    m_input->setClearButtonEnabled(true);
    m_input->installEventFilter(this);
    layout->addWidget(m_input);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("commandPaletteList"));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setMinimumHeight(200);
    m_list->setMaximumHeight(320);
    m_list->installEventFilter(this);
    layout->addWidget(m_list);

    m_hint = new QLabel(this);
    m_hint->setObjectName(QStringLiteral("commandPaletteHint"));
    layout->addWidget(m_hint);

    if (parent) parent->installEventFilter(this);

    connect(m_input, &QLineEdit::textChanged, this, &CommandPalette::filterEntries);
    connect(m_input, &QLineEdit::returnPressed, this, &CommandPalette::activateCurrent);
    connect(m_list, &QListWidget::itemActivated, this, [this] { activateCurrent(); });
    connect(m_list, &QListWidget::itemClicked, this, [this] { activateCurrent(); });
    connect(eTheme, &ElaTheme::themeModeChanged, this, &CommandPalette::applyPaletteStyle);
    ui::onThemeChanged(this, [this] { applyPaletteStyle(); });
    applyPaletteStyle();
}

void CommandPalette::applyPaletteStyle()
{
    const auto mode = eTheme->getThemeMode();
    const QString bg = eTheme->getThemeColor(mode, ElaThemeType::PopupBase).name();
    const QString border = eTheme->getThemeColor(mode, ElaThemeType::BasicBorderDeep).name();
    const QString text = eTheme->getThemeColor(mode, ElaThemeType::BasicText).name();
    const QString muted = eTheme->getThemeColor(mode, ElaThemeType::BasicDetailsText).name();
    const QString hover = eTheme->getThemeColor(mode, ElaThemeType::BasicHover).name();
    const QString accent = eTheme->getThemeColor(mode, ElaThemeType::PrimaryNormal).name();
    const QString accentText = eTheme->getThemeColor(mode, ElaThemeType::BasicTextInvert).name();

    setStyleSheet(QStringLiteral(
        "QFrame#commandPaletteDialog { background: %1; border: 1px solid %2; border-radius: 10px; }"
        "QListWidget#commandPaletteList { background: transparent; color: %3; outline: 0; }"
        "QListWidget#commandPaletteList::item { padding: 8px 10px; border-radius: 6px; margin: 1px 0; color: %3; }"
        "QListWidget#commandPaletteList::item:hover { background: %5; }"
        "QListWidget#commandPaletteList::item:selected { background: %6; color: %7; }"
        "QLabel#commandPaletteHint { color: %4; font-size: 11px; }"
    ).arg(bg, border, text, muted, hover, accent, accentText));
}

void CommandPalette::repositionInParent()
{
    if (QWidget* p = parentWidget()) {
        const int w = std::min(520, std::max(320, p->width() - 48));
        setFixedWidth(w);
        adjustSize();
        const int x = (p->width() - width()) / 2;
        const int y = std::min(56, std::max(16, p->height() / 10));
        move(x, y);
    }
}

void CommandPalette::rebuildEntries(const QStringList& recentToolIds)
{
    m_entries.clear();
    m_input->setPlaceholderText(tr("Jump to any tool, Home, Settings, or command…"));
    m_hint->setText(tr("↑/↓ select · Enter open · Esc close"));

    const auto sections = m_navigation.sections(m_tools);
    for (const auto& section : sections) {
        const QString groupZh = QCoreApplication::translate("Navigation", section.group.name.toUtf8().constData());
        for (const auto& item : section.items) {
            const auto tool = m_tools.findTool(item.toolId);
            if (!tool) continue;
            const QString title = QCoreApplication::translate("Tools", tool->name.toUtf8().constData());
            const QString desc = tool->description.isEmpty()
                ? QString()
                : QCoreApplication::translate("ToolDescriptions", tool->description.toUtf8().constData());
            const int recentIdx = recentToolIds.indexOf(tool->id);
            const int prio = recentIdx >= 0 ? (100 - recentIdx) : 10;
            const QString blob = (title + ' ' + tool->name + ' ' + groupZh + ' ' + section.group.name + ' ' + desc + ' ' + tool->id).toLower();
            m_entries.append({
                .id = tool->id,
                .title = title,
                .subtitle = groupZh + QStringLiteral(" · ") + desc,
                .searchBlob = blob,
                .priority = prio,
            });
        }
    }

    const QString homeTitle = tr("Home");
    m_entries.append({
        .id = QStringLiteral("home"),
        .title = homeTitle,
        .subtitle = tr("Tool directory, search, pinned and recent tools"),
        .searchBlob = (homeTitle + QStringLiteral(" home workspace")).toLower(),
        .priority = 5,
    });
    const QString settingsTitle = tr("Settings");
    m_entries.append({
        .id = QStringLiteral("settings"),
        .title = settingsTitle,
        .subtitle = tr("Appearance, themes, API endpoints, and navigation layout"),
        .searchBlob = (settingsTitle + QStringLiteral(" settings theme navigation api")).toLower(),
        .priority = 4,
    });
    const QString toggleTitle = tr("Toggle Light / Dark Theme");
    m_entries.append({
        .id = QStringLiteral("action.toggle_theme"),
        .title = toggleTitle,
        .subtitle = tr("Switch between light and dark appearance"),
        .searchBlob = (toggleTitle + QStringLiteral(" theme dark light 浅色 深色 主题")).toLower(),
        .priority = 3,
    });

    std::ranges::stable_sort(m_entries, [](const Entry& a, const Entry& b) {
        return a.priority > b.priority;
    });
}

void CommandPalette::filterEntries(const QString& query)
{
    m_list->clear();
    const QString needle = query.trimmed().toLower();
    const QStringList terms = needle.isEmpty() ? QStringList{} : needle.split(QLatin1Char(' '), Qt::SkipEmptyParts);

    for (const auto& entry : m_entries) {
        bool match = true;
        for (const auto& term : terms) {
            if (!entry.searchBlob.contains(term)) { match = false; break; }
        }
        if (!match) continue;
        auto* item = new QListWidgetItem(entry.title + QStringLiteral("  —  ") + entry.subtitle);
        item->setData(Qt::UserRole, entry.id);
        m_list->addItem(item);
    }
    if (m_list->count() > 0) {
        m_list->setCurrentRow(0);
    } else {
        auto* empty = new QListWidgetItem(tr("No matching tools or commands."));
        empty->setFlags(Qt::NoItemFlags);
        m_list->addItem(empty);
    }
}

void CommandPalette::openWithRecent(const QStringList& recentToolIds)
{
    applyPaletteStyle();
    rebuildEntries(recentToolIds);
    m_input->clear();
    filterEntries({});
    repositionInParent();
    show();
    raise();
    m_input->setFocus(Qt::ShortcutFocusReason);
}

void CommandPalette::activateCurrent()
{
    auto* item = m_list->currentItem();
    if (!item) return;
    const QString id = item->data(Qt::UserRole).toString();
    if (id.isEmpty()) return;
    hide();
    if (id == QLatin1String("action.toggle_theme")) emit toggleThemeRequested();
    else emit pageActivated(id);
}

bool CommandPalette::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == parentWidget()) {
        if (event->type() == QEvent::Resize && isVisible()) {
            repositionInParent();
        } else if (event->type() == QEvent::MouseButtonPress && isVisible()) {
            const auto* me = static_cast<QMouseEvent*>(event);
            if (!geometry().contains(me->position().toPoint())) hide();
        }
        return QFrame::eventFilter(watched, event);
    }
    if (event->type() == QEvent::KeyPress && (watched == m_input || watched == m_list)) {
        const auto* ke = static_cast<QKeyEvent*>(event);
        if (ke->key() == Qt::Key_Escape) {
            hide();
            return true;
        }
        if ((ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter) && watched == m_list) {
            activateCurrent();
            return true;
        }
        if (ke->key() == Qt::Key_Down && m_list->count() > 0) {
            m_list->setCurrentRow((m_list->currentRow() + 1) % m_list->count());
            return true;
        }
        if (ke->key() == Qt::Key_Up && m_list->count() > 0) {
            m_list->setCurrentRow((m_list->currentRow() - 1 + m_list->count()) % m_list->count());
            return true;
        }
    }
    return QFrame::eventFilter(watched, event);
}
