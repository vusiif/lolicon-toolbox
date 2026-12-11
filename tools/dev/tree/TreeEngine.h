#pragma once
#include "TreeTypes.h"
#include <QString>
#include <QStringList>
#include <atomic>
#include <memory>

namespace tree_generator {

class TreeEngine {
public:
    static TreeResult generate(const QString& rootPath,
                               const TreeOptions& options,
                               const std::shared_ptr<std::atomic_bool>& cancelled = {});
    static QString formatSize(qint64 bytes);
    static QString renderAscii(const TreeNode& root, const TreeOptions& options);
    static QString renderMarkdown(const TreeNode& root, const TreeOptions& options);
    static QString renderJson(const TreeNode& root, const TreeOptions& options);

};

} // namespace tree_generator
