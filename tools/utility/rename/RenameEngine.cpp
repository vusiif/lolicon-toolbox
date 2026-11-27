#include "RenameEngine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

namespace batch_rename {

namespace {

QString translateReplacementGroups(const QString& format)
{
    QString res = format;
    const QString placeholder = QStringLiteral("__DOLLAR_ESCAPE_PLACEHOLDER__");
    res.replace(QStringLiteral("$$"), placeholder);

    for (int i = 9; i >= 1; --i) {
        res.replace(QString("$%1").arg(i), QString("\\%1").arg(i));
    }
    res.replace(placeholder, QStringLiteral("$"));
    return res;
}

QStringList splitWords(const QString& text)
{
    QStringList words;
    QString current;
    for (int i = 0; i < text.length(); ++i) {
        QChar c = text[i];
        if (c.isSpace() || c == '_' || c == '-' || c == '.') {
            if (!current.isEmpty()) {
                words.append(current);
                current.clear();
            }
        } else if (c.isUpper() && !current.isEmpty() && !current.back().isUpper()) {
            words.append(current);
            current = c;
        } else {
            current.append(c);
        }
    }
    if (!current.isEmpty()) {
        words.append(current);
    }
    return words;
}

} // namespace

bool RenameEngine::isValidFileName(const QString& name)
{
    if (name.isEmpty() || name.trimmed().isEmpty()) return false;
    if (name.endsWith(' ') || name.endsWith('.')) return false;

    static const QString forbidden = "\\/:*?\"<>|";
    for (const QChar& c : name) {
        if (forbidden.contains(c) || c.unicode() < 32) return false;
    }

    static const QStringList reserved = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9"
    };
    QString base = name;
    int dotIdx = base.indexOf('.');
    if (dotIdx != -1) base = base.left(dotIdx);
    if (reserved.contains(base.toUpper())) return false;

    return true;
}

QString RenameEngine::transformCase(const QString& text, CaseTransformType type)
{
    switch (type) {
    case CaseTransformType::Lower:
        return text.toLower();
    case CaseTransformType::Upper:
        return text.toUpper();
    case CaseTransformType::Title: {
        QString result = text;
        bool capNext = true;
        for (int i = 0; i < result.length(); ++i) {
            if (result[i].isLetter()) {
                result[i] = capNext ? result[i].toUpper() : result[i].toLower();
                capNext = false;
            } else {
                capNext = true;
            }
        }
        return result;
    }
    case CaseTransformType::Camel: {
        QStringList words = splitWords(text);
        if (words.isEmpty()) return text;
        QString result = words.first().toLower();
        for (int i = 1; i < words.size(); ++i) {
            QString w = words[i].toLower();
            if (!w.isEmpty()) {
                w[0] = w[0].toUpper();
                result.append(w);
            }
        }
        return result;
    }
    case CaseTransformType::Snake: {
        QStringList words = splitWords(text);
        QStringList lowerWords;
        for (const auto& w : words) lowerWords.append(w.toLower());
        return lowerWords.join("_");
    }
    case CaseTransformType::Kebab: {
        QStringList words = splitWords(text);
        QStringList lowerWords;
        for (const auto& w : words) lowerWords.append(w.toLower());
        return lowerWords.join("-");
    }
    }
    return text;
}

QString RenameEngine::computeNewName(const QString& originalFullName, int index, const RenameRule& rule)
{
    int lastDot = originalFullName.lastIndexOf('.');
    QString baseName = (lastDot > 0) ? originalFullName.left(lastDot) : originalFullName;
    QString extension = (lastDot > 0) ? originalFullName.mid(lastDot + 1) : QString();

    switch (rule.mode) {
    case RenameMode::Replace: {
        if (rule.findText.isEmpty()) return originalFullName;
        Qt::CaseSensitivity cs = rule.caseSensitive ? Qt::CaseSensitive : Qt::CaseInsensitive;
        if (rule.applyToExtension) {
            QString replaced = originalFullName;
            replaced.replace(rule.findText, rule.replaceText, cs);
            return replaced;
        } else {
            QString replaced = baseName;
            replaced.replace(rule.findText, rule.replaceText, cs);
            return extension.isEmpty() ? replaced : QString("%1.%2").arg(replaced, extension);
        }
    }
    case RenameMode::Regex: {
        if (rule.findText.isEmpty()) return originalFullName;
        QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
        if (!rule.caseSensitive) {
            opts |= QRegularExpression::CaseInsensitiveOption;
        }
        QRegularExpression re(rule.findText, opts);
        if (!re.isValid()) return originalFullName;

        QString replacement = translateReplacementGroups(rule.replaceText);
        if (rule.applyToExtension) {
            QString replaced = originalFullName;
            replaced.replace(re, replacement);
            return replaced;
        } else {
            QString replaced = baseName;
            replaced.replace(re, replacement);
            return extension.isEmpty() ? replaced : QString("%1.%2").arg(replaced, extension);
        }
    }
    case RenameMode::Insert: {
        QString newBase = rule.prefix + baseName + rule.suffix;
        return extension.isEmpty() ? newBase : QString("%1.%2").arg(newBase, extension);
    }
    case RenameMode::Numbering: {
        int currentNum = rule.startNumber + index * rule.step;
        QString numStr = QString("%1").arg(currentNum, rule.paddingDigits, 10, QChar('0'));
        QString newBase;
        switch (rule.numberPosition) {
        case NumberPosition::Prefix:
            newBase = numStr + rule.separator + baseName;
            break;
        case NumberPosition::Suffix:
            newBase = baseName + rule.separator + numStr;
            break;
        case NumberPosition::ReplaceName:
            newBase = numStr;
            break;
        }
        return extension.isEmpty() ? newBase : QString("%1.%2").arg(newBase, extension);
    }
    case RenameMode::ChangeCase: {
        switch (rule.caseScope) {
        case CaseScope::NameOnly: {
            QString transformed = transformCase(baseName, rule.caseTransform);
            return extension.isEmpty() ? transformed : QString("%1.%2").arg(transformed, extension);
        }
        case CaseScope::ExtensionOnly: {
            QString transformedExt = transformCase(extension, rule.caseTransform);
            return extension.isEmpty() ? baseName : QString("%1.%2").arg(baseName, transformedExt);
        }
        case CaseScope::FullName: {
            return transformCase(originalFullName, rule.caseTransform);
        }
        }
        break;
    }
    }

    return originalFullName;
}

QList<FileRenameItem> RenameEngine::generatePreview(const QStringList& filePaths, const RenameRule& rule)
{
    QList<FileRenameItem> items;
    items.reserve(filePaths.size());

    QSet<QString> originalPathsSet;
    for (const auto& p : filePaths) {
        originalPathsSet.insert(QDir::cleanPath(p));
    }

    QMap<QString, int> targetPathCounts;

    for (int i = 0; i < filePaths.size(); ++i) {
        QFileInfo fi(filePaths[i]);
        FileRenameItem item;
        item.originalPath = QDir::cleanPath(fi.absoluteFilePath());
        item.originalDir = fi.absolutePath();
        item.originalName = fi.fileName();
        item.baseName = fi.completeBaseName();
        item.extension = fi.suffix();
        item.fileSizeBytes = fi.size();
        item.isFolder = fi.isDir();

        item.newName = computeNewName(item.originalName, i, rule);
        item.targetPath = QDir::cleanPath(QDir(item.originalDir).filePath(item.newName));

        targetPathCounts[item.targetPath]++;
        items.append(item);
    }

    // Second pass: Validate collisions and invalid names
    for (int i = 0; i < items.size(); ++i) {
        auto& item = items[i];

        if (!isValidFileName(item.newName)) {
            item.status = RenameItemStatus::InvalidChars;
            item.statusMessage = "Invalid characters in target file name";
            continue;
        }

        // Duplicate target name within the batch
        if (targetPathCounts[item.targetPath] > 1) {
            item.status = RenameItemStatus::Conflict;
            item.statusMessage = "Duplicate target file name in batch";
            continue;
        }

        // Target already exists on disk and is NOT one of the files being renamed
        if (item.targetPath != item.originalPath &&
            QFile::exists(item.targetPath) &&
            !originalPathsSet.contains(item.targetPath)) {
            item.status = RenameItemStatus::Conflict;
            item.statusMessage = "Target file already exists on disk";
            continue;
        }

        item.status = RenameItemStatus::Ready;
        item.statusMessage = (item.newName == item.originalName) ? "Unchanged" : "Ready";
    }

    return items;
}

RenameBatchResult RenameEngine::execute(QList<FileRenameItem>& items)
{
    RenameBatchResult result;
    result.totalCount = items.size();

    // Check if all items are Ready
    bool canProceed = true;
    for (const auto& item : items) {
        if (item.status != RenameItemStatus::Ready) {
            canProceed = false;
            break;
        }
    }

    if (!canProceed) {
        result.failCount = items.size();
        return result;
    }

    // Two-stage rename to completely avoid circular collisions (e.g. 1.jpg -> 2.jpg and 2.jpg -> 1.jpg)
    struct TempRename {
        int itemIndex;
        QString origPath;
        QString tempPath;
        QString targetPath;
    };
    QList<TempRename> tempOps;

    // Stage 1: Rename changed items to temporary names
    for (int i = 0; i < items.size(); ++i) {
        auto& item = items[i];
        if (item.originalPath == item.targetPath) {
            // No rename needed
            item.status = RenameItemStatus::Success;
            item.statusMessage = "Unchanged";
            result.successCount++;
            continue;
        }

        QString tempName = QString(".tmp_rename_%1_%2").arg(QUuid::createUuid().toString(QUuid::Id128)).arg(i);
        QString tempPath = QDir(item.originalDir).filePath(tempName);

        if (QFile::rename(item.originalPath, tempPath)) {
            tempOps.append(TempRename{i, item.originalPath, tempPath, item.targetPath});
        } else {
            item.status = RenameItemStatus::Error;
            item.statusMessage = "Failed to create temporary file";
            result.failCount++;
        }
    }

    // Stage 2: Move from temporary name to targetPath
    for (const auto& op : tempOps) {
        auto& item = items[op.itemIndex];
        if (QFile::rename(op.tempPath, op.targetPath)) {
            item.status = RenameItemStatus::Success;
            item.statusMessage = "Renamed successfully";
            item.originalPath = op.targetPath;
            item.originalName = item.newName;
            result.successCount++;
            result.history.append(RenameHistoryEntry{op.origPath, op.targetPath});
        } else {
            // Attempt recovery from temp
            QFile::rename(op.tempPath, op.origPath);
            item.status = RenameItemStatus::Error;
            item.statusMessage = "Failed to commit target name";
            result.failCount++;
        }
    }

    return result;
}

int RenameEngine::rollback(const QList<RenameHistoryEntry>& history)
{
    if (history.isEmpty()) return 0;

    int restored = 0;
    // Two-stage rollback to completely handle circular collisions (e.g. A->B, B->A)
    struct RollbackTemp {
        QString currentPath;
        QString tempPath;
        QString origPath;
    };
    QList<RollbackTemp> ops;

    // Stage 1: Move existing newPath to tempPath
    for (int i = history.size() - 1; i >= 0; --i) {
        const auto& entry = history[i];
        if (QFile::exists(entry.newPath)) {
            const QFileInfo fi(entry.newPath);
            QString tempName = QString(".tmp_rollback_%1_%2").arg(QUuid::createUuid().toString(QUuid::Id128)).arg(i);
            QString tempPath = fi.dir().filePath(tempName);
            if (QFile::rename(entry.newPath, tempPath)) {
                ops.append(RollbackTemp{entry.newPath, tempPath, entry.oldPath});
            }
        }
    }

    // Stage 2: Move tempPath to origPath
    for (const auto& op : ops) {
        if (QFile::rename(op.tempPath, op.origPath)) {
            restored++;
        }
    }

    return restored;
}

} // namespace batch_rename
