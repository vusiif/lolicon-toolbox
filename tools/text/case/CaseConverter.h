#pragma once
#include "CaseTypes.h"
#include <QString>
#include <QStringList>

namespace case_converter {

class CaseConverter {
public:
    static QString toUppercase(const QString& input);
    static QString toLowercase(const QString& input);
    static QString toToggleCase(const QString& input);
    static QString toTitleCase(const QString& input);
    static QString toSentenceCase(const QString& input);
    static QString toCamelCase(const QString& input);
    static QString toPascalCase(const QString& input);
    static QString toSnakeCase(const QString& input);
    static QString toKebabCase(const QString& input);
    static QString toConstantCase(const QString& input);
    static QString toDotCase(const QString& input);

    static QString convert(const QString& input, CaseMode mode);
    static CaseStats analyze(const QString& input);

    // Splits an identifier or sentence into logical word tokens,
    // recognizing camelCase boundaries, underscores, hyphens, and whitespace.
    static QStringList splitWords(const QString& input);
};

} // namespace case_converter
