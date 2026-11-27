#pragma once
#include <QString>
#include <QStringList>
#include <QList>

namespace batch_rename {

enum class RenameMode {
    Replace,     // Plain text find and replace
    Regex,       // Regular expression with capture groups ($1, $2)
    Insert,      // Insert prefix and/or suffix
    Numbering,   // Sequence numbering (e.g. 001, 002)
    ChangeCase   // Lowercase, uppercase, title case, camel, snake, kebab
};

enum class NumberPosition {
    Prefix,      // 001_filename.ext
    Suffix,      // filename_001.ext
    ReplaceName  // 001.ext
};

enum class CaseTransformType {
    Lower,       // hello world
    Upper,       // HELLO WORLD
    Title,       // Hello World
    Camel,       // helloWorld
    Snake,       // hello_world
    Kebab        // hello-world
};

enum class CaseScope {
    NameOnly,
    ExtensionOnly,
    FullName
};

enum class RenameItemStatus {
    Pending,
    Ready,
    Conflict,
    InvalidChars,
    Success,
    Error,
    Reverted
};

struct RenameRule {
    RenameMode mode = RenameMode::Replace;

    // Replace / Regex mode
    QString findText;
    QString replaceText;
    bool caseSensitive = false;
    bool isRegex = false;
    bool applyToExtension = false;

    // Insert mode
    QString prefix;
    QString suffix;

    // Numbering mode
    int startNumber = 1;
    int step = 1;
    int paddingDigits = 3;
    NumberPosition numberPosition = NumberPosition::Suffix;
    QString separator = "_";

    // ChangeCase mode
    CaseTransformType caseTransform = CaseTransformType::Lower;
    CaseScope caseScope = CaseScope::NameOnly;
};

struct FileRenameItem {
    QString originalPath;
    QString originalDir;
    QString originalName; // with extension
    QString baseName;     // without extension
    QString extension;    // e.g. "jpg" (without dot)
    QString newName;      // computed target file name with extension
    QString targetPath;   // full target path
    qint64 fileSizeBytes = 0;
    bool isFolder = false;

    RenameItemStatus status = RenameItemStatus::Pending;
    QString statusMessage;
};

struct RenameHistoryEntry {
    QString oldPath;
    QString newPath;
};

struct RenameBatchResult {
    int totalCount = 0;
    int successCount = 0;
    int failCount = 0;
    QList<RenameHistoryEntry> history;
};

struct RenameRollbackResult {
    int restoredCount = 0;
    QStringList currentPaths;
    QList<RenameHistoryEntry> pending;
};

} // namespace batch_rename
