#pragma once

#include <QSet>
#include <QSyntaxHighlighter>
#include <QTextCharFormat>

namespace notecalc {

class NoteCalcHighlighter : public QSyntaxHighlighter {
    Q_OBJECT

public:
    explicit NoteCalcHighlighter(QTextDocument* parent = nullptr);

    void setDefinedVariables(const QSet<QString>& vars);
    void refreshTheme();

protected:
    void highlightBlock(const QString& text) override;

private:
    void rebuildFormats();

    QSet<QString> m_definedVars;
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
