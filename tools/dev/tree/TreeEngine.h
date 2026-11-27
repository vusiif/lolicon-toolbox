#pragma once
#include "TreeTypes.h"
#include <QString>
#include <QStringList>

namespace tree_generator {

class TreeEngine {
public:
    static TreeResult generate(const QString& rootPath, const TreeOptions& options);
    static QString formatSize(qint64 bytes);
    static QString renderAscii(const TreeNode& root, const TreeOptions& options);
    static QString renderMarkdown(const TreeNode& root, const TreeOptions& options);
    static QString renderJson(const TreeNode& root, const TreeOptions& options);

};

} // namespace tree_generator
