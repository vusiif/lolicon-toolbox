#pragma once

#include "theme/ThemeManifest.h"

#include <QColor>
#include <QList>
#include <QString>

namespace theme_studio {

struct TokenDefinition {
    QString key;
    const char* labelSource;
};

struct ContrastCheckResult {
    QString label;
    bool darkMode = false;
    double ratio = 0.0;
    bool pass = false;
};

struct ContrastAuditReport {
    int totalPairs = 0;
    int passCount = 0;
    double worstRatio = 21.0;
    QList<ContrastCheckResult> results;
    QString worstFailureLabel;

    bool allPass() const { return passCount == totalPairs; }
};

class ThemeStudioAudit {
public:
    static constexpr double kWcagAaMin = 4.5;

    static const QList<TokenDefinition>& tokenDefinitions();
    static QColor tokenColor(const theme::ThemePalette& pal, const QString& key);
    static QColor* mutableTokenField(theme::ThemePalette& pal, const QString& key);

    // Strictly validates #RRGGBB (rejects named colors, #RGB, and alpha forms).
    static bool parseStrictHexColor(const QString& text, QColor* out = nullptr);

    static QString sanitizeSlug(const QString& raw, const QString& fallback = QStringLiteral("custom"));
    static QString uniqueAccentSlug(const QString& rawName, const QList<theme::ThemeAccentPreset>& existing);

    // Audits ALL 16 pairs (8 Light + 8 Dark) matching fixPaletteContrast() 1:1.
    static ContrastAuditReport auditManifest(const theme::ThemeManifest& manifest);
    static void fixPaletteContrast(theme::ThemePalette& palette);
};

}  // namespace theme_studio
