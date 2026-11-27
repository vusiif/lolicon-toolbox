#include "KMapView.h"
#include "KMapSolver.h"

#include <QPainter>
#include <QMouseEvent>
#include <QPainterPath>
#include <algorithm>

namespace kmap {

KMapView::KMapView(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 260);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setVariableCount(4);
}

void KMapView::setVariableCount(int varCount, const std::vector<QString>& varNames) {
    m_varCount = std::clamp(varCount, 2, 6);
    const std::vector<QString> defaultNames = {"A", "B", "C", "D", "E", "F"};
    m_varNames = defaultNames;
    if (static_cast<int>(varNames.size()) >= m_varCount) {
        for (int i = 0; i < m_varCount; ++i) {
            m_varNames[i] = varNames[i];
        }
    }
    m_varNames.resize(m_varCount);

    const int total = 1 << m_varCount;
    m_cellStates.assign(total, CellState::Zero);
    m_cellRects.assign(total, QRect());
    m_solution = {};
    update();
}

void KMapView::setCellStates(const std::vector<CellState>& states) {
    const int total = 1 << m_varCount;
    m_cellStates.assign(total, CellState::Zero);
    for (int i = 0; i < total && i < static_cast<int>(states.size()); ++i) {
        m_cellStates[i] = states[i];
    }
    update();
}

void KMapView::setCellState(int minterm, CellState state) {
    if (minterm >= 0 && minterm < static_cast<int>(m_cellStates.size())) {
        m_cellStates[minterm] = state;
        update();
    }
}

void KMapView::setSolution(const KMapSolution& sol) {
    m_solution = sol;
    update();
}

void KMapView::setHighlightedImplicant(int index) {
    m_highlightedImplicant = index;
    update();
}

KMapView::MapLayout KMapView::calculateLayout() const {
    MapLayout layout;
    if (m_varCount == 2) {
        layout.subMaps = 1;
        layout.subMapRows = 1;
        layout.subMapCols = 1;
        layout.rowBits = 1;
        layout.colBits = 1;
        layout.subMapBits = 0;
    } else if (m_varCount == 3) {
        layout.subMaps = 1;
        layout.subMapRows = 1;
        layout.subMapCols = 1;
        layout.rowBits = 1;
        layout.colBits = 2;
        layout.subMapBits = 0;
    } else if (m_varCount == 4) {
        layout.subMaps = 1;
        layout.subMapRows = 1;
        layout.subMapCols = 1;
        layout.rowBits = 2;
        layout.colBits = 2;
        layout.subMapBits = 0;
    } else if (m_varCount == 5) {
        layout.subMaps = 2;
        layout.subMapRows = 1;
        layout.subMapCols = 2;
        layout.rowBits = 2;
        layout.colBits = 2;
        layout.subMapBits = 1;
    } else { // 6 variables
        layout.subMaps = 4;
        layout.subMapRows = 2;
        layout.subMapCols = 2;
        layout.rowBits = 2;
        layout.colBits = 2;
        layout.subMapBits = 2;
    }
    return layout;
}

QSize KMapView::sizeHint() const {
    const auto layout = calculateLayout();
    const int cols = 1 << layout.colBits;
    const int rows = 1 << layout.rowBits;
    const int cellW = 48;
    const int cellH = 44;
    const int subW = (cols + 1) * cellW + 20;
    const int subH = (rows + 1) * cellH + 30;
    return QSize(subW * layout.subMapCols + 20, subH * layout.subMapRows + 20);
}

void KMapView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect bounds = rect();
    p.fillRect(bounds, QColor(28, 28, 34));

    const auto layout = calculateLayout();
    const int total = 1 << m_varCount;
    m_cellRects.assign(total, QRect());

    const int padding = 16;
    const int availW = bounds.width() - padding * 2;
    const int availH = bounds.height() - padding * 2;

    const int subMapW = availW / layout.subMapCols;
    const int subMapH = availH / layout.subMapRows;

    for (int smR = 0; smR < layout.subMapRows; ++smR) {
        for (int smC = 0; smC < layout.subMapCols; ++smC) {
            const int smIdx = smR * layout.subMapCols + smC;
            if (smIdx >= layout.subMaps) break;

            const QRect smRect(padding + smC * subMapW,
                               padding + smR * subMapH,
                               subMapW, subMapH);
            drawSubMap(p, smIdx, smRect, layout);
        }
    }
}

void KMapView::drawSubMap(QPainter& p, int subMapIdx, const QRect& bounds, const MapLayout& layout) {
    const int rows = 1 << layout.rowBits;
    const int cols = 1 << layout.colBits;

    const auto rowGrays = KMapSolver::generateGrayCode(layout.rowBits);
    const auto colGrays = KMapSolver::generateGrayCode(layout.colBits);

    // Submap title (e.g. for 5-var: A=0 or A=1)
    QString title;
    int subMapBitVal = 0;
    if (layout.subMapBits == 1) {
        subMapBitVal = subMapIdx;
        title = QString("%1 = %2").arg(m_varNames[0]).arg(subMapIdx);
    } else if (layout.subMapBits == 2) {
        const auto smGrays = KMapSolver::generateGrayCode(2);
        subMapBitVal = smGrays[subMapIdx];
        QString bStr = (subMapBitVal & 2) ? "1" : "0";
        bStr += (subMapBitVal & 1) ? "1" : "0";
        title = QString("%1%2 = %3").arg(m_varNames[0], m_varNames[1], bStr);
    }

    const int headerH = title.isEmpty() ? 0 : 22;
    if (!title.isEmpty()) {
        p.setPen(QColor(200, 200, 210));
        QFont f = p.font();
        f.setBold(true);
        f.setPointSize(10);
        p.setFont(f);
        p.drawText(QRect(bounds.left(), bounds.top(), bounds.width(), headerH), Qt::AlignCenter, title);
    }

    // Grid geometry
    const int labelColW = 44;
    const int labelRowH = 26;
    const int gridW = bounds.width() - labelColW - 16;
    const int gridH = bounds.height() - headerH - labelRowH - 16;

    const int cellW = std::clamp(gridW / cols, 34, 75);
    const int cellH = std::clamp(gridH / rows, 30, 65);

    const int startX = bounds.left() + (bounds.width() - (cellW * cols + labelColW)) / 2 + labelColW;
    const int startY = bounds.top() + headerH + labelRowH + 8;

    // Header label: e.g. "AB \ CD"
    QString rowVarStr;
    QString colVarStr;
    const int offsetVars = layout.subMapBits;
    for (int i = 0; i < layout.rowBits; ++i) rowVarStr += m_varNames[offsetVars + i];
    for (int i = 0; i < layout.colBits; ++i) colVarStr += m_varNames[offsetVars + layout.rowBits + i];

    p.setPen(QColor(160, 160, 175));
    QFont font = p.font();
    font.setPointSize(8);
    font.setBold(true);
    p.setFont(font);

    // Diagonal variable header
    p.drawText(QRect(startX - labelColW, startY - labelRowH, labelColW, labelRowH),
               Qt::AlignCenter, QString("%1 \\ %2").arg(rowVarStr, colVarStr));

    // Column Gray labels
    for (int c = 0; c < cols; ++c) {
        const int val = colGrays[c];
        QString lbl;
        for (int b = layout.colBits - 1; b >= 0; --b) {
            lbl += ((val >> b) & 1) ? '1' : '0';
        }
        const QRect colRect(startX + c * cellW, startY - labelRowH, cellW, labelRowH);
        p.drawText(colRect, Qt::AlignCenter, lbl);
    }

    // Row Gray labels & Cell rects
    for (int r = 0; r < rows; ++r) {
        const int val = rowGrays[r];
        QString lbl;
        for (int b = layout.rowBits - 1; b >= 0; --b) {
            lbl += ((val >> b) & 1) ? '1' : '0';
        }
        const QRect rowLabelRect(startX - labelColW, startY + r * cellH, labelColW, cellH);
        p.drawText(rowLabelRect, Qt::AlignCenter, lbl);

        for (int c = 0; c < cols; ++c) {
            const int cVal = colGrays[c];
            // Compute minterm index
            int minterm = 0;
            if (m_varCount == 2) {
                minterm = (val << 1) | cVal;
            } else if (m_varCount == 3) {
                minterm = (val << 2) | cVal;
            } else if (m_varCount == 4) {
                minterm = (val << 2) | cVal;
            } else if (m_varCount == 5) {
                minterm = (subMapBitVal << 4) | (val << 2) | cVal;
            } else if (m_varCount == 6) {
                minterm = (subMapBitVal << 4) | (val << 2) | cVal;
            }

            const QRect cellRect(startX + c * cellW, startY + r * cellH, cellW, cellH);
            if (minterm >= 0 && minterm < static_cast<int>(m_cellRects.size())) {
                m_cellRects[minterm] = cellRect;
            }

            // Draw Cell
            p.setPen(QColor(60, 60, 70));
            p.setBrush(QColor(36, 36, 44));
            p.drawRect(cellRect);

            // Minterm corner label (e.g. "m5")
            p.setPen(QColor(110, 110, 125));
            font.setPointSize(7);
            font.setBold(false);
            p.setFont(font);
            p.drawText(cellRect.adjusted(3, 2, -3, -2), Qt::AlignTop | Qt::AlignRight, QString("m%1").arg(minterm));

            // Cell value
            const CellState state = (minterm < static_cast<int>(m_cellStates.size()))
                                        ? m_cellStates[minterm] : CellState::Zero;
            font.setPointSize(12);
            font.setBold(true);
            p.setFont(font);

            if (state == CellState::One) {
                p.setPen(QColor(64, 158, 255));
                p.drawText(cellRect, Qt::AlignCenter, "1");
            } else if (state == CellState::DontCare) {
                p.setPen(QColor(230, 162, 60));
                p.drawText(cellRect, Qt::AlignCenter, "X");
            } else {
                p.setPen(QColor(100, 100, 115));
                p.drawText(cellRect, Qt::AlignCenter, "0");
            }
        }
    }

    // Draw Implicant Loops
    const QRect gridRect(startX, startY, cellW * cols, cellH * rows);
    for (size_t i = 0; i < m_solution.minimalCoverSop.size(); ++i) {
        const auto& imp = m_solution.minimalCoverSop[i];
        drawImplicantLoops(p, imp, subMapIdx, gridRect, rows, cols, subMapBitVal);
    }
}

void KMapView::drawImplicantLoops(QPainter& p,
                                 const Implicant& imp,
                                 int /*subMapIdx*/,
                                 const QRect& /*gridRect*/,
                                 int /*rows*/,
                                 int /*cols*/,
                                 int /*subMapBitVal*/) {
    // Collect all cell rects that belong to this implicant and are valid
    std::vector<QRect> activeRects;
    for (int m : imp.minterms) {
        if (m >= 0 && m < static_cast<int>(m_cellRects.size())) {
            const QRect r = m_cellRects[m];
            if (r.isValid() && !r.isEmpty()) {
                activeRects.push_back(r);
            }
        }
    }

    if (activeRects.empty()) return;

    // Compute bounding box of active rects in this submap
    QRect bbox = activeRects.front();
    for (const auto& r : activeRects) {
        bbox = bbox.united(r);
    }

    // Check if the minterms form a contiguous block or wrap around
    // For simplicity and clean visuals, draw rounded boxes with inset margins
    QColor c = imp.color;
    QPen pen(c, 2);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    c.setAlpha(45);
    p.setBrush(c);

    // If bbox contains exactly the same number of cells as activeRects, it's contiguous!
    // Otherwise draw individual / cluster bounds
    p.drawRoundedRect(bbox.adjusted(4, 4, -4, -4), 8, 8);
}

void KMapView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const QPoint pt = event->pos();
        for (size_t m = 0; m < m_cellRects.size(); ++m) {
            if (m_cellRects[m].contains(pt)) {
                CellState cur = m_cellStates[m];
                CellState next = CellState::Zero;
                if (cur == CellState::Zero) next = CellState::One;
                else if (cur == CellState::One) next = CellState::DontCare;
                else next = CellState::Zero;

                m_cellStates[m] = next;
                emit cellStateChanged(static_cast<int>(m), next);
                update();
                return;
            }
        }
    }
    QWidget::mousePressEvent(event);
}

} // namespace kmap
