#include "theme/ThemeManifest.h"

#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>
#include <algorithm>

namespace theme {
namespace {

QString colorToHex(const QColor& c) {
    if (!c.isValid()) {
        return QStringLiteral("#000000");
    }
    return c.toRgb().name(QColor::HexRgb).toUpper();
}

QColor opaqueOrFallback(const QColor& c, const QColor& fallback) {
    if (!c.isValid()) {
        return fallback;
    }
    const QColor rgb = c.toRgb();
    return QColor(rgb.red(), rgb.green(), rgb.blue());
}

QColor parseStrictHexColor(const QJsonValue& value, const QColor& fallback, const QString& fieldName,
                           QStringList* warnings) {
    if (value.isUndefined() || value.isNull()) {
        if (warnings) {
            warnings->append(QStringLiteral("Missing color '%1'; using default.").arg(fieldName));
        }
        return fallback;
    }
    if (!value.isString()) {
        if (warnings) {
            warnings->append(QStringLiteral("Invalid color type for '%1'; using default.").arg(fieldName));
        }
        return fallback;
    }
    static const QRegularExpression kHexRgb(QStringLiteral("\\A#[0-9A-Fa-f]{6}\\z"));
    const QString text = value.toString().trimmed();
    if (!kHexRgb.match(text).hasMatch()) {
        if (warnings) {
            warnings->append(QStringLiteral("Invalid hex color '%1' for '%2'; using default.").arg(text, fieldName));
        }
        return fallback;
    }
    return QColor(text).toRgb();
}

QJsonObject paletteToJson(const ThemePalette& p) {
    QJsonObject obj;
    const auto map = p.tokenMap();
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        obj.insert(it.key(), it.value());
    }
    return obj;
}

ThemePalette parsePalette(const QJsonObject& obj, const ThemePalette& defaults,
                          const QString& sectionName, QStringList* warnings) {
    ThemePalette p = defaults;
    auto read = [&](QColor& field, const char* key) {
        const QString k = QString::fromLatin1(key);
        field = parseStrictHexColor(obj.value(k), field,
                                    QStringLiteral("%1.%2").arg(sectionName, k), warnings);
    };
    read(p.shellBg, "shell_bg");
    read(p.canvasBg, "canvas_bg");
    read(p.surfaceBg, "surface_bg");
    read(p.wellBg, "well_bg");
    read(p.border, "border");
    read(p.borderStrong, "border_strong");
    read(p.textPrimary, "text_primary");
    read(p.textSecondary, "text_secondary");
    read(p.textMuted, "text_muted");
    read(p.primary, "primary");
    read(p.primaryHover, "primary_hover");
    read(p.primaryText, "primary_text");
    read(p.primaryTint, "primary_tint");
    read(p.primaryTintText, "primary_tint_text");
    read(p.success, "success");
    read(p.danger, "danger");
    read(p.warning, "warning");
    return p;
}

QMap<QString, QString> parseLocalizedMap(const QJsonValue& value, const QString& fieldName,
                                         QStringList* warnings) {
    QMap<QString, QString> map;
    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        for (auto it = obj.cbegin(); it != obj.cend(); ++it) {
            if (it.value().isString()) {
                const QString text = it.value().toString().trimmed();
                if (!text.isEmpty()) {
                    map.insert(it.key().trimmed(), text);
                }
            }
        }
    } else if (value.isString()) {
        const QString text = value.toString().trimmed();
        if (!text.isEmpty()) {
            map.insert(QStringLiteral("en"), text);
        }
        if (warnings) {
            warnings->append(QStringLiteral("Field '%1' is a plain string; normalized under 'en'.").arg(fieldName));
        }
    }
    return map;
}

QJsonObject localizedMapToJson(const QMap<QString, QString>& map) {
    QJsonObject obj;
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        obj.insert(it.key(), it.value());
    }
    return obj;
}

QString lookupLocalized(const QMap<QString, QString>& map, const QString& locale, const QString& fallback) {
    if (map.isEmpty()) {
        return fallback;
    }
    if (!locale.isEmpty()) {
        QString normalized = locale;
        normalized.replace(u'-', u'_');
        const auto tryLookup = [&](const QString& key) -> QString {
            if (const auto it = map.constFind(key); it != map.cend() && !it.value().isEmpty()) {
                return it.value();
            }
            QString dashed = key;
            dashed.replace(u'_', u'-');
            if (dashed != key) {
                if (const auto it = map.constFind(dashed); it != map.cend() && !it.value().isEmpty()) {
                    return it.value();
                }
            }
            return {};
        };

        QString current = normalized;
        while (!current.isEmpty()) {
            const QString hit = tryLookup(current);
            if (!hit.isEmpty()) {
                return hit;
            }
            const int lastSep = current.lastIndexOf(u'_');
            if (lastSep <= 0) {
                break;
            }
            current = current.left(lastSep);
        }
    }
    if (const auto it = map.constFind(QStringLiteral("en")); it != map.cend() && !it.value().isEmpty()) {
        return it.value();
    }
    return fallback;
}

int readClampedInt(const QJsonObject& obj, const QString& key, int fallback, int minVal, int maxVal,
                   QStringList* warnings) {
    const QJsonValue val = obj.value(key);
    if (val.isUndefined() || val.isNull()) {
        return fallback;
    }
    if (!val.isDouble()) {
        if (warnings) {
            warnings->append(QStringLiteral("Invalid integer for '%1'; using %2.").arg(key).arg(fallback));
        }
        return fallback;
    }
    const int parsed = val.toInt(fallback);
    const int clamped = std::clamp(parsed, minVal, maxVal);
    if (clamped != parsed && warnings) {
        warnings->append(QStringLiteral("Value %1 for '%2' clamped to %3.").arg(parsed).arg(key).arg(clamped));
    }
    return clamped;
}

} // namespace

ThemePalette ThemePalette::withAccent(const QColor& accent, const QColor& hover, bool dark) const {
    ThemePalette copy = *this;
    copy.primary = opaqueOrFallback(accent, copy.primary);
    if (hover.isValid()) {
        copy.primaryHover = opaqueOrFallback(hover, copy.primary);
    } else {
        copy.primaryHover = dark ? copy.primary.lighter(115).toRgb() : copy.primary.darker(115).toRgb();
    }

    const QColor lightText(255, 255, 255);
    const QColor darkText(0x14, 0x14, 0x18);
    const double lightPrimary = ThemeColorMath::contrastRatio(lightText, copy.primary);
    const double darkPrimary = ThemeColorMath::contrastRatio(darkText, copy.primary);
    const double lightMin = std::min(lightPrimary, ThemeColorMath::contrastRatio(lightText, copy.primaryHover));
    const double darkMin = std::min(darkPrimary, ThemeColorMath::contrastRatio(darkText, copy.primaryHover));
    const QColor preferredPrimaryText =
        (lightMin != darkMin) ? (lightMin > darkMin ? lightText : darkText)
                              : (lightPrimary >= darkPrimary ? lightText : darkText);
    copy.primaryText = ThemeColorMath::ensureContrast(preferredPrimaryText, copy.primary, 4.5);
    if (ThemeColorMath::contrastRatio(copy.primaryText, copy.primaryHover) < 4.5) {
        copy.primaryHover = ThemeColorMath::ensureContrast(copy.primaryHover, copy.primaryText, 4.5);
    }

    copy.primaryTint = ThemeColorMath::blend(copy.surfaceBg, copy.primary, dark ? 0.22 : 0.12);
    const QColor tintSeed = dark ? copy.primary.lighter(120).toRgb() : copy.primary.darker(120).toRgb();
    copy.primaryTintText = ThemeColorMath::ensureContrast(tintSeed, copy.primaryTint, 4.5);
    return copy;
}

QMap<QString, QString> ThemePalette::tokenMap() const {
    return {
        {QStringLiteral("shell_bg"), colorToHex(shellBg)},
        {QStringLiteral("canvas_bg"), colorToHex(canvasBg)},
        {QStringLiteral("surface_bg"), colorToHex(surfaceBg)},
        {QStringLiteral("well_bg"), colorToHex(wellBg)},
        {QStringLiteral("border"), colorToHex(border)},
        {QStringLiteral("border_strong"), colorToHex(borderStrong)},
        {QStringLiteral("text_primary"), colorToHex(textPrimary)},
        {QStringLiteral("text_secondary"), colorToHex(textSecondary)},
        {QStringLiteral("text_muted"), colorToHex(textMuted)},
        {QStringLiteral("primary"), colorToHex(primary)},
        {QStringLiteral("primary_hover"), colorToHex(primaryHover)},
        {QStringLiteral("primary_text"), colorToHex(primaryText)},
        {QStringLiteral("primary_tint"), colorToHex(primaryTint)},
        {QStringLiteral("primary_tint_text"), colorToHex(primaryTintText)},
        {QStringLiteral("success"), colorToHex(success)},
        {QStringLiteral("danger"), colorToHex(danger)},
        {QStringLiteral("warning"), colorToHex(warning)},
    };
}

ThemePalette ThemePalette::classicLight() {
    ThemePalette p;
    p.shellBg = QColor(0xF3, 0xF3, 0xF3);
    p.canvasBg = QColor(0xF9, 0xF9, 0xFB);
    p.surfaceBg = QColor(0xFF, 0xFF, 0xFF);
    p.wellBg = QColor(0xF0, 0xF1, 0xF5);
    p.border = QColor(0xE1, 0xE3, 0xE8);
    p.borderStrong = QColor(0xC4, 0xC7, 0xCE);

    p.textPrimary = QColor(0x1B, 0x1D, 0x21);
    p.textSecondary = QColor(0x4A, 0x4F, 0x5A);
    p.textMuted = QColor(0x62, 0x68, 0x75);

    p.primary = QColor(0x00, 0x67, 0xC0);
    p.primaryHover = QColor(0x00, 0x5A, 0x9E);
    p.primaryText = QColor(0xFF, 0xFF, 0xFF);
    p.primaryTint = QColor(0xE5, 0xF0, 0xFA);
    p.primaryTintText = QColor(0x00, 0x4E, 0x8C);

    p.success = QColor(0x0F, 0x7B, 0x0F);
    p.danger = QColor(0xC4, 0x2B, 0x1C);
    p.warning = QColor(0x9D, 0x5D, 0x00);
    return p;
}

ThemePalette ThemePalette::classicDark() {
    ThemePalette p;
    p.shellBg = QColor(0x18, 0x18, 0x1B);
    p.canvasBg = QColor(0x1E, 0x1E, 0x22);
    p.surfaceBg = QColor(0x26, 0x26, 0x2B);
    p.wellBg = QColor(0x1A, 0x1A, 0x1E);
    p.border = QColor(0x38, 0x38, 0x42);
    p.borderStrong = QColor(0x4E, 0x4E, 0x5A);

    p.textPrimary = QColor(0xF4, 0xF4, 0xF6);
    p.textSecondary = QColor(0xC5, 0xC7, 0xCE);
    p.textMuted = QColor(0x98, 0x9B, 0xA6);

    p.primary = QColor(0x4C, 0xC2, 0xFF);
    p.primaryHover = QColor(0x66, 0xCC, 0xFF);
    p.primaryText = QColor(0x14, 0x14, 0x18);
    p.primaryTint = QColor(0x1F, 0x35, 0x45);
    p.primaryTintText = QColor(0x7C, 0xD4, 0xFF);

    p.success = QColor(0x6C, 0xCB, 0x5F);
    p.danger = QColor(0xFF, 0x99, 0xA4);
    p.warning = QColor(0xFC, 0xE1, 0x00);
    return p;
}

ThemePalette ThemePalette::generateFromBrand(const QColor& brand500, GreyTemperature temp, bool dark) {
    const ColorRamp neutrals = ThemeColorMath::generateNeutralRamp(temp);
    const ColorRamp brand = ThemeColorMath::generateColorRamp(brand500);

    ThemePalette p;
    if (!dark) {
        p.shellBg = neutrals.shades.value(100);
        p.canvasBg = neutrals.shades.value(50);
        p.surfaceBg = QColor(0xFF, 0xFF, 0xFF);
        p.wellBg = neutrals.shades.value(100);
        p.border = neutrals.shades.value(200);
        p.borderStrong = neutrals.shades.value(300);

        p.textPrimary = ThemeColorMath::ensureContrast(neutrals.shades.value(900), p.surfaceBg, 4.5);
        p.textSecondary = ThemeColorMath::ensureContrast(neutrals.shades.value(700), p.surfaceBg, 4.5);
        p.textMuted = ThemeColorMath::ensureContrast(neutrals.shades.value(500), p.surfaceBg, 4.5);

        p.primary = brand.shades.value(600);
        p.primaryHover = brand.shades.value(700);
        p.primaryTint = brand.shades.value(100);

        p.success = ThemeColorMath::ensureContrast(QColor(0x16, 0x79, 0x4F), p.surfaceBg, 4.5);
        p.danger = ThemeColorMath::ensureContrast(QColor(0xC4, 0x2B, 0x1C), p.surfaceBg, 4.5);
        p.warning = ThemeColorMath::ensureContrast(QColor(0x9D, 0x5D, 0x00), p.surfaceBg, 4.5);
    } else {
        p.shellBg = neutrals.shades.value(950);
        p.canvasBg = neutrals.shades.value(900);
        p.surfaceBg = neutrals.shades.value(800);
        p.wellBg = neutrals.shades.value(900);
        p.border = neutrals.shades.value(700);
        p.borderStrong = neutrals.shades.value(600);

        p.textPrimary = ThemeColorMath::ensureContrast(neutrals.shades.value(50), p.surfaceBg, 4.5);
        p.textSecondary = ThemeColorMath::ensureContrast(neutrals.shades.value(200), p.surfaceBg, 4.5);
        p.textMuted = ThemeColorMath::ensureContrast(neutrals.shades.value(400), p.surfaceBg, 4.5);

        p.primary = brand.shades.value(300);
        p.primaryHover = brand.shades.value(200);
        p.primaryTint = ThemeColorMath::blend(p.surfaceBg, brand.shades.value(500), 0.25);

        p.success = ThemeColorMath::ensureContrast(QColor(0x6C, 0xCB, 0x5F), p.surfaceBg, 4.5);
        p.danger = ThemeColorMath::ensureContrast(QColor(0xFF, 0x99, 0xA4), p.surfaceBg, 4.5);
        p.warning = ThemeColorMath::ensureContrast(QColor(0xF6, 0xC9, 0x45), p.surfaceBg, 4.5);
    }

    const QColor white(255, 255, 255);
    const QColor nearBlack(0x14, 0x14, 0x18);
    const QColor preferredPrimaryText =
        ThemeColorMath::contrastRatio(white, p.primary) >=
                ThemeColorMath::contrastRatio(nearBlack, p.primary)
            ? white
            : nearBlack;
    p.primaryText = ThemeColorMath::ensureContrast(preferredPrimaryText, p.primary, 4.5);

    const QColor tintTextSeed = dark ? brand.shades.value(200) : brand.shades.value(800);
    p.primaryTintText = ThemeColorMath::ensureContrast(tintTextSeed, p.primaryTint, 4.5);
    return p;
}

QString ThemeManifest::localizedName(const QString& locale) const {
    return lookupLocalized(name, locale, id);
}

QString ThemeManifest::localizedDescription(const QString& locale) const {
    return lookupLocalized(description, locale, {});
}

const ThemePalette& ThemeManifest::palette(bool isDark) const {
    return isDark ? dark : light;
}

ThemePalette ThemeManifest::effectivePalette(bool isDark, const QString& accentId) const {
    const ThemePalette& base = palette(isDark);
    if (accentId.isEmpty()) {
        return base;
    }
    for (const auto& preset : accents) {
        if (preset.id == accentId) {
            const QColor accentColor = isDark ? preset.dark : preset.light;
            if (accentColor.isValid() &&
                accentColor.toRgb().name(QColor::HexRgb).compare(
                    base.primary.toRgb().name(QColor::HexRgb), Qt::CaseInsensitive) == 0) {
                return base;
            }
            return isDark ? base.withAccent(preset.dark, preset.darkHover, true)
                          : base.withAccent(preset.light, preset.lightHover, false);
        }
    }
    return base;
}

QJsonObject ThemeManifest::toJson() const {
    QJsonObject obj;
    obj.insert(QStringLiteral("schema_version"), schemaVersion);
    obj.insert(QStringLiteral("id"), id);
    obj.insert(QStringLiteral("name"), localizedMapToJson(name));
    if (!description.isEmpty()) {
        obj.insert(QStringLiteral("description"), localizedMapToJson(description));
    }
    if (!author.isEmpty()) {
        obj.insert(QStringLiteral("author"), author);
    }
    obj.insert(QStringLiteral("version"), version);
    obj.insert(QStringLiteral("min_app_version"), minAppVersion);
    obj.insert(QStringLiteral("default_mode"), defaultMode);

    QJsonObject layoutObj;
    layoutObj.insert(QStringLiteral("shell"), layout.shell);
    layoutObj.insert(QStringLiteral("home_layout"), layout.homeLayout);
    layoutObj.insert(QStringLiteral("sidebar_width"), layout.sidebarWidth);
    layoutObj.insert(QStringLiteral("density"), layout.density);
    obj.insert(QStringLiteral("layout"), layoutObj);

    QJsonObject metricsObj;
    metricsObj.insert(QStringLiteral("radius_sm"), metrics.radiusSm);
    metricsObj.insert(QStringLiteral("radius_md"), metrics.radiusMd);
    metricsObj.insert(QStringLiteral("radius_lg"), metrics.radiusLg);
    metricsObj.insert(QStringLiteral("border_width"), metrics.borderWidth);
    metricsObj.insert(QStringLiteral("shadow_style"), metrics.shadowStyle);
    metricsObj.insert(QStringLiteral("typography"), metrics.typography);
    metricsObj.insert(QStringLiteral("button_style"), metrics.buttonStyle);
    obj.insert(QStringLiteral("metrics"), metricsObj);

    if (!accents.isEmpty()) {
        QJsonArray accentsArr;
        for (const auto& a : accents) {
            QJsonObject aObj;
            aObj.insert(QStringLiteral("id"), a.id);
            aObj.insert(QStringLiteral("name"), a.name);
            aObj.insert(QStringLiteral("light"), colorToHex(a.light));
            aObj.insert(QStringLiteral("light_hover"), colorToHex(a.lightHover));
            aObj.insert(QStringLiteral("dark"), colorToHex(a.dark));
            aObj.insert(QStringLiteral("dark_hover"), colorToHex(a.darkHover));
            accentsArr.append(aObj);
        }
        obj.insert(QStringLiteral("accents"), accentsArr);
    }

    QJsonObject palettesObj;
    palettesObj.insert(QStringLiteral("light"), paletteToJson(light));
    palettesObj.insert(QStringLiteral("dark"), paletteToJson(dark));
    obj.insert(QStringLiteral("palettes"), palettesObj);
    return obj;
}

bool ThemeManifest::isValidId(const QString& id) {
    static const QRegularExpression kIdPattern(QStringLiteral("\\A[a-z0-9][a-z0-9_-]{0,47}\\z"));
    return kIdPattern.match(id).hasMatch();
}

std::optional<ThemeManifest> ThemeManifest::fromJson(const QJsonObject& obj,
                                                     QString* error,
                                                     QStringList* warnings) {
    const QJsonValue schemaVal = obj.value(QStringLiteral("schema_version"));
    if (!schemaVal.isDouble() || schemaVal.toDouble() != 1.0) {
        if (error) {
            *error = QStringLiteral("Unsupported or missing schema_version (expected 1).");
        }
        return std::nullopt;
    }

    const QString id = obj.value(QStringLiteral("id")).toString();
    if (!isValidId(id)) {
        if (error) {
            *error = QStringLiteral("Invalid theme id '%1'.").arg(id);
        }
        return std::nullopt;
    }

    ThemeManifest manifest;
    manifest.schemaVersion = 1;
    manifest.id = id;
    manifest.name = parseLocalizedMap(obj.value(QStringLiteral("name")), QStringLiteral("name"), warnings);
    manifest.description = parseLocalizedMap(obj.value(QStringLiteral("description")),
                                             QStringLiteral("description"), warnings);
    manifest.author = obj.value(QStringLiteral("author")).toString().trimmed();

    const QString ver = obj.value(QStringLiteral("version")).toString().trimmed();
    if (!ver.isEmpty()) {
        manifest.version = ver;
    }
    const QString minVer = obj.value(QStringLiteral("min_app_version")).toString().trimmed();
    if (!minVer.isEmpty()) {
        manifest.minAppVersion = minVer;
    }

    const QString mode = obj.value(QStringLiteral("default_mode")).toString(QStringLiteral("system")).trimmed();
    if (mode == QLatin1String("system") || mode == QLatin1String("light") || mode == QLatin1String("dark")) {
        manifest.defaultMode = mode;
    } else {
        if (warnings) {
            warnings->append(QStringLiteral("Unknown default_mode '%1'; falling back to 'system'.").arg(mode));
        }
        manifest.defaultMode = QStringLiteral("system");
    }

    if (const QJsonValue layoutVal = obj.value(QStringLiteral("layout")); layoutVal.isObject()) {
        const QJsonObject layoutObj = layoutVal.toObject();
        const QString shell = layoutObj.value(QStringLiteral("shell"))
                                  .toString(QStringLiteral("classic"))
                                  .trimmed();
        if (shell == QLatin1String("classic") || shell == QLatin1String("sidebar") ||
            shell == QLatin1String("workbench") || shell == QLatin1String("top-nav") ||
            shell == QLatin1String("rail-drawer") || shell == QLatin1String("inset-canvas")) {
            manifest.layout.shell = shell;
        } else {
            if (warnings) {
                warnings->append(QStringLiteral("Unknown shell '%1'; falling back to 'classic'.").arg(shell));
            }
            manifest.layout.shell = QStringLiteral("classic");
        }

        const QString homeLayout = layoutObj.value(QStringLiteral("home_layout"))
                                       .toString(QStringLiteral("cards"))
                                       .trimmed();
        if (homeLayout == QLatin1String("cards") || homeLayout == QLatin1String("workbench") ||
            homeLayout == QLatin1String("chapters") || homeLayout == QLatin1String("matrix") ||
            homeLayout == QLatin1String("bento") || homeLayout == QLatin1String("list")) {
            manifest.layout.homeLayout = homeLayout;
        } else {
            if (warnings) {
                warnings->append(
                    QStringLiteral("Unknown home_layout '%1'; falling back to 'cards'.").arg(homeLayout));
            }
            manifest.layout.homeLayout = QStringLiteral("cards");
        }

        manifest.layout.sidebarWidth = readClampedInt(layoutObj, QStringLiteral("sidebar_width"),
                                                      manifest.layout.sidebarWidth, 180, 320, warnings);

        const QString density = layoutObj.value(QStringLiteral("density"))
                                    .toString(QStringLiteral("comfortable"))
                                    .trimmed();
        if (density == QLatin1String("comfortable") || density == QLatin1String("compact") ||
            density == QLatin1String("spacious")) {
            manifest.layout.density = density;
        } else {
            if (warnings) {
                warnings->append(QStringLiteral("Unknown density '%1'; falling back to 'comfortable'.").arg(density));
            }
            manifest.layout.density = QStringLiteral("comfortable");
        }
    }

    if (const QJsonValue metricsVal = obj.value(QStringLiteral("metrics")); metricsVal.isObject()) {
        const QJsonObject metricsObj = metricsVal.toObject();
        manifest.metrics.radiusSm = readClampedInt(metricsObj, QStringLiteral("radius_sm"),
                                                   manifest.metrics.radiusSm, 0, 20, warnings);
        manifest.metrics.radiusMd = readClampedInt(metricsObj, QStringLiteral("radius_md"),
                                                   manifest.metrics.radiusMd, 0, 20, warnings);
        manifest.metrics.radiusLg = readClampedInt(metricsObj, QStringLiteral("radius_lg"),
                                                   manifest.metrics.radiusLg, 0, 20, warnings);
        manifest.metrics.borderWidth = readClampedInt(metricsObj, QStringLiteral("border_width"),
                                                      manifest.metrics.borderWidth, 0, 3, warnings);
        const QString shadow = metricsObj.value(QStringLiteral("shadow_style"))
                                   .toString(QStringLiteral("subtle"))
                                   .trimmed();
        if (shadow == QLatin1String("none") || shadow == QLatin1String("subtle") ||
            shadow == QLatin1String("soft") || shadow == QLatin1String("elevated")) {
            manifest.metrics.shadowStyle = shadow;
        } else if (warnings) {
            warnings->append(QStringLiteral("Unknown shadow_style '%1'; falling back to 'subtle'.").arg(shadow));
        }

        const QString typography = metricsObj.value(QStringLiteral("typography"))
                                       .toString(QStringLiteral("sans"))
                                       .trimmed();
        if (typography == QLatin1String("sans") || typography == QLatin1String("serif") ||
            typography == QLatin1String("mono")) {
            manifest.metrics.typography = typography;
        } else if (warnings) {
            warnings->append(QStringLiteral("Unknown typography '%1'; falling back to 'sans'.").arg(typography));
        }

        const QString buttonStyle = metricsObj.value(QStringLiteral("button_style"))
                                        .toString(QStringLiteral("fluent"))
                                        .trimmed();
        if (buttonStyle == QLatin1String("fluent") || buttonStyle == QLatin1String("flat") ||
            buttonStyle == QLatin1String("industrial") || buttonStyle == QLatin1String("pill")) {
            manifest.metrics.buttonStyle = buttonStyle;
        } else if (warnings) {
            warnings->append(QStringLiteral("Unknown button_style '%1'; falling back to 'fluent'.").arg(buttonStyle));
        }
    }

    if (const QJsonValue accentsVal = obj.value(QStringLiteral("accents")); accentsVal.isArray()) {
        const QJsonArray arr = accentsVal.toArray();
        const ThemePalette defLight = ThemePalette::classicLight();
        const ThemePalette defDark = ThemePalette::classicDark();
        for (int i = 0; i < arr.size(); ++i) {
            if (!arr.at(i).isObject()) {
                continue;
            }
            const QJsonObject aObj = arr.at(i).toObject();
            const QString accentId = aObj.value(QStringLiteral("id")).toString();
            if (!isValidId(accentId)) {
                if (warnings) {
                    warnings->append(QStringLiteral("Skipping accent with invalid id '%1'.").arg(accentId));
                }
                continue;
            }
            ThemeAccentPreset preset;
            preset.id = accentId;
            preset.name = aObj.value(QStringLiteral("name")).toString(accentId).trimmed();
            preset.light = parseStrictHexColor(aObj.value(QStringLiteral("light")), defLight.primary,
                                               QStringLiteral("accents[%1].light").arg(i), warnings);
            preset.lightHover = parseStrictHexColor(aObj.value(QStringLiteral("light_hover")),
                                                    preset.light.darker(115).toRgb(),
                                                    QStringLiteral("accents[%1].light_hover").arg(i), warnings);
            preset.dark = parseStrictHexColor(aObj.value(QStringLiteral("dark")), defDark.primary,
                                              QStringLiteral("accents[%1].dark").arg(i), warnings);
            preset.darkHover = parseStrictHexColor(aObj.value(QStringLiteral("dark_hover")),
                                                   preset.dark.lighter(115).toRgb(),
                                                   QStringLiteral("accents[%1].dark_hover").arg(i), warnings);
            manifest.accents.append(preset);
        }
    }

    const QJsonObject palettesObj = obj.value(QStringLiteral("palettes")).toObject();
    const QJsonValue lightVal = palettesObj.contains(QStringLiteral("light"))
                                    ? palettesObj.value(QStringLiteral("light"))
                                    : obj.value(QStringLiteral("light"));
    manifest.light = lightVal.isObject()
                         ? parsePalette(lightVal.toObject(), ThemePalette::classicLight(),
                                        QStringLiteral("light"), warnings)
                         : ThemePalette::classicLight();
    if (!lightVal.isObject() && warnings) {
        warnings->append(QStringLiteral("Missing 'light' palette; using Classic light defaults."));
    }

    const QJsonValue darkVal = palettesObj.contains(QStringLiteral("dark"))
                                   ? palettesObj.value(QStringLiteral("dark"))
                                   : obj.value(QStringLiteral("dark"));
    manifest.dark = darkVal.isObject()
                        ? parsePalette(darkVal.toObject(), ThemePalette::classicDark(),
                                       QStringLiteral("dark"), warnings)
                        : ThemePalette::classicDark();
    if (!darkVal.isObject() && warnings) {
        warnings->append(QStringLiteral("Missing 'dark' palette; using Classic dark defaults."));
    }

    return manifest;
}

ThemeManifest ThemeManifest::builtinClassic() {
    ThemeManifest m;
    m.schemaVersion = 1;
    m.id = QStringLiteral("classic");
    m.name = {
        {QStringLiteral("en"), QStringLiteral("Classic")},
        {QStringLiteral("zh_CN"), QStringLiteral("经典")},
    };
    m.description = {
        {QStringLiteral("en"), QStringLiteral("Default balanced light and dark theme.")},
        {QStringLiteral("zh_CN"), QStringLiteral("默认的平衡浅色与深色主题。")},
    };
    m.author = QStringLiteral("Toolbox");
    m.version = QStringLiteral("1.0.0");
    m.minAppVersion = QStringLiteral("0.4.0");
    m.defaultMode = QStringLiteral("system");
    m.layout = ThemeLayout{};
    m.metrics = ThemeMetrics{};
    m.light = ThemePalette::classicLight();
    m.dark = ThemePalette::classicDark();
    m.accents = {
        {QStringLiteral("blue"), QStringLiteral("Blue"),
         QColor(0x00, 0x67, 0xC0), QColor(0x00, 0x5A, 0x9E),
         QColor(0x4C, 0xC2, 0xFF), QColor(0x66, 0xCC, 0xFF)},
        {QStringLiteral("violet"), QStringLiteral("Violet"),
         QColor(0x6A, 0x4C, 0xD4), QColor(0x57, 0x3B, 0xB8),
         QColor(0xA7, 0x8B, 0xFA), QColor(0xB8, 0xA1, 0xFC)},
        {QStringLiteral("emerald"), QStringLiteral("Emerald"),
         QColor(0x0F, 0x7B, 0x5C), QColor(0x0B, 0x63, 0x49),
         QColor(0x4E, 0xD1, 0xA4), QColor(0x6C, 0xDC, 0xB6)},
        {QStringLiteral("rose"), QStringLiteral("Rose"),
         QColor(0xC2, 0x2F, 0x5C), QColor(0xA4, 0x24, 0x4B),
         QColor(0xFB, 0x71, 0x85), QColor(0xFC, 0x8D, 0x9D)},
    };
    m.builtIn = true;
    return m;
}

} // namespace theme
