#include "ThemePreviewWidget.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace theme_studio {

ThemePreviewWidget::ThemePreviewWidget(const bool darkMode, QWidget* parent)
    : QWidget(parent), m_manifest(theme::ThemeManifest::builtinClassic()), m_darkMode(darkMode)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setMinimumSize(230, 178);
    setFixedHeight(196);
}

void ThemePreviewWidget::setManifest(const theme::ThemeManifest& manifest, const QString& accentId)
{
    m_manifest = manifest;
    m_accentId = accentId;
    update();
}

void ThemePreviewWidget::setDarkMode(const bool darkMode)
{
    if (m_darkMode == darkMode) return;
    m_darkMode = darkMode;
    update();
}

QSize ThemePreviewWidget::sizeHint() const
{
    return {320, 196};
}

QSize ThemePreviewWidget::minimumSizeHint() const
{
    return {230, 178};
}

void ThemePreviewWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    const theme::ThemePalette p = m_manifest.effectivePalette(m_darkMode, m_accentId);
    const theme::ThemeMetrics& m = m_manifest.metrics;
    const QString& shell = m_manifest.layout.shell;
    const QString& homeLayout = m_manifest.layout.homeLayout;
    const qreal rSm = std::clamp(m.radiusSm, 0, 8);
    const qreal rMd = std::clamp(m.radiusMd, 0, 10);
    const qreal rLg = std::clamp(m.radiusLg, 0, 14);
    const qreal bw = std::max(1, m.borderWidth);

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF outer = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    QPainterPath clip;
    clip.addRoundedRect(outer, rLg, rLg);
    painter.save();
    painter.setClipPath(clip);

    // Window base shell background
    painter.fillRect(outer, p.shellBg);

    // Top titlebar strip
    const qreal titleH = 22.0;
    const QRectF titleRect(outer.left(), outer.top(), outer.width(), titleH);
    painter.fillRect(titleRect, p.shellBg);

    // Mini app logo square + title
    const QRectF logoRect(titleRect.left() + 8, titleRect.top() + 5, 12, 12);
    painter.setPen(Qt::NoPen);
    painter.setBrush(p.primary);
    painter.drawRoundedRect(logoRect, 3, 3);

    QFont titleFont = font();
    titleFont.setPointSize(7);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(p.textPrimary);
    painter.drawText(QRectF(logoRect.right() + 6, titleRect.top(), 110, titleH),
                     Qt::AlignVCenter | Qt::AlignLeft,
                     m_darkMode ? QStringLiteral("DARK") : QStringLiteral("LIGHT"));

    // Right badge: shell / home_layout
    QFont tagFont(QStringLiteral("Consolas"));
    tagFont.setPointSize(7);
    painter.setFont(tagFont);
    painter.setPen(p.textMuted);
    painter.drawText(QRectF(titleRect.left() + 80, titleRect.top(), titleRect.width() - 90, titleH),
                     Qt::AlignVCenter | Qt::AlignRight,
                     shell + QStringLiteral(" · ") + homeLayout);

    // Body area below title bar
    const QRectF body(outer.left(), titleRect.bottom(), outer.width(), outer.height() - titleH);

    // Left navigation region depends on shell
    qreal navWidth = 0.0;
    if (shell == QLatin1String("rail-drawer")) {
        const qreal railW = 22.0;
        const qreal drawerW = 54.0;
        navWidth = railW + drawerW;
        const QRectF railRect(body.left(), body.top(), railW, body.height());
        const QRectF drawerRect(railRect.right(), body.top(), drawerW, body.height());
        painter.fillRect(railRect, p.shellBg);
        painter.fillRect(drawerRect, p.wellBg);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(railRect.topRight(), railRect.bottomRight());
        painter.drawLine(drawerRect.topRight(), drawerRect.bottomRight());

        // Rail dots/icons
        for (int i = 0; i < 4; ++i) {
            const QRectF iconBox(railRect.left() + 5, railRect.top() + 8 + i * 18, 12, 12);
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 1 ? p.primary : p.borderStrong);
            painter.drawRoundedRect(iconBox, rSm * 0.5, rSm * 0.5);
        }
        // Drawer rows
        for (int i = 0; i < 4; ++i) {
            const QRectF row(drawerRect.left() + 5, drawerRect.top() + 10 + i * 16, drawerRect.width() - 10, 11);
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 0 ? p.primaryTint : Qt::transparent);
            painter.drawRoundedRect(row, rSm * 0.5, rSm * 0.5);
            if (i == 0) {
                painter.setBrush(p.primary);
                painter.drawRect(QRectF(row.left(), row.top() + 1, 2, row.height() - 2));
            }
            painter.setBrush(i == 0 ? p.primaryTintText : p.textSecondary);
            painter.drawRoundedRect(QRectF(row.left() + 6, row.top() + 4, row.width() - 14, 3), 1.5, 1.5);
        }
    } else {
        navWidth = 62.0;
        const QRectF navRect(body.left(), body.top(), navWidth, body.height());
        painter.fillRect(navRect, p.shellBg);
        for (int i = 0; i < 5; ++i) {
            const QRectF row(navRect.left() + 6, navRect.top() + 8 + i * 17, navRect.width() - 12, 12);
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 0 ? p.primaryTint : Qt::transparent);
            painter.drawRoundedRect(row, rSm, rSm);
            if (i == 0) {
                painter.setBrush(p.primary);
                painter.drawRoundedRect(QRectF(row.left() + 2, row.top() + 3, 2.5, 6), 1, 1);
            }
            painter.setBrush(i == 0 ? p.primaryTintText : p.textSecondary);
            painter.drawRoundedRect(QRectF(row.left() + 9, row.top() + 4.5, row.width() - 16, 3), 1.5, 1.5);
        }
    }

    // Canvas rect
    const bool isInset = (shell == QLatin1String("inset-canvas"));
    QRectF canvas(body.left() + navWidth, body.top(), body.width() - navWidth, body.height());
    if (isInset) {
        canvas.adjust(4, 2, -7, -7);
    }
    const qreal canvasRadius = isInset ? rLg : (shell == QLatin1String("rail-drawer") ? 0.0 : rMd);
    painter.setPen(QPen(p.border, bw));
    painter.setBrush(p.canvasBg);
    painter.drawRoundedRect(canvas, canvasRadius, canvasRadius);

    // Optional top chrome strip inside canvas (for non-classic)
    qreal contentTop = canvas.top() + 8;
    if (shell != QLatin1String("classic")) {
        const qreal barH = 18.0;
        const QRectF barRect(canvas.left() + 1, canvas.top() + 1, canvas.width() - 2, barH);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isInset ? p.canvasBg : p.surfaceBg);
        painter.drawRect(barRect);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(QPointF(canvas.left() + 1, barRect.bottom()), QPointF(canvas.right() - 1, barRect.bottom()));

        // Breadcrumb bar line
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.textSecondary);
        painter.drawRoundedRect(QRectF(barRect.left() + 8, barRect.top() + 7, 36, 3.5), 1.5, 1.5);

        // Accent dots if >= 2 accents
        if (m_manifest.accents.size() >= 2) {
            qreal dx = barRect.right() - 36;
            const int count = std::min(static_cast<int>(m_manifest.accents.size()), 4);
            for (int i = count - 1; i >= 0; --i) {
                const auto& preset = m_manifest.accents.at(i);
                painter.setBrush(m_darkMode ? preset.dark : preset.light);
                painter.drawEllipse(QPointF(dx, barRect.center().y()), 3.2, 3.2);
                dx -= 9;
            }
        }
        // Mini search pill
        painter.setBrush(p.wellBg);
        painter.setPen(QPen(p.border, 0.8));
        painter.drawRoundedRect(QRectF(barRect.right() - 28, barRect.top() + 4, 22, 10), rSm, rSm);

        contentTop = barRect.bottom() + 7;
    }

    // Mini search bar inside canvas
    const QRectF inner(canvas.left() + 9, contentTop, canvas.width() - 18, canvas.bottom() - contentTop - 8);
    const QRectF searchBar(inner.left(), inner.top(), inner.width(), 15);
    painter.setPen(QPen(p.border, bw));
    painter.setBrush(p.surfaceBg);
    painter.drawRoundedRect(searchBar, rMd, rMd);

    // Primary pill button on right of search bar
    const QRectF ctaRect(searchBar.right() - 34, searchBar.top() + 2.5, 31, 10);
    painter.setPen(Qt::NoPen);
    painter.setBrush(p.primary);
    painter.drawRoundedRect(ctaRect, rSm, rSm);
    painter.setBrush(p.primaryText);
    painter.drawRoundedRect(QRectF(ctaRect.left() + 7, ctaRect.top() + 3.5, 17, 3), 1.5, 1.5);

    // Cards / Matrix / List area
    const QRectF gridArea(inner.left(), searchBar.bottom() + 7, inner.width(), inner.bottom() - searchBar.bottom() - 24);
    const qreal cardR = (homeLayout == QLatin1String("matrix")) ? std::min(rSm, 2.5) : rMd;

    if (homeLayout == QLatin1String("list")) {
        const int rows = 3;
        const qreal gap = 4.0;
        const qreal rh = (gridArea.height() - gap * (rows - 1)) / rows;
        for (int r = 0; r < rows; ++r) {
            const QRectF card(gridArea.left(), gridArea.top() + r * (rh + gap), gridArea.width(), rh);
            painter.setPen(QPen(r == 0 ? p.primary : p.border, bw));
            painter.setBrush(p.surfaceBg);
            painter.drawRoundedRect(card, cardR, cardR);
            painter.setPen(Qt::NoPen);
            painter.setBrush(p.primaryTint);
            painter.drawRoundedRect(QRectF(card.left() + 5, card.center().y() - 5, 10, 10), rSm * 0.6, rSm * 0.6);
            painter.setBrush(p.textPrimary);
            painter.drawRoundedRect(QRectF(card.left() + 20, card.center().y() - 4, card.width() * 0.35, 3.2), 1.5, 1.5);
            painter.setBrush(p.textMuted);
            painter.drawRoundedRect(QRectF(card.left() + 20, card.center().y() + 1.5, card.width() * 0.55, 2.5), 1.2, 1.2);
        }
    } else {
        const int cols = (homeLayout == QLatin1String("matrix")) ? 3 : 2;
        const int rows = 2;
        const qreal gap = (homeLayout == QLatin1String("chapters")) ? 7.0 : 5.0;
        const qreal cw = (gridArea.width() - gap * (cols - 1)) / cols;
        const qreal ch = (gridArea.height() - gap * (rows - 1)) / rows;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                const QRectF card(gridArea.left() + c * (cw + gap), gridArea.top() + r * (ch + gap), cw, ch);
                painter.setPen(QPen((r == 0 && c == 0) ? p.primary : p.border, bw));
                painter.setBrush(p.surfaceBg);
                painter.drawRoundedRect(card, cardR, cardR);

                painter.setPen(Qt::NoPen);
                painter.setBrush(p.primaryTint);
                painter.drawRoundedRect(QRectF(card.left() + 5, card.top() + 5, 10, 10), cardR * 0.6, cardR * 0.6);
                painter.setBrush(p.primary);
                painter.drawEllipse(QPointF(card.left() + 10, card.top() + 10), 2.3, 2.3);

                painter.setBrush(p.textPrimary);
                painter.drawRoundedRect(QRectF(card.left() + 19, card.top() + 8, std::max(10.0, cw - 25), 3.2), 1.5, 1.5);
                painter.setBrush(p.textSecondary);
                painter.drawRoundedRect(QRectF(card.left() + 5, card.top() + 20, std::max(10.0, cw - 14), 2.6), 1.2, 1.2);
            }
        }
    }

    // Bottom semantic chips (Success / Warning / Danger)
    const qreal chipY = inner.bottom() - 12;
    const QList<QColor> chips = {p.primary, p.success, p.warning, p.danger};
    qreal cx = inner.left();
    for (const QColor& col : chips) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(col);
        painter.drawRoundedRect(QRectF(cx, chipY, 22, 9), rSm, rSm);
        cx += 26;
    }

    painter.restore();

    // Outer frame border
    painter.setPen(QPen(p.borderStrong, 1.2));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(outer, rLg, rLg);
}

}  // namespace theme_studio
