#pragma once

#include "NoteCalcTypes.h"
#include <QList>
#include <QSet>
#include <QString>
#include <optional>

namespace notecalc {

enum class TokenKind {
    Number,
    DateLiteral,
    Percent,
    Plus,
    Minus,
    Star,
    Slash,
    Caret,
    Mod,
    LParen,
    RParen,
    Comma,
    Convert,        // in, to, ->, =>, 转, 换算为
    Of,             // of
    AsPercentOf,    // as % of, 占
    PrefixCurrency, // $, ¥, €, £ ...
    Identifier,     // variable, function, constant, unit, keyword
    LineRef,        // @3, line3
    PrevRef,        // prev, ans, 上行
    BlockSum,       // sum, total, 合计 (bare keyword)
    BlockAvg,       // avg, mean, 平均 (bare keyword)
    Today,
    Tomorrow,
    Yesterday,
    Noise,          // unmatched prose word
    End,
};

struct Token {
    TokenKind kind = TokenKind::End;
    QString text;
    double numberValue = 0.0;
    QDate dateValue;
    int intValue = 0; // line index (1-based) for LineRef
    qsizetype pos = 0;
    qsizetype length = 0;
};

struct ParsedLineHeader {
    enum class Kind {
        Blank,
        CommentOrHeading,
        RateDefinition,
        Expression,
    };
    Kind kind = Kind::Blank;
    QString assignedVar;
    QString labelPrefix;
    QString expressionText;
    RateRule rateRule;
};

class NoteCalcParser {
public:
    static QString normalizeLine(const QString& raw);
    static bool isValidVariableName(const QString& name);
    static bool isReservedKeyword(const QString& token);
    static ParsedLineHeader classifyLine(const QString& rawLine);

    static QList<Token> tokenize(const QString& expr, const QSet<QString>& definedVars);
};

} // namespace notecalc
