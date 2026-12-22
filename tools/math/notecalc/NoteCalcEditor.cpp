#include "NoteCalcEditor.h"
#include "NoteCalcHighlighter.h"
#include "UiTheme.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextBlock>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>

namespace notecalc {

// --- NoteCalcTextEdit ---

NoteCalcTextEdit::NoteCalcTextEdit(QWidget* parent)
    : QPlainTextEdit(parent) {
    setFrameShape(QFrame::NoFrame);
    setLineWrapMode(QPlainTextEdit::WidgetWidth);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    setTabStopDistance(28.0);
    setViewportMargins(4, 6, 4, 6);
}

int NoteCalcTextEdit::currentBlockNumber() const {
    return textCursor().blockNumber();
}

void NoteCalcTextEdit::selectionLineRange(int* startLine, int* endLine) const {
    const QTextCursor cur = textCursor();
    if (!cur.hasSelection()) {
        if (startLine) *startLine = 0;
        if (endLine) *endLine = -1;
        return;
    }
    const int s = document()->findBlock(cur.selectionStart()).blockNumber();
    int endPos = cur.selectionEnd();
    if (endPos > cur.selectionStart() && document()->characterAt(endPos - 1) == QChar::ParagraphSeparator) {
        --endPos;
    }
    const int e = document()->findBlock(endPos).blockNumber();
    if (startLine) *startLine = s;
    if (endLine) *endLine = e;
}

void NoteCalcTextEdit::paintEvent(QPaintEvent* event) {
    QPlainTextEdit::paintEvent(event);
}

// --- NoteCalcResultPane ---

class NoteCalcResultPane : public QWidget {
public:
    explicit NoteCalcResultPane(NoteCalcTextEdit* editor, NoteCalcEditor* owner)
        : QWidget(owner), m_editor(editor), m_owner(owner) {
        setMouseTracking(true);
        setAttribute(Qt::WA_OpaquePaintEvent, false);
        setCursor(Qt::ArrowCursor);

        m_copiedResetTimer = new QTimer(this);
        m_copiedResetTimer->setSingleShot(true);
        m_copiedResetTimer->setInterval(950);
        connect(m_copiedResetTimer, &QTimer::timeout, this, [this] {
            m_copiedBlock = -1;
            update();
        });
    }

    void setLines(const QList<LineResult>& lines) {
        m_lines = lines;
        update();
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const auto p = ui::activePalette();
        painter.fillRect(rect(), p.wellBg);

        if (!m_editor) return;

        const QFont baseFont = ui::monoFont(11);
        QFont boldFont = baseFont;
        boldFont.setWeight(QFont::DemiBold);
        QFont smallFont = baseFont;
        smallFont.setPointSizeF(std::max(8.5, baseFont.pointSizeF() - 1.5));

        const int activeBlock = m_editor->currentBlockNumber();
        const int topMargin = m_editor->topViewportMargin();
        const QPointF offset = m_editor->textContentOffset();
        QTextBlock block = m_editor->firstVisibleTextBlock();

        while (block.isValid()) {
            const QRectF geom = m_editor->textBlockBoundingGeometry(block).translated(offset);
            const qreal top = geom.top() + topMargin;
            const qreal bottom = top + geom.height();
            if (top > height()) break;

            if (bottom >= 0.0) {
                const int idx = block.blockNumber();
                const QRectF rowRect(0.0, top, static_cast<qreal>(width()), geom.height());

                if (idx == activeBlock) {
                    QColor band = p.primaryTint;
                    band.setAlpha(p.surfaceBg.lightness() < 128 ? 50 : 95);
                    painter.fillRect(rowRect, band);
                }

                if (idx >= 0 && idx < m_lines.size()) {
                    const LineResult& lr = m_lines.at(idx);
                    const QRectF textRect = rowRect.adjusted(10.0, 1.0, -12.0, -1.0);

                    if (idx == m_copiedBlock && lr.hasResult) {
                        QColor pill = p.success;
                        pill.setAlpha(p.surfaceBg.lightness() < 128 ? 55 : 35);
                        painter.setPen(Qt::NoPen);
                        painter.setBrush(pill);
                        painter.drawRoundedRect(rowRect.adjusted(6.0, 2.0, -6.0, -2.0), 4.0, 4.0);
                        painter.setFont(boldFont);
                        painter.setPen(p.success);
                        const QString copiedLabel = QCoreApplication::translate("notecalc::NoteCalcEditor", "Copied");
                        painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, copiedLabel);
                    } else if (lr.hasResult) {
                        if (idx == m_hoverBlock) {
                            QColor pill = p.primaryTint;
                            pill.setAlpha(p.surfaceBg.lightness() < 128 ? 85 : 150);
                            painter.setPen(Qt::NoPen);
                            painter.setBrush(pill);
                            painter.drawRoundedRect(rowRect.adjusted(6.0, 2.0, -6.0, -2.0), 4.0, 4.0);
                        }
                        painter.setFont(boldFont);
                        if (lr.isRateDefinition || lr.isFunctionDefinition || lr.value.kind == ValueKind::Date) {
                            painter.setPen(p.success);
                        } else {
                            painter.setPen(p.primary);
                        }
                        const QFontMetrics fm(boldFont);
                        const QString elided = fm.elidedText(lr.formatted, Qt::ElideMiddle,
                                                             std::max(24, static_cast<int>(textRect.width())));
                        painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, elided);
                    } else if (lr.isError) {
                        painter.setFont(smallFont);
                        QColor errCol = p.danger;
                        errCol.setAlpha(195);
                        painter.setPen(errCol);
                        const QFontMetrics fm(smallFont);
                        const QString elided = fm.elidedText(lr.formatted, Qt::ElideRight,
                                                             std::max(24, static_cast<int>(textRect.width())));
                        painter.drawText(textRect, Qt::AlignRight | Qt::AlignVCenter, elided);
                    }
                }
            }

            block = block.next();
        }
    }

    int blockAtY(int y) const {
        if (!m_editor) return -1;
        const int topMargin = m_editor->topViewportMargin();
        const QPointF offset = m_editor->textContentOffset();
        QTextBlock block = m_editor->firstVisibleTextBlock();
        while (block.isValid()) {
            const QRectF geom = m_editor->textBlockBoundingGeometry(block).translated(offset);
            const qreal top = geom.top() + topMargin;
            const qreal bottom = top + geom.height();
            if (y >= top && y <= bottom) {
                return block.blockNumber();
            }
            if (top > height()) break;
            block = block.next();
        }
        return -1;
    }

    void mouseMoveEvent(QMouseEvent* event) override {
        const int idx = blockAtY(static_cast<int>(event->position().y()));
        if (idx != m_hoverBlock) {
            m_hoverBlock = idx;
            const bool clickable = (idx >= 0 && idx < m_lines.size() && m_lines.at(idx).hasResult);
            setCursor(clickable ? Qt::PointingHandCursor : Qt::ArrowCursor);
            update();
        }
    }

    void leaveEvent(QEvent*) override {
        if (m_hoverBlock != -1) {
            m_hoverBlock = -1;
            setCursor(Qt::ArrowCursor);
            update();
        }
    }

    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() != Qt::LeftButton) return;
        const int idx = blockAtY(static_cast<int>(event->position().y()));
        if (idx >= 0 && idx < m_lines.size() && m_lines.at(idx).hasResult) {
            const QString copyText = m_lines.at(idx).copyText;
            if (auto* cb = QGuiApplication::clipboard()) {
                cb->setText(copyText);
            }
            m_copiedBlock = idx;
            m_copiedResetTimer->start();
            update();
            if (m_owner) {
                emit m_owner->resultCopied(idx, copyText);
            }
        }
    }

    void wheelEvent(QWheelEvent* event) override {
        if (m_editor && m_editor->verticalScrollBar()) {
            QCoreApplication::sendEvent(m_editor->verticalScrollBar(), event);
        }
    }

    bool event(QEvent* ev) override {
        if (ev->type() == QEvent::ToolTip) {
            auto* helpEv = static_cast<QHelpEvent*>(ev);
            const int idx = blockAtY(helpEv->pos().y());
            if (idx >= 0 && idx < m_lines.size() && !m_lines.at(idx).tooltip.isEmpty()) {
                QToolTip::showText(helpEv->globalPos(), m_lines.at(idx).tooltip, this);
            } else {
                QToolTip::hideText();
            }
            return true;
        }
        return QWidget::event(ev);
    }

private:
    NoteCalcTextEdit* m_editor = nullptr;
    NoteCalcEditor* m_owner = nullptr;
    QList<LineResult> m_lines;
    int m_hoverBlock = -1;
    int m_copiedBlock = -1;
    QTimer* m_copiedResetTimer = nullptr;
};

// --- NoteCalcEditor ---

NoteCalcEditor::NoteCalcEditor(QWidget* parent)
    : QFrame(parent) {
    setObjectName(QStringLiteral("noteCalcEditorFrame"));
    setProperty("tbCard", true);
    setMinimumHeight(320);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(1, 1, 1, 1);
    layout->setSpacing(0);

    m_textEdit = new NoteCalcTextEdit(this);
    m_textEdit->setObjectName(QStringLiteral("noteCalcInput"));
    m_textEdit->setFont(ui::monoFont(11));

    m_divider = new QFrame(this);
    m_divider->setFixedWidth(1);
    m_divider->setFrameShape(QFrame::NoFrame);

    m_resultPane = new NoteCalcResultPane(m_textEdit, this);
    m_resultPane->setObjectName(QStringLiteral("noteCalcResults"));
    m_resultPane->setFixedWidth(200);

    layout->addWidget(m_textEdit, 1);
    layout->addWidget(m_divider);
    layout->addWidget(m_resultPane);

    m_highlighter = new NoteCalcHighlighter(m_textEdit->document());

    connect(m_textEdit, &QPlainTextEdit::textChanged, this, &NoteCalcEditor::textChanged);
    connect(m_textEdit, &QPlainTextEdit::updateRequest, this, [this](const QRect&, int) {
        m_resultPane->update();
    });
    connect(m_textEdit, &NoteCalcTextEdit::viewportRepaintNeeded, this, [this] {
        m_resultPane->update();
    });
    connect(m_textEdit->verticalScrollBar(), &QScrollBar::valueChanged, this, [this] {
        m_resultPane->update();
    });
    connect(m_textEdit, &QPlainTextEdit::cursorPositionChanged, this, [this] {
        updateActiveLineHighlight();
        m_resultPane->update();
    });
    connect(m_textEdit, &QPlainTextEdit::selectionChanged, this, &NoteCalcEditor::selectionLinesChanged);

    applyTheme();
}

QString NoteCalcEditor::text() const {
    return m_textEdit ? m_textEdit->toPlainText() : QString();
}

void NoteCalcEditor::setText(const QString& text) {
    if (!m_textEdit) return;
    if (m_textEdit->toPlainText() == text) return;
    const QSignalBlocker blocker(m_textEdit);
    m_textEdit->setPlainText(text);
    updateActiveLineHighlight();
    m_resultPane->update();
}

void NoteCalcEditor::setPlaceholderText(const QString& text) {
    if (m_textEdit) m_textEdit->setPlaceholderText(text);
}

void NoteCalcEditor::setEvaluationResult(const DocumentResult& result) {
    if (m_highlighter) {
        QSet<QString> vars;
        for (auto it = result.variables.cbegin(); it != result.variables.cend(); ++it) {
            vars.insert(it.key());
        }
        QSet<QString> funcs;
        for (auto it = result.functions.cbegin(); it != result.functions.cend(); ++it) {
            funcs.insert(it.key());
        }
        m_highlighter->setDefinedSymbols(vars, funcs, result.currencyUnitsPerUsd);
    }
    if (m_resultPane) {
        m_resultPane->setLines(result.lines);
    }
}

void NoteCalcEditor::selectionLineRange(int* startLine, int* endLine) const {
    if (m_textEdit) {
        m_textEdit->selectionLineRange(startLine, endLine);
    } else {
        if (startLine) *startLine = 0;
        if (endLine) *endLine = -1;
    }
}

bool NoteCalcEditor::hasMultiLineSelection() const {
    if (!m_textEdit || !m_textEdit->textCursor().hasSelection()) return false;
    int s = 0, e = -1;
    m_textEdit->selectionLineRange(&s, &e);
    return e > s;
}

void NoteCalcEditor::applyTheme() {
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();

    setStyleSheet(QStringLiteral(
        "QFrame#noteCalcEditorFrame {"
        "  background-color: %1;"
        "  border: %2px solid %3;"
        "  border-radius: %4px;"
        "}")
        .arg(p.surfaceBg.name())
        .arg(m.borderWidth)
        .arg(p.border.name())
        .arg(m.radiusMd));

    m_textEdit->setFont(ui::monoFont(11));
    m_textEdit->setStyleSheet(QStringLiteral(
        "QPlainTextEdit#noteCalcInput {"
        "  background-color: %1;"
        "  color: %2;"
        "  selection-background-color: %3;"
        "  selection-color: %4;"
        "  border: none;"
        "}")
        .arg(p.surfaceBg.name(), p.textPrimary.name(), p.primaryTint.name(), p.textPrimary.name()));

    m_divider->setStyleSheet(QStringLiteral("background-color: %1;").arg(p.border.name()));

    if (m_highlighter) m_highlighter->refreshTheme();
    updateActiveLineHighlight();
    if (m_resultPane) m_resultPane->update();
}

void NoteCalcEditor::resizeEvent(QResizeEvent* event) {
    QFrame::resizeEvent(event);
    updateResultPaneWidth();
}

void NoteCalcEditor::updateResultPaneWidth() {
    if (!m_resultPane) return;
    const int w = width();
    int target = 200;
    if (w < 460) {
        target = 135;
    } else if (w < 620) {
        target = 165;
    } else if (w > 960) {
        target = 230;
    }
    if (m_resultPane->width() != target) {
        m_resultPane->setFixedWidth(target);
    }
}

void NoteCalcEditor::updateActiveLineHighlight() {
    if (!m_textEdit) return;
    const auto p = ui::activePalette();
    QColor band = p.primaryTint;
    band.setAlpha(p.surfaceBg.lightness() < 128 ? 45 : 85);

    QTextEdit::ExtraSelection sel;
    sel.format.setBackground(band);
    sel.format.setProperty(QTextFormat::FullWidthSelection, true);
    sel.cursor = m_textEdit->textCursor();
    sel.cursor.clearSelection();
    m_textEdit->setExtraSelections({sel});
}

} // namespace notecalc
