#include "ThemeStudioAudit.h"

#include "theme/ThemeColorMath.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>

namespace theme_studio {
namespace {

const QRegularExpression& strictHexRegex()
{
    static const QRegularExpression re(QStringLiteral("^#[0-9A-Fa-f]{6}$"));
    return re;
}

void appendPaletteChecks(const theme::ThemePalette& p, const bool dark, ContrastAuditReport& report)
{
    auto check = [&](const char* name, const QColor& fg, const QColor& bg) {
        const double ratio = theme::ThemeColorMath::contrastRatio(fg, bg);
        const bool pass = ratio >= ThemeStudioAudit::kWcagAaMin;
        const QString fullLabel = QStringLiteral("%1 %2")
            .arg(dark ? QStringLiteral("Dark") : QStringLiteral("Light"), QString::fromLatin1(name));
        report.results.append({fullLabel, dark, ratio, pass});
        ++report.totalPairs;
        if (pass) {
            ++report.passCount;
        }
        if (ratio < report.worstRatio) {
            report.worstRatio = ratio;
            if (!pass) report.worstFailureLabel = fullLabel;
        }
    };

    check("text/surface", p.textPrimary, p.surfaceBg);
    check("secondary/surface", p.textSecondary, p.surfaceBg);
    check("muted/surface", p.textMuted, p.surfaceBg);
    check("primary_text/primary", p.primaryText, p.primary);
    check("tint_text/tint", p.primaryTintText, p.primaryTint);
    check("success/surface", p.success, p.surfaceBg);
    check("danger/surface", p.danger, p.surfaceBg);
    check("warning/surface", p.warning, p.surfaceBg);
}

}  // namespace

const QList<TokenDefinition>& ThemeStudioAudit::tokenDefinitions()
{
    static const QList<TokenDefinition> kDefs = {
        {QStringLiteral("shell_bg"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Shell Background")},
        {QStringLiteral("canvas_bg"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Canvas Background")},
        {QStringLiteral("surface_bg"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Surface / Card")},
        {QStringLiteral("well_bg"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Well / Recessed")},
        {QStringLiteral("border"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Border")},
        {QStringLiteral("border_strong"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Border Strong")},
        {QStringLiteral("text_primary"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Primary Text")},
        {QStringLiteral("text_secondary"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Secondary Text")},
        {QStringLiteral("text_muted"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Muted Text")},
        {QStringLiteral("primary"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Primary Accent")},
        {QStringLiteral("primary_hover"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Primary Hover")},
        {QStringLiteral("primary_text"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Primary Text On Fill")},
        {QStringLiteral("primary_tint"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Primary Tint")},
        {QStringLiteral("primary_tint_text"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Primary Tint Text")},
        {QStringLiteral("success"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Success")},
        {QStringLiteral("danger"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Danger")},
        {QStringLiteral("warning"), QT_TRANSLATE_NOOP("theme_studio::ThemeStudioPage", "Warning")},
    };
    return kDefs;
}

QColor ThemeStudioAudit::tokenColor(const theme::ThemePalette& pal, const QString& key)
{
    if (key == QLatin1String("shell_bg")) return pal.shellBg;
    if (key == QLatin1String("canvas_bg")) return pal.canvasBg;
    if (key == QLatin1String("surface_bg")) return pal.surfaceBg;
    if (key == QLatin1String("well_bg")) return pal.wellBg;
    if (key == QLatin1String("border")) return pal.border;
    if (key == QLatin1String("border_strong")) return pal.borderStrong;
    if (key == QLatin1String("text_primary")) return pal.textPrimary;
    if (key == QLatin1String("text_secondary")) return pal.textSecondary;
    if (key == QLatin1String("text_muted")) return pal.textMuted;
    if (key == QLatin1String("primary")) return pal.primary;
    if (key == QLatin1String("primary_hover")) return pal.primaryHover;
    if (key == QLatin1String("primary_text")) return pal.primaryText;
    if (key == QLatin1String("primary_tint")) return pal.primaryTint;
    if (key == QLatin1String("primary_tint_text")) return pal.primaryTintText;
    if (key == QLatin1String("success")) return pal.success;
    if (key == QLatin1String("danger")) return pal.danger;
    if (key == QLatin1String("warning")) return pal.warning;
    return {};
}

QColor* ThemeStudioAudit::mutableTokenField(theme::ThemePalette& pal, const QString& key)
{
    if (key == QLatin1String("shell_bg")) return &pal.shellBg;
    if (key == QLatin1String("canvas_bg")) return &pal.canvasBg;
    if (key == QLatin1String("surface_bg")) return &pal.surfaceBg;
    if (key == QLatin1String("well_bg")) return &pal.wellBg;
    if (key == QLatin1String("border")) return &pal.border;
    if (key == QLatin1String("border_strong")) return &pal.borderStrong;
    if (key == QLatin1String("text_primary")) return &pal.textPrimary;
    if (key == QLatin1String("text_secondary")) return &pal.textSecondary;
    if (key == QLatin1String("text_muted")) return &pal.textMuted;
    if (key == QLatin1String("primary")) return &pal.primary;
    if (key == QLatin1String("primary_hover")) return &pal.primaryHover;
    if (key == QLatin1String("primary_text")) return &pal.primaryText;
    if (key == QLatin1String("primary_tint")) return &pal.primaryTint;
    if (key == QLatin1String("primary_tint_text")) return &pal.primaryTintText;
    if (key == QLatin1String("success")) return &pal.success;
    if (key == QLatin1String("danger")) return &pal.danger;
    if (key == QLatin1String("warning")) return &pal.warning;
    return nullptr;
}

bool ThemeStudioAudit::parseStrictHexColor(const QString& text, QColor* out)
{
    const QString trimmed = text.trimmed();
    if (!strictHexRegex().match(trimmed).hasMatch()) {
        return false;
    }
    const QColor c(trimmed);
    if (!c.isValid()) {
        return false;
    }
    if (out) *out = c;
    return true;
}

QString ThemeStudioAudit::sanitizeSlug(const QString& raw, const QString& fallback)
{
    QString s = raw.trimmed().toLower();
    s.replace(QRegularExpression(QStringLiteral("[^a-z0-9_-]+")), QStringLiteral("-"));
    s.remove(QRegularExpression(QStringLiteral("^-+|-+$")));
    if (s.isEmpty() || !s.at(0).isLetterOrNumber()) {
        s = fallback;
    }
    return s.left(44);
}

QString ThemeStudioAudit::uniqueAccentSlug(const QString& rawName, const QList<theme::ThemeAccentPreset>& existing)
{
    QSet<QString> used;
    used.reserve(existing.size());
    for (const auto& acc : existing) {
        used.insert(acc.id);
    }

    const QString base = sanitizeSlug(rawName, QStringLiteral("accent"));
    if (!used.contains(base)) {
        return base;
    }
    for (int n = 2; n < 1000; ++n) {
        const QString suffix = QStringLiteral("-%1").arg(n);
        const QString candidate = base.left(44 - suffix.size()) + suffix;
        if (!used.contains(candidate)) {
            return candidate;
        }
    }
    return base;
}

ContrastAuditReport ThemeStudioAudit::auditManifest(const theme::ThemeManifest& manifest)
{
    ContrastAuditReport report;
    appendPaletteChecks(manifest.light, false, report);
    appendPaletteChecks(manifest.dark, true, report);
    return report;
}

void ThemeStudioAudit::fixPaletteContrast(theme::ThemePalette& p)
{
    p.textPrimary = theme::ThemeColorMath::ensureContrast(p.textPrimary, p.surfaceBg, kWcagAaMin);
    p.textSecondary = theme::ThemeColorMath::ensureContrast(p.textSecondary, p.surfaceBg, kWcagAaMin);
    p.textMuted = theme::ThemeColorMath::ensureContrast(p.textMuted, p.surfaceBg, kWcagAaMin);
    p.primaryText = theme::ThemeColorMath::ensureContrast(p.primaryText, p.primary, kWcagAaMin);
    p.primaryTintText = theme::ThemeColorMath::ensureContrast(p.primaryTintText, p.primaryTint, kWcagAaMin);
    p.success = theme::ThemeColorMath::ensureContrast(p.success, p.surfaceBg, kWcagAaMin);
    p.danger = theme::ThemeColorMath::ensureContrast(p.danger, p.surfaceBg, kWcagAaMin);
    p.warning = theme::ThemeColorMath::ensureContrast(p.warning, p.surfaceBg, kWcagAaMin);
}

}  // namespace theme_studio
