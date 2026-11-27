#pragma once
#include "TreeTypes.h"
#include <QString>
#include <QStringList>

namespace tree_generator {

class TreeEngine {
public:
    static TreeResult generate(const QString& rootPath, const TreeOptions& options);
    static QString formatSize(qint64 bytes);
    static QStringList parseGitignore(const QString& dirPath);

    static bool shouldExclude(const QString& name,
                              const QString& relPath,
                              bool isDir,
                              const TreeOptions& options,
                              const QStringList& gitignorePatterns);

    static QString renderAscii(const TreeNode& root, const TreeOptions& options);
    static QString renderMarkdown(const TreeNode& root, const TreeOptions& options);
    static QString renderJson(const TreeNode& root, const TreeOptions& options);

private:
    static TreeNode scanDirectory(const QString& currentPath,
                                  const QString& relativePath,
                                  int currentDepth,
                                  const TreeOptions& options,
                                  const QStringList& gitignorePatterns,
                                  int& dirCount,
                                  int& fileCount,
                                  qint64& totalSize);
};

} // namespace tree_generator
