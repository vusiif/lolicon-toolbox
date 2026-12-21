#pragma once
#include "RenameTypes.h"
#include <QStringList>
#include <QList>
#include <atomic>

namespace batch_rename {

class RenameEngine {
public:
    // File name validation against OS restrictions
    static bool isValidFileName(const QString& name);

    // Case transformation helpers (Lower, Upper, Title, Camel, Snake, Kebab)
    static QString transformCase(const QString& text, CaseTransformType type);

    // Compute new file name according to a rule and index
    static QString computeNewName(const QString& originalFullName, int index, const RenameRule& rule);

    // Generate full preview with conflict detection for a list of file paths
    static QList<FileRenameItem> generatePreview(const QStringList& filePaths, const RenameRule& rule);

    // Execute rename operation with two-stage temporary swap to prevent circular collision
    static RenameBatchResult execute(QList<FileRenameItem>& items, const std::atomic_bool* cancel = nullptr);

    // Rollback previous rename operation
    static RenameRollbackResult rollback(const QList<RenameHistoryEntry>& history);
};

} // namespace batch_rename
