#pragma once

#include <QColor>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>
#include <optional>

#include "theme/ThemeColorMath.h"

namespace theme {

struct ThemePalette {
    QColor shellBg{0xF3, 0xF3, 0xF3};
    QColor canvasBg{0xF9, 0xF9, 0xFB};
    QColor surfaceBg{0xFF, 0xFF, 0xFF};
    QColor wellBg{0xF0, 0xF1, 0xF5};
    QColor border{0xE1, 0xE3, 0xE8};
    QColor borderStrong{0xC4, 0xC7, 0xCE};

    QColor textPrimary{0x1B, 0x1D, 0x21};
    QColor textSecondary{0x4A, 0x4F, 0x5A};
    QColor textMuted{0x62, 0x68, 0x75};

    QColor primary{0x00, 0x67, 0xC0};
    QColor primaryHover{0x00, 0x5A, 0x9E};
    QColor primaryText{0xFF, 0xFF, 0xFF};
    QColor primaryTint{0xE5, 0xF0, 0xFA};
    QColor primaryTintText{0x00, 0x4E, 0x8C};

    QColor success{0x0F, 0x7B, 0x0F};
    QColor danger{0xC4, 0x2B, 0x1C};
    QColor warning{0x9D, 0x5D, 0x00};

    ThemePalette withAccent(const QColor& accent, const QColor& hover, bool dark) const;
    QMap<QString, QString> tokenMap() const;

    static ThemePalette classicLight();
    static ThemePalette classicDark();
    static ThemePalette generateFromBrand(const QColor& brand500, GreyTemperature temp, bool dark);
};

struct ThemeAccentPreset {
    QString id;
    QString name;
    QColor light;
    QColor lightHover;
    QColor dark;
    QColor darkHover;
};

struct ThemeMetrics {
    int radiusSm = 4;
    int radiusMd = 6;
    int radiusLg = 8;
    int borderWidth = 1;
    QString shadowStyle = QStringLiteral("subtle");
    QString typography = QStringLiteral("sans");
    QString buttonStyle = QStringLiteral("fluent");
};

struct ThemeLayout {
    QString shell = QStringLiteral("classic");
    QString homeLayout = QStringLiteral("cards");
    int sidebarWidth = 220;
    QString density = QStringLiteral("comfortable");
};

struct ThemeManifest {
    int schemaVersion = 1;
    QString id;
    QMap<QString, QString> name;
    QMap<QString, QString> description;
    QString author;
    QString version = QStringLiteral("1.0.0");
    QString minAppVersion = QStringLiteral("0.4.0");
    QString defaultMode = QStringLiteral("system");
    ThemeLayout layout;
    ThemeMetrics metrics;
    QList<ThemeAccentPreset> accents;
    ThemePalette light;
    ThemePalette dark;
    QString overrideQss;
    bool builtIn = false;
    QString sourceDir;

    QString localizedName(const QString& locale) const;
    QString localizedDescription(const QString& locale) const;
    const ThemePalette& palette(bool dark) const;
    ThemePalette effectivePalette(bool dark, const QString& accentId = {}) const;
    QJsonObject toJson() const;

    static bool isValidId(const QString& id);
    static std::optional<ThemeManifest> fromJson(const QJsonObject& obj,
                                                 QString* error = nullptr,
                                                 QStringList* warnings = nullptr);
    static ThemeManifest builtinClassic();
};

} // namespace theme
