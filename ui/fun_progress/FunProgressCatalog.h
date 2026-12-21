#pragma once

#include "FunProgressTypes.h"

#include <QList>
#include <QString>
#include <memory>

namespace ui {

const QList<FunProgressInfo>& allFunProgressStyles();
const FunProgressInfo* findFunProgressStyle(const QString& id);
QString localizedFunProgressName(const FunProgressInfo& info);
QString localizedFunProgressSubtitle(const FunProgressInfo& info);
QString localizedFunProgressHint(const FunProgressInfo& info);
QString localizedFunCategoryName(FunProgressCategory category);
QString pickRandomFunProgressStyleId(bool compactOnly = false, const QString& excludeId = {});
std::unique_ptr<IFunProgressRenderer> createFunProgressRenderer(const QString& id);

namespace fun {
std::unique_ptr<IFunProgressRenderer> createBaseFunRenderer(const QString& id);
std::unique_ptr<IFunProgressRenderer> createPhysicsFunRenderer(const QString& id);
std::unique_ptr<IFunProgressRenderer> createFourthWallFunRenderer(const QString& id);
std::unique_ptr<IFunProgressRenderer> createMetaFunRenderer(const QString& id);
} // namespace fun

} // namespace ui
