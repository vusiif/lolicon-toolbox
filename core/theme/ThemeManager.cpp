#include "theme/ThemeManager.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <QUuid>
#include <algorithm>

#include "theme/ThemePackage.h"

namespace theme {
namespace {

int builtinSortRank(const QString& id) {
    if (id == QLatin1String("classic")) return 0;
    if (id == QLatin1String("obsidian-workbench")) return 1;
    if (id == QLatin1String("editorial-paper")) return 2;
    if (id == QLatin1String("braun-instrument")) return 3;
    if (id == QLatin1String("zenith-inset")) return 4;
    return 100;
}

bool isPathStrictlyInside(const QString& baseDir, const QString& childDir) {
    const QFileInfo baseInfo(baseDir);
    const QFileInfo childInfo(childDir);
    const QString baseCanon = baseInfo.canonicalFilePath();
    const QString childCanon = childInfo.canonicalFilePath();
    if (baseCanon.isEmpty() || childCanon.isEmpty()) {
        return false;
    }
    const QString prefix = baseCanon.endsWith(u'/') ? baseCanon : (baseCanon + u'/');
    return childCanon.startsWith(prefix, Qt::CaseInsensitive) && childCanon.size() > prefix.size();
}

bool isPathEqualOrInside(const QString& baseDir, const QString& childDir) {
    const QString baseCanon = QFileInfo(baseDir).canonicalFilePath();
    const QString childCanon = QFileInfo(childDir).canonicalFilePath();
    if (baseCanon.isEmpty() || childCanon.isEmpty()) {
        return false;
    }
    if (childCanon.compare(baseCanon, Qt::CaseInsensitive) == 0) {
        return true;
    }
    const QString prefix = baseCanon.endsWith(u'/') ? baseCanon : (baseCanon + u'/');
    return childCanon.startsWith(prefix, Qt::CaseInsensitive) && childCanon.size() > prefix.size();
}

bool isPlannedChildInside(const QString& rootCanon, const QString& childId) {
    if (rootCanon.isEmpty() || !ThemeManifest::isValidId(childId)) {
        return false;
    }
    const QString cleanedRoot = QDir::cleanPath(rootCanon);
    const QString cleanedChild = QDir::cleanPath(QDir(cleanedRoot).filePath(childId));
    const QString prefix = cleanedRoot.endsWith(u'/') ? cleanedRoot : (cleanedRoot + u'/');
    return cleanedChild.startsWith(prefix, Qt::CaseInsensitive) &&
           cleanedChild.size() > prefix.size() &&
           QFileInfo(cleanedChild).path().compare(cleanedRoot, Qt::CaseInsensitive) == 0;
}

bool writeDirAtomically(const QString& rootDirPath,
                        const QString& themeId,
                        const QMap<QString, QByteArray>& files,
                        QString* error) {
    QDir rootDir(rootDirPath);
    if (QFileInfo(rootDirPath).isSymLink()) {
        if (error) *error = QStringLiteral("User themes directory must not be a symbolic link.");
        return false;
    }
    if (!rootDir.exists() && !rootDir.mkpath(QStringLiteral("."))) {
        if (error) *error = QStringLiteral("Failed to create user themes directory.");
        return false;
    }
    const QString rootCanon = QFileInfo(rootDirPath).canonicalFilePath();
    if (rootCanon.isEmpty() || !isPlannedChildInside(rootCanon, themeId)) {
        if (error) *error = QStringLiteral("Target theme directory escapes user themes directory.");
        return false;
    }

    const QString targetDirPath = QDir(rootCanon).filePath(themeId);
    const QFileInfo existingInfo(targetDirPath);
    if (existingInfo.isSymLink()) {
        if (error) *error = QStringLiteral("Target theme directory must not be a symbolic link.");
        return false;
    }
    if (existingInfo.exists() && !isPathStrictlyInside(rootCanon, targetDirPath)) {
        if (error) *error = QStringLiteral("Target theme directory escapes user themes directory.");
        return false;
    }

    const QString token = QUuid::createUuid().toString(QUuid::Id128);
    const QString stagingDirPath = QDir(rootCanon).filePath(QStringLiteral(".staging-%1-%2").arg(themeId, token));
    const QString backupDirPath = QDir(rootCanon).filePath(QStringLiteral(".backup-%1-%2").arg(themeId, token));

    if (!QDir().mkpath(stagingDirPath)) {
        if (error) *error = QStringLiteral("Failed to create staging directory for theme '%1'.").arg(themeId);
        return false;
    }
    const QString stagingCanon = QFileInfo(stagingDirPath).canonicalFilePath();
    if (!isPathStrictlyInside(rootCanon, stagingDirPath)) {
        QDir(stagingDirPath).removeRecursively();
        if (error) *error = QStringLiteral("Staging directory escapes user themes directory.");
        return false;
    }

    auto writeOne = [&](const QString& filePath, const QByteArray& bytes) -> bool {
        QSaveFile save(filePath);
        if (!save.open(QIODevice::WriteOnly)) {
            if (error) *error = save.errorString();
            return false;
        }
        if (save.write(bytes) != bytes.size()) {
            if (error) *error = save.errorString();
            save.cancelWriting();
            return false;
        }
        if (!save.commit()) {
            if (error) *error = save.errorString();
            return false;
        }
        return true;
    };

    const QDir stagingDir(stagingCanon);
    for (auto it = files.cbegin(); it != files.cend(); ++it) {
        QString pathError;
        if (!ThemePackage::isSafePackagePath(it.key(), &pathError)) {
            QDir(stagingDirPath).removeRecursively();
            if (error) *error = pathError;
            return false;
        }
        const QString destPath = stagingDir.filePath(it.key());
        const QFileInfo destInfo(destPath);
        if (destInfo.isSymLink()) {
            QDir(stagingDirPath).removeRecursively();
            if (error) *error = QStringLiteral("Refusing to write through symbolic link '%1'.").arg(it.key());
            return false;
        }
        if (!QDir().mkpath(destInfo.path()) || !isPathEqualOrInside(stagingCanon, destInfo.path())) {
            QDir(stagingDirPath).removeRecursively();
            if (error) *error = QStringLiteral("Asset subdirectory escapes staging directory for '%1'.").arg(it.key());
            return false;
        }
        if (!writeOne(destPath, it.value())) {
            QDir(stagingDirPath).removeRecursively();
            return false;
        }
        if (!isPathStrictlyInside(stagingCanon, destPath)) {
            QDir(stagingDirPath).removeRecursively();
            if (error) *error = QStringLiteral("Written asset escapes staging directory for '%1'.").arg(it.key());
            return false;
        }
    }

    QDir rootMover(rootCanon);
    const bool hadTarget = QFileInfo::exists(targetDirPath);
    if (hadTarget) {
        if (!rootMover.rename(targetDirPath, backupDirPath)) {
            QDir(stagingDirPath).removeRecursively();
            if (error) *error = QStringLiteral("Failed to prepare atomic replacement for theme '%1'.").arg(themeId);
            return false;
        }
    }

    if (!rootMover.rename(stagingDirPath, targetDirPath)) {
        if (hadTarget) {
            rootMover.rename(backupDirPath, targetDirPath);
        }
        QDir(stagingDirPath).removeRecursively();
        if (error) *error = QStringLiteral("Failed to commit theme '%1' into user themes directory.").arg(themeId);
        return false;
    }

    if (hadTarget) {
        QDir(backupDirPath).removeRecursively();
    }
    return true;
}

std::optional<ThemeManifest> loadManifestFromResource(const QString& jsonPath) {
    QFile file(jsonPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    const QByteArray bytes = file.read(ThemePackage::MaxManifestBytes + 1);
    file.close();
    if (bytes.size() > ThemePackage::MaxManifestBytes) {
        return std::nullopt;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return std::nullopt;
    }
    auto parsed = ThemeManifest::fromJson(doc.object());
    if (!parsed.has_value()) {
        return std::nullopt;
    }
    parsed->builtIn = true;
    parsed->sourceDir.clear();

    const QFileInfo info(jsonPath);
    const QString siblingQss = info.dir().filePath(QStringLiteral("override.qss"));
    if (info.fileName() == QLatin1String("theme.json") && QFileInfo::exists(siblingQss)) {
        QFile qssFile(siblingQss);
        if (qssFile.open(QIODevice::ReadOnly)) {
            const QByteArray qssBytes = qssFile.read(ThemePackage::MaxQssBytes + 1);
            if (qssBytes.size() <= ThemePackage::MaxQssBytes) {
                const QString qss = QString::fromUtf8(qssBytes);
                if (ThemePackage::validateSafeQss(qss)) {
                    parsed->overrideQss = qss;
                }
            }
        }
    }
    return parsed;
}

} // namespace

ThemeManager::ThemeManager(const QString& userThemesDir, QObject* parent)
    : QObject(parent)
    , m_userThemesDir(userThemesDir) {
    loadAll();
}

void ThemeManager::loadAll() {
    m_themes.clear();
    QSet<QString> loadedIds;

    // Load built-in themes from Qt resources if mounted.
    const QDir resourceDir(QStringLiteral(":/themes"));
    if (resourceDir.exists()) {
        QDirIterator it(QStringLiteral(":/themes"), QStringList{QStringLiteral("*.json")}, QDir::Files,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            const auto manifest = loadManifestFromResource(path);
            if (manifest.has_value() && !loadedIds.contains(manifest->id)) {
                m_themes.append(*manifest);
                loadedIds.insert(manifest->id);
            }
        }
    }

    // Always guarantee Classic is available even when resources are not mounted.
    if (!loadedIds.contains(QStringLiteral("classic"))) {
        m_themes.prepend(ThemeManifest::builtinClassic());
        loadedIds.insert(QStringLiteral("classic"));
    }

    // Load user themes from disk.
    if (!m_userThemesDir.isEmpty()) {
        const QDir userDir(m_userThemesDir);
        if (userDir.exists()) {
            const QFileInfoList subdirs = userDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                                                QDir::Name);
            for (const QFileInfo& subInfo : subdirs) {
                if (subInfo.isSymLink()) {
                    continue;
                }
                const auto pkg = ThemePackage::inspectDirectory(subInfo.absoluteFilePath());
                if (!pkg.ok) {
                    continue;
                }
                if (loadedIds.contains(pkg.manifest.id)) {
                    continue;
                }
                ThemeManifest manifest = pkg.manifest;
                manifest.builtIn = false;
                manifest.sourceDir = subInfo.canonicalFilePath();
                m_themes.append(manifest);
                loadedIds.insert(manifest.id);
            }
        }
    }

    std::stable_sort(m_themes.begin(), m_themes.end(), [](const ThemeManifest& a, const ThemeManifest& b) {
        if (a.builtIn != b.builtIn) return a.builtIn > b.builtIn;
        if (a.builtIn) {
            const int ra = builtinSortRank(a.id);
            const int rb = builtinSortRank(b.id);
            if (ra != rb) return ra < rb;
        }
        return a.id < b.id;
    });

    if (!loadedIds.contains(m_activeThemeId)) {
        m_activeThemeId = QStringLiteral("classic");
        m_activeAccentId.clear();
    }
}

bool ThemeManager::isBuiltInId(const QString& id) const {
    for (const auto& t : m_themes) {
        if (t.id == id) {
            return t.builtIn;
        }
    }
    return false;
}

bool ThemeManager::writeBytesAtomic(const QString& filePath, const QByteArray& bytes, QString* error) const {
    QSaveFile save(filePath);
    if (!save.open(QIODevice::WriteOnly)) {
        if (error) *error = save.errorString();
        return false;
    }
    if (save.write(bytes) != bytes.size()) {
        if (error) *error = save.errorString();
        save.cancelWriting();
        return false;
    }
    if (!save.commit()) {
        if (error) *error = save.errorString();
        return false;
    }
    return true;
}

QList<ThemeManifest> ThemeManager::themes() const {
    return m_themes;
}

std::optional<ThemeManifest> ThemeManager::findTheme(const QString& id) const {
    for (const auto& t : m_themes) {
        if (t.id == id) {
            return t;
        }
    }
    return std::nullopt;
}

const ThemeManifest& ThemeManager::activeTheme() const {
    if (m_previewTheme.has_value()) {
        return *m_previewTheme;
    }
    for (const auto& t : m_themes) {
        if (t.id == m_activeThemeId) {
            return t;
        }
    }
    for (const auto& t : m_themes) {
        if (t.id == QLatin1String("classic")) {
            return t;
        }
    }
    return m_themes.first();
}

QString ThemeManager::activeThemeId() const {
    return m_activeThemeId;
}

QString ThemeManager::activeAccentId() const {
    return m_activeAccentId;
}

bool ThemeManager::setActiveTheme(const QString& id, const QString& accentId) {
    QString targetId = id;
    bool found = false;
    for (const auto& t : m_themes) {
        if (t.id == targetId) {
            found = true;
            break;
        }
    }
    if (!found) {
        targetId = QStringLiteral("classic");
    }

    const bool changed = (m_activeThemeId != targetId) || (m_activeAccentId != accentId);
    m_activeThemeId = targetId;
    m_activeAccentId = accentId;
    if (changed && !m_previewTheme.has_value()) {
        emit activeThemeChanged();
    }
    return found;
}

bool ThemeManager::setActiveAccent(const QString& accentId) {
    if (!accentId.isEmpty()) {
        const auto current = findTheme(m_activeThemeId);
        bool validAccent = false;
        if (current.has_value()) {
            for (const auto& preset : current->accents) {
                if (preset.id == accentId) {
                    validAccent = true;
                    break;
                }
            }
        }
        if (!validAccent) {
            return false;
        }
    }
    if (m_activeAccentId == accentId) {
        return true;
    }
    m_activeAccentId = accentId;
    if (!m_previewTheme.has_value()) {
        emit activeThemeChanged();
    }
    return true;
}

void ThemeManager::setPreviewTheme(std::optional<ThemeManifest> preview, const QString& previewAccentId) {
    m_previewTheme = std::move(preview);
    m_previewAccentId = m_previewTheme.has_value() ? previewAccentId : QString{};
    emit activeThemeChanged();
}

bool ThemeManager::isPreviewActive() const {
    return m_previewTheme.has_value();
}

ThemePalette ThemeManager::effectivePalette(bool dark) const {
    const QString& accent = m_previewTheme.has_value() ? m_previewAccentId : m_activeAccentId;
    return activeTheme().effectivePalette(dark, accent);
}

QString ThemeManager::effectiveOverrideQss(bool dark) const {
    const ThemeManifest& theme = activeTheme();
    if (theme.overrideQss.isEmpty()) {
        return {};
    }
    if (m_cachedQssText != theme.overrideQss) {
        m_cachedQssText = theme.overrideQss;
        m_cachedQssValid = ThemePackage::validateSafeQss(theme.overrideQss);
    }
    if (!m_cachedQssValid) {
        return {};
    }
    return ThemePackage::resolveQssTokens(theme.overrideQss, effectivePalette(dark), theme.metrics);
}

void ThemeManager::reload() {
    const QString prevActiveId = m_activeThemeId;
    const QString prevAccentId = m_activeAccentId;
    loadAll();
    emit themesChanged();
    if (!m_previewTheme.has_value() && (prevActiveId != m_activeThemeId || prevAccentId != m_activeAccentId)) {
        emit activeThemeChanged();
    }
}

bool ThemeManager::saveUserTheme(const ThemeManifest& manifest, QString* error) {
    if (m_userThemesDir.isEmpty()) {
        if (error) *error = QStringLiteral("User themes directory is not configured.");
        return false;
    }
    if (!ThemeManifest::isValidId(manifest.id)) {
        if (error) *error = QStringLiteral("Invalid theme id '%1'.").arg(manifest.id);
        return false;
    }
    if (isBuiltInId(manifest.id)) {
        if (error) *error = QStringLiteral("Cannot overwrite built-in theme '%1'.").arg(manifest.id);
        return false;
    }
    if (!manifest.overrideQss.isEmpty() && !ThemePackage::validateSafeQss(manifest.overrideQss, error)) {
        return false;
    }

    const QByteArray manifestBytes = QJsonDocument(manifest.toJson()).toJson(QJsonDocument::Indented);
    if (manifestBytes.size() > ThemePackage::MaxManifestBytes) {
        if (error) *error = QStringLiteral("Manifest JSON exceeds maximum allowed size.");
        return false;
    }

    QMap<QString, QByteArray> files;
    files.insert(QStringLiteral("theme.json"), manifestBytes);
    if (!manifest.overrideQss.isEmpty()) {
        const QByteArray qssBytes = manifest.overrideQss.toUtf8();
        if (qssBytes.size() > ThemePackage::MaxQssBytes) {
            if (error) *error = QStringLiteral("Override QSS exceeds maximum allowed size.");
            return false;
        }
        files.insert(QStringLiteral("override.qss"), qssBytes);
    }

    // Preserve any existing validated extra assets (e.g., images) during manifest updates.
    const auto existing = findTheme(manifest.id);
    if (existing.has_value() && !existing->sourceDir.isEmpty()) {
        const auto dirPkg = ThemePackage::inspectDirectory(existing->sourceDir);
        if (dirPkg.ok) {
            for (auto it = dirPkg.files.cbegin(); it != dirPkg.files.cend(); ++it) {
                if (it.key() != QLatin1String("theme.json") && it.key() != QLatin1String("override.qss")) {
                    files.insert(it.key(), it.value());
                }
            }
        }
    }

    if (!writeDirAtomically(m_userThemesDir, manifest.id, files, error)) {
        return false;
    }

    reload();
    return true;
}

bool ThemeManager::deleteUserTheme(const QString& id, QString* error) {
    if (m_userThemesDir.isEmpty()) {
        if (error) *error = QStringLiteral("User themes directory is not configured.");
        return false;
    }
    const auto found = findTheme(id);
    if (!found.has_value()) {
        if (error) *error = QStringLiteral("Theme '%1' does not exist.").arg(id);
        return false;
    }
    if (found->builtIn) {
        if (error) *error = QStringLiteral("Cannot delete built-in theme '%1'.").arg(id);
        return false;
    }

    const QString dirPath = found->sourceDir.isEmpty() ? QDir(m_userThemesDir).filePath(id) : found->sourceDir;
    if (!isPathStrictlyInside(m_userThemesDir, dirPath)) {
        if (error) *error = QStringLiteral("Theme directory lies outside user themes directory.");
        return false;
    }

    QDir dir(dirPath);
    if (dir.exists() && !dir.removeRecursively()) {
        if (error) *error = QStringLiteral("Failed to remove theme directory '%1'.").arg(dirPath);
        return false;
    }

    const bool wasActive = (m_activeThemeId == id);
    if (wasActive) {
        m_activeThemeId = QStringLiteral("classic");
        m_activeAccentId.clear();
    }
    reload();
    if (wasActive && !m_previewTheme.has_value()) {
        emit activeThemeChanged();
    }
    return true;
}

std::optional<ThemeManifest> ThemeManager::cloneTheme(const QString& sourceId,
                                                      const QString& newId,
                                                      const QString& newName,
                                                      QString* error) {
    const auto source = findTheme(sourceId);
    if (!source.has_value()) {
        if (error) *error = QStringLiteral("Source theme '%1' does not exist.").arg(sourceId);
        return std::nullopt;
    }
    if (!ThemeManifest::isValidId(newId)) {
        if (error) *error = QStringLiteral("Invalid theme id '%1'.").arg(newId);
        return std::nullopt;
    }
    if (findTheme(newId).has_value()) {
        if (error) *error = QStringLiteral("Theme id '%1' already exists.").arg(newId);
        return std::nullopt;
    }

    ThemeManifest copy = *source;
    copy.id = newId;
    copy.builtIn = false;
    copy.sourceDir.clear();
    if (!newName.trimmed().isEmpty()) {
        copy.name.clear();
        copy.name.insert(QStringLiteral("en"), newName.trimmed());
    }

    if (!saveUserTheme(copy, error)) {
        return std::nullopt;
    }
    return findTheme(newId);
}

std::optional<ThemeManifest> ThemeManager::importPackage(const QString& archivePath, QString* error) {
    if (m_userThemesDir.isEmpty()) {
        if (error) *error = QStringLiteral("User themes directory is not configured.");
        return std::nullopt;
    }

    const auto pkg = ThemePackage::inspectPackage(archivePath);
    if (!pkg.ok) {
        if (error) *error = pkg.error;
        return std::nullopt;
    }
    if (isBuiltInId(pkg.manifest.id)) {
        if (error) *error = QStringLiteral("Cannot import theme colliding with built-in id '%1'.").arg(pkg.manifest.id);
        return std::nullopt;
    }

    if (!writeDirAtomically(m_userThemesDir, pkg.manifest.id, pkg.files, error)) {
        return std::nullopt;
    }

    reload();
    return findTheme(pkg.manifest.id);
}

bool ThemeManager::exportTheme(const QString& themeId, const QString& destinationPath, QString* error) const {
    const auto found = findTheme(themeId);
    if (!found.has_value()) {
        if (error) *error = QStringLiteral("Theme '%1' does not exist.").arg(themeId);
        return false;
    }

    QMap<QString, QByteArray> extraAssets;
    if (!found->sourceDir.isEmpty()) {
        const auto dirPkg = ThemePackage::inspectDirectory(found->sourceDir);
        if (dirPkg.ok) {
            for (auto it = dirPkg.files.cbegin(); it != dirPkg.files.cend(); ++it) {
                if (it.key() != QLatin1String("theme.json") && it.key() != QLatin1String("override.qss")) {
                    extraAssets.insert(it.key(), it.value());
                }
            }
        }
    }

    return ThemePackage::exportPackage(*found, destinationPath, error, extraAssets);
}

} // namespace theme
