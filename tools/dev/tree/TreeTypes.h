#pragma once
#include <QString>
#include <QStringList>
#include <QList>

namespace tree_generator {

enum class TreeFormat {
    AsciiTree,      // ├── child1 \n └── child2
    MarkdownList,   // - child1 \n   - child2
    JsonTree        // { "name": "...", "children": [...] }
};

struct TreeOptions {
    int maxDepth = 4;                 // 0 means unlimited
    int maxEntries = 50000;           // Hard upper bound on scanned entries
    bool directoriesOnly = false;
    bool showHidden = false;
    bool showSize = false;
    bool showIcons = false;           // 📁 for dir, 📄 for file
    bool useGitignore = true;
    bool ignoreCommon = true;         // Ignore .git, node_modules, build, etc.
    QStringList customExcludePatterns; // e.g. *.tmp, *.log
    QStringList customIncludePatterns; // e.g. *.cpp, *.h
    TreeFormat format = TreeFormat::AsciiTree;
};

struct TreeNode {
    QString name;
    QString relativePath;
    bool isDir = false;
    qint64 size = 0;
    QList<TreeNode> children;
};

struct TreeResult {
    QString renderedText;
    int dirCount = 0;
    int fileCount = 0;
    qint64 totalSize = 0;
    QString rootPath;
    bool success = false;
    bool truncated = false;
    QString errorMessage;
};

} // namespace tree_generator
