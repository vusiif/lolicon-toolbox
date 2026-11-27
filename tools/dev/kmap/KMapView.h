#pragma once

#include "KMapTypes.h"
#include <QWidget>
#include <vector>

namespace kmap {

class KMapView : public QWidget {
    Q_OBJECT

public:
    explicit KMapView(QWidget* parent = nullptr);
    ~KMapView() override = default;

    void setVariableCount(int varCount, const std::vector<QString>& varNames = {});
    void setCellStates(const std::vector<CellState>& states);
    void setCellState(int minterm, CellState state);
    void setSolution(const KMapSolution& sol);
    void setHighlightedImplicant(int index);

    const std::vector<CellState>& cellStates() const { return m_cellStates; }
    int variableCount() const { return m_varCount; }

signals:
    void cellStateChanged(int minterm, CellState state);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    QSize sizeHint() const override;

private:
    struct MapLayout {
        int subMaps = 1;
        int subMapRows = 1;
        int subMapCols = 1;
        int rowBits = 1;
        int colBits = 1;
        int subMapBits = 0;
    };

    MapLayout calculateLayout() const;
    int getMintermAt(const QPoint& pt) const;
    void drawSubMap(QPainter& p, int subMapIdx, const QRect& bounds, const MapLayout& layout);
    void drawImplicantLoops(QPainter& p, const Implicant& imp, int subMapIdx, const QRect& gridRect, int rows, int cols, int subMapBitVal);

    int m_varCount = 4;
    std::vector<QString> m_varNames = {"A", "B", "C", "D"};
    std::vector<CellState> m_cellStates;
    KMapSolution m_solution;
    int m_highlightedImplicant = -1;

    // Cache cell rectangles for hit-testing: minterm -> QRect
    std::vector<QRect> m_cellRects;
};

} // namespace kmap
