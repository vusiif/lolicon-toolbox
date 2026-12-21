#include "ThemePreviewWidget.h"

#include "UiTheme.h"
#include "theme/ThemeColorMath.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <array>

namespace ui {

ThemePreviewWidget::ThemePreviewWidget(const bool darkMode, QWidget* parent, const bool compact)
    : QWidget(parent),
      m_manifest(theme::ThemeManifest::builtinClassic()),
      m_darkMode(darkMode),
      m_compact(compact)
{
    if (m_compact) {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMinimumSize(130, 84);
        setFixedHeight(92);
    } else {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setMinimumSize(230, 178);
        setFixedHeight(196);
    }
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
    return m_compact ? QSize{156, 92} : QSize{320, 196};
}

QSize ThemePreviewWidget::minimumSizeHint() const
{
    return m_compact ? QSize{130, 84} : QSize{230, 178};
}

void ThemePreviewWidget::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    const theme::ThemePalette p = m_manifest.effectivePalette(m_darkMode, m_accentId);
    const theme::ThemeMetrics& m = m_manifest.metrics;
    const QString& shell = m_manifest.layout.shell;
    const QString& homeLayout = m_manifest.layout.homeLayout;
    const qreal scale = m_compact ? 0.56 : 1.0;
    const qreal rSm = std::clamp(m.radiusSm * scale, 0.0, 6.0);
    const qreal rMd = std::clamp(m.radiusMd * scale, 0.0, 8.0);
    const qreal rLg = std::clamp(m.radiusLg * scale, 0.0, 12.0);
    const qreal bw = std::max<qreal>(0.8, m.borderWidth * (m_compact ? 0.8 : 1.0));

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF outer = QRectF(rect()).adjusted(1.0, 1.0, -1.0, -1.0);
    QPainterPath clip;
    clip.addRoundedRect(outer, rLg, rLg);
    painter.save();
    painter.setClipPath(clip);

    // Base window shell background
    painter.fillRect(outer, p.shellBg);

    // Top title bar strip
    const qreal titleH = m_compact ? 13.0 : 22.0;
    const QRectF titleRect(outer.left(), outer.top(), outer.width(), titleH);
    painter.fillRect(titleRect, p.shellBg);

    const qreal logoSz = m_compact ? 7.0 : 12.0;
    const QRectF logoRect(titleRect.left() + (m_compact ? 5.0 : 8.0),
                          titleRect.top() + (titleH - logoSz) * 0.5, logoSz, logoSz);
    painter.setPen(Qt::NoPen);
    painter.setBrush(p.primary);
    painter.drawRoundedRect(logoRect, m_compact ? 2.0 : 3.0, m_compact ? 2.0 : 3.0);

    if (!m_compact) {
        QFont titleFont = font();
        titleFont.setPointSize(7);
        titleFont.setBold(true);
        painter.setFont(titleFont);
        painter.setPen(p.textPrimary);
        const QString modeText = m_darkMode ? QStringLiteral("DARK") : QStringLiteral("LIGHT");
        const qreal modeX = logoRect.right() + 6.0;
        const int modeW = QFontMetrics(titleFont).horizontalAdvance(modeText);
        painter.drawText(QRectF(modeX, titleRect.top(), modeW + 4.0, titleH),
                         Qt::AlignVCenter | Qt::AlignLeft,
                         modeText);

        QFont tagFont = ui::monoFont(7, false);
        painter.setFont(tagFont);
        painter.setPen(p.textMuted);
        const qreal tagLeft = modeX + modeW + 10.0;
        const qreal tagRight = titleRect.right() - 8.0;
        const int availTagW = std::max(0, static_cast<int>(tagRight - tagLeft));
        if (availTagW > 18) {
            const QString rawTag = shell + QStringLiteral(" · ") + homeLayout;
            const QString elidedTag = QFontMetrics(tagFont).elidedText(rawTag, Qt::ElideRight, availTagW);
            painter.drawText(QRectF(tagLeft, titleRect.top(), availTagW, titleH),
                             Qt::AlignVCenter | Qt::AlignRight,
                             elidedTag);
        }
    } else {
        // Mini window control dots on top-right
        painter.setBrush(p.borderStrong);
        for (int i = 0; i < 3; ++i) {
            painter.drawEllipse(QPointF(titleRect.right() - 7 - i * 6, titleRect.center().y()), 1.6, 1.6);
        }
    }

    const QRectF body(outer.left(), titleRect.bottom(), outer.width(), outer.height() - titleH);

    // Left navigation region depends on shell
    const bool isTopNav = (shell == QLatin1String("top-nav"));
    const bool isRailDrawer = (shell == QLatin1String("rail-drawer"));
    const bool isWorkbench = (shell == QLatin1String("workbench"));
    const bool isInset = (shell == QLatin1String("inset-canvas"));

    qreal navWidth = 0.0;
    if (isTopNav) {
        navWidth = 0.0; // Zero left sidebar!
    } else if (isRailDrawer) {
        const qreal railW = m_compact ? 13.0 : 22.0;
        const qreal drawerW = m_compact ? 32.0 : 54.0;
        navWidth = railW + drawerW;
        const QRectF railRect(body.left(), body.top(), railW, body.height());
        const QRectF drawerRect(railRect.right(), body.top(), drawerW, body.height());
        painter.fillRect(railRect, p.shellBg);
        painter.fillRect(drawerRect, p.wellBg);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(railRect.topRight(), railRect.bottomRight());
        painter.drawLine(drawerRect.topRight(), drawerRect.bottomRight());

        const int iconCount = m_compact ? 3 : 4;
        for (int i = 0; i < iconCount; ++i) {
            const qreal sz = m_compact ? 7.0 : 12.0;
            const QRectF iconBox(railRect.left() + (railW - sz) * 0.5,
                                 railRect.top() + (m_compact ? 5 : 8) + i * (m_compact ? 12 : 18), sz, sz);
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 1 ? p.primary : p.borderStrong);
            painter.drawRoundedRect(iconBox, rSm * 0.5, rSm * 0.5);
        }
        for (int i = 0; i < iconCount; ++i) {
            const qreal rh = m_compact ? 7.0 : 11.0;
            const QRectF row(drawerRect.left() + 3,
                             drawerRect.top() + (m_compact ? 6 : 10) + i * (m_compact ? 11 : 16),
                             drawerRect.width() - 6, rh);
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 0 ? p.primaryTint : Qt::transparent);
            painter.drawRoundedRect(row, rSm * 0.5, rSm * 0.5);
            if (i == 0) {
                painter.setBrush(p.primary);
                painter.drawRect(QRectF(row.left(), row.top() + 1, 2, row.height() - 2));
            }
            painter.setBrush(i == 0 ? p.primaryTintText : p.textSecondary);
            painter.drawRoundedRect(QRectF(row.left() + 4, row.center().y() - 1.2, row.width() - 9, 2.4), 1.0, 1.0);
        }
    } else if (isWorkbench) {
        navWidth = m_compact ? 40.0 : 66.0;
        const QRectF navRect(body.left(), body.top(), navWidth, body.height());
        painter.fillRect(navRect, p.shellBg);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(navRect.topRight(), navRect.bottomRight());

        // Inline filter box at top of workbench sidebar
        const QRectF filterBox(navRect.left() + 4, navRect.top() + 4, navRect.width() - 8, m_compact ? 8 : 13);
        painter.setPen(QPen(p.border, bw));
        painter.setBrush(p.wellBg);
        painter.drawRoundedRect(filterBox, rSm, rSm);

        // Dense rows
        const int rows = m_compact ? 4 : 6;
        qreal y = filterBox.bottom() + (m_compact ? 5 : 8);
        for (int i = 0; i < rows; ++i) {
            const qreal rh = m_compact ? 6.0 : 10.0;
            const QRectF row(navRect.left() + 4, y, navRect.width() - 8, rh);
            painter.setPen(Qt::NoPen);
            if (i == 1) {
                painter.setBrush(p.primaryTint);
                painter.drawRoundedRect(row, rSm * 0.5, rSm * 0.5);
                painter.setBrush(p.primary);
                painter.drawRect(QRectF(row.left(), row.top() + 1, 2, row.height() - 2));
            }
            painter.setBrush(i == 1 ? p.primaryTintText : (i == 0 ? p.textMuted : p.textSecondary));
            painter.drawRoundedRect(QRectF(row.left() + 5, row.center().y() - 1.1,
                                           (i == 0 ? row.width() * 0.45 : row.width() - 10), 2.2), 1.0, 1.0);
            y += rh + (m_compact ? 4 : 6);
        }
    } else {
        navWidth = m_compact ? 36.0 : 62.0;
        const QRectF navRect(body.left(), body.top(), navWidth, body.height());
        painter.fillRect(navRect, p.shellBg);
        const int rows = m_compact ? 4 : 5;
        for (int i = 0; i < rows; ++i) {
            const qreal rh = m_compact ? 7.5 : 12.0;
            const QRectF row(navRect.left() + 4, navRect.top() + (m_compact ? 5 : 8) + i * (m_compact ? 11 : 17),
                             navRect.width() - 8, rh);
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 0 ? p.primaryTint : Qt::transparent);
            painter.drawRoundedRect(row, rSm, rSm);
            if (i == 0) {
                painter.setBrush(p.primary);
                painter.drawRoundedRect(QRectF(row.left() + 1.5, row.top() + 1.5, 2.0, rh - 3.0), 1, 1);
            }
            painter.setBrush(i == 0 ? p.primaryTintText : p.textSecondary);
            painter.drawRoundedRect(QRectF(row.left() + 6, row.center().y() - 1.2, row.width() - 10, 2.4), 1.0, 1.0);
        }
    }

    // Canvas rect
    QRectF canvas(body.left() + navWidth, body.top(), body.width() - navWidth, body.height());
    if (isInset) {
        const qreal pad = m_compact ? 5.0 : 8.0;
        canvas.adjust(pad * 0.6, pad * 0.4, -pad, -pad);
    }
    const qreal canvasRadius = isInset ? std::max<qreal>(rLg, m_compact ? 6.0 : 10.0)
                                       : ((isRailDrawer || isWorkbench || isTopNav) ? 0.0 : rMd);
    painter.setPen(QPen(isInset ? p.borderStrong : p.border, bw));
    painter.setBrush(p.canvasBg);
    painter.drawRoundedRect(canvas, canvasRadius, canvasRadius);

    // Top bar inside canvas
    qreal contentTop = canvas.top() + (m_compact ? 5.0 : 8.0);
    qreal contentBottom = canvas.bottom() - (m_compact ? 4.0 : 8.0);

    if (isTopNav) {
        // ShellTopBar strip above TopNavBar (matches actual top-nav shell chrome)
        const qreal shellTopH = m_compact ? 7.0 : 12.0;
        const QRectF shellTopRect(canvas.left() + 1, canvas.top() + 1, canvas.width() - 2, shellTopH);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.surfaceBg);
        painter.drawRect(shellTopRect);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(QPointF(canvas.left() + 1, shellTopRect.bottom()), QPointF(canvas.right() - 1, shellTopRect.bottom()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.textSecondary);
        painter.drawRoundedRect(QRectF(shellTopRect.left() + (m_compact ? 5 : 9), shellTopRect.center().y() - 1.2,
                                       m_compact ? 22 : 38, 2.4), 1.0, 1.0);
        if (m_manifest.accents.size() >= 2) {
            qreal dx = shellTopRect.right() - (m_compact ? 6 : 10);
            const int count = std::min(static_cast<int>(m_manifest.accents.size()), 4);
            for (int i = count - 1; i >= 0; --i) {
                const auto& preset = m_manifest.accents.at(i);
                painter.setBrush(m_darkMode ? preset.dark : preset.light);
                const qreal dr = m_compact ? 1.5 : 2.3;
                painter.drawEllipse(QPointF(dx, shellTopRect.center().y()), dr, dr);
                dx -= (m_compact ? 4.5 : 7.0);
            }
        }

        const qreal barH = m_compact ? 11.0 : 18.0;
        const QRectF barRect(canvas.left() + 1, shellTopRect.bottom(), canvas.width() - 2, barH);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.shellBg);
        painter.drawRect(barRect);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(QPointF(canvas.left() + 1, barRect.bottom()), QPointF(canvas.right() - 1, barRect.bottom()));

        // Horizontal category tabs
        qreal tx = barRect.left() + (m_compact ? 6 : 10);
        const int tabCount = m_compact ? 4 : 5;
        for (int i = 0; i < tabCount; ++i) {
            const qreal tw = m_compact ? 16.0 : 28.0;
            if (tx + tw > barRect.right() - 6.0) break;
            painter.setPen(Qt::NoPen);
            painter.setBrush(i == 0 ? p.primary : p.textMuted);
            painter.drawRoundedRect(QRectF(tx, barRect.center().y() - 1.5, tw, 2.8), 1.2, 1.2);
            if (i == 0) {
                painter.drawRect(QRectF(tx, barRect.bottom() - 2.0, tw, 2.0));
            }
            tx += tw + (m_compact ? 5 : 9);
        }
        contentTop = barRect.bottom() + (m_compact ? 4.0 : 7.0);
    } else if (shell != QLatin1String("classic")) {
        const qreal barH = m_compact ? 10.0 : 18.0;
        const QRectF barRect(canvas.left() + 1, canvas.top() + 1, canvas.width() - 2, barH);
        painter.setPen(Qt::NoPen);
        painter.setBrush(isInset ? p.canvasBg : p.surfaceBg);
        painter.drawRect(barRect);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(QPointF(canvas.left() + 1, barRect.bottom()), QPointF(canvas.right() - 1, barRect.bottom()));

        painter.setPen(Qt::NoPen);
        painter.setBrush(p.textSecondary);
        painter.drawRoundedRect(QRectF(barRect.left() + 6, barRect.center().y() - 1.5, m_compact ? 22 : 36, 3.0), 1.2, 1.2);

        if (m_manifest.accents.size() >= 2) {
            qreal dx = barRect.right() - (m_compact ? 18 : 36);
            const int count = std::min(static_cast<int>(m_manifest.accents.size()), 4);
            for (int i = count - 1; i >= 0; --i) {
                const auto& preset = m_manifest.accents.at(i);
                painter.setBrush(m_darkMode ? preset.dark : preset.light);
                painter.drawEllipse(QPointF(dx, barRect.center().y()), m_compact ? 2.0 : 3.2, m_compact ? 2.0 : 3.2);
                dx -= (m_compact ? 6 : 9);
            }
        }
        contentTop = barRect.bottom() + (m_compact ? 4.0 : 7.0);
    }

    // Bottom IDE status bar for workbench
    if (isWorkbench) {
        const qreal statusH = m_compact ? 8.0 : 13.0;
        const QRectF statusRect(canvas.left() + 1, canvas.bottom() - statusH - 1, canvas.width() - 2, statusH);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.wellBg);
        painter.drawRect(statusRect);
        painter.setPen(QPen(p.border, bw));
        painter.drawLine(QPointF(canvas.left() + 1, statusRect.top()), QPointF(canvas.right() - 1, statusRect.top()));
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.primary);
        painter.drawEllipse(QPointF(statusRect.left() + 6, statusRect.center().y()), m_compact ? 1.5 : 2.2, m_compact ? 1.5 : 2.2);
        painter.setBrush(p.textSecondary);
        painter.drawRoundedRect(QRectF(statusRect.left() + 11, statusRect.center().y() - 1.2, m_compact ? 24 : 42, 2.4), 1.0, 1.0);
        painter.setBrush(p.success);
        painter.drawRoundedRect(QRectF(statusRect.right() - (m_compact ? 22 : 36), statusRect.center().y() - 1.2,
                                       m_compact ? 18 : 30, 2.4), 1.0, 1.0);
        contentBottom = statusRect.top() - (m_compact ? 3.0 : 6.0);
    }

    // Content area inside canvas
    const qreal sidePad = isTopNav ? (m_compact ? 14.0 : 26.0) : (m_compact ? 6.0 : 9.0);
    const QRectF inner(canvas.left() + sidePad, contentTop, canvas.width() - sidePad * 2.0,
                       std::max<qreal>(12.0, contentBottom - contentTop));

    qreal gridTop = inner.top();

    if (homeLayout == QLatin1String("bento")) {
        // Tinted Hero Banner
        const qreal heroH = m_compact ? 13.0 : 24.0;
        const QRectF hero(inner.left(), inner.top(), inner.width(), heroH);
        painter.setPen(QPen(theme::ThemeColorMath::blend(p.border, p.primary, 0.35), bw));
        painter.setBrush(p.primaryTint);
        painter.drawRoundedRect(hero, rLg, rLg);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.primary);
        painter.drawRoundedRect(QRectF(hero.left() + 4, hero.center().y() - (m_compact ? 3.0 : 5.0),
                                       m_compact ? 6 : 10, m_compact ? 6 : 10), rSm, rSm);
        painter.setBrush(p.primaryTintText);
        painter.drawRoundedRect(QRectF(hero.left() + (m_compact ? 13 : 19), hero.center().y() - 1.8,
                                       hero.width() * 0.42, m_compact ? 2.4 : 3.6), 1.5, 1.5);
        gridTop = hero.bottom() + (m_compact ? 3.0 : 5.0);

        // Search bar below Bento Hero
        const qreal barH = m_compact ? 7.0 : 12.0;
        const QRectF searchBar(inner.left(), gridTop, inner.width(), barH);
        painter.setPen(QPen(p.border, bw));
        painter.setBrush(p.surfaceBg);
        painter.drawRoundedRect(searchBar, rMd, rMd);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.textMuted);
        painter.drawRoundedRect(QRectF(searchBar.left() + 5, searchBar.center().y() - 1.0,
                                       searchBar.width() * 0.30, 2.0), 1.0, 1.0);
        gridTop = searchBar.bottom() + (m_compact ? 3.0 : 5.0);
    } else if (homeLayout == QLatin1String("workbench")) {
        // Workbench telemetry strip + search bar
        const qreal stripH = m_compact ? 6.0 : 10.0;
        const QRectF strip(inner.left(), inner.top(), inner.width(), stripH);
        painter.setPen(QPen(p.border, bw));
        painter.setBrush(p.wellBg);
        painter.drawRoundedRect(strip, rSm, rSm);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.primary);
        painter.drawEllipse(QPointF(strip.left() + 4.5, strip.center().y()), m_compact ? 1.2 : 1.8, m_compact ? 1.2 : 1.8);
        painter.setBrush(p.textSecondary);
        painter.drawRoundedRect(QRectF(strip.left() + 9, strip.center().y() - 1.0,
                                       strip.width() * 0.36, 2.0), 1.0, 1.0);
        painter.setBrush(p.success);
        painter.drawRoundedRect(QRectF(strip.right() - (m_compact ? 12 : 20), strip.center().y() - 1.0,
                                       m_compact ? 9 : 16, 2.0), 1.0, 1.0);
        gridTop = strip.bottom() + (m_compact ? 2.5 : 4.0);

        const qreal barH = m_compact ? 7.0 : 12.0;
        const QRectF searchBar(inner.left(), gridTop, inner.width(), barH);
        painter.setPen(QPen(p.border, bw));
        painter.setBrush(p.surfaceBg);
        painter.drawRoundedRect(searchBar, rSm, rSm);
        gridTop = searchBar.bottom() + (m_compact ? 3.0 : 5.0);
    } else {
        // Mini search / telemetry bar
        const qreal barH = m_compact ? 9.0 : 15.0;
        const QRectF searchBar(inner.left(), inner.top(), inner.width(), barH);
        painter.setPen(QPen(p.border, bw));
        painter.setBrush(p.surfaceBg);
        painter.drawRoundedRect(searchBar, rMd, rMd);

        const qreal ctaW = m_compact ? 18.0 : 31.0;
        const QRectF ctaRect(searchBar.right() - ctaW - 2, searchBar.top() + 2, ctaW, barH - 4);
        painter.setPen(Qt::NoPen);
        painter.setBrush(p.primary);
        const qreal pillR = (m.buttonStyle == QLatin1String("pill")) ? (ctaRect.height() * 0.5) : rSm;
        painter.drawRoundedRect(ctaRect, pillR, pillR);
        gridTop = searchBar.bottom() + (m_compact ? 4.0 : 7.0);
    }

    const qreal chipReserve = m_compact ? 2.0 : 18.0;
    const QRectF gridArea(inner.left(), gridTop, inner.width(),
                          std::max<qreal>(12.0, inner.bottom() - gridTop - chipReserve));
    const qreal cardR = (homeLayout == QLatin1String("matrix")) ? std::min<qreal>(rSm, 2.0) : rMd;

    if (homeLayout == QLatin1String("list")) {
        const int rows = 3;
        const qreal gap = m_compact ? 2.5 : 4.0;
        const qreal rh = (gridArea.height() - gap * (rows - 1)) / rows;
        for (int r = 0; r < rows; ++r) {
            const QRectF card(gridArea.left(), gridArea.top() + r * (rh + gap), gridArea.width(), rh);
            painter.setPen(QPen(r == 0 ? p.primary : p.border, bw));
            painter.setBrush(p.surfaceBg);
            painter.drawRoundedRect(card, cardR, cardR);
            painter.setPen(Qt::NoPen);
            painter.setBrush(p.textPrimary);
            painter.drawRoundedRect(QRectF(card.left() + 6, card.center().y() - 1.5, card.width() * 0.45, 2.6), 1.0, 1.0);
        }
    } else {
        const int cols = (homeLayout == QLatin1String("matrix")) ? 3 : 2;
        const int rows = 2;
        const qreal gap = (homeLayout == QLatin1String("chapters")) ? (m_compact ? 4.0 : 7.0) : (m_compact ? 3.0 : 5.0);
        const qreal cw = (gridArea.width() - gap * (cols - 1)) / cols;
        const qreal ch = (gridArea.height() - gap * (rows - 1)) / rows;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                const QRectF card(gridArea.left() + c * (cw + gap), gridArea.top() + r * (ch + gap), cw, ch);
                painter.setPen(QPen((r == 0 && c == 0) ? p.primary : p.border, bw));
                painter.setBrush(p.surfaceBg);
                painter.drawRoundedRect(card, cardR, cardR);

                painter.setPen(Qt::NoPen);
                if (homeLayout == QLatin1String("chapters")) {
                    // Left editorial accent stripe
                    painter.setBrush((r == 0 && c == 0) ? p.primary : p.borderStrong);
                    painter.drawRect(QRectF(card.left() + 1, card.top() + 2, 2.0, card.height() - 4));
                }
                painter.setBrush(p.primaryTint);
                const qreal bSz = m_compact ? 5.5 : 10.0;
                const qreal badgeLeft = card.left() + (homeLayout == QLatin1String("chapters") ? 5.0 : 4.0);
                painter.drawRoundedRect(QRectF(badgeLeft, card.top() + 4, bSz, bSz), cardR * 0.5, cardR * 0.5);
                if (homeLayout == QLatin1String("matrix") || homeLayout == QLatin1String("workbench")) {
                    // Index number badge pill ("01", "#01")
                    const qreal idxW = m_compact ? 6.0 : 10.0;
                    const qreal idxH = m_compact ? 3.5 : 6.0;
                    const qreal idxLeft = badgeLeft + bSz + 2.5;
                    painter.setBrush(homeLayout == QLatin1String("matrix") ? p.primary : p.wellBg);
                    painter.drawRoundedRect(QRectF(idxLeft, card.top() + (m_compact ? 5.0 : 6.0), idxW, idxH), 1.5, 1.5);
                    painter.setBrush(p.textPrimary);
                    painter.drawRoundedRect(QRectF(idxLeft + idxW + 2.5, card.top() + 5.5,
                                                   std::max<qreal>(4.0, cw - bSz - idxW - 14.0), m_compact ? 2.2 : 3.0), 1.0, 1.0);
                } else {
                    painter.setBrush(p.textPrimary);
                    painter.drawRoundedRect(QRectF(badgeLeft + bSz + 3.0, card.top() + 5.5,
                                                   std::max<qreal>(6.0, cw - bSz - 12.0), m_compact ? 2.2 : 3.0), 1.0, 1.0);
                }
                if (!m_compact && ch > 22) {
                    painter.setBrush(p.textSecondary);
                    painter.drawRoundedRect(QRectF(card.left() + 5, card.top() + 19,
                                                   std::max<qreal>(8.0, cw - 12), 2.4), 1.0, 1.0);
                }
            }
        }
    }

    // Bottom semantic chips (only in full studio preview)
    if (!m_compact) {
        const qreal chipY = inner.bottom() - 12;
        const std::array<QColor, 4> chips = {p.primary, p.success, p.warning, p.danger};
        qreal cx = inner.left();
        for (const QColor& col : chips) {
            painter.setPen(QPen(p.borderStrong, 0.7));
            painter.setBrush(col);
            painter.drawRoundedRect(QRectF(cx, chipY, 22, 9), rSm, rSm);
            cx += 26;
        }
    }

    painter.restore();

    // Outer frame border
    painter.setPen(QPen(p.borderStrong, 1.1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(outer, rLg, rLg);
}

}  // namespace ui
