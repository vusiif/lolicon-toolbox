#include "TreeEngine.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QTextStream>
#include <QRegularExpression>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <algorithm>

namespace tree_generator {

static const QStringList kCommonIgnores = {
    ".git", ".svn", ".hg", "node_modules", "build", "cmake-build-debug",
    "cmake-build-release", ".vs", ".vscode", ".idea", "__pycache__",
    "dist", "target", ".DS_Store", "Thumbs.db", ".gradle", "venv",
    ".venv", ".pytest_cache"
};

QString TreeEngine::formatSize(qint64 bytes)
{
    if (bytes < 1024) {
        return QString("%1 B").arg(bytes);
    } else if (bytes < 1024 * 1024) {
        return QString("%1 KB").arg(bytes / 1024.0, 0, 'f', 1);
    } else if (bytes < 1024LL * 1024 * 1024) {
        return QString("%1 MB").arg(bytes / (1024.0 * 1024.0), 0, 'f', 1);
    } else {
        return QString("%1 GB").arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
    }
}

QStringList TreeEngine::parseGitignore(const QString& dirPath)
{
    QStringList patterns;
    QString gitignorePath = QDir(dirPath).filePath(".gitignore");
    QFile file(gitignorePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return patterns;
    }

    QTextStream in(&file);
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith('#')) {
            continue;
        }
        // Normalize trailing slashes
        if (line.endsWith('/')) {
            line.chop(1);
        }
        // Normalize leading slashes
        if (line.startsWith('/')) {
            line.remove(0, 1);
        }
        if (!line.isEmpty()) {
            patterns.append(line);
        }
    }
    return patterns;
}

bool TreeEngine::shouldExclude(const QString& name,
                               const QString& relPath,
                               bool isDir,
                               const TreeOptions& options,
                               const QStringList& gitignorePatterns)
{
    // 1. Hidden file check
    if (!options.showHidden && name.startsWith('.')) {
        return true;
    }

    // 2. Directories-only filter
    if (options.directoriesOnly && !isDir) {
        return true;
    }

    // 3. Common ignores
    if (options.ignoreCommon) {
        for (const QString& ignore : kCommonIgnores) {
            if (name.compare(ignore, Qt::CaseInsensitive) == 0) {
                return true;
            }
        }
        if (name.startsWith("cmake-build-", Qt::CaseInsensitive)) {
            return true;
        }
    }

    // 4. Gitignore patterns
    if (options.useGitignore) {
        for (const QString& pattern : gitignorePatterns) {
            if (QDir::match(pattern, name) || (!relPath.isEmpty() && QDir::match(pattern, relPath))) {
                return true;
            }
        }
    }

    // 5. Custom exclude patterns
    for (const QString& pattern : options.customExcludePatterns) {
        QString trimmed = pattern.trimmed();
        if (!trimmed.isEmpty() && QDir::match(trimmed, name)) {
            return true;
        }
    }

    // 6. Custom include patterns (only affects files)
    if (!isDir && !options.customIncludePatterns.isEmpty()) {
        bool matchedAny = false;
        for (const QString& pattern : options.customIncludePatterns) {
            QString trimmed = pattern.trimmed();
            if (!trimmed.isEmpty() && QDir::match(trimmed, name)) {
                matchedAny = true;
                break;
            }
        }
        if (!matchedAny) {
            return true; // Exclude if not in include patterns
        }
    }

    return false;
}

TreeNode TreeEngine::scanDirectory(const QString& currentPath,
                                   const QString& relativePath,
                                   int currentDepth,
                                   const TreeOptions& options,
                                   const QStringList& gitignorePatterns,
                                   int& dirCount,
                                   int& fileCount,
                                   qint64& totalSize)
{
    QDir dir(currentPath);
    TreeNode node;
    node.name = QFileInfo(currentPath).fileName();
    if (node.name.isEmpty()) {
        node.name = currentPath;
    }
    node.relativePath = relativePath;
    node.isDir = true;

    // Check if we hit max depth limit for children
    if (options.maxDepth > 0 && currentDepth >= options.maxDepth) {
        return node;
    }

    QDir::Filters filters = QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot;
    if (options.showHidden) {
        filters |= QDir::Hidden;
    }

    QFileInfoList entries = dir.entryInfoList(filters, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);

    for (const QFileInfo& info : entries) {
        QString childName = info.fileName();
        QString childRel = relativePath.isEmpty() ? childName : (relativePath + "/" + childName);
        bool childIsDir = info.isDir();

        if (shouldExclude(childName, childRel, childIsDir, options, gitignorePatterns)) {
            continue;
        }

        if (childIsDir) {
            dirCount++;
            TreeNode childNode = scanDirectory(info.absoluteFilePath(),
                                               childRel,
                                               currentDepth + 1,
                                               options,
                                               gitignorePatterns,
                                               dirCount,
                                               fileCount,
                                               totalSize);
            node.children.append(childNode);
        } else {
            fileCount++;
            qint64 fileSize = info.size();
            totalSize += fileSize;

            TreeNode fileNode;
            fileNode.name = childName;
            fileNode.relativePath = childRel;
            fileNode.isDir = false;
            fileNode.size = fileSize;
            node.children.append(fileNode);
        }
    }

    return node;
}

static void renderAsciiHelper(const QList<TreeNode>& nodes,
                              const QString& prefix,
                              bool showIcons,
                              bool showSize,
                              QStringList& lines)
{
    for (int i = 0; i < nodes.size(); ++i) {
        const TreeNode& node = nodes[i];
        bool isLast = (i == nodes.size() - 1);
        QString branch = isLast ? "└── " : "├── ";
        QString icon = showIcons ? (node.isDir ? "📁 " : "📄 ") : "";
        QString sizeStr = (showSize && !node.isDir) ? QString(" (%1)").arg(TreeEngine::formatSize(node.size)) : "";
        QString nameStr = node.isDir ? (node.name + "/") : node.name;

        lines.append(prefix + branch + icon + nameStr + sizeStr);

        if (node.isDir && !node.children.isEmpty()) {
            QString childPrefix = prefix + (isLast ? "    " : "│   ");
            renderAsciiHelper(node.children, childPrefix, showIcons, showSize, lines);
        }
    }
}

QString TreeEngine::renderAscii(const TreeNode& root, const TreeOptions& options)
{
    QStringList lines;
    QString rootIcon = options.showIcons ? "📁 " : "";
    lines.append(rootIcon + root.name + "/");

    renderAsciiHelper(root.children, "", options.showIcons, options.showSize, lines);
    return lines.join("\n");
}

static void renderMarkdownHelper(const QList<TreeNode>& nodes,
                                 int indentLevel,
                                 bool showIcons,
                                 bool showSize,
                                 QStringList& lines)
{
    QString indent(indentLevel * 2, ' ');
    for (const TreeNode& node : nodes) {
        QString icon = showIcons ? (node.isDir ? "📁 " : "📄 ") : "";
        QString sizeStr = (showSize && !node.isDir) ? QString(" *(%1)*").arg(TreeEngine::formatSize(node.size)) : "";
        QString nameStr = node.isDir ? QString("**%1/**").arg(node.name) : QString("`%1`").arg(node.name);

        lines.append(QString("%1- %2%3%4").arg(indent, icon, nameStr, sizeStr));

        if (node.isDir && !node.children.isEmpty()) {
            renderMarkdownHelper(node.children, indentLevel + 1, showIcons, showSize, lines);
        }
    }
}

QString TreeEngine::renderMarkdown(const TreeNode& root, const TreeOptions& options)
{
    QStringList lines;
    QString rootIcon = options.showIcons ? "📁 " : "";
    lines.append(QString("- %1**%2/**").arg(rootIcon, root.name));

    renderMarkdownHelper(root.children, 1, options.showIcons, options.showSize, lines);
    return lines.join("\n");
}

static QJsonObject nodeToJson(const TreeNode& node, bool showSize)
{
    QJsonObject obj;
    obj["name"] = node.name;
    obj["type"] = node.isDir ? "directory" : "file";
    if (!node.isDir && showSize) {
        obj["size"] = node.size;
        obj["sizeFormatted"] = TreeEngine::formatSize(node.size);
    }
    if (node.isDir) {
        QJsonArray childrenArr;
        for (const TreeNode& child : node.children) {
            childrenArr.append(nodeToJson(child, showSize));
        }
        obj["children"] = childrenArr;
    }
    return obj;
}

QString TreeEngine::renderJson(const TreeNode& root, const TreeOptions& options)
{
    QJsonObject rootObj = nodeToJson(root, options.showSize);
    QJsonDocument doc(rootObj);
    return QString::fromUtf8(doc.toJson(QJsonDocument::Indented));
}

TreeResult TreeEngine::generate(const QString& rootPath, const TreeOptions& options)
{
    TreeResult result;
    result.rootPath = rootPath;

    QFileInfo rootInfo(rootPath);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        result.success = false;
        result.errorMessage = "Specified path does not exist or is not a directory.";
        return result;
    }

    QStringList gitignorePatterns;
    if (options.useGitignore) {
        gitignorePatterns = parseGitignore(rootPath);
    }

    int dirCount = 0;
    int fileCount = 0;
    qint64 totalSize = 0;

    TreeNode rootNode = scanDirectory(QDir::cleanPath(rootPath),
                                      "",
                                      0,
                                      options,
                                      gitignorePatterns,
                                      dirCount,
                                      fileCount,
                                      totalSize);

    result.dirCount = dirCount;
    result.fileCount = fileCount;
    result.totalSize = totalSize;
    result.success = true;

    switch (options.format) {
    case TreeFormat::AsciiTree:
        result.renderedText = renderAscii(rootNode, options);
        break;
    case TreeFormat::MarkdownList:
        result.renderedText = renderMarkdown(rootNode, options);
        break;
    case TreeFormat::JsonTree:
        result.renderedText = renderJson(rootNode, options);
        break;
    }

    return result;
}

} // namespace tree_generator
