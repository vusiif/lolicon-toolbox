#pragma once

#include "NoteCalcTypes.h"
#include <QFrame>
#include <QPlainTextEdit>
#include <QSet>
#include <QTextBlock>

class QTimer;

namespace notecalc {

class NoteCalcHighlighter;
class NoteCalcResultPane;

class NoteCalcTextEdit : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit NoteCalcTextEdit(QWidget* parent = nullptr);

    QTextBlock firstVisibleTextBlock() const { return firstVisibleBlock(); }
    QRectF textBlockBoundingGeometry(const QTextBlock& block) const { return blockBoundingGeometry(block); }
    QPointF textContentOffset() const { return contentOffset(); }
    int topViewportMargin() const { return viewportMargins().top(); }
    int currentBlockNumber() const;
    void selectionLineRange(int* startLine, int* endLine) const;

signals:
    void viewportRepaintNeeded();

protected:
    void paintEvent(QPaintEvent* event) override;
};

class NoteCalcEditor : public QFrame {
    Q_OBJECT

public:
    explicit NoteCalcEditor(QWidget* parent = nullptr);

    QString text() const;
    void setText(const QString& text);
    void setPlaceholderText(const QString& text);
    void setEvaluationResult(const DocumentResult& result);
    void selectionLineRange(int* startLine, int* endLine) const;
    bool hasMultiLineSelection() const;
    void applyTheme();

signals:
    void textChanged();
    void selectionLinesChanged();
    void resultCopied(int lineIndex, const QString& copiedText);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateActiveLineHighlight();
    void updateResultPaneWidth();

    NoteCalcTextEdit* m_textEdit = nullptr;
    QFrame* m_divider = nullptr;
    NoteCalcResultPane* m_resultPane = nullptr;
    NoteCalcHighlighter* m_highlighter = nullptr;
};

} // namespace notecalc
