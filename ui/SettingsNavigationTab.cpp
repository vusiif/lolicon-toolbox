#include "SettingsNavigationTab.h"

#include "UiTheme.h"
#include "navigation/NavigationManager.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"

#include <ElaFlowLayout.h>
#include <ElaPushButton.h>

#include <QBoxLayout>
#include <QCoreApplication>
#include <QFrame>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <array>

namespace {
constexpr int kNavStackBreakpoint = 720;
}

SettingsNavigationTab::SettingsNavigationTab(
    AppSettings& settings,
    const ToolRegistry* tools,
    NavigationManager* navigation,
    std::function<bool(const QString&, const QString&)> confirmDestructive,
    QWidget* parent)
    : QWidget(parent),
      m_settings(settings),
      m_tools(tools),
      m_navigation(navigation),
      m_confirmDestructive(std::move(confirmDestructive))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 4, 0, 0);
    layout->setSpacing(12);

    auto* card = ui::makeCard(this);
    auto* box = new QVBoxLayout(card);
    box->setContentsMargins(16, 16, 16, 16);
    box->setSpacing(12);

    auto* titleCol = new QVBoxLayout;
    titleCol->setSpacing(4);
    m_navHeading = ui::label({}, 13, ui::Tone::Primary, card);
    m_navInfo = ui::label({}, 10, ui::Tone::Secondary, card);
    titleCol->addWidget(m_navHeading);
    titleCol->addWidget(m_navInfo);
    box->addLayout(titleCol);

    auto* headerBtnHost = new QWidget(card);
    auto* headerBtnRow = new ElaFlowLayout(headerBtnHost, 0, 6, 6);
    headerBtnRow->setContentsMargins(0, 0, 0, 0);
    m_navJsonToggleBtn = new ElaPushButton(headerBtnHost);
    m_navJsonToggleBtn->setObjectName(QStringLiteral("navJsonToggleButton"));
    m_navJsonToggleBtn->setCheckable(true);
    m_navResetBtn = new ElaPushButton(headerBtnHost);
    m_navResetBtn->setObjectName(QStringLiteral("navResetButton"));
    headerBtnRow->addWidget(m_navJsonToggleBtn);
    headerBtnRow->addWidget(m_navResetBtn);
    box->addWidget(headerBtnHost);

    m_navSplitLayout = new QBoxLayout(QBoxLayout::LeftToRight);
    m_navSplitLayout->setSpacing(12);

    auto* leftCol = new QVBoxLayout;
    leftCol->setSpacing(8);
    m_navGroupsTitle = ui::label({}, 10, ui::Tone::Secondary, card);
    m_navGroupList = new QListWidget(card);
    m_navGroupList->setObjectName(QStringLiteral("navGroupList"));
    m_navGroupList->setMinimumSize(0, 200);
    auto* grpBtnHost = new QWidget(card);
    auto* grpBtns = new ElaFlowLayout(grpBtnHost, 0, 6, 6);
    grpBtns->setContentsMargins(0, 0, 0, 0);
    m_navGroupToggle = new ElaPushButton(grpBtnHost);
    m_navGroupToggle->setObjectName(QStringLiteral("navGroupToggleBtn"));
    m_navGroupUp = new ElaPushButton(grpBtnHost);
    m_navGroupUp->setObjectName(QStringLiteral("navGroupUpBtn"));
    m_navGroupDown = new ElaPushButton(grpBtnHost);
    m_navGroupDown->setObjectName(QStringLiteral("navGroupDownBtn"));
    grpBtns->addWidget(m_navGroupToggle);
    grpBtns->addWidget(m_navGroupUp);
    grpBtns->addWidget(m_navGroupDown);
    leftCol->addWidget(m_navGroupsTitle);
    leftCol->addWidget(m_navGroupList, 1);
    leftCol->addWidget(grpBtnHost);

    auto* rightCol = new QVBoxLayout;
    rightCol->setSpacing(8);
    m_navToolsTitle = ui::label({}, 10, ui::Tone::Secondary, card);
    m_navToolList = new QListWidget(card);
    m_navToolList->setObjectName(QStringLiteral("navToolList"));
    m_navToolList->setMinimumSize(0, 200);
    auto* toolBtnHost = new QWidget(card);
    auto* toolBtns = new ElaFlowLayout(toolBtnHost, 0, 6, 6);
    toolBtns->setContentsMargins(0, 0, 0, 0);
    m_navToolToggle = new ElaPushButton(toolBtnHost);
    m_navToolToggle->setObjectName(QStringLiteral("navToolToggleBtn"));
    m_navToolUp = new ElaPushButton(toolBtnHost);
    m_navToolUp->setObjectName(QStringLiteral("navToolUpBtn"));
    m_navToolDown = new ElaPushButton(toolBtnHost);
    m_navToolDown->setObjectName(QStringLiteral("navToolDownBtn"));
    toolBtns->addWidget(m_navToolToggle);
    toolBtns->addWidget(m_navToolUp);
    toolBtns->addWidget(m_navToolDown);
    rightCol->addWidget(m_navToolsTitle);
    rightCol->addWidget(m_navToolList, 1);
    rightCol->addWidget(toolBtnHost);

    m_navSplitLayout->addLayout(leftCol, 1);
    m_navSplitLayout->addLayout(rightCol, 1);
    box->addLayout(m_navSplitLayout);

    m_navJsonPreview = new QPlainTextEdit(card);
    m_navJsonPreview->setObjectName(QStringLiteral("navJsonPreview"));
    m_navJsonPreview->setFont(ui::monoFont(9));
    m_navJsonPreview->setReadOnly(true);
    m_navJsonPreview->setMaximumHeight(160);
    m_navJsonPreview->hide();
    box->addWidget(m_navJsonPreview);

    layout->addWidget(card);
    layout->addStretch(1);

    connect(m_navGroupList, &QListWidget::currentRowChanged, this, [this] {
        refreshNavToolsList();
        updateButtonStates();
    });
    connect(m_navToolList, &QListWidget::currentRowChanged, this, [this] {
        updateButtonStates();
    });
    connect(m_navGroupToggle, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navGroupList->currentItem()) return;
        const QString id = m_navGroupList->currentItem()->data(Qt::UserRole).toString();
        const bool curVis = m_navGroupList->currentItem()->data(Qt::UserRole + 1).toBool();
        if (m_navigation->setGroupVisible(id, !curVis)) persistNavigationChange();
    });
    connect(m_navGroupUp, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navGroupList->currentItem()) return;
        const QString id = m_navGroupList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveGroup(id, -1)) persistNavigationChange();
    });
    connect(m_navGroupDown, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navGroupList->currentItem()) return;
        const QString id = m_navGroupList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveGroup(id, 1)) persistNavigationChange();
    });
    connect(m_navToolToggle, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navToolList->currentItem()) return;
        const QString id = m_navToolList->currentItem()->data(Qt::UserRole).toString();
        const bool curVis = m_navToolList->currentItem()->data(Qt::UserRole + 1).toBool();
        if (m_navigation->setItemVisible(id, !curVis)) persistNavigationChange();
    });
    connect(m_navToolUp, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navToolList->currentItem()) return;
        const QString id = m_navToolList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveItem(id, -1)) persistNavigationChange();
    });
    connect(m_navToolDown, &ElaPushButton::clicked, this, [this] {
        if (!m_navigation || !m_navToolList->currentItem()) return;
        const QString id = m_navToolList->currentItem()->data(Qt::UserRole).toString();
        if (m_navigation->moveItem(id, 1)) persistNavigationChange();
    });
    connect(m_navResetBtn, &ElaPushButton::clicked, this, [this] {
        if (m_confirmDestructive && !m_confirmDestructive(
                tr("Reset Navigation"),
                tr("Reset all category and tool visibility and order back to defaults?"))) {
            return;
        }
        emit navigationResetRequested();
    });
    connect(m_navJsonToggleBtn, &ElaPushButton::clicked, this, [this] {
        const bool show = m_navJsonToggleBtn->isChecked();
        m_navJsonPreview->setVisible(show);
        if (show && m_navigation) {
            m_navJsonPreview->setPlainText(
                QString::fromUtf8(QJsonDocument(m_navigation->toJson()).toJson(QJsonDocument::Indented)));
        }
    });

    const bool hasNav = m_tools && m_navigation;
    for (auto* w : std::array<QWidget*, 10>{m_navGroupList, m_navToolList, m_navGroupToggle, m_navGroupUp, m_navGroupDown,
                                            m_navToolToggle, m_navToolUp, m_navToolDown, m_navResetBtn, m_navJsonToggleBtn}) {
        w->setEnabled(hasNav);
    }
}

void SettingsNavigationTab::updateResponsiveLayout(const int viewportWidth)
{
    if (!m_navSplitLayout) return;
    const bool stack = (viewportWidth > 0 && viewportWidth < kNavStackBreakpoint);
    m_navSplitLayout->setDirection(stack ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}

void SettingsNavigationTab::updateButtonStates()
{
    if (!m_tools || !m_navigation) return;

    const int gRow = m_navGroupList->currentRow();
    const int gCount = m_navGroupList->count();
    m_navGroupToggle->setEnabled(gRow >= 0);
    m_navGroupUp->setEnabled(gRow > 0);
    m_navGroupDown->setEnabled(gRow >= 0 && gRow < gCount - 1);

    const int tRow = m_navToolList->currentRow();
    const int tCount = m_navToolList->count();
    m_navToolToggle->setEnabled(tRow >= 0);
    m_navToolUp->setEnabled(tRow > 0);
    m_navToolDown->setEnabled(tRow >= 0 && tRow < tCount - 1);
}

void SettingsNavigationTab::persistNavigationChange()
{
    if (!m_navigation) return;
    m_settings.setNavigationConfigJson(m_navigation->toJson());
    refreshNavigationView();
}

void SettingsNavigationTab::refreshNavigationView()
{
    if (!m_tools || !m_navigation || !m_navGroupList) return;
    const QString prevGroup = m_navGroupList->currentItem()
        ? m_navGroupList->currentItem()->data(Qt::UserRole).toString()
        : QString();

    const QColor mutedColor = ui::activePalette().textMuted;
    const QSignalBlocker blocker(m_navGroupList);
    m_navGroupList->clear();
    const auto sections = m_navigation->allSections(*m_tools);
    int selectRow = 0;
    for (int i = 0; i < sections.size(); ++i) {
        const auto& sec = sections[i];
        int visCount = 0;
        for (const auto& item : sec.items) if (item.visible) ++visCount;
        const QString title = QCoreApplication::translate("Navigation", sec.group.name.toUtf8().constData());
        const QString prefix = sec.group.visible ? QStringLiteral("[✓] ") : QStringLiteral("[×] ");
        auto* li = new QListWidgetItem(QStringLiteral("%1%2 (%3/%4)")
            .arg(prefix, title).arg(visCount).arg(sec.items.size()));
        li->setData(Qt::UserRole, sec.group.id);
        li->setData(Qt::UserRole + 1, sec.group.visible);
        if (!sec.group.visible) {
            li->setForeground(mutedColor);
            QFont f = li->font();
            f.setItalic(true);
            li->setFont(f);
        }
        m_navGroupList->addItem(li);
        if (sec.group.id == prevGroup) selectRow = i;
    }
    if (m_navGroupList->count() > 0) m_navGroupList->setCurrentRow(selectRow);
    refreshNavToolsList();
    updateButtonStates();
    if (m_navJsonPreview && m_navJsonPreview->isVisible()) {
        m_navJsonPreview->setPlainText(
            QString::fromUtf8(QJsonDocument(m_navigation->toJson()).toJson(QJsonDocument::Indented)));
    }
}

void SettingsNavigationTab::refreshNavToolsList()
{
    if (!m_tools || !m_navigation || !m_navToolList) return;
    const QString prevTool = m_navToolList->currentItem()
        ? m_navToolList->currentItem()->data(Qt::UserRole).toString()
        : QString();
    const QString groupId = m_navGroupList && m_navGroupList->currentItem()
        ? m_navGroupList->currentItem()->data(Qt::UserRole).toString()
        : QString();

    const QColor mutedColor = ui::activePalette().textMuted;
    const QSignalBlocker blocker(m_navToolList);
    m_navToolList->clear();
    if (groupId.isEmpty()) {
        updateButtonStates();
        return;
    }

    int selectRow = 0;
    for (const auto& sec : m_navigation->allSections(*m_tools)) {
        if (sec.group.id != groupId) continue;
        for (const auto& item : sec.items) {
            const auto tool = m_tools->findTool(item.toolId);
            if (!tool) continue;
            const QString title = QCoreApplication::translate("Tools", tool->name.toUtf8().constData());
            const QString prefix = item.visible ? QStringLiteral("[✓] ") : QStringLiteral("[×] ");
            auto* li = new QListWidgetItem(prefix + title);
            li->setData(Qt::UserRole, item.toolId);
            li->setData(Qt::UserRole + 1, item.visible);
            if (!item.visible) {
                li->setForeground(mutedColor);
                QFont f = li->font();
                f.setItalic(true);
                li->setFont(f);
            }
            m_navToolList->addItem(li);
            if (item.toolId == prevTool) selectRow = m_navToolList->count() - 1;
        }
        break;
    }
    if (m_navToolList->count() > 0) m_navToolList->setCurrentRow(selectRow);
    updateButtonStates();
}

void SettingsNavigationTab::retranslate()
{
    m_navHeading->setText(tr("Customize Navigation & Tool Order"));
    m_navInfo->setText(tr("Show, hide, or reorder categories and tools. Changes apply immediately to the sidebar and Home page and persist to navigation.json."));
    m_navGroupsTitle->setText(tr("Categories"));
    m_navToolsTitle->setText(tr("Tools in selected category"));
    ui::setButtonText(m_navGroupToggle, tr("Show / Hide"));
    ui::setButtonText(m_navGroupUp, tr("Move up"));
    ui::setButtonText(m_navGroupDown, tr("Move down"));
    ui::setButtonText(m_navToolToggle, tr("Show / Hide"));
    ui::setButtonText(m_navToolUp, tr("Move up"));
    ui::setButtonText(m_navToolDown, tr("Move down"));
    ui::setButtonText(m_navResetBtn, tr("Reset defaults"));
    ui::setButtonText(m_navJsonToggleBtn, tr("Preview JSON"));
    refreshNavigationView();
}
