#include "CaseConverter.h"
#include <QRegularExpression>
#include <functional>

namespace case_converter {

namespace {

qsizetype codePointLength(const QString& s, qsizetype index)
{
    if (index + 1 < s.size() && s[index].isHighSurrogate() && s[index + 1].isLowSurrogate()) {
        return 2;
    }
    return 1;
}

char32_t codePointAt(const QString& s, qsizetype index, qsizetype& len)
{
    len = codePointLength(s, index);
    if (len == 2) {
        return QChar::surrogateToUcs4(s[index], s[index + 1]);
    }
    return s[index].unicode();
}

QString capitalizeWord(const QString& word)
{
    const QString lower = word.toLower();
    if (lower.isEmpty()) {
        return lower;
    }
    const qsizetype firstLen = codePointLength(lower, 0);
    return lower.left(firstLen).toUpper() + lower.mid(firstLen);
}

} // namespace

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
    for (qsizetype i = 0; i < input.size(); ) {
        qsizetype len = 1;
        const char32_t cp = codePointAt(input, i, len);
        const QString ch = input.mid(i, len);
        if (QChar::isUpper(cp)) {
            result.append(ch.toLower());
        } else if (QChar::isLower(cp)) {
            result.append(ch.toUpper());
        } else {
            result.append(ch);
        }
        i += len;
    }
    return result;
}

QString CaseConverter::toTitleCase(const QString& input)
{
    QString result;
    result.reserve(input.size());
    bool atWordStart = true;

    for (qsizetype i = 0; i < input.size(); ) {
        qsizetype len = 1;
        const char32_t cp = codePointAt(input, i, len);
        const QString ch = input.mid(i, len);
        if (QChar::isLetter(cp)) {
            if (atWordStart) {
                result.append(ch.toUpper());
                atWordStart = false;
            } else {
                result.append(ch.toLower());
            }
        } else {
            result.append(ch);
            if (!QChar::isDigit(cp)) {
                atWordStart = true;
            }
        }
        i += len;
    }
    return result;
}

QString CaseConverter::toSentenceCase(const QString& input)
{
    QString result;
    result.reserve(input.size());
    bool newSentence = true;

    for (qsizetype i = 0; i < input.size(); ) {
        qsizetype len = 1;
        const char32_t cp = codePointAt(input, i, len);
        const QString ch = input.mid(i, len);
        if (QChar::isLetter(cp)) {
            if (newSentence) {
                result.append(ch.toUpper());
                newSentence = false;
            } else {
                result.append(ch.toLower());
            }
        } else {
            result.append(ch);
            if (cp == '.' || cp == '!' || cp == '?' || cp == '\n') {
                newSentence = true;
            }
        }
        i += len;
    }
    return result;
}

QStringList CaseConverter::splitWords(const QString& input)
{
    QStringList words;
    QString current;
    char32_t prevCp = 0;

    for (qsizetype i = 0; i < input.size(); ) {
        qsizetype len = 1;
        const char32_t cp = codePointAt(input, i, len);
        if (QChar::isSpace(cp) || cp == '_' || cp == '-' || cp == '.' || cp == '/' || cp == '\\' || cp == ':') {
            if (!current.isEmpty()) {
                words.append(current);
                current.clear();
            }
        } else if (QChar::isUpper(cp)) {
            bool isBoundary = false;
            if (!current.isEmpty()) {
                if (QChar::isLower(prevCp) || QChar::isDigit(prevCp)) {
                    isBoundary = true;
                } else if (QChar::isUpper(prevCp) && i + len < input.size()) {
                    qsizetype nextLen = 1;
                    const char32_t nextCp = codePointAt(input, i + len, nextLen);
                    if (QChar::isLower(nextCp)) {
                        isBoundary = true;
                    }
                }
            }
            if (isBoundary) {
                words.append(current);
                current.clear();
            }
            current.append(QStringView(input).mid(i, len));
            prevCp = cp;
        } else {
            current.append(QStringView(input).mid(i, len));
            prevCp = cp;
        }
        i += len;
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
            const QString w = capitalizeWord(words[i]);
            if (!w.isEmpty()) {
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
            const QString w = capitalizeWord(word);
            if (!w.isEmpty()) {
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

    stats.lineCount = 1 + static_cast<int>(input.count('\n'));

    bool inWord = false;
    for (qsizetype i = 0; i < input.size(); ) {
        qsizetype len = 1;
        const char32_t cp = codePointAt(input, i, len);
        if (!QChar::isSpace(cp)) {
            stats.charWithoutSpaces += static_cast<int>(len);
        }
        if (QChar::isUpper(cp)) {
            stats.uppercaseCount++;
        } else if (QChar::isLower(cp)) {
            stats.lowercaseCount++;
        } else if (QChar::isDigit(cp)) {
            stats.digitCount++;
        }

        if (QChar::isLetterOrNumber(cp)) {
            if (!inWord) {
                stats.wordCount++;
                inWord = true;
            }
        } else {
            inWord = false;
        }
        i += len;
    }
    return stats;
}

} // namespace case_converter
