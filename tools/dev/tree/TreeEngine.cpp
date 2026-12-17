#include "TreeEngine.h"
#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QSet>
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

namespace {

struct GitignoreRule
{
    QRegularExpression expression;
    qsizetype prefixLength;
    bool fromIgnoreDirectory;
    bool directoriesOnly;
    bool excludes;
};

QRegularExpression compileGitignorePattern(QStringView pattern)
{
    QString regex = QStringLiteral("\\A");
    bool lastWasGlobstarDir = false;
    for (qsizetype pos = 0; pos < pattern.size(); ++pos) {
        const QChar token = pattern[pos];
        if (token == '\\' && pos + 1 < pattern.size()) {
            regex += QRegularExpression::escape(pattern.mid(++pos, 1));
            lastWasGlobstarDir = false;
        } else if (token == '?') {
            regex += QStringLiteral("[^/]");
            lastWasGlobstarDir = false;
        } else if (token == '*') {
            const qsizetype first = pos;
            while (pos + 1 < pattern.size() && pattern[pos + 1] == '*')
                ++pos;
            const bool componentStart = first == 0 || pattern[first - 1] == '/';
            if (pos > first && componentStart && pos + 1 < pattern.size() && pattern[pos + 1] == '/') {
                if (!lastWasGlobstarDir) {
                    regex += QStringLiteral("(?:[^/]+/)*");
                    lastWasGlobstarDir = true;
                }
                ++pos;
            } else if (pos > first && componentStart && pos + 1 == pattern.size()) {
                if (lastWasGlobstarDir) {
                    static constexpr qsizetype kGlobstarDirLen = 11; // "(?:[^/]+/)*"
                    regex.chop(kGlobstarDirLen);
                }
                regex += QStringLiteral(".*");
                lastWasGlobstarDir = false;
            } else {
                regex += QStringLiteral("[^/]*");
                lastWasGlobstarDir = false;
            }
        } else if (token == '[') {
            lastWasGlobstarDir = false;
            qsizetype close = pos + 1;
            const bool negated = close < pattern.size() && (pattern[close] == '!' || pattern[close] == '^');
            if (negated) ++close;
            if (close < pattern.size() && pattern[close] == ']') ++close;
            for (; close < pattern.size() && pattern[close] != ']'; ++close) {
                if (pattern[close] == '\\' && close + 1 < pattern.size()) {
                    ++close;
                } else if (pattern.mid(close, 2) == u"[:") {
                    const auto endClass = pattern.indexOf(u":]", close + 2);
                    if (endClass >= 0) close = endClass + 1;
                }
            }
            const qsizetype contentStart = pos + (negated ? 2 : 1);
            if (close < pattern.size() && close > contentStart) {
                const QStringView content = pattern.mid(contentStart, close - contentStart);
                regex += negated ? QStringLiteral("(?!/)[^") : QStringLiteral("(?!/)[");
                if (content.startsWith(u']')) {
                    regex += QStringLiteral("\\]");
                    regex += content.mid(1);
                } else {
                    regex += content;
                }
                regex += ']';
                pos = close;
            } else {
                regex += QStringLiteral("\\[");
            }
        } else {
            regex += QRegularExpression::escape(QString(token));
            lastWasGlobstarDir = false;
        }
    }
    regex += QStringLiteral("\\z");
    return QRegularExpression(regex, QRegularExpression::DotMatchesEverythingOption);
}

void appendGitignoreRules(const QString& path, qsizetype prefixLength, QList<GitignoreRule>& rules)
{
    constexpr qint64 kMaxGitignoreBytes = 256 * 1024;
    constexpr qsizetype kMaxGitignoreRules = 2000;
    constexpr qsizetype kMaxGitignoreLineLen = 1024;

    if (rules.size() >= kMaxGitignoreRules) return;

    const QString ignorePath = QDir(path).filePath(".gitignore");
    const QFileInfo ignoreInfo(ignorePath);
    if (ignoreInfo.isSymLink() || ignoreInfo.isJunction()) return;
    QFile file(ignorePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return;

    QByteArray raw = file.read(kMaxGitignoreBytes);
    QTextStream in(&raw, QIODevice::ReadOnly);
    while (!in.atEnd() && rules.size() < kMaxGitignoreRules) {
        QString line = in.readLine();
        if (line.endsWith('\r')) {
            line.chop(1);
        }
        if (line.size() > kMaxGitignoreLineLen) continue;
        while (line.endsWith(' ')) {
            qsizetype escapeCount = 0;
            for (qsizetype i = line.size() - 2; i >= 0 && line[i] == '\\'; --i)
                ++escapeCount;
            if (escapeCount % 2 != 0) break;
            line.chop(1);
        }
        if (line.isEmpty() || line.startsWith('#')) continue;
        const bool excludes = !line.startsWith('!');
        if (!excludes) line.removeFirst();
        const bool directoriesOnly = line.endsWith('/');
        if (directoriesOnly) line.chop(1);
        const bool fromIgnoreDirectory = line.contains('/');
        if (line.startsWith('/')) line.removeFirst();
        if (line.isEmpty()) continue;

        auto expression = compileGitignorePattern(line);
        if (expression.isValid())
            rules.append(GitignoreRule{std::move(expression), prefixLength, fromIgnoreDirectory, directoriesOnly, excludes});
    }
}

bool shouldExclude(const QString& name,
                               const QString& relPath,
                               bool isDir,
                               const TreeOptions& options,
                               const QList<GitignoreRule>& gitignoreRules)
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
    bool gitIgnored = false;
    for (const auto& rule : gitignoreRules) {
        if (!isDir && rule.directoriesOnly) continue;
        const QStringView target = rule.fromIgnoreDirectory ? QStringView(relPath).mid(rule.prefixLength) : QStringView(name);
        if (rule.expression.matchView(target).hasMatch()) {
            gitIgnored = rule.excludes;
        }
    }
    if (gitIgnored) return true;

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

constexpr int kMaxTreeEntries = 50000;

QString canonicalDirKey(const QString& canonicalPath)
{
#ifdef Q_OS_WIN
    return canonicalPath.toCaseFolded();
#else
    return canonicalPath;
#endif
}

TreeNode scanDirectory(const QString& currentPath,
                       const QString& relativePath,
                       int currentDepth,
                       const TreeOptions& options,
                       int maxEntries,
                       QList<GitignoreRule>& gitignoreRules,
                       QSet<QString>& visitedDirs,
                       const std::shared_ptr<std::atomic_bool>& cancelled,
                       int& dirCount,
                       int& fileCount,
                       qint64& totalSize,
                       bool& truncated)
{
    QDir dir(currentPath);
    TreeNode node;
    node.name = QFileInfo(currentPath).fileName();
    if (node.name.isEmpty()) {
        node.name = currentPath;
    }
    node.relativePath = relativePath;
    node.isDir = true;

    if ((cancelled && cancelled->load()) || truncated) {
        return node;
    }

    // Check if we hit max depth limit for children
    if (options.maxDepth > 0 && currentDepth >= options.maxDepth) {
        return node;
    }

    QDir::Filters filters = QDir::Dirs | QDir::Files | QDir::NoDotAndDotDot;
    if (options.showHidden) {
        filters |= QDir::Hidden;
    }

    QFileInfoList entries = dir.entryInfoList(filters, QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);

    const qsizetype inheritedRuleCount = gitignoreRules.size();
    if (options.useGitignore)
        appendGitignoreRules(currentPath, relativePath.isEmpty() ? 0 : relativePath.size() + 1, gitignoreRules);

    for (const QFileInfo& info : entries) {
        if ((cancelled && cancelled->load()) || truncated) {
            break;
        }
        if (info.isSymLink() || info.isJunction()) {
            continue;
        }

        QString childName = info.fileName();
        QString childRel = relativePath.isEmpty() ? childName : (relativePath + "/" + childName);
        bool childIsDir = info.isDir();

        if (shouldExclude(childName, childRel, childIsDir, options, gitignoreRules)) {
            continue;
        }

        if (dirCount + fileCount >= maxEntries) {
            truncated = true;
            break;
        }

        if (childIsDir) {
            const QString canon = info.canonicalFilePath();
            const QString key = canonicalDirKey(canon.isEmpty() ? info.absoluteFilePath() : canon);
            if (visitedDirs.contains(key)) {
                continue;
            }
            visitedDirs.insert(key);

            dirCount++;
            TreeNode childNode = scanDirectory(info.absoluteFilePath(),
                                               childRel,
                                               currentDepth + 1,
                                               options,
                                               maxEntries,
                                               gitignoreRules,
                                               visitedDirs,
                                               cancelled,
                                               dirCount,
                                               fileCount,
                                               totalSize,
                                               truncated);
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

    gitignoreRules.resize(inheritedRuleCount);
    return node;
}

} // namespace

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
    const QString rootLabel = root.name.endsWith('/') ? root.name : (root.name + '/');
    lines.append(rootIcon + rootLabel);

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
    const QString rootLabel = root.name.endsWith('/') ? root.name : (root.name + '/');
    lines.append(QString("- %1**%2**").arg(rootIcon, rootLabel));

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

TreeResult TreeEngine::generate(const QString& rootPath,
                              const TreeOptions& options,
                              const std::shared_ptr<std::atomic_bool>& cancelled)
{
    TreeResult result;
    result.rootPath = rootPath;

    if (cancelled && cancelled->load()) {
        result.success = false;
        result.errorMessage = QStringLiteral("Scan cancelled.");
        return result;
    }

    QFileInfo rootInfo(rootPath);
    if (!rootInfo.exists() || !rootInfo.isDir()) {
        result.success = false;
        result.errorMessage = "Specified path does not exist or is not a directory.";
        return result;
    }

    QList<GitignoreRule> gitignoreRules;
    QSet<QString> visitedDirs;
    const QString rootCanon = rootInfo.canonicalFilePath();
    visitedDirs.insert(canonicalDirKey(rootCanon.isEmpty() ? rootInfo.absoluteFilePath() : rootCanon));

    int dirCount = 0;
    int fileCount = 0;
    qint64 totalSize = 0;
    bool truncated = false;
    const int maxEntries = (options.maxEntries > 0) ? std::min(options.maxEntries, kMaxTreeEntries) : kMaxTreeEntries;

    TreeNode rootNode = scanDirectory(QDir::cleanPath(rootPath),
                                      "",
                                      0,
                                      options,
                                      maxEntries,
                                      gitignoreRules,
                                      visitedDirs,
                                      cancelled,
                                      dirCount,
                                      fileCount,
                                      totalSize,
                                      truncated);

    if (cancelled && cancelled->load()) {
        result.success = false;
        result.errorMessage = QStringLiteral("Scan cancelled.");
        return result;
    }

    result.dirCount = dirCount;
    result.fileCount = fileCount;
    result.totalSize = totalSize;
    result.truncated = truncated;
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
