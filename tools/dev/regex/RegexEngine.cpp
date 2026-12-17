#include "RegexEngine.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <algorithm>
#include <utility>

namespace regex_tool {

namespace {
// Expand $0..$99 and \0..\99 capture references in a single pass.
// "$$" produces a literal "$" and "\\" produces a literal "\".
QString expandReplacement(const QRegularExpressionMatch& match, int captureCount, const QString& replacement) {
    QString out;
    out.reserve(replacement.size());
    const auto isAsciiDigit = [](const QChar ch) { return ch >= u'0' && ch <= u'9'; };
    const qsizetype size = replacement.size();
    for (qsizetype i = 0; i < size; ++i) {
        const QChar ch = replacement.at(i);
        if ((ch == u'$' || ch == u'\\') && i + 1 < size) {
            const QChar next = replacement.at(i + 1);
            if (next == ch) {
                out += ch;
                ++i;
                continue;
            }
            if (isAsciiDigit(next)) {
                int group = next.unicode() - u'0';
                qsizetype advance = 1;
                if (next != u'0' && i + 2 < size && isAsciiDigit(replacement.at(i + 2))) {
                    const int twoDigit = group * 10 + (replacement.at(i + 2).unicode() - u'0');
                    if (twoDigit <= captureCount) {
                        group = twoDigit;
                        advance = 2;
                    }
                }
                if (group <= captureCount) {
                    out += match.captured(group);
                }
                i += advance;
                continue;
            }
        }
        out += ch;
    }
    return out;
}

int findCharClassEnd(const QString& pattern, int start)
{
    const int len = static_cast<int>(pattern.length());
    int p = start + 1;
    if (p < len && pattern[p] == '^') {
        ++p;
    }
    if (p < len && pattern[p] == ']') {
        ++p;
    }
    while (p < len) {
        if (pattern[p] == '\\' && p + 1 < len) {
            p += 2;
            continue;
        }
        if (pattern[p] == ']') {
            return p;
        }
        ++p;
    }
    return -1;
}

int findGroupEnd(const QString& pattern, int start)
{
    const int len = static_cast<int>(pattern.length());
    int depth = 1;
    int p = start + 1;
    while (p < len) {
        const QChar ch = pattern[p];
        if (ch == '\\' && p + 1 < len) {
            p += 2;
            continue;
        }
        if (ch == '[') {
            const int clsEnd = findCharClassEnd(pattern, p);
            if (clsEnd != -1) {
                p = clsEnd + 1;
                continue;
            }
            ++p;
            continue;
        }
        if (ch == '(') {
            ++depth;
        } else if (ch == ')') {
            --depth;
            if (depth == 0) {
                return p;
            }
        }
        ++p;
    }
    return -1;
}
} // namespace

RegexResult RegexEngine::test(const QString& pattern,
                              const QString& text,
                              const QString& replacement,
                              bool caseInsensitive,
                              bool multiline,
                              bool dotMatchesAll)
{
    RegexResult result;
    if (pattern.isEmpty()) {
        result.isValid = true;
        result.replacedText = text;
        return result;
    }

    QRegularExpression::PatternOptions options = QRegularExpression::NoPatternOption;
    if (caseInsensitive) {
        options |= QRegularExpression::CaseInsensitiveOption;
    }
    if (multiline) {
        options |= QRegularExpression::MultilineOption;
    }
    if (dotMatchesAll) {
        options |= QRegularExpression::DotMatchesEverythingOption;
    }

    QRegularExpression re(pattern, options);
    if (!re.isValid()) {
        result.isValid = false;
        result.errorString = re.errorString();
        result.errorOffset = re.patternErrorOffset();
        return result;
    }

    constexpr int kMaxMatches = 5000;
    result.isValid = true;
    const int captureCount = re.captureCount();
    QString replaced;
    replaced.reserve(text.size());
    qsizetype lastPos = 0;

    QRegularExpressionMatchIterator it = re.globalMatch(text);
    int idx = 1;
    while (it.hasNext()) {
        if (result.matches.size() >= kMaxMatches) {
            break;
        }
        QRegularExpressionMatch match = it.next();
        const qsizetype start = match.capturedStart(0);
        const qsizetype length = match.capturedLength(0);

        RegexMatch m;
        m.index = idx++;
        m.start = static_cast<int>(start);
        m.length = static_cast<int>(length);
        m.value = match.captured(0);
        for (int g = 1; g <= match.lastCapturedIndex(); ++g) {
            m.groups.append(match.captured(g));
        }
        result.matches.append(m);

        if (start >= lastPos) {
            replaced.append(QStringView(text).mid(lastPos, start - lastPos));
            replaced.append(expandReplacement(match, captureCount, replacement));
            lastPos = start + length;
        }
    }
    result.matchCount = result.matches.size();

    replaced.append(QStringView(text).mid(lastPos));
    result.replacedText = std::move(replaced);

    return result;
}

QString RegexEngine::buildFromBlocks(const QList<RegexBlock>& blocks,
                                     bool startOfLine,
                                     bool endOfLine)
{
    QString pattern;
    if (startOfLine) {
        pattern += "^";
    }

    for (const RegexBlock& b : blocks) {
        QString base;
        switch (b.type) {
        case BlockType::Digits:
            base = "\\d";
            break;
        case BlockType::Letters:
            base = "[a-zA-Z]";
            break;
        case BlockType::Chinese:
            base = "[\\x{4e00}-\\x{9fa5}]";
            break;
        case BlockType::AnyChar:
            base = ".";
            break;
        case BlockType::Whitespace:
            base = "\\s";
            break;
        case BlockType::WordChar:
            base = "\\w";
            break;
        case BlockType::CustomText:
            base = QRegularExpression::escape(b.customText);
            break;
        }

        if (base.isEmpty()) {
            continue;
        }

        QString quant;
        switch (b.quantifier) {
        case QuantifierType::Once:
            quant = "";
            break;
        case QuantifierType::OneOrMore:
            quant = "+";
            break;
        case QuantifierType::ZeroOrMore:
            quant = "*";
            break;
        case QuantifierType::Optional:
            quant = "?";
            break;
        case QuantifierType::ExactCount:
            quant = QString("{%1}").arg(b.minCount);
            break;
        case QuantifierType::RangeCount: {
            const auto [lo, hi] = std::minmax(b.minCount, b.maxCount);
            quant = QString("{%1,%2}").arg(lo).arg(hi);
            break;
        }
        }

        if (b.type == BlockType::CustomText && b.customText.length() > 1 && !quant.isEmpty()) {
            base = "(?:" + base + ")";
        }

        if (b.isGroup) {
            pattern += "(" + base + quant + ")";
        } else {
            pattern += base + quant;
        }
    }

    if (endOfLine) {
        pattern += "$";
    }
    return pattern;
}

QString RegexEngine::buildBetweenDelimiter(const QString& left,
                                           const QString& right,
                                           bool includeDelimiters,
                                           bool greedy)
{
    QString escapedLeft = QRegularExpression::escape(left);
    QString escapedRight = QRegularExpression::escape(right);
    QString quantifier = greedy ? ".*" : ".*?";

    if (includeDelimiters) {
        return escapedLeft + "(" + quantifier + ")" + escapedRight;
    } else {
        return QString("(?<=%1)%2(?=%3)").arg(escapedLeft, quantifier, escapedRight);
    }
}

QString RegexEngine::buildPrefixNumberSuffix(const QString& prefix,
                                             int minDigits,
                                             int maxDigits,
                                             const QString& suffix)
{
    QString escapedPrefix = QRegularExpression::escape(prefix);
    QString escapedSuffix = QRegularExpression::escape(suffix);

    const auto [lo, hi] = std::minmax(minDigits, maxDigits);
    QString digitPart;
    if (lo == hi) {
        digitPart = QString("\\d{%1}").arg(lo);
    } else {
        digitPart = QString("\\d{%1,%2}").arg(lo).arg(hi);
    }

    return escapedPrefix + digitPart + escapedSuffix;
}

QList<RegexExplanationItem> RegexEngine::explain(const QString& pattern)
{
    QList<RegexExplanationItem> items;
    if (pattern.isEmpty()) {
        return items;
    }

    auto addItem = [&items](const QString& tok, const QString& expl) {
        items.append(RegexExplanationItem{tok, expl});
    };

    int i = 0;
    int len = static_cast<int>(pattern.length());

    while (i < len) {
        QChar c = pattern[i];

        // 1. Lookarounds or special groups (?<=...), (?<!...), (?=...), (?!...), (?:...), (?<name>...)
        if (c == '(' && i + 1 < len && pattern[i + 1] == '?') {
            int closePos = findGroupEnd(pattern, i);
            if (closePos != -1) {
                QString groupToken = pattern.mid(i, closePos - i + 1);
                if (groupToken.startsWith("(?<=")) {
                    addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Positive lookbehind: Preceded immediately by \"%1\" (not included in match)").arg(groupToken.mid(4, groupToken.length() - 5)));
                } else if (groupToken.startsWith("(?<!")) {
                    addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Negative lookbehind: Must NOT be preceded by \"%1\"").arg(groupToken.mid(4, groupToken.length() - 5)));
                } else if (groupToken.startsWith("(?=")) {
                    addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Positive lookahead: Followed immediately by \"%1\" (not included in match)").arg(groupToken.mid(3, groupToken.length() - 4)));
                } else if (groupToken.startsWith("(?!")) {
                    addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Negative lookahead: Must NOT be followed by \"%1\"").arg(groupToken.mid(3, groupToken.length() - 4)));
                } else if (groupToken.startsWith("(?:")) {
                    addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Non-capturing group: Groups \"%1\" as a unit without capturing group index").arg(groupToken.mid(3, groupToken.length() - 4)));
                } else if (groupToken.startsWith("(?P<") || (groupToken.startsWith("(?<") && !groupToken.startsWith("(?<="))) {
                    int nameEnd = groupToken.indexOf('>');
                    if (nameEnd != -1) {
                        int startName = groupToken.startsWith("(?P<") ? 4 : 3;
                        QString groupName = groupToken.mid(startName, nameEnd - startName);
                        addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Named capture group \"%1\": Captures matched text into group named \"%1\"").arg(groupName));
                    } else {
                        addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Named capture group"));
                    }
                } else {
                    addItem(groupToken, QCoreApplication::translate("regex_tool::RegexEngine", "Special pattern group"));
                }
                i = closePos + 1;
                continue;
            }
        }

        // 2. Character class [...]
        if (c == '[') {
            int closeBracket = findCharClassEnd(pattern, i);
            if (closeBracket != -1) {
                QString classToken = pattern.mid(i, closeBracket - i + 1);
                if (classToken.startsWith("[^")) {
                    addItem(classToken, QCoreApplication::translate("regex_tool::RegexEngine", "Negated character class: Matches any single character NOT in \"%1\"").arg(classToken.mid(2, classToken.length() - 3)));
                } else if (classToken == "[a-zA-Z]") {
                    addItem(classToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any single uppercase or lowercase English letter (a-z, A-Z)"));
                } else if (classToken == "[0-9]") {
                    addItem(classToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any single decimal digit (0-9)"));
                } else if (classToken.contains("4e00")) {
                    addItem(classToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any single common Chinese CJK ideograph"));
                } else {
                    addItem(classToken, QCoreApplication::translate("regex_tool::RegexEngine", "Character class: Matches any single character in \"%1\"").arg(classToken.mid(1, classToken.length() - 2)));
                }
                i = closeBracket + 1;
                continue;
            }
        }

        // 3. Quantifier braces {m,n} or {n}
        if (c == '{') {
            int closeBrace = pattern.indexOf('}', i);
            if (closeBrace != -1) {
                QString qToken = pattern.mid(i, closeBrace - i + 1);
                QString inner = qToken.mid(1, qToken.length() - 2);
                bool nonGreedy = (closeBrace + 1 < len && pattern[closeBrace + 1] == '?');
                if (nonGreedy) {
                    qToken += "?";
                }

                QString nonGreedyNote = nonGreedy ? QCoreApplication::translate("regex_tool::RegexEngine", " (lazy / non-greedy: matches as few as possible)") : "";
                if (inner.contains(',')) {
                    QStringList parts = inner.split(',');
                    addItem(qToken, QCoreApplication::translate("regex_tool::RegexEngine", "Quantifier: Repeat %1 to %2 times%3").arg(parts[0], parts[1].isEmpty() ? QCoreApplication::translate("regex_tool::RegexEngine", "unlimited") : parts[1], nonGreedyNote).trimmed());
                } else {
                    addItem(qToken, QCoreApplication::translate("regex_tool::RegexEngine", "Quantifier: Repeat exactly %1 times%2").arg(inner, nonGreedyNote).trimmed());
                }
                i = closeBrace + 1 + (nonGreedy ? 1 : 0);
                continue;
            }
        }

        // 4. Escape sequences
        if (c == '\\' && i + 1 < len) {
            QChar next = pattern[i + 1];
            QString escToken = pattern.mid(i, 2);

            // \x{4e00} unicode
            if (next == 'x' && i + 2 < len && pattern[i + 2] == '{') {
                int hexEnd = pattern.indexOf('}', i + 2);
                if (hexEnd != -1) {
                    QString hexToken = pattern.mid(i, hexEnd - i + 1);
                    QString hexVal = pattern.mid(i + 3, hexEnd - (i + 3));
                    addItem(hexToken, QCoreApplication::translate("regex_tool::RegexEngine", "Unicode code point: Matches character with hex code U+%1").arg(hexVal.toUpper()));
                    i = hexEnd + 1;
                    continue;
                }
            }

            switch (next.toLatin1()) {
            case 'd': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any single decimal digit (0-9)")); break;
            case 'D': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any single non-digit character")); break;
            case 'w': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any word character (alphanumeric and underscore)")); break;
            case 'W': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any non-word character")); break;
            case 's': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any whitespace character (space, tab, newline)")); break;
            case 'S': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches any non-whitespace character")); break;
            case 'b': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches word boundary (position between word and non-word characters)")); break;
            case 'B': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches non-word boundary")); break;
            case 'n': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches line feed character (LF)")); break;
            case 'r': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches carriage return character (CR)")); break;
            case 't': addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Matches horizontal tab character (Tab)")); break;
            default:
                addItem(escToken, QCoreApplication::translate("regex_tool::RegexEngine", "Escaped literal: Matches character \"%1\"").arg(next));
                break;
            }
            i += 2;
            continue;
        }

        // 5. Anchors and single meta-characters
        if (c == '^') {
            addItem("^", QCoreApplication::translate("regex_tool::RegexEngine", "Line start assertion: Matches beginning of string or line"));
        } else if (c == '$') {
            addItem("$", QCoreApplication::translate("regex_tool::RegexEngine", "Line end assertion: Matches end of string or line"));
        } else if (c == '.') {
            addItem(".", QCoreApplication::translate("regex_tool::RegexEngine", "Matches any single character except newline (matches all in dotAll mode)"));
        } else if (c == '+') {
            if (i + 1 < len && pattern[i + 1] == '?') {
                addItem("+?", QCoreApplication::translate("regex_tool::RegexEngine", "Lazy quantifier: Matches 1 or more times (as few as possible)"));
                i += 2;
                continue;
            }
            addItem("+", QCoreApplication::translate("regex_tool::RegexEngine", "Greedy quantifier: Matches 1 or more times (as many as possible)"));
        } else if (c == '*') {
            if (i + 1 < len && pattern[i + 1] == '?') {
                addItem("*?", QCoreApplication::translate("regex_tool::RegexEngine", "Lazy quantifier: Matches 0 or more times (as few as possible)"));
                i += 2;
                continue;
            }
            addItem("*", QCoreApplication::translate("regex_tool::RegexEngine", "Greedy quantifier: Matches 0 or more times (as many as possible)"));
        } else if (c == '?') {
            addItem("?", QCoreApplication::translate("regex_tool::RegexEngine", "Optional quantifier: Preceding element appears 0 or 1 time"));
        } else if (c == '|') {
            addItem("|", QCoreApplication::translate("regex_tool::RegexEngine", "Alternation branch: Matches sub-pattern on left OR right"));
        } else if (c == '(') {
            addItem("(", QCoreApplication::translate("regex_tool::RegexEngine", "Start capturing group: Extracts enclosed sub-pattern as a group"));
        } else if (c == ')') {
            addItem(")", QCoreApplication::translate("regex_tool::RegexEngine", "End capturing group"));
        } else {
            // Literal sequence
            const int literalStart = i++;
            while (i < len && !QString("^$.*+?|()[]{}\\").contains(pattern[i])) {
                i++;
            }
            QString lit = pattern.mid(literalStart, i - literalStart);
            addItem(lit, QCoreApplication::translate("regex_tool::RegexEngine", "Literal text: Matches \"%1\"").arg(lit));
            continue;
        }
        i++;
    }

    return items;
}

QList<RegexTemplate> RegexEngine::getBuiltinTemplates()
{
    return {
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "China Mobile Phone Number"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Validation"),
            "1[3-9]\\d{9}",
            QCoreApplication::translate("regex_tool::RegexEngine", "Matches 11-digit China mainland mobile numbers (starts with 1, second digit 3-9)"),
            "13800138000, 19912345678"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "Email Address"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Validation"),
            "[a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\\.[a-zA-Z]{2,}",
            QCoreApplication::translate("regex_tool::RegexEngine", "Standard email address format matching"),
            "user@example.com, test.name+tag@sub.domain.org"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "IPv4 Address"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Network"),
            "(?:25[0-5]|2[0-4]\\d|[01]?\\d\\d?)(?:\\.(?:25[0-5]|2[0-4]\\d|[01]?\\d\\d?)){3}",
            QCoreApplication::translate("regex_tool::RegexEngine", "Strict dotted-decimal IPv4 address (0.0.0.0 ~ 255.255.255.255)"),
            "192.168.1.1, 10.0.0.254"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "URL Web Address"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Network"),
            "https?://[^\\s/$.?#].[^\\s]*",
            QCoreApplication::translate("regex_tool::RegexEngine", "Matches URLs starting with http:// or https://"),
            "https://github.com/vusiif/toolbox?query=1"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "China National ID Card"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Validation"),
            "\\d{17}[\\dXx]",
            QCoreApplication::translate("regex_tool::RegexEngine", "Matches 18-digit China 2nd-gen national resident ID card"),
            "11010119900307239X"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "Standard Date (YYYY-MM-DD)"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Text & Data"),
            "\\d{4}-(?:0[1-9]|1[0-2])-(?:0[1-9]|[12]\\d|3[01])",
            QCoreApplication::translate("regex_tool::RegexEngine", "Matches ISO standard YYYY-MM-DD date"),
            "2026-11-22, 1998-05-18"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "Hex Color Code (#HEX)"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Design & Web"),
            "#(?:[0-9a-fA-F]{3}){1,2}\\b",
            QCoreApplication::translate("regex_tool::RegexEngine", "Matches 3-digit or 6-digit hex web color values"),
            "#FFF, #3498db, #E74C3C"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "Consecutive Chinese Characters"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Text & Data"),
            "[\\x{4e00}-\\x{9fa5}]+",
            QCoreApplication::translate("regex_tool::RegexEngine", "Matches a continuous sequence of Chinese CJK characters"),
            "你好世界，很高兴认识你！"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "Content Inside Parentheses"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Text & Data"),
            "(?<=[(（]).*?(?=[)）])",
            QCoreApplication::translate("regex_tool::RegexEngine", "Extracts text inside ASCII or full-width parentheses without the brackets"),
            "func(arg1, arg2) -> arg1, arg2"
        },
        {
            QCoreApplication::translate("regex_tool::RegexEngine", "Integer or Float Number"),
            QCoreApplication::translate("regex_tool::RegexEngine", "Math & Number"),
            "[+-]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][+-]?\\d+)?",
            QCoreApplication::translate("regex_tool::RegexEngine", "Supports signed integers, decimals, and scientific notation floats"),
            "-3.14159, +42, 6.022e23"
        }
    };
}

} // namespace regex_tool
