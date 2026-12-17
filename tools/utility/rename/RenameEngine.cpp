#include "RenameEngine.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QUuid>

namespace batch_rename {

namespace {

QString expandReplacement(const QRegularExpressionMatch& match, int captureCount, const QString& format)
{
    QString out;
    out.reserve(format.size());
    const auto isAsciiDigit = [](const QChar ch) { return ch >= u'0' && ch <= u'9'; };
    const qsizetype size = format.size();
    for (qsizetype i = 0; i < size; ++i) {
        const QChar ch = format.at(i);
        if ((ch == u'$' || ch == u'\\') && i + 1 < size) {
            const QChar next = format.at(i + 1);
            if (next == ch) {
                out += ch;
                ++i;
                continue;
            }
            if (isAsciiDigit(next)) {
                int group = next.unicode() - u'0';
                qsizetype advance = 1;
                if (next != u'0' && i + 2 < size && isAsciiDigit(format.at(i + 2))) {
                    const int twoDigit = group * 10 + (format.at(i + 2).unicode() - u'0');
                    if (twoDigit <= captureCount) {
                        group = twoDigit;
                        advance = 2;
                    }
                }
                if (group <= captureCount) {
                    out += match.captured(group);
                }
                i += advance;
                continue;
            }
        }
        out += ch;
    }
    return out;
}

QString applyRegexReplacement(const QString& input, const QRegularExpression& re, const QString& format)
{
    const int captureCount = re.captureCount();
    QString out;
    out.reserve(input.size());
    qsizetype lastPos = 0;
    QRegularExpressionMatchIterator it = re.globalMatch(input);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const qsizetype start = match.capturedStart(0);
        const qsizetype length = match.capturedLength(0);
        if (start >= lastPos) {
            out.append(QStringView(input).mid(lastPos, start - lastPos));
            out.append(expandReplacement(match, captureCount, format));
            lastPos = start + length;
        }
    }
    out.append(QStringView(input).mid(lastPos));
    return out;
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

QString pathKey(const QString& path)
{
#ifdef Q_OS_WIN
    return path.toCaseFolded();
#else
    return path;
#endif
}

bool pathOccupied(const QString& path)
{
    const QFileInfo info(path);
    return info.exists() || info.isSymLink();
}

} // namespace

bool RenameEngine::isValidFileName(const QString& name)
{
    if (name.isEmpty() || name.trimmed().isEmpty()) return false;
    if (!name.isValidUtf16()) return false;
    if (name.size() > 255) return false;
    if (name.endsWith(' ') || name.endsWith('.')) return false;

    static const QString forbidden = "\\/:*?\"<>|";
    for (const QChar& c : name) {
        const char16_t u = c.unicode();
        if (forbidden.contains(c) || u < 32 || u == 0x007F) return false;
        if ((u >= 0x202A && u <= 0x202E) ||
            (u >= 0x2066 && u <= 0x2069) ||
            u == 0x200E || u == 0x200F) {
            return false;
        }
    }

    static const QStringList reserved = {
        "CON", "PRN", "AUX", "NUL", "CONIN$", "CONOUT$",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
        QStringLiteral("COM\u00B9"), QStringLiteral("COM\u00B2"), QStringLiteral("COM\u00B3"),
        QStringLiteral("LPT\u00B9"), QStringLiteral("LPT\u00B2"), QStringLiteral("LPT\u00B3")
    };
    qsizetype dotIdx = name.indexOf('.');
    QString base = (dotIdx != -1) ? name.left(dotIdx) : name;
    while (base.endsWith(' ')) {
        base.chop(1);
    }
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

namespace {
QString computeNewNameImpl(const QString& originalFullName,
                           int index,
                           const RenameRule& rule,
                           const QRegularExpression* compiledRegex,
                           const QString& compiledReplacement)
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
        if (!compiledRegex || !compiledRegex->isValid()) return originalFullName;
        if (rule.applyToExtension) {
            return applyRegexReplacement(originalFullName, *compiledRegex, compiledReplacement);
        } else {
            const QString replaced = applyRegexReplacement(baseName, *compiledRegex, compiledReplacement);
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
            QString transformed = RenameEngine::transformCase(baseName, rule.caseTransform);
            return extension.isEmpty() ? transformed : QString("%1.%2").arg(transformed, extension);
        }
        case CaseScope::ExtensionOnly: {
            QString transformedExt = RenameEngine::transformCase(extension, rule.caseTransform);
            return extension.isEmpty() ? baseName : QString("%1.%2").arg(baseName, transformedExt);
        }
        case CaseScope::FullName: {
            return RenameEngine::transformCase(originalFullName, rule.caseTransform);
        }
        }
        break;
    }
    }

    return originalFullName;
}
} // namespace

QString RenameEngine::computeNewName(const QString& originalFullName, int index, const RenameRule& rule)
{
    if (rule.mode == RenameMode::Regex && !rule.findText.isEmpty()) {
        QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
        if (!rule.caseSensitive) {
            opts |= QRegularExpression::CaseInsensitiveOption;
        }
        const QRegularExpression re(rule.findText, opts);
        return computeNewNameImpl(originalFullName, index, rule, &re, rule.replaceText);
    }
    return computeNewNameImpl(originalFullName, index, rule, nullptr, QString());
}

QList<FileRenameItem> RenameEngine::generatePreview(const QStringList& filePaths, const RenameRule& rule)
{
    QList<FileRenameItem> items;
    items.reserve(filePaths.size());

    QRegularExpression compiledRegex;
    QString compiledReplacement;
    const QRegularExpression* regexPtr = nullptr;
    if (rule.mode == RenameMode::Regex && !rule.findText.isEmpty()) {
        QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
        if (!rule.caseSensitive) {
            opts |= QRegularExpression::CaseInsensitiveOption;
        }
        compiledRegex = QRegularExpression(rule.findText, opts);
        compiledReplacement = rule.replaceText;
        regexPtr = &compiledRegex;
    }

    QSet<QString> originalPathsSet;
    for (const auto& p : filePaths) {
        originalPathsSet.insert(pathKey(QDir::cleanPath(QFileInfo(p).absoluteFilePath())));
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

        item.newName = computeNewNameImpl(item.originalName, i, rule, regexPtr, compiledReplacement);
        item.targetPath = QDir::cleanPath(QDir(item.originalDir).filePath(item.newName));

        targetPathCounts[pathKey(item.targetPath)]++;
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
        const QString targetKey = pathKey(item.targetPath);
        if (targetPathCounts[targetKey] > 1) {
            item.status = RenameItemStatus::Conflict;
            item.statusMessage = "Duplicate target file name in batch";
            continue;
        }

        // Target already exists on disk and is NOT one of the files being renamed
        if (item.targetPath != item.originalPath &&
            pathOccupied(item.targetPath) &&
            !originalPathsSet.contains(targetKey)) {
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
    QSet<QString> blockedTargetKeys;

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

        if (QDir().rename(item.originalPath, tempPath)) {
            tempOps.append(TempRename{i, item.originalPath, tempPath, item.targetPath});
        } else {
            blockedTargetKeys.insert(pathKey(item.originalPath));
            item.status = RenameItemStatus::Error;
            item.statusMessage = "Failed to create temporary file";
            result.failCount++;
        }
    }

    // Propagate blocked targets across any chains/cycles so Stage 2 never collides with
    // an unmoved file from Stage 1 or overwrites a path needed for rollback.
    QList<bool> opBlocked(tempOps.size(), false);
    if (!blockedTargetKeys.isEmpty()) {
        bool changed = true;
        while (changed) {
            changed = false;
            for (qsizetype k = 0; k < tempOps.size(); ++k) {
                if (!opBlocked[k] && blockedTargetKeys.contains(pathKey(tempOps[k].targetPath))) {
                    opBlocked[k] = true;
                    blockedTargetKeys.insert(pathKey(tempOps[k].origPath));
                    changed = true;
                }
            }
        }
    }

    // Stage 2: Move from temporary name to targetPath
    for (qsizetype k = 0; k < tempOps.size(); ++k) {
        const auto& op = tempOps[k];
        auto& item = items[op.itemIndex];
        const bool targetBlocked = opBlocked[k] || pathOccupied(op.targetPath);
        if (!targetBlocked && QDir().rename(op.tempPath, op.targetPath)) {
            item.status = RenameItemStatus::Success;
            item.statusMessage = "Renamed successfully";
            item.originalPath = op.targetPath;
            item.originalName = item.newName;
            result.successCount++;
            result.history.append(RenameHistoryEntry{op.origPath, op.targetPath});
        } else {
            if (!QDir().rename(op.tempPath, op.origPath)) {
                item.originalPath = op.tempPath;
                item.originalName = QFileInfo(op.tempPath).fileName();
                result.history.append({op.origPath, op.tempPath});
            }
            item.status = RenameItemStatus::Error;
            item.statusMessage = targetBlocked ? "Target path occupied by unmoved file" : "Failed to commit target name";
            result.failCount++;
        }
    }

    return result;
}

RenameRollbackResult RenameEngine::rollback(const QList<RenameHistoryEntry>& history)
{
    RenameRollbackResult result;
    QSet<QString> currentKeys;
    for (const auto& entry : history) {
        result.currentPaths.append(entry.newPath);
        currentKeys.insert(pathKey(entry.newPath));
    }
    for (const auto& entry : history) {
        if (!pathOccupied(entry.newPath) ||
            (pathOccupied(entry.oldPath) && !currentKeys.contains(pathKey(entry.oldPath)))) {
            result.pending = history;
            return result;
        }
    }

    // Stage every entry before restoring original names, including rename cycles.
    QStringList temporaryPaths;
    QDir directory;
    for (const auto& entry : history) {
        const QString name = QStringLiteral(".tmp_rollback_%1").arg(QUuid::createUuid().toString(QUuid::Id128));
        const QString temporary = QFileInfo(entry.newPath).dir().filePath(name);
        if (!directory.rename(entry.newPath, temporary)) break;
        result.currentPaths[temporaryPaths.size()] = temporary;
        temporaryPaths.append(temporary);
    }

    qsizetype restored = 0;
    if (temporaryPaths.size() == history.size()) {
        for (; restored < history.size(); ++restored) {
            const QString& original = history[restored].oldPath;
            if (!directory.rename(temporaryPaths[restored], original)) break;
            result.currentPaths[restored] = original;
        }
    }

    if (restored != history.size()) {
        // Free any restored names before returning staged entries to their starting paths.
        for (qsizetype i = 0; i < restored; ++i) {
            if (directory.rename(result.currentPaths[i], temporaryPaths[i])) {
                result.currentPaths[i] = temporaryPaths[i];
            }
        }
        for (qsizetype i = 0; i < temporaryPaths.size(); ++i) {
            if (result.currentPaths[i] == temporaryPaths[i] &&
                directory.rename(temporaryPaths[i], history[i].newPath)) {
                result.currentPaths[i] = history[i].newPath;
            }
        }
    }

    for (qsizetype i = 0; i < history.size(); ++i) {
        if (result.currentPaths[i] == history[i].oldPath) {
            ++result.restoredCount;
        } else {
            result.pending.append({history[i].oldPath, result.currentPaths[i]});
        }
    }
    return result;
}

} // namespace batch_rename
