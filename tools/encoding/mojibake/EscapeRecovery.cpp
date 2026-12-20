#include "EscapeRecovery.h"
#include <QStringView>
#include <algorithm>
#include <array>
#include <string_view>
namespace mojibake {
namespace {
struct NamedEntity {
    std::string_view name;
    char32_t codePoint;
    bool syntax;
};
constexpr std::array<NamedEntity, 34> NamedEntities{{
    {"amp", U'&', true},      {"lt", U'<', true},       {"gt", U'>', true},
    {"quot", U'"', true},     {"apos", U'\'', true},    {"nbsp", 0x00A0, false},
    {"copy", 0x00A9, false},  {"reg", 0x00AE, false},   {"trade", 0x2122, false},
    {"mdash", 0x2014, false}, {"ndash", 0x2013, false}, {"hellip", 0x2026, false},
    {"ldquo", 0x201C, false}, {"rdquo", 0x201D, false}, {"lsquo", 0x2018, false},
    {"rsquo", 0x2019, false}, {"laquo", 0x00AB, false}, {"raquo", 0x00BB, false},
    {"bull", 0x2022, false},  {"middot", 0x00B7, false},{"times", 0x00D7, false},
    {"divide", 0x00F7, false},{"plusmn", 0x00B1, false},{"deg", 0x00B0, false},
    {"euro", 0x20AC, false},  {"pound", 0x00A3, false}, {"yen", 0x00A5, false},
    {"cent", 0x00A2, false},  {"sect", 0x00A7, false},  {"para", 0x00B6, false},
    {"larr", 0x2190, false},  {"rarr", 0x2192, false},  {"uarr", 0x2191, false},
    {"darr", 0x2193, false},
}};
constexpr std::array<std::string_view, 36> CommonHtmlTags{
    "html", "head", "body", "div", "span", "p", "a", "br", "hr", "img",
    "ul", "ol", "li", "table", "tr", "td", "th", "thead", "tbody", "script",
    "style", "meta", "link", "title", "h1", "h2", "h3", "h4", "h5", "h6",
    "form", "input", "button", "section", "article", "pre",
};

bool isAsciiAlpha(const char16_t c) {
    return (c >= u'a' && c <= u'z') || (c >= u'A' && c <= u'Z');
}
bool isAsciiAlnum(const char16_t c) {
    return isAsciiAlpha(c) || (c >= u'0' && c <= u'9');
}
int hexValue(const char16_t c) {
    if (c >= u'0' && c <= u'9') return c - u'0';
    if (c >= u'a' && c <= u'f') return 10 + (c - u'a');
    if (c >= u'A' && c <= u'F') return 10 + (c - u'A');
    return -1;
}
bool isValidDecodedCodePoint(const char32_t cp) {
    return cp > 0 && cp <= 0x10FFFFu && !(cp >= 0xD800u && cp <= 0xDFFFu);
}
bool isTextualNonAscii(const char32_t cp) {
    return (cp >= 0x0100u && cp <= 0x1FFFu) || (cp >= 0x2E80u && cp <= 0xD7AFu) ||
           (cp >= 0xF900u && cp <= 0xFAFFu) || (cp >= 0xFF00u && cp <= 0xFFEFu) || cp >= 0x20000u;
}
void appendCodePoint(QString& out, const char32_t cp) {
    if (cp <= 0xFFFFu) {
        out.append(QChar(static_cast<char16_t>(cp)));
    } else {
        out.append(QChar(QChar::highSurrogate(cp)));
        out.append(QChar(QChar::lowSurrogate(cp)));
    }
}
bool isSyntaxChar(const char32_t cp) {
    return cp == U'&' || cp == U'<' || cp == U'>' || cp == U'"' || cp == U'\'';
}

bool looksLikeHtmlMarkup(const QString& text) {
    const qsizetype n = text.size();
    if (!text.contains(u'<') || !text.contains(u'>')) return false;
    const qsizetype limit = std::min<qsizetype>(n, 65536);
    int inspected = 0;
    for (qsizetype i = 0; i < limit && inspected < 256; ++i) {
        if (text[i] != u'<') continue;
        ++inspected;
        if (i + 3 < n && text[i + 1] == u'!' && text[i + 2] == u'-' && text[i + 3] == u'-') return true;
        if (i + 9 <= n && QStringView(text).mid(i, 9).compare(QStringView(u"<!DOCTYPE"), Qt::CaseInsensitive) == 0)
            return true;
        if (i + 3 < n && text[i + 1] == u'/') {
            qsizetype j = i + 2;
            while (j < n && j - (i + 2) < 16 && isAsciiAlnum(text[j].unicode())) ++j;
            if (j > i + 2 && isAsciiAlpha(text[i + 2].unicode())) {
                while (j < n && text[j].isSpace()) ++j;
                if (j < n && text[j] == u'>') return true;
            }
            continue;
        }
        if (i + 2 < n && isAsciiAlpha(text[i + 1].unicode())) {
            char nameBuf[16];
            qsizetype len = 0;
            qsizetype j = i + 1;
            while (j < n && len < 15 && isAsciiAlnum(text[j].unicode())) {
                const char16_t ch = text[j].unicode();
                nameBuf[len++] = static_cast<char>((ch >= u'A' && ch <= u'Z') ? (ch + 32) : ch);
                ++j;
            }
            if (j < n && (text[j] == u'>' || text[j] == u'/' || text[j].isSpace())) {
                const std::string_view tag(nameBuf, static_cast<size_t>(len));
                if (std::ranges::find(CommonHtmlTags, tag) != CommonHtmlTags.end()) {
                    const qsizetype close = text.indexOf(u'>', j);
                    if (close > j && close - i <= 256) return true;
                }
            }
        }
    }
    return false;
}

bool looksLikeJsonContainer(const QString& text) {
    qsizetype start = 0;
    qsizetype end = text.size();
    while (start < end && text[start].isSpace()) ++start;
    while (end > start && text[end - 1].isSpace()) --end;
    if (end - start < 2) return false;
    const QChar first = text[start];
    const QChar last = text[end - 1];
    if (first == u'{' && last == u'}') {
        const QStringView body(text.constData() + start, end - start);
        return body.contains(u'"') && body.contains(u':');
    }
    if (first == u'[' && last == u']') {
        const QStringView body(text.constData() + start, end - start);
        return body.contains(u'"');
    }
    return false;
}

struct ParsedEntity {
    char32_t codePoint = 0;
    qsizetype endPos = 0;  // Index immediately after ';'
    bool numeric = false;
    bool syntax = false;
};

// Parses an entity body starting right after '&' (at index bodyPos), ending at ';'.
std::optional<ParsedEntity> parseEntityBody(const QString& text, const qsizetype bodyPos) {
    const qsizetype n = text.size();
    if (bodyPos >= n) return {};
    if (text[bodyPos] == u'#') {
        qsizetype j = bodyPos + 1;
        if (j >= n) return {};
        bool hex = false;
        if (text[j] == u'x' || text[j] == u'X') {
            hex = true;
            ++j;
        }
        const qsizetype digitsStart = j;
        char32_t val = 0;
        const int maxDigits = hex ? 6 : 7;
        while (j < n && text[j] != u';') {
            if (j - digitsStart >= maxDigits) return {};
            const char16_t ch = text[j].unicode();
            if (hex) {
                const int d = hexValue(ch);
                if (d < 0) return {};
                val = (val << 4) | static_cast<char32_t>(d);
            } else {
                if (ch < u'0' || ch > u'9') return {};
                val = val * 10u + static_cast<char32_t>(ch - u'0');
            }
            if (val > 0x10FFFFu) return {};
            ++j;
        }
        if (j >= n || text[j] != u';' || j == digitsStart || !isValidDecodedCodePoint(val)) return {};
        return ParsedEntity{.codePoint = val, .endPos = j + 1, .numeric = true, .syntax = isSyntaxChar(val)};
    }
    char nameBuf[10];
    qsizetype len = 0;
    qsizetype j = bodyPos;
    while (j < n && text[j] != u';') {
        if (len >= 8 || !isAsciiAlpha(text[j].unicode())) return {};
        nameBuf[len++] = static_cast<char>(text[j].unicode());
        ++j;
    }
    if (j >= n || text[j] != u';' || len < 2) return {};
    const std::string_view name(nameBuf, static_cast<size_t>(len));
    for (const auto& entry : NamedEntities) {
        if (entry.name == name) {
            return ParsedEntity{.codePoint = entry.codePoint, .endPos = j + 1, .numeric = false, .syntax = entry.syntax};
        }
    }
    return {};
}

std::optional<ParsedEntity> parseEntityAt(const QString& text, const qsizetype ampPos) {
    if (ampPos >= text.size() || text[ampPos] != u'&') return {};
    return parseEntityBody(text, ampPos + 1);
}

// Checks whether text at ampPos starts with "&amp;" immediately followed by a valid entity body.
std::optional<ParsedEntity> parseDoubleEntityAt(const QString& text, const qsizetype ampPos) {
    if (ampPos + 6 >= text.size()) return {};
    if (QStringView(text).mid(ampPos, 5) != QStringView(u"&amp;")) return {};
    return parseEntityBody(text, ampPos + 5);
}

struct HtmlScanStats {
    int doubleNumeric = 0;
    int doubleOther = 0;
    int numericNonAscii = 0;
    int numericTextual = 0;
    bool htmlMarkup = false;
    int anomalyCount = 0;
};

HtmlScanStats scanHtml(const QString& text) {
    HtmlScanStats stats;
    if (!text.contains(u'&')) return stats;
    stats.htmlMarkup = looksLikeHtmlMarkup(text);
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n; ++i) {
        if (text[i] != u'&') continue;
        if (const auto dbl = parseDoubleEntityAt(text, i)) {
            if (dbl->numeric && dbl->codePoint >= 0x80u) ++stats.doubleNumeric;
            else ++stats.doubleOther;
            i = dbl->endPos - 1;
            continue;
        }
        if (const auto ent = parseEntityAt(text, i)) {
            if (ent->numeric && ent->codePoint >= 0x80u) {
                ++stats.numericNonAscii;
                if (isTextualNonAscii(ent->codePoint)) ++stats.numericTextual;
            }
            i = ent->endPos - 1;
        }
    }
    if (stats.doubleNumeric >= 1) {
        stats.anomalyCount = 4 * stats.doubleNumeric + 3 * stats.doubleOther + 2 * stats.numericNonAscii;
    } else if (!stats.htmlMarkup && stats.doubleOther >= 2) {
        stats.anomalyCount = 3 * stats.doubleOther + 2 * stats.numericNonAscii;
    } else if (!stats.htmlMarkup && (stats.numericNonAscii >= 2 || (stats.numericNonAscii == 1 && n <= 16))) {
        stats.anomalyCount = 2 * stats.numericNonAscii;
    } else if (stats.htmlMarkup && stats.numericNonAscii >= 4 && stats.numericTextual >= 3) {
        stats.anomalyCount = 2 * stats.numericNonAscii;
    }
    return stats;
}

bool parseHex4(const QString& text, const qsizetype pos, char16_t& out) {
    if (pos + 4 > text.size()) return false;
    char16_t v = 0;
    for (int k = 0; k < 4; ++k) {
        const int d = hexValue(text[pos + k].unicode());
        if (d < 0) return false;
        v = static_cast<char16_t>((v << 4) | d);
    }
    out = v;
    return true;
}

struct JsonScanStats {
    int nonAsciiEscapes = 0;
    int textualEscapes = 0;
    bool jsonContainer = false;
    int anomalyCount = 0;
};

JsonScanStats scanJson(const QString& text) {
    JsonScanStats stats;
    if (!text.contains(QStringView(u"\\u"))) return stats;
    stats.jsonContainer = looksLikeJsonContainer(text);
    const qsizetype n = text.size();
    for (qsizetype i = 0; i + 1 < n; ++i) {
        if (text[i] != u'\\') continue;
        const QChar next = text[i + 1];
        if (next == u'\\') {
            ++i;  // Skip escaped backslash so "\\u4f60" is not treated as a Unicode escape.
            continue;
        }
        if (next != u'u') continue;
        char16_t u1 = 0;
        if (!parseHex4(text, i + 2, u1)) continue;
        if (QChar::isHighSurrogate(u1)) {
            char16_t u2 = 0;
            if (i + 11 < n && text[i + 6] == u'\\' && text[i + 7] == u'u' &&
                parseHex4(text, i + 8, u2) && QChar::isLowSurrogate(u2)) {
                ++stats.nonAsciiEscapes;
                ++stats.textualEscapes;
                i += 11;
            }
            continue;
        }
        if (QChar::isLowSurrogate(u1)) continue;
        if (u1 >= 0x0080u) {
            ++stats.nonAsciiEscapes;
            if (u1 >= 0x0100u) ++stats.textualEscapes;
            i += 5;
        }
    }
    if (!stats.jsonContainer) {
        if (stats.nonAsciiEscapes >= 2 || (stats.nonAsciiEscapes == 1 && n <= 16))
            stats.anomalyCount = 2 * stats.nonAsciiEscapes;
    } else if (stats.nonAsciiEscapes >= 3 && stats.textualEscapes >= 2) {
        stats.anomalyCount = 2 * stats.nonAsciiEscapes;
    }
    return stats;
}

bool verifyHtmlEscapeInverse(const QString& original, const QString& decoded) {
    const bool escapeQuot = original.contains(QStringView(u"&quot;"));
    QStringView aposReplacement;
    if (original.contains(QStringView(u"&#x27;"))) aposReplacement = u"&#x27;";
    else if (original.contains(QStringView(u"&#X27;"))) aposReplacement = u"&#X27;";
    else if (original.contains(QStringView(u"&#39;"))) aposReplacement = u"&#39;";
    else if (original.contains(QStringView(u"&apos;"))) aposReplacement = u"&apos;";

    QString reEscaped;
    reEscaped.reserve(original.size());
    for (const QChar ch : decoded) {
        switch (ch.unicode()) {
        case u'&': reEscaped += u"&amp;"; break;
        case u'<': reEscaped += u"&lt;"; break;
        case u'>': reEscaped += u"&gt;"; break;
        case u'"':
            if (escapeQuot) reEscaped += u"&quot;";
            else reEscaped += ch;
            break;
        case u'\'':
            if (!aposReplacement.isEmpty()) reEscaped += aposReplacement;
            else reEscaped += ch;
            break;
        default: reEscaped += ch; break;
        }
    }
    return reEscaped == original;
}

bool verifyHtmlNumericInverse(const QString& original, const QString& decoded) {
    // Only exact when the original carried no literal non-ASCII characters.
    for (const QChar ch : original) {
        if (ch.unicode() >= 0x80u) return false;
    }
    // Detect numeric entity formatting style from the first non-ASCII numeric entity in original.
    bool foundStyle = false;
    bool isHex = false;
    bool upperX = false;
    bool upperHex = true;
    int minHexWidth = 1;
    for (qsizetype i = 0; i < original.size(); ++i) {
        if (original[i] != u'&') continue;
        const auto ent = parseEntityAt(original, i);
        if (ent && ent->numeric && ent->codePoint >= 0x80u) {
            foundStyle = true;
            if (original[i + 2] == u'x' || original[i + 2] == u'X') {
                isHex = true;
                upperX = (original[i + 2] == u'X');
                const QStringView digits(original.constData() + i + 3, ent->endPos - 1 - (i + 3));
                if (digits.size() >= 4 && digits[0] == u'0') minHexWidth = 4;
                for (const QChar d : digits) {
                    if (d >= u'a' && d <= u'f') { upperHex = false; break; }
                    if (d >= u'A' && d <= u'F') { upperHex = true; break; }
                }
            }
            break;
        }
    }
    if (!foundStyle) return false;

    QString reEncoded;
    reEncoded.reserve(original.size());
    for (qsizetype i = 0; i < decoded.size(); ++i) {
        char32_t cp = decoded[i].unicode();
        if (QChar::isHighSurrogate(cp) && i + 1 < decoded.size() && decoded[i + 1].isLowSurrogate()) {
            cp = QChar::surrogateToUcs4(static_cast<char16_t>(cp), decoded[++i].unicode());
        }
        if (cp < 0x80u) {
            reEncoded.append(QChar(static_cast<char16_t>(cp)));
        } else if (isHex) {
            QString hex = QString::number(cp, 16);
            if (upperHex) hex = hex.toUpper();
            while (hex.size() < minHexWidth) hex.prepend(u'0');
            reEncoded += upperX ? u"&#X" : u"&#x";
            reEncoded += hex;
            reEncoded += u';';
        } else {
            reEncoded += u"&#";
            reEncoded += QString::number(cp, 10);
            reEncoded += u';';
        }
    }
    return reEncoded == original;
}

std::optional<EscapeDecodeResult> decodeHtml(const QString& text) {
    const auto stats = scanHtml(text);
    if (stats.anomalyCount <= 0) return {};

    QString out;
    out.reserve(text.size());
    const qsizetype n = text.size();
    int decodedCount = 0;

    for (qsizetype i = 0; i < n; ++i) {
        if (text[i] != u'&') {
            out.append(text[i]);
            continue;
        }
        if (stats.htmlMarkup) {
            // Preserve HTML markup syntax entities (&lt;, &gt;, &amp;, &quot;, &apos;)
            // unless &amp; is explicitly double-escaping another entity.
            if (parseDoubleEntityAt(text, i)) {
                out.append(u'&');
                i += 4;
                ++decodedCount;
                continue;
            }
            if (const auto ent = parseEntityAt(text, i); ent && !ent->syntax && ent->codePoint >= 0x80u) {
                appendCodePoint(out, ent->codePoint);
                i = ent->endPos - 1;
                ++decodedCount;
                continue;
            }
            out.append(text[i]);
            continue;
        }
        if (const auto ent = parseEntityAt(text, i)) {
            appendCodePoint(out, ent->codePoint);
            i = ent->endPos - 1;
            ++decodedCount;
            continue;
        }
        out.append(text[i]);
    }
    if (decodedCount == 0 || out == text) return {};
    const bool reversible = verifyHtmlEscapeInverse(text, out) || verifyHtmlNumericInverse(text, out);
    return EscapeDecodeResult{.text = std::move(out), .reversible = reversible};
}

bool isStrictJsonStringBody(const QString& text) {
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n; ++i) {
        const char16_t ch = text[i].unicode();
        if (ch < 0x20u || ch == u'"') return false;
        if (ch != u'\\') continue;
        if (i + 1 >= n) return false;
        const char16_t esc = text[i + 1].unicode();
        switch (esc) {
        case u'"': case u'\\': case u'/': case u'b':
        case u'f': case u'n': case u'r': case u't':
            ++i;
            break;
        case u'u': {
            char16_t u1 = 0;
            if (!parseHex4(text, i + 2, u1)) return false;
            if (QChar::isHighSurrogate(u1)) {
                char16_t u2 = 0;
                if (i + 11 >= n || text[i + 6] != u'\\' || text[i + 7] != u'u' ||
                    !parseHex4(text, i + 8, u2) || !QChar::isLowSurrogate(u2))
                    return false;
                i += 11;
            } else if (QChar::isLowSurrogate(u1)) {
                return false;
            } else {
                i += 5;
            }
            break;
        }
        default:
            return false;
        }
    }
    return true;
}

void appendHex4(QString& out, const char16_t v, const bool upperHex) {
    static constexpr char16_t Lower[] = u"0123456789abcdef";
    static constexpr char16_t Upper[] = u"0123456789ABCDEF";
    const char16_t* digits = upperHex ? Upper : Lower;
    out.append(u'\\');
    out.append(u'u');
    out.append(QChar(digits[(v >> 12) & 0xF]));
    out.append(QChar(digits[(v >> 8) & 0xF]));
    out.append(QChar(digits[(v >> 4) & 0xF]));
    out.append(QChar(digits[v & 0xF]));
}

bool detectJsonUpperHex(const QString& text) {
    for (qsizetype i = 0; i + 5 < text.size(); ++i) {
        if (text[i] == u'\\' && text[i + 1] == u'\\') { ++i; continue; }
        if (text[i] == u'\\' && text[i + 1] == u'u') {
            for (int k = 0; k < 4; ++k) {
                const char16_t ch = text[i + 2 + k].unicode();
                if (ch >= u'a' && ch <= u'f') return false;
                if (ch >= u'A' && ch <= u'F') return true;
            }
        }
    }
    return false;
}

bool verifyJsonInverse(const QString& original, const QString& decoded, const bool fullStringBody) {
    const bool upperHex = detectJsonUpperHex(original);
    if (fullStringBody) {
        const bool escapeSlash = original.contains(QStringView(u"\\/"));
        QString reEncoded;
        reEncoded.reserve(original.size());
        for (const QChar ch : decoded) {
            switch (const char16_t u = ch.unicode()) {
            case u'"': reEncoded += u"\\\""; break;
            case u'\\': reEncoded += u"\\\\"; break;
            case u'/': reEncoded += escapeSlash ? u"\\/" : u"/"; break;
            case u'\b': reEncoded += u"\\b"; break;
            case u'\f': reEncoded += u"\\f"; break;
            case u'\n': reEncoded += u"\\n"; break;
            case u'\r': reEncoded += u"\\r"; break;
            case u'\t': reEncoded += u"\\t"; break;
            default:
                if (u < 0x20u || u >= 0x80u) appendHex4(reEncoded, u, upperHex);
                else reEncoded.append(ch);
                break;
            }
        }
        return reEncoded == original;
    }
    for (const QChar ch : original) {
        if (ch.unicode() >= 0x80u) return false;
    }
    QString reEncoded;
    reEncoded.reserve(original.size());
    for (const QChar ch : decoded) {
        if (ch.unicode() >= 0x80u) appendHex4(reEncoded, ch.unicode(), upperHex);
        else reEncoded.append(ch);
    }
    return reEncoded == original;
}

std::optional<EscapeDecodeResult> decodeJson(const QString& text) {
    const auto stats = scanJson(text);
    if (stats.anomalyCount <= 0) return {};

    const bool fullStringBody = !stats.jsonContainer && isStrictJsonStringBody(text);
    QString out;
    out.reserve(text.size());
    const qsizetype n = text.size();

    if (fullStringBody) {
        for (qsizetype i = 0; i < n; ++i) {
            if (text[i] != u'\\') { out.append(text[i]); continue; }
            switch (text[i + 1].unicode()) {
            case u'"': out.append(u'"'); ++i; break;
            case u'\\': out.append(u'\\'); ++i; break;
            case u'/': out.append(u'/'); ++i; break;
            case u'b': out.append(u'\b'); ++i; break;
            case u'f': out.append(u'\f'); ++i; break;
            case u'n': out.append(u'\n'); ++i; break;
            case u'r': out.append(u'\r'); ++i; break;
            case u't': out.append(u'\t'); ++i; break;
            case u'u': {
                char16_t u1 = 0;
                parseHex4(text, i + 2, u1);
                out.append(QChar(u1));
                if (QChar::isHighSurrogate(u1)) {
                    char16_t u2 = 0;
                    parseHex4(text, i + 8, u2);
                    out.append(QChar(u2));
                    i += 11;
                } else {
                    i += 5;
                }
                break;
            }
            default: out.append(text[i]); break;
            }
        }
    } else {
        for (qsizetype i = 0; i < n; ++i) {
            if (text[i] != u'\\' || i + 1 >= n) { out.append(text[i]); continue; }
            if (text[i + 1] == u'\\') {
                out.append(u'\\');
                out.append(u'\\');
                ++i;
                continue;
            }
            if (text[i + 1] == u'u') {
                char16_t u1 = 0;
                if (parseHex4(text, i + 2, u1)) {
                    if (QChar::isHighSurrogate(u1)) {
                        char16_t u2 = 0;
                        if (i + 11 < n && text[i + 6] == u'\\' && text[i + 7] == u'u' &&
                            parseHex4(text, i + 8, u2) && QChar::isLowSurrogate(u2)) {
                            out.append(QChar(u1));
                            out.append(QChar(u2));
                            i += 11;
                            continue;
                        }
                    } else if (!QChar::isLowSurrogate(u1) && u1 >= 0x0080u) {
                        out.append(QChar(u1));
                        i += 5;
                        continue;
                    }
                }
            }
            out.append(text[i]);
        }
    }
    if (out == text) return {};
    const bool reversible = verifyJsonInverse(text, out, fullStringBody);
    return EscapeDecodeResult{.text = std::move(out), .reversible = reversible};
}
}

int EscapeRecovery::anomalies(const QString& text) {
    return scanHtml(text).anomalyCount + scanJson(text).anomalyCount;
}

std::optional<EscapeDecodeResult> EscapeRecovery::decode(const QString& text, const EscapeKind kind) {
    switch (kind) {
    case EscapeKind::HtmlEntity: return decodeHtml(text);
    case EscapeKind::JsonUnicode: return decodeJson(text);
    case EscapeKind::None: return {};
    }
    return {};
}
}
