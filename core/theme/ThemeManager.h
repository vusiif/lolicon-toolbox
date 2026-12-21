#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <optional>

#include "theme/ThemeManifest.h"

namespace theme {

class ThemeManager : public QObject {
    Q_OBJECT

public:
    explicit ThemeManager(const QString& userThemesDir = {}, QObject* parent = nullptr);

    QList<ThemeManifest> themes() const;
    std::optional<ThemeManifest> findTheme(const QString& id) const;

    const ThemeManifest& activeTheme() const;
    QString activeThemeId() const;
    QString activeAccentId() const;

    bool setActiveTheme(const QString& id, const QString& accentId = {});
    bool setActiveAccent(const QString& accentId);

    void setPreviewTheme(std::optional<ThemeManifest> preview, const QString& previewAccentId = {});
    bool isPreviewActive() const;

    ThemePalette effectivePalette(bool dark) const;
    QString effectiveOverrideQss(bool dark) const;

    void reload();

    bool saveUserTheme(const ThemeManifest& manifest, QString* error = nullptr);
    bool deleteUserTheme(const QString& id, QString* error = nullptr);
    std::optional<ThemeManifest> cloneTheme(const QString& sourceId,
                                            const QString& newId,
                                            const QString& newName,
                                            QString* error = nullptr);
    std::optional<ThemeManifest> importPackage(const QString& archivePath, QString* error = nullptr);
    bool exportTheme(const QString& themeId, const QString& destinationPath, QString* error = nullptr) const;

signals:
    void activeThemeChanged();
    void themesChanged();

private:
    void loadAll();
    bool isBuiltInId(const QString& id) const;
    bool writeBytesAtomic(const QString& filePath, const QByteArray& bytes, QString* error) const;

    QString m_userThemesDir;
    QList<ThemeManifest> m_themes;
    QString m_activeThemeId = QStringLiteral("classic");
    QString m_activeAccentId;
    std::optional<ThemeManifest> m_previewTheme;
    QString m_previewAccentId;
    mutable QString m_cachedQssText;
    mutable bool m_cachedQssValid = false;
};

} // namespace theme
