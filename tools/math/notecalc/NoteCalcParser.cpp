#include "NoteCalcParser.h"
#include "NoteCalcUnits.h"

#include <QRegularExpression>
#include <algorithm>

namespace notecalc {

namespace {

bool isIdentStart(QChar ch) {
    return ch.isLetter() || ch == QLatin1Char('_');
}

bool isIdentContinue(QChar ch) {
    return ch.isLetterOrNumber() || ch == QLatin1Char('_');
}

bool isCjkChar(QChar ch) {
    const uint u = ch.unicode();
    return (u >= 0x4E00 && u <= 0x9FFF)
        || (u >= 0x3400 && u <= 0x4DBF)
        || (u >= 0xF900 && u <= 0xFAFF);
}

QString stripInlineComment(const QString& line) {
    const int idx = line.indexOf(QLatin1String("//"));
    if (idx < 0) return line;
    return line.left(idx);
}

bool isBuiltinFunctionName(const QString& lower) {
    static const QSet<QString> funcs = {
        "sqrt", "abs", "round", "floor", "ceil", "pow",
        "ln", "log", "log10", "sin", "cos", "tan",
        "min", "max", "sum", "avg", "mean", "median", "count",
        "workdays"
    };
    return funcs.contains(lower);
}

bool isBuiltinConstantName(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("pi") || lower == QLatin1String("e")
        || lower == QLatin1String("tau") || token == QStringLiteral("π");
}

bool isBlockSumWord(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("sum") || lower == QLatin1String("total")
        || lower == QLatin1String("subtotal")
        || token == QStringLiteral("合计") || token == QStringLiteral("合計")
        || token == QStringLiteral("总计") || token == QStringLiteral("總計")
        || token == QStringLiteral("小计") || token == QStringLiteral("小計");
}

bool isBlockAvgWord(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("avg") || lower == QLatin1String("average")
        || lower == QLatin1String("mean")
        || token == QStringLiteral("平均") || token == QStringLiteral("均值");
}

bool isPrevWord(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("prev") || lower == QLatin1String("ans")
        || lower == QLatin1String("last")
        || token == QStringLiteral("上行") || token == QStringLiteral("上一行");
}

bool isConvertWord(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("in") || lower == QLatin1String("to")
        || token == QStringLiteral("转") || token == QStringLiteral("轉")
        || token == QStringLiteral("换算") || token == QStringLiteral("換算")
        || token == QStringLiteral("换算为") || token == QStringLiteral("換算為")
        || token == QStringLiteral("换成") || token == QStringLiteral("換成");
}

bool isColSumWord(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("colsum") || token == QStringLiteral("列合计") || token == QStringLiteral("列合計");
}

bool isColAvgWord(const QString& token) {
    const QString lower = token.toLower();
    return lower == QLatin1String("colavg") || token == QStringLiteral("列平均");
}

bool parseFunctionDef(const QString& codePart, UserFunction* out) {
    if (!codePart.startsWith(QLatin1String("fn")) && !codePart.startsWith(QLatin1String("def"))) {
        return false;
    }
    static const QRegularExpression fnRe(
        QStringLiteral(R"(^(?:fn|def)\s+([^\s(]+)\s*\(([^)]*)\)\s*=\s*(.+)$)"));
    const auto m = fnRe.match(codePart);
    if (!m.hasMatch()) return false;

    const QString name = m.captured(1).trimmed();
    const QString paramsRaw = m.captured(2).trimmed();
    const QString body = m.captured(3).trimmed();
    if (!NoteCalcParser::isValidVariableName(name) || body.isEmpty()) return false;

    QStringList params;
    QSet<QString> seen;
    if (!paramsRaw.isEmpty()) {
        const QStringList parts = paramsRaw.split(QLatin1Char(','));
        for (const QString& rawP : parts) {
            const QString p = rawP.trimmed();
            if (!NoteCalcParser::isValidVariableName(p) || seen.contains(p)) return false;
            seen.insert(p);
            params.push_back(p);
        }
    }

    out->name = name;
    out->params = std::move(params);
    out->body = body;
    return true;
}

bool parseMarkdownTableLine(const QString& codePart, QStringList* outCells, bool* outIsSeparator) {
    if (codePart.size() < 3 || !codePart.startsWith(QLatin1Char('|')) || !codePart.endsWith(QLatin1Char('|'))) {
        return false;
    }
    QStringList cells;
    QString current;
    for (int i = 1; i < codePart.size() - 1; ++i) {
        const QChar ch = codePart.at(i);
        if (ch == QLatin1Char('\\') && i + 1 < codePart.size() - 1 && codePart.at(i + 1) == QLatin1Char('|')) {
            current.append(QLatin1Char('|'));
            ++i;
        } else if (ch == QLatin1Char('|')) {
            cells.push_back(current.trimmed());
            current.clear();
        } else {
            current.append(ch);
        }
    }
    cells.push_back(current.trimmed());
    if (cells.isEmpty()) return false;

    static const QRegularExpression sepRe(QStringLiteral(R"(^:?-{2,}:?$)"));
    bool allSep = true;
    for (const QString& c : cells) {
        if (!sepRe.match(c).hasMatch()) {
            allSep = false;
            break;
        }
    }
    *outCells = std::move(cells);
    *outIsSeparator = allSep;
    return true;
}

bool parseRateRule(const QString& trimmed, RateRule* out, const QHash<QString, double>* extraRates) {
    // Pattern 1: @rate USD 7.25 CNY  or  @rate USD/CNY 7.25
    if (trimmed.startsWith(QLatin1Char('@'))) {
        static const QRegularExpression atRate1(
            QStringLiteral(R"(^@rate\s+([A-Za-z$¥€£₩₹\x{4E00}-\x{9FFF}]+)\s+([0-9][0-9_,]*(?:\.[0-9]+)?)\s+([A-Za-z$¥€£₩₹\x{4E00}-\x{9FFF}]+)$)"),
            QRegularExpression::CaseInsensitiveOption);
        if (auto m = atRate1.match(trimmed); m.hasMatch()) {
            auto from = UnitRegistry::lookupCurrencyCode(m.captured(1), extraRates);
            auto to = UnitRegistry::lookupCurrencyCode(m.captured(3), extraRates);
            QString numStr = m.captured(2);
            numStr.remove(QLatin1Char(',')).remove(QLatin1Char('_'));
            bool ok = false;
            const double r = numStr.toDouble(&ok);
            if (from && to && ok && r > 0.0 && *from != *to) {
                out->fromCode = *from;
                out->toCode = *to;
                out->rate = r;
                return true;
            }
        }

        static const QRegularExpression atRate2(
            QStringLiteral(R"(^@rate\s+([A-Za-z]+)\s*/\s*([A-Za-z]+)\s*=?\s*([0-9][0-9_,]*(?:\.[0-9]+)?)$)"),
            QRegularExpression::CaseInsensitiveOption);
        if (auto m = atRate2.match(trimmed); m.hasMatch()) {
            auto from = UnitRegistry::lookupCurrencyCode(m.captured(1), extraRates);
            auto to = UnitRegistry::lookupCurrencyCode(m.captured(2), extraRates);
            QString numStr = m.captured(3);
            numStr.remove(QLatin1Char(',')).remove(QLatin1Char('_'));
            bool ok = false;
            const double r = numStr.toDouble(&ok);
            if (from && to && ok && r > 0.0 && *from != *to) {
                out->fromCode = *from;
                out->toCode = *to;
                out->rate = r;
                return true;
            }
        }
        return false;
    }

    // Pattern 2: 1 USD = 7.25 CNY   or   100 JPY = 4.75 CNY
    if (trimmed.isEmpty() || !trimmed.at(0).isDigit() || !trimmed.contains(QLatin1Char('='))) {
        return false;
    }
    static const QRegularExpression eqRate(
        QStringLiteral(R"(^([0-9][0-9_,]*(?:\.[0-9]+)?)\s*([A-Za-z$¥€£₩₹\x{4E00}-\x{9FFF}]+)\s*=\s*([0-9][0-9_,]*(?:\.[0-9]+)?)\s*([A-Za-z$¥€£₩₹\x{4E00}-\x{9FFF}]+)$)"),
        QRegularExpression::CaseInsensitiveOption);
    if (auto m = eqRate.match(trimmed); m.hasMatch()) {
        auto from = UnitRegistry::lookupCurrencyCode(m.captured(2), extraRates);
        auto to = UnitRegistry::lookupCurrencyCode(m.captured(4), extraRates);
        QString lhsStr = m.captured(1);
        QString rhsStr = m.captured(3);
        lhsStr.remove(QLatin1Char(',')).remove(QLatin1Char('_'));
        rhsStr.remove(QLatin1Char(',')).remove(QLatin1Char('_'));
        bool ok1 = false, ok2 = false;
        const double lhsVal = lhsStr.toDouble(&ok1);
        const double rhsVal = rhsStr.toDouble(&ok2);
        if (from && to && ok1 && ok2 && lhsVal > 0.0 && rhsVal > 0.0 && *from != *to) {
            out->fromCode = *from;
            out->toCode = *to;
            out->rate = rhsVal / lhsVal;
            return true;
        }
    }

    return false;
}

bool looksLikeUnitOrCurrencyOrVar(const QString& word,
                                  const QSet<QString>& definedVars,
                                  const QSet<QString>& definedFuncs,
                                  const QHash<QString, double>* extraRates) {
    if (definedVars.contains(word) || definedFuncs.contains(word)) return true;
    if (isBuiltinFunctionName(word.toLower())) return true;
    if (isBuiltinConstantName(word)) return true;
    if (isBlockSumWord(word) || isBlockAvgWord(word) || isColSumWord(word) || isColAvgWord(word)
        || isPrevWord(word) || isConvertWord(word)) {
        return true;
    }
    if (UnitRegistry::lookupUnit(word).has_value()) return true;
    if (UnitRegistry::lookupCurrencyCode(word, extraRates).has_value()) return true;
    if (UnitRegistry::lookupCalendarUnit(word).has_value()) return true;
    const QString lower = word.toLower();
    if (lower == QLatin1String("today") || lower == QLatin1String("tomorrow") || lower == QLatin1String("yesterday")
        || word == QStringLiteral("今天") || word == QStringLiteral("明天") || word == QStringLiteral("昨天")
        || lower == QLatin1String("of") || lower == QLatin1String("as") || lower == QLatin1String("mod")
        || word == QStringLiteral("占")) {
        return true;
    }
    return false;
}

} // namespace

QString NoteCalcParser::normalizeLine(const QString& raw) {
    QString out;
    out.reserve(raw.size());
    for (int i = 0; i < raw.size(); ++i) {
        const QChar ch = raw.at(i);
        switch (ch.unicode()) {
        case 0xFF0B: out.append(QLatin1Char('+')); break; // ＋
        case 0xFF0D:                                       // －
        case 0x2212:                                       // −
        case 0x2013:                                       // –
        case 0x2014: out.append(QLatin1Char('-')); break;  // —
        case 0x00D7:                                       // ×
        case 0xFF0A: out.append(QLatin1Char('*')); break;  // ＊
        case 0x00F7:                                       // ÷
        case 0xFF0F: out.append(QLatin1Char('/')); break;  // ／
        case 0xFF08: out.append(QLatin1Char('(')); break;  // （
        case 0xFF09: out.append(QLatin1Char(')')); break;  // ）
        case 0xFF1D: out.append(QLatin1Char('=')); break;  // ＝
        case 0xFF05: out.append(QLatin1Char('%')); break;  // ％
        case 0xFF1A: out.append(QLatin1Char(':')); break;  // ：
        case 0xFF0C: out.append(QLatin1Char(',')); break;  // ，
        case 0xFFE5: out.append(QChar(0x00A5)); break;     // ￥ -> ¥
        case 0xFF04: out.append(QLatin1Char('$')); break;  // ＄
        case 0x3000: out.append(QLatin1Char(' ')); break;  // fullwidth space
        case 0x2103: out.append(QStringLiteral("°C")); break; // ℃
        case 0x2109: out.append(QStringLiteral("°F")); break; // ℉
        case 0xFF0E: out.append(QLatin1Char('.')); break;     // ．
        default:
            if (ch.unicode() >= 0xFF10 && ch.unicode() <= 0xFF19) {
                out.append(QLatin1Char('0' + (ch.unicode() - 0xFF10)));
            } else {
                out.append(ch);
            }
            break;
        }
    }
    return out;
}

bool NoteCalcParser::isReservedKeyword(const QString& token) {
    const QString lower = token.toLower();
    if (isBuiltinFunctionName(lower) || isBuiltinConstantName(token)) return true;
    if (isPrevWord(token) || isConvertWord(token)) return true;
    if (lower == QLatin1String("today") || lower == QLatin1String("tomorrow") || lower == QLatin1String("yesterday")
        || token == QStringLiteral("今天") || token == QStringLiteral("明天") || token == QStringLiteral("昨天")
        || lower == QLatin1String("mod") || lower == QLatin1String("of") || lower == QLatin1String("as")) {
        return true;
    }
    return false;
}

bool NoteCalcParser::isValidVariableName(const QString& name) {
    if (name.isEmpty()) return false;
    if (!isIdentStart(name.at(0))) return false;
    for (int i = 1; i < name.size(); ++i) {
        if (!isIdentContinue(name.at(i))) return false;
    }
    return !isReservedKeyword(name);
}

ParsedLineHeader NoteCalcParser::classifyLine(const QString& rawLine,
                                              const QHash<QString, double>* extraCurrencyRates) {
    ParsedLineHeader header;
    const QString normalized = normalizeLine(rawLine);
    const QString trimmed = normalized.trimmed();
    if (trimmed.isEmpty()) {
        header.kind = ParsedLineHeader::Kind::Blank;
        return header;
    }
    if (trimmed.startsWith(QLatin1Char('#')) || trimmed.startsWith(QLatin1String("//"))) {
        header.kind = ParsedLineHeader::Kind::CommentOrHeading;
        return header;
    }

    const QString codePart = stripInlineComment(normalized).trimmed();
    if (codePart.isEmpty()) {
        header.kind = ParsedLineHeader::Kind::CommentOrHeading;
        return header;
    }

    // Markdown table row or separator
    QStringList tableCells;
    bool isTableSep = false;
    if (parseMarkdownTableLine(codePart, &tableCells, &isTableSep)) {
        header.kind = isTableSep ? ParsedLineHeader::Kind::TableSeparator : ParsedLineHeader::Kind::TableRow;
        header.tableCells = std::move(tableCells);
        return header;
    }

    // User-defined function: `fn name(x, y) = expr`
    UserFunction fnDef;
    if (parseFunctionDef(codePart, &fnDef)) {
        header.kind = ParsedLineHeader::Kind::FunctionDefinition;
        header.functionDef = std::move(fnDef);
        return header;
    }

    RateRule rule;
    if (parseRateRule(codePart, &rule, extraCurrencyRates)) {
        header.kind = ParsedLineHeader::Kind::RateDefinition;
        header.rateRule = rule;
        return header;
    }

    // Check assignment: `identifier = expression` (not `=>`)
    int eqPos = -1;
    for (int i = 0; i < codePart.size(); ++i) {
        if (codePart.at(i) == QLatin1Char('=')) {
            const bool nextArrow = (i + 1 < codePart.size() && codePart.at(i + 1) == QLatin1Char('>'));
            const bool nextEq = (i + 1 < codePart.size() && codePart.at(i + 1) == QLatin1Char('='));
            if (!nextArrow && !nextEq) {
                eqPos = i;
                break;
            }
        }
    }
    if (eqPos > 0) {
        const QString lhs = codePart.left(eqPos).trimmed();
        const QString rhs = codePart.mid(eqPos + 1).trimmed();
        if (isValidVariableName(lhs) && !rhs.isEmpty()) {
            header.kind = ParsedLineHeader::Kind::Expression;
            header.assignedVar = lhs;
            header.expressionText = rhs;
            return header;
        }
    }

    // Check label prefix: `Label text: expression`
    const int colonPos = codePart.indexOf(QLatin1Char(':'));
    if (colonPos > 0) {
        const QString lhs = codePart.left(colonPos).trimmed();
        const QString rhs = codePart.mid(colonPos + 1).trimmed();
        // Avoid splitting numeric time-like patterns such as "12:30"
        bool lhsAllDigits = !lhs.isEmpty();
        for (const QChar c : lhs) {
            if (!c.isDigit()) {
                lhsAllDigits = false;
                break;
            }
        }
        if (!lhsAllDigits && !rhs.isEmpty()) {
            header.kind = ParsedLineHeader::Kind::Expression;
            header.labelPrefix = lhs;
            header.expressionText = rhs;
            return header;
        }
    }

    header.kind = ParsedLineHeader::Kind::Expression;
    header.expressionText = codePart;
    return header;
}

QList<Token> NoteCalcParser::tokenize(const QString& expr,
                                      const QSet<QString>& definedVars,
                                      const QSet<QString>& definedFuncs,
                                      const QHash<QString, double>* extraCurrencyRates) {
    QList<Token> tokens;
    const int n = expr.size();
    int i = 0;

    // Pre-sort defined variable names by descending length for deterministic longest-prefix matching.
    QStringList sortedVars(definedVars.cbegin(), definedVars.cend());
    std::sort(sortedVars.begin(), sortedVars.end(), [](const QString& a, const QString& b) {
        return a.size() > b.size();
    });

    // Track whether we are inside a function call argument list so `max(1,200)` splits on `,`.
    QList<bool> parenIsFuncCall;
    auto inFuncCall = [&]() -> bool {
        return !parenIsFuncCall.isEmpty() && parenIsFuncCall.last();
    };

    auto prevIsValueLike = [&]() -> bool {
        if (tokens.isEmpty()) return false;
        const auto k = tokens.last().kind;
        return k == TokenKind::Number || k == TokenKind::RParen || k == TokenKind::Identifier
            || k == TokenKind::LineRef || k == TokenKind::PrevRef
            || k == TokenKind::BlockSum || k == TokenKind::BlockAvg;
    };

    auto prevIsConvert = [&]() -> bool {
        return !tokens.isEmpty() && tokens.last().kind == TokenKind::Convert;
    };

    while (i < n) {
        const QChar ch = expr.at(i);
        if (ch.isSpace()) {
            ++i;
            continue;
        }

        // Two-char operators: ->, =>, **
        if (i + 1 < n) {
            const QString two = expr.mid(i, 2);
            if (two == QLatin1String("->") || two == QLatin1String("=>")) {
                tokens.push_back({TokenKind::Convert, two, 0.0, {}, 0, i, 2});
                i += 2;
                continue;
            }
            if (two == QLatin1String("**")) {
                tokens.push_back({TokenKind::Caret, two, 0.0, {}, 0, i, 2});
                i += 2;
                continue;
            }
        }

        // Line reference: @3
        if (ch == QLatin1Char('@')) {
            int j = i + 1;
            while (j < n && expr.at(j).isDigit()) ++j;
            if (j > i + 1) {
                const int lineNum = expr.mid(i + 1, j - i - 1).toInt();
                tokens.push_back({TokenKind::LineRef, expr.mid(i, j - i), 0.0, {}, lineNum, i, j - i});
                i = j;
                continue;
            }
        }

        // Degree temperature unit: °C, °F
        if (ch == QChar(0x00B0) && i + 1 < n) {
            const QChar next = expr.at(i + 1);
            if (next == QLatin1Char('C') || next == QLatin1Char('c')
                || next == QLatin1Char('F') || next == QLatin1Char('f')) {
                const QString unitTok = QString(QChar(0x00B0)) + next.toUpper();
                tokens.push_back({TokenKind::Identifier, unitTok, 0.0, {}, 0, i, 2});
                i += 2;
                continue;
            }
        }

        // Prefix currency symbols ($, ¥, €, £, NT$, HK$, ...)
        {
            int symLen = 0;
            if (auto code = UnitRegistry::lookupPrefixCurrencySymbol(expr, i, &symLen)) {
                // Only treat as prefix currency if followed by digit, whitespace+digit, or '(';
                // otherwise treat as suffix currency identifier (e.g., `100$`, `100 -> $`).
                int look = i + symLen;
                while (look < n && expr.at(look).isSpace()) ++look;
                const bool followedByValue = look < n && (expr.at(look).isDigit() || expr.at(look) == QLatin1Char('('));
                if (!prevIsValueLike() && !prevIsConvert() && followedByValue) {
                    tokens.push_back({TokenKind::PrefixCurrency, *code, 0.0, {}, 0, i, symLen});
                } else {
                    tokens.push_back({TokenKind::Identifier, *code, 0.0, {}, 0, i, symLen});
                }
                i += symLen;
                continue;
            }
        }

        // ISO Date literal: YYYY-MM-DD (strict 2-digit month and day to avoid colliding with subtraction like 2026-10-5)
        if (ch.isDigit() && i + 10 <= n) {
            static const QRegularExpression dateRe(QStringLiteral(R"(^(\d{4})-(\d{2})-(\d{2})(?![0-9A-Za-z_]))"));
            const auto m = dateRe.match(expr.mid(i, 11));
            if (m.hasMatch()) {
                const int y = m.captured(1).toInt();
                const int mo = m.captured(2).toInt();
                const int day = m.captured(3).toInt();
                const QDate d(y, mo, day);
                if (d.isValid()) {
                    const int len = m.capturedLength(0);
                    tokens.push_back({TokenKind::DateLiteral, m.captured(0), 0.0, d, 0, i, len});
                    i += len;
                    continue;
                }
            }
        }

        // Number literal (with optional thousands commas outside function calls, underscores, decimals, scientific notation)
        if (ch.isDigit() || (ch == QLatin1Char('.') && i + 1 < n && expr.at(i + 1).isDigit())) {
            int j = i;
            QString cleaned;
            bool seenDot = false;
            while (j < n) {
                const QChar c = expr.at(j);
                if (c.isDigit()) {
                    cleaned.append(c);
                    ++j;
                } else if (c == QLatin1Char('_') && j + 1 < n && expr.at(j + 1).isDigit()) {
                    ++j;
                } else if (c == QLatin1Char(',') && !seenDot
                           && j + 3 < n && expr.at(j + 1).isDigit() && expr.at(j + 2).isDigit() && expr.at(j + 3).isDigit()
                           && (j + 4 >= n || !expr.at(j + 4).isDigit())) {
                    // Outside function calls, always merge thousands commas. Inside function calls,
                    // preserve `max(1,200)` as 2 args unless unambiguously a thousands number
                    // (preceded by currency symbol, leading zero like `,000`, followed by `.` or another `,ddd`).
                    const bool hasPrefixCurrency = !tokens.isEmpty() && tokens.last().kind == TokenKind::PrefixCurrency;
                    const bool nextGroupStartsZero = (expr.at(j + 1) == QLatin1Char('0'));
                    const bool followedByDotOrComma = (j + 4 < n && (expr.at(j + 4) == QLatin1Char('.')
                                                                     || expr.at(j + 4) == QLatin1Char(',')));
                    if (!inFuncCall() || hasPrefixCurrency || nextGroupStartsZero || followedByDotOrComma) {
                        ++j;
                    } else {
                        break;
                    }
                } else if (c == QLatin1Char('.') && !seenDot) {
                    seenDot = true;
                    cleaned.append(c);
                    ++j;
                } else {
                    break;
                }
            }
            // Scientific notation e.g. 1.5e6, 2E-3
            if (j < n && (expr.at(j) == QLatin1Char('e') || expr.at(j) == QLatin1Char('E'))) {
                int k = j + 1;
                if (k < n && (expr.at(k) == QLatin1Char('+') || expr.at(k) == QLatin1Char('-'))) ++k;
                if (k < n && expr.at(k).isDigit()) {
                    cleaned.append(expr.at(j));
                    if (j + 1 < k) cleaned.append(expr.at(j + 1));
                    j = k;
                    while (j < n && expr.at(j).isDigit()) {
                        cleaned.append(expr.at(j));
                        ++j;
                    }
                }
            }
            bool ok = false;
            const double val = cleaned.toDouble(&ok);
            tokens.push_back({TokenKind::Number, expr.mid(i, j - i), ok ? val : 0.0, {}, 0, i, j - i});
            i = j;
            continue;
        }

        // Single-char operators & punctuation
        switch (ch.unicode()) {
        case '+': tokens.push_back({TokenKind::Plus, "+", 0.0, {}, 0, i, 1}); ++i; continue;
        case '-': tokens.push_back({TokenKind::Minus, "-", 0.0, {}, 0, i, 1}); ++i; continue;
        case '*': tokens.push_back({TokenKind::Star, "*", 0.0, {}, 0, i, 1}); ++i; continue;
        case '/': tokens.push_back({TokenKind::Slash, "/", 0.0, {}, 0, i, 1}); ++i; continue;
        case '^': tokens.push_back({TokenKind::Caret, "^", 0.0, {}, 0, i, 1}); ++i; continue;
        case '%': tokens.push_back({TokenKind::Percent, "%", 0.0, {}, 0, i, 1}); ++i; continue;
        case ',': tokens.push_back({TokenKind::Comma, ",", 0.0, {}, 0, i, 1}); ++i; continue;
        case '(': {
            const bool isFunc = !tokens.isEmpty() && tokens.last().kind == TokenKind::Identifier
                && (isBuiltinFunctionName(tokens.last().text.toLower()) || definedFuncs.contains(tokens.last().text));
            parenIsFuncCall.push_back(isFunc);
            tokens.push_back({TokenKind::LParen, "(", 0.0, {}, 0, i, 1});
            ++i;
            continue;
        }
        case ')':
            if (!parenIsFuncCall.isEmpty()) parenIsFuncCall.pop_back();
            tokens.push_back({TokenKind::RParen, ")", 0.0, {}, 0, i, 1});
            ++i;
            continue;
        default: break;
        }

        // Compound speed units (m/s, km/h) when in unit position
        if (prevIsValueLike() || prevIsConvert()) {
            const QString restLower = expr.mid(i, 4).toLower();
            if (restLower.startsWith(QLatin1String("km/h"))
                && (i + 4 >= n || !isIdentContinue(expr.at(i + 4)))) {
                tokens.push_back({TokenKind::Identifier, QStringLiteral("km/h"), 0.0, {}, 0, i, 4});
                i += 4;
                continue;
            }
            if (restLower.startsWith(QLatin1String("m/s"))
                && (i + 3 >= n || !isIdentContinue(expr.at(i + 3)))) {
                tokens.push_back({TokenKind::Identifier, QStringLiteral("m/s"), 0.0, {}, 0, i, 3});
                i += 3;
                continue;
            }
        }

        // Longest-prefix match against defined variables (crucial for CJK variable names)
        if (!sortedVars.isEmpty() && isIdentStart(ch)) {
            QString matchedVar;
            const QStringView exprView(expr);
            for (const QString& var : sortedVars) {
                if (var.isEmpty() || var.at(0) != ch || i + var.size() > n) continue;
                if (exprView.mid(i, var.size()) != var) continue;
                // For ASCII variables, enforce word boundary so `a` doesn't split `abs`.
                const bool asciiVar = !isCjkChar(var.at(0));
                if (asciiVar && i + var.size() < n && isIdentContinue(expr.at(i + var.size()))) {
                    continue;
                }
                matchedVar = var;
                break;
            }
            if (!matchedVar.isEmpty()) {
                // Only prefer variable over unit when not right after a number/convert (unless unit doesn't match)
                const bool unitPos = prevIsValueLike() || prevIsConvert();
                const bool isAlsoUnit = UnitRegistry::lookupUnit(matchedVar).has_value()
                    || UnitRegistry::lookupCurrencyCode(matchedVar, extraCurrencyRates).has_value();
                if (!unitPos || !isAlsoUnit) {
                    tokens.push_back({TokenKind::Identifier, matchedVar, 0.0, {}, 0, i, matchedVar.size()});
                    i += matchedVar.size();
                    continue;
                }
            }
        }

        // Special symbols like ㎡, π, m², km², cm², mm², ft², m³
        if (ch == QChar(0x33A1) || ch == QChar(0x03C0)) {
            tokens.push_back({TokenKind::Identifier, QString(ch), 0.0, {}, 0, i, 1});
            ++i;
            continue;
        }

        // Identifier / word / CJK run
        if (isIdentStart(ch)) {
            int j = i + 1;
            if (isCjkChar(ch)) {
                while (j < n && (isCjkChar(expr.at(j)) || expr.at(j) == QLatin1Char('_'))) ++j;
            } else {
                while (j < n && (isIdentContinue(expr.at(j))
                                 || expr.at(j) == QChar(0x00B2)   // ²
                                 || expr.at(j) == QChar(0x00B3))) { // ³
                    ++j;
                }
            }
            const QString word = expr.mid(i, j - i);
            const QString lower = word.toLower();

            // `line3` or `line 3`
            if (lower.startsWith(QLatin1String("line")) && lower.size() > 4) {
                bool ok = false;
                const int num = lower.mid(4).toInt(&ok);
                if (ok && num > 0) {
                    tokens.push_back({TokenKind::LineRef, word, 0.0, {}, num, i, word.size()});
                    i = j;
                    continue;
                }
            }

            // `as % of` multi-token phrase
            if (lower == QLatin1String("as")) {
                static const QRegularExpression asPctRe(QStringLiteral(R"(^as\s+%\s+of\b)"),
                                                        QRegularExpression::CaseInsensitiveOption);
                if (auto m = asPctRe.match(expr.mid(i)); m.hasMatch()) {
                    tokens.push_back({TokenKind::AsPercentOf, m.captured(0), 0.0, {}, 0, i, m.capturedLength(0)});
                    i += m.capturedLength(0);
                    continue;
                }
            }

            if (word == QStringLiteral("占")) {
                tokens.push_back({TokenKind::AsPercentOf, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }

            if (lower == QLatin1String("mod")) {
                tokens.push_back({TokenKind::Mod, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (lower == QLatin1String("of")) {
                tokens.push_back({TokenKind::Of, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (isConvertWord(word)) {
                tokens.push_back({TokenKind::Convert, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (isPrevWord(word)) {
                tokens.push_back({TokenKind::PrevRef, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (lower == QLatin1String("today") || word == QStringLiteral("今天")) {
                tokens.push_back({TokenKind::Today, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (lower == QLatin1String("tomorrow") || word == QStringLiteral("明天")) {
                tokens.push_back({TokenKind::Tomorrow, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (lower == QLatin1String("yesterday") || word == QStringLiteral("昨天")) {
                tokens.push_back({TokenKind::Yesterday, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }

            // Look ahead for '(' to distinguish `sum(a, b)` function call from bare `sum` block keyword
            int look = j;
            while (look < n && expr.at(look).isSpace()) ++look;
            const bool followedByLParen = (look < n && expr.at(look) == QLatin1Char('('));

            if (!followedByLParen && isColSumWord(word)) {
                tokens.push_back({TokenKind::ColSum, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (!followedByLParen && isColAvgWord(word)) {
                tokens.push_back({TokenKind::ColAvg, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (!followedByLParen && isBlockSumWord(word)) {
                tokens.push_back({TokenKind::BlockSum, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }
            if (!followedByLParen && isBlockAvgWord(word)) {
                tokens.push_back({TokenKind::BlockAvg, word, 0.0, {}, 0, i, word.size()});
                i = j;
                continue;
            }

            // For CJK words that glue a unit/keyword/var together (e.g., "元转美元" -> "元", "转", "美元")
            if (isCjkChar(ch) && !looksLikeUnitOrCurrencyOrVar(word, definedVars, definedFuncs, extraCurrencyRates) && word.size() > 1) {
                bool splitFound = false;
                for (int len = word.size() - 1; len >= 1; --len) {
                    const QString prefix = word.left(len);
                    if (!looksLikeUnitOrCurrencyOrVar(prefix, definedVars, definedFuncs, extraCurrencyRates)) continue;
                    const QString suffix = word.mid(len);
                    const bool suffixHasKnownHead = [&]() {
                        for (int sl = suffix.size(); sl >= 1; --sl) {
                            if (looksLikeUnitOrCurrencyOrVar(suffix.left(sl), definedVars, definedFuncs, extraCurrencyRates)) return true;
                        }
                        return false;
                    }();
                    // Only split CJK compound if right after a value/convert or followed by another known token
                    if (!prevIsValueLike() && !prevIsConvert() && !suffixHasKnownHead) {
                        continue;
                    }
                    if (isConvertWord(prefix)) {
                        tokens.push_back({TokenKind::Convert, prefix, 0.0, {}, 0, i, len});
                    } else if (isPrevWord(prefix)) {
                        tokens.push_back({TokenKind::PrevRef, prefix, 0.0, {}, 0, i, len});
                    } else if (prefix == QStringLiteral("占")) {
                        tokens.push_back({TokenKind::AsPercentOf, prefix, 0.0, {}, 0, i, len});
                    } else if (prefix == QStringLiteral("今天")) {
                        tokens.push_back({TokenKind::Today, prefix, 0.0, {}, 0, i, len});
                    } else if (prefix == QStringLiteral("明天")) {
                        tokens.push_back({TokenKind::Tomorrow, prefix, 0.0, {}, 0, i, len});
                    } else if (prefix == QStringLiteral("昨天")) {
                        tokens.push_back({TokenKind::Yesterday, prefix, 0.0, {}, 0, i, len});
                    } else if (isColSumWord(prefix)) {
                        tokens.push_back({TokenKind::ColSum, prefix, 0.0, {}, 0, i, len});
                    } else if (isColAvgWord(prefix)) {
                        tokens.push_back({TokenKind::ColAvg, prefix, 0.0, {}, 0, i, len});
                    } else if (isBlockSumWord(prefix)) {
                        tokens.push_back({TokenKind::BlockSum, prefix, 0.0, {}, 0, i, len});
                    } else if (isBlockAvgWord(prefix)) {
                        tokens.push_back({TokenKind::BlockAvg, prefix, 0.0, {}, 0, i, len});
                    } else {
                        tokens.push_back({TokenKind::Identifier, prefix, 0.0, {}, 0, i, len});
                    }
                    i += len;
                    splitFound = true;
                    break;
                }
                if (splitFound) continue;
            }

            if (looksLikeUnitOrCurrencyOrVar(word, definedVars, definedFuncs, extraCurrencyRates)) {
                tokens.push_back({TokenKind::Identifier, word, 0.0, {}, 0, i, word.size()});
            } else {
                tokens.push_back({TokenKind::Noise, word, 0.0, {}, 0, i, word.size()});
            }
            i = j;
            continue;
        }

        // Unknown punctuation (e.g., Chinese quotes, bullets, emoji): treat as Noise so prose notes don't crash.
        tokens.push_back({TokenKind::Noise, QString(ch), 0.0, {}, 0, i, 1});
        ++i;
    }

    tokens.push_back({TokenKind::End, {}, 0.0, {}, 0, n, 0});
    return tokens;
}

} // namespace notecalc
