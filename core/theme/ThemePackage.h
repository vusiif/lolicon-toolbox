#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QtGlobal>

#include "theme/ThemeManifest.h"

namespace theme {

class ThemePackage {
public:
    static constexpr qint64 MaxArchiveBytes = 2 * 1024 * 1024;
    static constexpr qint64 MaxUncompressedTotal = 4 * 1024 * 1024;
    static constexpr int MaxEntries = 64;
    static constexpr qint64 MaxManifestBytes = 256 * 1024;
    static constexpr qint64 MaxQssBytes = 128 * 1024;

    struct PackageResult {
        bool ok = false;
        QString error;
        ThemeManifest manifest;
        QMap<QString, QByteArray> files;
    };

    static bool validateSafeQss(const QString& qss, QString* error = nullptr);
    static QString resolveQssTokens(const QString& qss,
                                    const ThemePalette& palette,
                                    const ThemeMetrics& metrics);

    static PackageResult inspectPackage(const QString& archivePath);
    static PackageResult inspectDirectory(const QString& dirPath);

    static bool exportPackage(const ThemeManifest& manifest,
                              const QString& destinationPath,
                              QString* error = nullptr,
                              const QMap<QString, QByteArray>& extraAssets = {});

    // Returns true if entryPath is a safe relative package file path with a whitelisted extension.
    static bool isSafePackagePath(const QString& entryPath, QString* error = nullptr);
};

} // namespace theme
