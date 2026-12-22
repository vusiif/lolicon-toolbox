#include "NoteCalcHighlighter.h"
#include "NoteCalcParser.h"
#include "NoteCalcUnits.h"
#include "UiTheme.h"

namespace notecalc {

namespace {

bool isHighlightFunction(const QString& lower) {
    static const QSet<QString> funcs = {
        "sqrt", "abs", "round", "floor", "ceil", "pow",
        "ln", "log", "log10", "sin", "cos", "tan",
        "min", "max", "sum", "avg", "mean", "median", "count",
        "workdays"
    };
    return funcs.contains(lower);
}

bool isHighlightConstant(const QString& tok) {
    const QString l = tok.toLower();
    return l == QLatin1String("pi") || l == QLatin1String("e")
        || l == QLatin1String("tau") || tok == QStringLiteral("π");
}

} // namespace

NoteCalcHighlighter::NoteCalcHighlighter(QTextDocument* parent)
    : QSyntaxHighlighter(parent) {
    rebuildFormats();
}

void NoteCalcHighlighter::setDefinedVariables(const QSet<QString>& vars) {
    if (m_definedVars == vars) return;
    m_definedVars = vars;
    rehighlight();
}

void NoteCalcHighlighter::refreshTheme() {
    rebuildFormats();
    rehighlight();
}

void NoteCalcHighlighter::rebuildFormats() {
    const auto p = ui::activePalette();

    m_headingFmt = QTextCharFormat();
    m_headingFmt.setForeground(p.primary);
    m_headingFmt.setFontWeight(QFont::Bold);

    m_commentFmt = QTextCharFormat();
    m_commentFmt.setForeground(p.textMuted);
    m_commentFmt.setFontItalic(true);

    m_rateFmt = QTextCharFormat();
    m_rateFmt.setForeground(p.warning);
    m_rateFmt.setFontWeight(QFont::DemiBold);

    m_varFmt = QTextCharFormat();
    m_varFmt.setForeground(p.primary);
    m_varFmt.setFontWeight(QFont::DemiBold);

    m_labelFmt = QTextCharFormat();
    m_labelFmt.setForeground(p.textSecondary);
    m_labelFmt.setFontWeight(QFont::Medium);

    m_numberFmt = QTextCharFormat();
    m_numberFmt.setForeground(p.textPrimary);
    m_numberFmt.setFontWeight(QFont::DemiBold);

    m_operatorFmt = QTextCharFormat();
    m_operatorFmt.setForeground(p.textSecondary);

    m_keywordFmt = QTextCharFormat();
    m_keywordFmt.setForeground(p.warning);
    m_keywordFmt.setFontWeight(QFont::DemiBold);

    m_unitFmt = QTextCharFormat();
    m_unitFmt.setForeground(p.success);
    m_unitFmt.setFontWeight(QFont::Medium);

    m_dateFmt = QTextCharFormat();
    m_dateFmt.setForeground(p.success);
    m_dateFmt.setFontWeight(QFont::DemiBold);
}

void NoteCalcHighlighter::highlightBlock(const QString& text) {
    if (text.isEmpty()) return;

    const QString trimmed = text.trimmed();
    if (trimmed.startsWith(QLatin1Char('#'))) {
        setFormat(0, static_cast<int>(text.size()), m_headingFmt);
        return;
    }
    if (trimmed.startsWith(QLatin1String("//"))) {
        setFormat(0, static_cast<int>(text.size()), m_commentFmt);
        return;
    }

    // Highlight trailing inline comment `// ...`
    const int commentIdx = text.indexOf(QLatin1String("//"));
    const QString activeSlice = (commentIdx >= 0) ? text.left(commentIdx) : text;
    if (commentIdx >= 0) {
        setFormat(commentIdx, static_cast<int>(text.size() - commentIdx), m_commentFmt);
    }

    const ParsedLineHeader header = NoteCalcParser::classifyLine(activeSlice);
    if (header.kind == ParsedLineHeader::Kind::RateDefinition) {
        setFormat(0, static_cast<int>(activeSlice.size()), m_rateFmt);
        return;
    }

    int exprOffset = 0;
    if (!header.assignedVar.isEmpty()) {
        const int eqPos = activeSlice.indexOf(QLatin1Char('='));
        const int fwEqPos = activeSlice.indexOf(QChar(0xFF1D));
        const int splitPos = (eqPos >= 0 && (fwEqPos < 0 || eqPos < fwEqPos)) ? eqPos : fwEqPos;
        if (splitPos >= 0) {
            setFormat(0, splitPos, m_varFmt);
            setFormat(splitPos, 1, m_operatorFmt);
            exprOffset = splitPos + 1;
        }
    } else if (!header.labelPrefix.isEmpty()) {
        const int colonPos = activeSlice.indexOf(QLatin1Char(':'));
        const int fwColonPos = activeSlice.indexOf(QChar(0xFF1A));
        const int splitPos = (colonPos >= 0 && (fwColonPos < 0 || colonPos < fwColonPos)) ? colonPos : fwColonPos;
        if (splitPos >= 0) {
            setFormat(0, splitPos + 1, m_labelFmt);
            exprOffset = splitPos + 1;
        }
    }

    const QString exprSlice = activeSlice.mid(exprOffset);
    // Normalize single-char fullwidth symbols 1:1 (except ℃/℉ which expand 1->2, handled safely via bounds check)
    const QString normalized = NoteCalcParser::normalizeLine(exprSlice);
    const bool exactOffsets = (normalized.size() == exprSlice.size());
    const QList<Token> tokens = NoteCalcParser::tokenize(exactOffsets ? normalized : exprSlice, m_definedVars);

    for (const auto& tok : tokens) {
        if (tok.kind == TokenKind::End || tok.kind == TokenKind::Noise || tok.length <= 0) continue;
        const int start = exprOffset + static_cast<int>(tok.pos);
        const int len = static_cast<int>(tok.length);
        if (start < 0 || start + len > activeSlice.size()) continue;

        switch (tok.kind) {
        case TokenKind::Number:
        case TokenKind::Percent:
            setFormat(start, len, m_numberFmt);
            break;
        case TokenKind::DateLiteral:
        case TokenKind::Today:
        case TokenKind::Tomorrow:
        case TokenKind::Yesterday:
            setFormat(start, len, m_dateFmt);
            break;
        case TokenKind::Plus:
        case TokenKind::Minus:
        case TokenKind::Star:
        case TokenKind::Slash:
        case TokenKind::Caret:
        case TokenKind::LParen:
        case TokenKind::RParen:
        case TokenKind::Comma:
            setFormat(start, len, m_operatorFmt);
            break;
        case TokenKind::Mod:
        case TokenKind::Convert:
        case TokenKind::Of:
        case TokenKind::AsPercentOf:
        case TokenKind::BlockSum:
        case TokenKind::BlockAvg:
        case TokenKind::PrevRef:
        case TokenKind::LineRef:
            setFormat(start, len, m_keywordFmt);
            break;
        case TokenKind::PrefixCurrency:
            setFormat(start, len, m_unitFmt);
            break;
        case TokenKind::Identifier:
            if (m_definedVars.contains(tok.text)) {
                setFormat(start, len, m_varFmt);
            } else if (isHighlightFunction(tok.text.toLower()) || isHighlightConstant(tok.text)) {
                setFormat(start, len, m_keywordFmt);
            } else if (UnitRegistry::lookupUnit(tok.text)
                       || UnitRegistry::lookupCurrencyCode(tok.text)
                       || UnitRegistry::lookupCalendarUnit(tok.text)) {
                setFormat(start, len, m_unitFmt);
            }
            break;
        case TokenKind::Noise:
        case TokenKind::End:
            break;
        }
    }
}

} // namespace notecalc
