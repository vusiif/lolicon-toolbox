#pragma once
#include <ElaWidgetToolsDef.h>
#include <QString>

struct NavigationGroup
{
    QString id;
    QString name; // Translation source in the Navigation context.
    int order = 0;
    bool visible = true;
    ElaIconType::IconName icon = ElaIconType::Folder;
};
