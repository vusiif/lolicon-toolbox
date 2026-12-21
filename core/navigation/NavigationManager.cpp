#include "NavigationManager.h"
#include "tool/ToolRegistry.h"
#include <QHash>
#include <QJsonArray>
#include <algorithm>

bool NavigationManager::addGroup(const NavigationGroup& group)
{
    if (group.id.trimmed().isEmpty() || group.name.trimmed().isEmpty()) return false;
    for (const auto& existing : m_groups)
        if (existing.id == group.id) return false;
    m_groups.append(group);
    return true;
}

bool NavigationManager::addItem(const NavigationItem& item)
{
    if (item.toolId.trimmed().isEmpty()) return false;
    for (const auto& existing : m_items)
        if (existing.toolId == item.toolId) return false;
    for (const auto& group : m_groups) {
        if (group.id == item.groupId) {
            m_items.append(item);
            return true;
        }
    }
    return false;
}

QList<NavigationSection> NavigationManager::sections(const ToolRegistry& tools) const
{
    auto groups = m_groups;
    std::ranges::sort(groups, [](const auto& a, const auto& b) {
        return a.order == b.order ? a.id < b.id : a.order < b.order;
    });
    QList<NavigationSection> result;
    for (const auto& group : groups) {
        if (!group.visible) continue;
        NavigationSection section{.group = group, .items = {}};
        for (const auto& item : m_items)
            if (item.groupId == group.id && item.visible && tools.contains(item.toolId))
                section.items.append(item);
        std::ranges::sort(section.items, [](const auto& a, const auto& b) {
            return a.order == b.order ? a.toolId < b.toolId : a.order < b.order;
        });
        // Don't display categories that have no available, visible tools.
        if (!section.items.isEmpty()) result.append(section);
    }
    return result;
}

QList<NavigationSection> NavigationManager::allSections(const ToolRegistry& tools) const
{
    auto groups = m_groups;
    std::ranges::sort(groups, [](const auto& a, const auto& b) {
        return a.order == b.order ? a.id < b.id : a.order < b.order;
    });
    QList<NavigationSection> result;
    for (const auto& group : groups) {
        NavigationSection section{.group = group, .items = {}};
        for (const auto& item : m_items)
            if (item.groupId == group.id && tools.contains(item.toolId))
                section.items.append(item);
        std::ranges::sort(section.items, [](const auto& a, const auto& b) {
            return a.order == b.order ? a.toolId < b.toolId : a.order < b.order;
        });
        if (!section.items.isEmpty()) result.append(section);
    }
    return result;
}

void NavigationManager::normalizeGroupOrders()
{
    std::ranges::sort(m_groups, [](const auto& a, const auto& b) {
        return a.order == b.order ? a.id < b.id : a.order < b.order;
    });
    for (int i = 0; i < m_groups.size(); ++i)
        m_groups[i].order = (i + 1) * 10;
}

void NavigationManager::normalizeItemOrders(const QString& groupId)
{
    QList<int> indices;
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].groupId == groupId) indices.append(i);
    std::ranges::sort(indices, [this](const int a, const int b) {
        const auto& ia = m_items[a];
        const auto& ib = m_items[b];
        return ia.order == ib.order ? ia.toolId < ib.toolId : ia.order < ib.order;
    });
    for (int k = 0; k < indices.size(); ++k)
        m_items[indices[k]].order = (k + 1) * 10;
}

bool NavigationManager::setGroupVisible(const QString& groupId, const bool visible)
{
    for (auto& g : m_groups) {
        if (g.id == groupId) {
            if (g.visible == visible) return false;
            g.visible = visible;
            return true;
        }
    }
    return false;
}

bool NavigationManager::moveGroup(const QString& groupId, const int delta)
{
    if (delta == 0) return false;
    normalizeGroupOrders();
    int idx = -1;
    for (int i = 0; i < m_groups.size(); ++i)
        if (m_groups[i].id == groupId) { idx = i; break; }
    const qsizetype target = static_cast<qsizetype>(idx) + static_cast<qsizetype>(delta);
    if (idx < 0 || target < 0 || target >= m_groups.size()) return false;
    const NavigationGroup moved = m_groups.takeAt(idx);
    m_groups.insert(target, moved);
    for (int i = 0; i < m_groups.size(); ++i)
        m_groups[i].order = (i + 1) * 10;
    return true;
}

bool NavigationManager::setItemVisible(const QString& toolId, const bool visible)
{
    for (auto& item : m_items) {
        if (item.toolId == toolId) {
            if (item.visible == visible) return false;
            item.visible = visible;
            return true;
        }
    }
    return false;
}

bool NavigationManager::moveItem(const QString& toolId, const int delta)
{
    if (delta == 0) return false;
    QString groupId;
    for (const auto& item : m_items)
        if (item.toolId == toolId) { groupId = item.groupId; break; }
    if (groupId.isEmpty()) return false;

    normalizeItemOrders(groupId);
    QList<int> indices;
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].groupId == groupId) indices.append(i);
    std::ranges::sort(indices, [this](const int a, const int b) {
        return m_items[a].order < m_items[b].order;
    });
    int pos = -1;
    for (int k = 0; k < indices.size(); ++k)
        if (m_items[indices[k]].toolId == toolId) { pos = k; break; }
    const qsizetype target = static_cast<qsizetype>(pos) + static_cast<qsizetype>(delta);
    if (pos < 0 || target < 0 || target >= indices.size()) return false;
    const int movedIdx = indices.takeAt(pos);
    indices.insert(target, movedIdx);
    for (int k = 0; k < indices.size(); ++k)
        m_items[indices[k]].order = (k + 1) * 10;
    return true;
}

QJsonObject NavigationManager::toJson() const
{
    auto groups = m_groups;
    std::ranges::sort(groups, [](const auto& a, const auto& b) {
        return a.order == b.order ? a.id < b.id : a.order < b.order;
    });
    QJsonArray groupArr;
    for (int i = 0; i < groups.size(); ++i) {
        groupArr.append(QJsonObject{
            {QStringLiteral("id"), groups[i].id},
            {QStringLiteral("visible"), groups[i].visible},
            {QStringLiteral("order"), (i + 1) * 10},
        });
    }

    QJsonArray itemArr;
    for (const auto& g : groups) {
        QList<NavigationItem> groupItems;
        for (const auto& item : m_items)
            if (item.groupId == g.id) groupItems.append(item);
        std::ranges::sort(groupItems, [](const auto& a, const auto& b) {
            return a.order == b.order ? a.toolId < b.toolId : a.order < b.order;
        });
        for (int k = 0; k < groupItems.size(); ++k) {
            itemArr.append(QJsonObject{
                {QStringLiteral("id"), groupItems[k].toolId},
                {QStringLiteral("group"), groupItems[k].groupId},
                {QStringLiteral("visible"), groupItems[k].visible},
                {QStringLiteral("order"), (k + 1) * 10},
            });
        }
    }

    return QJsonObject{
        {QStringLiteral("schema_version"), SchemaVersion},
        {QStringLiteral("groups"), groupArr},
        {QStringLiteral("items"), itemArr},
    };
}

bool NavigationManager::applyJson(const QJsonObject& json)
{
    if (json.value(QStringLiteral("schema_version")).toInt() != SchemaVersion) return false;
    const auto groupsVal = json.value(QStringLiteral("groups"));
    const auto itemsVal = json.value(QStringLiteral("items"));
    if (!groupsVal.isArray() && !itemsVal.isArray()) return false;

    constexpr int kMinOrder = -1000000;
    constexpr int kMaxOrder = 1000000;

    // Forward/backward compatible merge: known IDs receive saved order/visibility;
    // newly introduced tools/groups keep default visibility and append cleanly after saved items;
    // removed/unknown IDs in JSON are safely ignored.
    if (groupsVal.isArray()) {
        struct SavedGroup { int order = 0; bool visible = true; };
        QHash<QString, SavedGroup> savedGroups;
        bool hasSavedGroups = false;
        int maxOrder = 0;
        int seq = 0;
        for (const auto& val : groupsVal.toArray()) {
            if (!val.isObject()) continue;
            const auto o = val.toObject();
            const auto id = o.value(QStringLiteral("id")).toString().trimmed();
            if (id.isEmpty() || savedGroups.contains(id)) continue;
            const double rawOrder = o.value(QStringLiteral("order")).isDouble()
                ? o.value(QStringLiteral("order")).toDouble()
                : static_cast<double>((++seq) * 10);
            const int order = static_cast<int>(std::clamp(rawOrder,
                static_cast<double>(kMinOrder), static_cast<double>(kMaxOrder)));
            const bool visible = o.value(QStringLiteral("visible")).toBool(true);
            savedGroups.insert(id, {order, visible});
            maxOrder = hasSavedGroups ? std::max(maxOrder, order) : order;
            hasSavedGroups = true;
        }
        int nextNewOrder = maxOrder + 10;
        for (auto& g : m_groups) {
            if (const auto it = savedGroups.constFind(g.id); it != savedGroups.constEnd()) {
                g.order = it->order;
                g.visible = it->visible;
            } else {
                g.order = nextNewOrder;
                nextNewOrder += 10;
            }
        }
        normalizeGroupOrders();
    }

    if (itemsVal.isArray()) {
        struct SavedItem { int order = 0; bool visible = true; };
        QHash<QString, SavedItem> savedItems;
        QHash<QString, int> maxOrderByGroup;
        int seq = 0;
        for (const auto& val : itemsVal.toArray()) {
            if (!val.isObject()) continue;
            const auto o = val.toObject();
            const auto id = o.value(QStringLiteral("id")).toString().trimmed();
            if (id.isEmpty() || savedItems.contains(id)) continue;
            const double rawOrder = o.value(QStringLiteral("order")).isDouble()
                ? o.value(QStringLiteral("order")).toDouble()
                : static_cast<double>((++seq) * 10);
            const int order = static_cast<int>(std::clamp(rawOrder,
                static_cast<double>(kMinOrder), static_cast<double>(kMaxOrder)));
            const bool visible = o.value(QStringLiteral("visible")).toBool(true);
            savedItems.insert(id, {order, visible});
        }
        for (const auto& item : m_items) {
            if (const auto it = savedItems.constFind(item.toolId); it != savedItems.constEnd()) {
                if (maxOrderByGroup.contains(item.groupId)) {
                    maxOrderByGroup[item.groupId] = std::max(maxOrderByGroup.value(item.groupId), it->order);
                } else {
                    maxOrderByGroup.insert(item.groupId, it->order);
                }
            }
        }
        QHash<QString, int> nextNewOrderByGroup;
        for (auto& item : m_items) {
            if (const auto it = savedItems.constFind(item.toolId); it != savedItems.constEnd()) {
                item.order = it->order;
                item.visible = it->visible;
            } else {
                auto nextIt = nextNewOrderByGroup.find(item.groupId);
                if (nextIt == nextNewOrderByGroup.end()) {
                    const int base = maxOrderByGroup.contains(item.groupId) ? maxOrderByGroup.value(item.groupId) : 0;
                    nextIt = nextNewOrderByGroup.insert(item.groupId, base + 10);
                }
                item.order = *nextIt;
                *nextIt += 10;
            }
        }
        for (const auto& g : m_groups) normalizeItemOrders(g.id);
    }

    return true;
}
