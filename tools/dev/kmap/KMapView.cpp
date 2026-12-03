#include "KMapView.h"
#include "KMapSolver.h"

#include <QPainter>
#include <QPalette>
#include <QMouseEvent>
#include <QResizeEvent>
#include <algorithm>

namespace kmap {

namespace {
constexpr int boardPadding = 12;
constexpr int subMapGap = 12;
constexpr int subMapInset = 8;
constexpr int labelColumnWidth = 44;
constexpr int labelRowHeight = 26;
constexpr int subMapTitleHeight = 22;
constexpr int minimumCellWidth = 34;
constexpr int preferredCellHeight = 38;
}

KMapView::KMapView(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(boardPadding * 2 + labelColumnWidth + subMapInset * 2 + minimumCellWidth * 4);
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
    setMinimumHeight(boardHeight());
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
    if (layout.subMaps > 1) {
        const int subMapWidth = labelColumnWidth + 2 * subMapInset + 4 * minimumCellWidth;
        const int twoColumnsWidth = 2 * boardPadding + 2 * subMapWidth + subMapGap;
        if (width() < twoColumnsWidth) {
            layout.subMapRows = layout.subMaps;
            layout.subMapCols = 1;
        }
    }
    return layout;
}

int KMapView::boardHeight() const {
    const auto layout = calculateLayout();
    const int title = layout.subMapBits ? subMapTitleHeight : 0;
    const int panelHeight = title + labelRowHeight + subMapInset * 2 + (1 << layout.rowBits) * preferredCellHeight;
    return boardPadding * 2 + layout.subMapRows * panelHeight + (layout.subMapRows - 1) * subMapGap;
}

QSize KMapView::sizeHint() const {
    return QSize(520, boardHeight());
}

void KMapView::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (event->oldSize().width() != event->size().width()) setMinimumHeight(boardHeight());
}

void KMapView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    const QRect bounds = rect();
    p.fillRect(bounds, palette().color(QPalette::Window));

    const auto layout = calculateLayout();
    const int total = 1 << m_varCount;
    m_cellRects.assign(total, QRect());

    const int availW = bounds.width() - boardPadding * 2;
    const int availH = bounds.height() - boardPadding * 2;

    const int subMapW = (availW - (layout.subMapCols - 1) * subMapGap) / layout.subMapCols;
    const int subMapH = (availH - (layout.subMapRows - 1) * subMapGap) / layout.subMapRows;

    for (int smR = 0; smR < layout.subMapRows; ++smR) {
        for (int smC = 0; smC < layout.subMapCols; ++smC) {
            const int smIdx = smR * layout.subMapCols + smC;
            if (smIdx >= layout.subMaps) break;

            const QRect smRect(boardPadding + smC * (subMapW + subMapGap),
                               boardPadding + smR * (subMapH + subMapGap),
                               subMapW, subMapH);
            drawSubMap(p, smIdx, smRect, layout);
        }
    }
}

void KMapView::drawSubMap(QPainter& p, int subMapIdx, const QRect& bounds, const MapLayout& layout) {
    const auto colors = palette();
    const QColor secondary = colors.color(QPalette::PlaceholderText);
    const bool dark = colors.color(QPalette::Window).lightness() < 128;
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

    const int headerH = title.isEmpty() ? 0 : subMapTitleHeight;
    if (!title.isEmpty()) {
        p.setPen(colors.color(QPalette::WindowText));
        QFont f = p.font();
        f.setBold(true);
        f.setPointSize(10);
        p.setFont(f);
        p.drawText(QRect(bounds.left(), bounds.top(), bounds.width(), headerH), Qt::AlignCenter, title);
    }

    // Grid geometry
    const int labelColW = labelColumnWidth;
    const int labelRowH = labelRowHeight;
    const int gridW = bounds.width() - labelColW - subMapInset * 2;
    const int gridH = bounds.height() - headerH - labelRowH - subMapInset * 2;

    const int cellW = std::clamp(gridW / cols, 34, 75);
    const int cellH = std::clamp(gridH / rows, 30, 65);

    const int startX = bounds.left() + (bounds.width() - (cellW * cols + labelColW)) / 2 + labelColW;
    const int startY = bounds.top() + headerH + labelRowH + subMapInset;

    // Header label: e.g. "AB \ CD"
    QString rowVarStr;
    QString colVarStr;
    const int offsetVars = layout.subMapBits;
    for (int i = 0; i < layout.rowBits; ++i) rowVarStr += m_varNames[offsetVars + i];
    for (int i = 0; i < layout.colBits; ++i) colVarStr += m_varNames[offsetVars + layout.rowBits + i];

    p.setPen(secondary);
    QFont headerFont = p.font();
    headerFont.setPointSize(8);
    headerFont.setBold(true);
    p.setFont(headerFont);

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
        p.setPen(secondary);
        p.setFont(headerFont);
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
            p.setPen(colors.color(QPalette::Mid));
            p.setBrush(colors.color(QPalette::Base));
            p.drawRect(cellRect);

            // Minterm corner label (e.g. "m5")
            p.setPen(secondary);
            QFont font = headerFont;
            font.setPointSize(7);
            font.setBold(false);
            p.setFont(font);
            // Inside the implicant loop's outline, which runs 3-5 px from the cell edge.
            p.drawText(cellRect.adjusted(7, 5, -7, -5), Qt::AlignTop | Qt::AlignRight, QString("m%1").arg(minterm));

            // Cell value
            const CellState state = (minterm < static_cast<int>(m_cellStates.size()))
                                        ? m_cellStates[minterm] : CellState::Zero;
            font.setPointSize(12);
            font.setBold(true);
            p.setFont(font);

            if (state == CellState::One) {
                p.setPen(colors.color(QPalette::Highlight));
                p.drawText(cellRect, Qt::AlignCenter, "1");
            } else if (state == CellState::DontCare) {
                p.setPen(dark ? QColor(230, 162, 60) : QColor(137, 81, 0));
                p.drawText(cellRect, Qt::AlignCenter, "X");
            } else {
                p.setPen(colors.color(QPalette::Text));
                p.drawText(cellRect, Qt::AlignCenter, "0");
            }
        }
    }

    // Draw Implicant Loops
    const QRect gridRect(startX, startY, cellW * cols, cellH * rows);
    for (size_t i = 0; i < m_solution.minimalCoverSop.size(); ++i) {
        const auto& imp = m_solution.minimalCoverSop[i];
        drawImplicantLoops(p, imp, gridRect);
    }
}

void KMapView::drawImplicantLoops(QPainter& p, const Implicant& imp, const QRect& gridRect) {
    // Collect all cell rects that belong to this implicant and are valid
    std::vector<QRect> activeRects;
    for (int m : imp.minterms) {
        if (m >= 0 && m < static_cast<int>(m_cellRects.size())) {
            const QRect r = m_cellRects[m];
            if (r.isValid() && gridRect.contains(r)) {
                activeRects.push_back(r);
            }
        }
    }

    if (activeRects.empty()) return;

    QColor c = imp.color;
    QPen pen(c, 2);
    pen.setJoinStyle(Qt::RoundJoin);
    p.setPen(pen);
    c.setAlpha(45);
    p.setBrush(c);

    // A group that wraps around the map edge is split on screen (corners, or the
    // left and right columns). One box around all of it would also cover cells
    // outside the group, so draw one loop per edge-connected cluster of cells.
    const auto touches = [](const QRect& a, const QRect& b) {
        const bool sameRow = a.top() == b.top() && (a.right() + 1 == b.left() || b.right() + 1 == a.left());
        const bool sameColumn = a.left() == b.left() && (a.bottom() + 1 == b.top() || b.bottom() + 1 == a.top());
        return sameRow || sameColumn;
    };
    std::vector<bool> placed(activeRects.size(), false);
    for (size_t start = 0; start < activeRects.size(); ++start) {
        if (placed[start]) continue;
        placed[start] = true;
        QRect bbox = activeRects[start];
        std::vector<size_t> pending{start};
        while (!pending.empty()) {
            const size_t current = pending.back();
            pending.pop_back();
            for (size_t other = 0; other < activeRects.size(); ++other) {
                if (placed[other] || !touches(activeRects[current], activeRects[other])) continue;
                placed[other] = true;
                bbox = bbox.united(activeRects[other]);
                pending.push_back(other);
            }
        }
        p.drawRoundedRect(bbox.adjusted(4, 4, -4, -4), 8, 8);
    }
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
