#pragma once

#include "UiTheme.h"

#include <QColor>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QRect>
#include <QString>
#include <algorithm>

namespace image_common {

inline int previewRadiusMd() {
    return std::max(0, ui::activeMetrics().radiusMd);
}

inline int previewRadiusSm() {
    return std::max(0, ui::activeMetrics().radiusSm);
}

inline int previewBorderWidth() {
    return std::max(1, ui::activeMetrics().borderWidth);
}

inline QPainterPath previewFramePath(const QRect& rect, int radius = -1) {
    const int r = (radius >= 0) ? radius : previewRadiusMd();
    const qreal half = previewBorderWidth() / 2.0;
    QPainterPath path;
    path.addRoundedRect(QRectF(rect).adjusted(half, half, -half, -half), r, r);
    return path;
}

inline void paintCheckerboard(QPainter& p, const QRect& rect, int squareSize = 12) {
    const auto pal = ui::activePalette();
    const QColor c1 = pal.wellBg;
    const QColor c2 = pal.surfaceBg;
    const int sq = std::max(2, squareSize);

    p.fillRect(rect, c1);
    for (int y = rect.top(); y <= rect.bottom(); y += sq) {
        const int rowIdx = (y - rect.top()) / sq;
        for (int x = rect.left(); x <= rect.right(); x += sq) {
            const int colIdx = (x - rect.left()) / sq;
            if ((rowIdx + colIdx) % 2 == 1) {
                const int w = std::min(sq, rect.right() - x + 1);
                const int h = std::min(sq, rect.bottom() - y + 1);
                p.fillRect(x, y, w, h, c2);
            }
        }
    }
}

inline void paintPreviewFrame(QPainter& p,
                              const QRect& rect,
                              bool fillWell = true,
                              bool useStrongBorder = false) {
    const auto pal = ui::activePalette();
    const int bw = previewBorderWidth();
    const QPainterPath path = previewFramePath(rect);
    if (fillWell) {
        p.fillPath(path, pal.wellBg);
    }
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(useStrongBorder ? pal.borderStrong : pal.border, bw));
    p.drawPath(path);
}

inline void applyThumbnailPreviewStyle(QLabel* label) {
    if (!label) return;
    const auto pal = ui::activePalette();
    const auto metrics = ui::activeMetrics();
    const int bw = std::max(1, metrics.borderWidth);
    const int r = std::max(0, metrics.radiusMd);
    label->setStyleSheet(QStringLiteral(
                             "background-color: %1; border: %2px solid %3; border-radius: %4px; color: %5;")
                             .arg(pal.wellBg.name(QColor::HexArgb))
                             .arg(bw)
                             .arg(pal.border.name(QColor::HexArgb))
                             .arg(r)
                             .arg(pal.textSecondary.name(QColor::HexArgb)));
}

inline void styleThumbnailPreview(QLabel* label) {
    if (!label) return;
    applyThumbnailPreviewStyle(label);
    ui::onThemeChanged(label, [label] { applyThumbnailPreviewStyle(label); });
}

inline void applyColorSwatchStyle(QFrame* frame, const QColor& color) {
    if (!frame) return;
    const auto pal = ui::activePalette();
    const auto metrics = ui::activeMetrics();
    const int bw = std::max(1, metrics.borderWidth);
    const int r = std::max(0, metrics.radiusSm);
    const QString bg = (color.isValid() && color.alpha() > 0)
                           ? color.name(QColor::HexRgb)
                           : QStringLiteral("transparent");
    frame->setStyleSheet(QStringLiteral(
                             "background: %1; border: %2px solid %3; border-radius: %4px;")
                             .arg(bg)
                             .arg(bw)
                             .arg(pal.borderStrong.name(QColor::HexArgb))
                             .arg(r));
}

} // namespace image_common
