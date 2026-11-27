#include "CaseConverter.h"
#include <QRegularExpression>

namespace case_converter {

QString CaseConverter::toUppercase(const QString& input)
{
    return input.toUpper();
}

QString CaseConverter::toLowercase(const QString& input)
{
    return input.toLower();
}

QString CaseConverter::toToggleCase(const QString& input)
{
    QString result;
    result.reserve(input.size());
    for (const QChar& c : input) {
        if (c.isUpper()) {
            result.append(c.toLower());
        } else if (c.isLower()) {
            result.append(c.toUpper());
        } else {
            result.append(c);
        }
    }
    return result;
}

QString CaseConverter::toTitleCase(const QString& input)
{
    QString result;
    result.reserve(input.size());
    bool atWordStart = true;

    for (int i = 0; i < input.size(); ++i) {
        QChar c = input[i];
        if (c.isLetter()) {
            if (atWordStart) {
                result.append(c.toUpper());
                atWordStart = false;
            } else {
                result.append(c.toLower());
            }
        } else {
            result.append(c);
            if (!c.isDigit()) {
                atWordStart = true;
            }
        }
    }
    return result;
}

QString CaseConverter::toSentenceCase(const QString& input)
{
    QString result;
    result.reserve(input.size());
    bool newSentence = true;

    for (int i = 0; i < input.size(); ++i) {
        QChar c = input[i];
        if (c.isLetter()) {
            if (newSentence) {
                result.append(c.toUpper());
                newSentence = false;
            } else {
                result.append(c.toLower());
            }
        } else {
            result.append(c);
            if (c == '.' || c == '!' || c == '?' || c == '\n') {
                newSentence = true;
            }
        }
    }
    return result;
}

QStringList CaseConverter::splitWords(const QString& input)
{
    QStringList words;
    QString current;

    for (int i = 0; i < input.size(); ++i) {
        QChar c = input[i];
        if (c.isSpace() || c == '_' || c == '-' || c == '.' || c == '/' || c == '\\' || c == ':') {
            if (!current.isEmpty()) {
                words.append(current);
                current.clear();
            }
        } else if (c.isUpper()) {
            bool isBoundary = false;
            if (!current.isEmpty()) {
                QChar prev = current.back();
                if (prev.isLower() || prev.isDigit()) {
                    isBoundary = true;
                } else if (prev.isUpper() && i + 1 < input.size() && input[i + 1].isLower()) {
                    isBoundary = true;
                }
            }
            if (isBoundary) {
                words.append(current);
                current.clear();
            }
            current.append(c);
        } else {
            current.append(c);
        }
    }

    if (!current.isEmpty()) {
        words.append(current);
    }
    return words;
}

static QString convertLineByLine(const QString& input, const std::function<QString(const QString&)>& func)
{
    if (!input.contains('\n')) {
        return func(input);
    }
    QStringList lines = input.split('\n');
    for (QString& line : lines) {
        if (!line.trimmed().isEmpty()) {
            line = func(line);
        }
    }
    return lines.join('\n');
}

QString CaseConverter::toCamelCase(const QString& input)
{
    return convertLineByLine(input, [](const QString& line) {
        QStringList words = splitWords(line);
        if (words.isEmpty()) return QString();
        QString res = words[0].toLower();
        for (int i = 1; i < words.size(); ++i) {
            QString w = words[i].toLower();
            if (!w.isEmpty()) {
                w[0] = w[0].toUpper();
                res.append(w);
            }
        }
        return res;
    });
}

QString CaseConverter::toPascalCase(const QString& input)
{
    return convertLineByLine(input, [](const QString& line) {
        QStringList words = splitWords(line);
        QString res;
        for (const QString& word : words) {
            QString w = word.toLower();
            if (!w.isEmpty()) {
                w[0] = w[0].toUpper();
                res.append(w);
            }
        }
        return res;
    });
}

QString CaseConverter::toSnakeCase(const QString& input)
{
    return convertLineByLine(input, [](const QString& line) {
        QStringList words = splitWords(line);
        QStringList lowered;
        for (const QString& w : words) {
            lowered.append(w.toLower());
        }
        return lowered.join('_');
    });
}

QString CaseConverter::toKebabCase(const QString& input)
{
    return convertLineByLine(input, [](const QString& line) {
        QStringList words = splitWords(line);
        QStringList lowered;
        for (const QString& w : words) {
            lowered.append(w.toLower());
        }
        return lowered.join('-');
    });
}

QString CaseConverter::toConstantCase(const QString& input)
{
    return convertLineByLine(input, [](const QString& line) {
        QStringList words = splitWords(line);
        QStringList uppered;
        for (const QString& w : words) {
            uppered.append(w.toUpper());
        }
        return uppered.join('_');
    });
}

QString CaseConverter::toDotCase(const QString& input)
{
    return convertLineByLine(input, [](const QString& line) {
        QStringList words = splitWords(line);
        QStringList lowered;
        for (const QString& w : words) {
            lowered.append(w.toLower());
        }
        return lowered.join('.');
    });
}

QString CaseConverter::convert(const QString& input, CaseMode mode)
{
    switch (mode) {
    case CaseMode::Uppercase:    return toUppercase(input);
    case CaseMode::Lowercase:    return toLowercase(input);
    case CaseMode::ToggleCase:   return toToggleCase(input);
    case CaseMode::TitleCase:    return toTitleCase(input);
    case CaseMode::SentenceCase: return toSentenceCase(input);
    case CaseMode::CamelCase:    return toCamelCase(input);
    case CaseMode::PascalCase:   return toPascalCase(input);
    case CaseMode::SnakeCase:    return toSnakeCase(input);
    case CaseMode::KebabCase:    return toKebabCase(input);
    case CaseMode::ConstantCase: return toConstantCase(input);
    case CaseMode::DotCase:      return toDotCase(input);
    }
    return input;
}

CaseStats CaseConverter::analyze(const QString& input)
{
    CaseStats stats;
    stats.charCount = static_cast<int>(input.length());
    if (input.isEmpty()) {
        return stats;
    }

    stats.lineCount = static_cast<int>(input.split('\n').size());

    bool inWord = false;
    for (const QChar& c : input) {
        if (!c.isSpace()) {
            stats.charWithoutSpaces++;
        }
        if (c.isUpper()) {
            stats.uppercaseCount++;
        } else if (c.isLower()) {
            stats.lowercaseCount++;
        } else if (c.isDigit()) {
            stats.digitCount++;
        }

        if (c.isLetterOrNumber()) {
            if (!inWord) {
                stats.wordCount++;
                inWord = true;
            }
        } else {
            inWord = false;
        }
    }
    return stats;
}

} // namespace case_converter
