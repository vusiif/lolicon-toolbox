#pragma once

#include <QHash>
#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

namespace notecalc {

class NoteCalcHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit NoteCalcHighlighter(QTextDocument* parent = nullptr);

    void setDefinedSymbols(const QSet<QString>& vars,
                           const QSet<QString>& funcs,
                           const QHash<QString, double>& currencyRates);
    void refreshTheme();

protected:
    void highlightBlock(const QString& text) override;

private:
    void rebuildFormats();
    void highlightExprSlice(const QString& slice, int baseOffset, int maxEnd);

    QSet<QString> m_definedVars;
    QSet<QString> m_definedFuncs;
    QHash<QString, double> m_currencyRates;
    QTextCharFormat m_headingFmt;
    QTextCharFormat m_commentFmt;
    QTextCharFormat m_rateFmt;
    QTextCharFormat m_varFmt;
    QTextCharFormat m_labelFmt;
    QTextCharFormat m_numberFmt;
    QTextCharFormat m_operatorFmt;
    QTextCharFormat m_keywordFmt;
    QTextCharFormat m_unitFmt;
    QTextCharFormat m_dateFmt;
};

} // namespace notecalc
