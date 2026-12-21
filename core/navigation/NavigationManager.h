#pragma once
#include "NavigationGroup.h"
#include "NavigationItem.h"
#include <QJsonObject>
#include <QList>

class ToolRegistry;

struct NavigationSection
{
    NavigationGroup group;
    QList<NavigationItem> items;
};

// Navigation placement is separate from tool implementation and registration.
class NavigationManager
{
public:
    static constexpr int SchemaVersion = 1;

    bool addGroup(const NavigationGroup& group);
    bool addItem(const NavigationItem& item);

    // Visible groups (with at least one visible registered tool), sorted by order.
    QList<NavigationSection> sections(const ToolRegistry& tools) const;
    // All groups (including hidden) with all registered items (including hidden), for settings editors.
    QList<NavigationSection> allSections(const ToolRegistry& tools) const;

    const QList<NavigationGroup>& groups() const { return m_groups; }
    const QList<NavigationItem>& items() const { return m_items; }

    bool setGroupVisible(const QString& groupId, bool visible);
    bool moveGroup(const QString& groupId, int delta);
    bool setItemVisible(const QString& toolId, bool visible);
    bool moveItem(const QString& toolId, int delta);

    QJsonObject toJson() const;
    bool applyJson(const QJsonObject& json);

private:
    void normalizeGroupOrders();
    void normalizeItemOrders(const QString& groupId);

    QList<NavigationGroup> m_groups;
    QList<NavigationItem> m_items;
};
