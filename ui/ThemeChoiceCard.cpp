#include "ThemeChoiceCard.h"

#include "ThemePreviewWidget.h"
#include "UiTheme.h"
#include "theme/ThemeColorMath.h"

#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <algorithm>

QString ThemeChoiceCard::localizedShellName(const QString& shellId)
{
    if (shellId == QLatin1String("classic")) return tr("Classic");
    if (shellId == QLatin1String("workbench") || shellId == QLatin1String("sidebar")) return tr("Workbench");
    if (shellId == QLatin1String("top-nav")) return tr("Top Nav");
    if (shellId == QLatin1String("rail-drawer")) return tr("Rail + Drawer");
    if (shellId == QLatin1String("inset-canvas")) return tr("Inset Canvas");
    return shellId;
}

ThemeChoiceCard::ThemeChoiceCard(const theme::ThemeManifest& manifest, const QString& displayName,
                                 const bool active, const bool darkMode, QWidget* parent)
    : QFrame(parent),
      m_themeId(manifest.id),
      m_displayName(displayName),
      m_shellId(manifest.layout.shell),
      m_active(active)
{
    setObjectName(QStringLiteral("themeCard_") + manifest.id);
    setProperty("tbThemeCard", true);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setFixedWidth(166);
    setToolTip(displayName);

    auto* box = new QVBoxLayout(this);
    box->setContentsMargins(6, 6, 6, 6);
    box->setSpacing(5);

    m_preview = new ui::ThemePreviewWidget(darkMode, this, true);
    m_preview->setManifest(manifest);
    m_preview->setAttribute(Qt::WA_TransparentForMouseEvents);
    box->addWidget(m_preview);

    m_nameLabel = new QLabel(this);
    m_nameLabel->setTextFormat(Qt::PlainText);
    m_nameLabel->setWordWrap(false);
    m_nameLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    QFont nf = m_nameLabel->font();
    nf.setPointSize(9);
    nf.setBold(true);
    m_nameLabel->setFont(nf);
    box->addWidget(m_nameLabel);

    auto* badgeRow = new QHBoxLayout;
    badgeRow->setContentsMargins(0, 0, 0, 0);
    badgeRow->setSpacing(4);
    m_badge = new QLabel(localizedShellName(m_shellId), this);
    m_badge->setTextFormat(Qt::PlainText);
    m_badge->setFont(ui::monoFont(7, false));
    m_badge->setAttribute(Qt::WA_TransparentForMouseEvents);
    badgeRow->addWidget(m_badge, 0);
    badgeRow->addStretch(1);
    box->addLayout(badgeRow);

    setAccessibleName(QStringLiteral("%1 (%2)").arg(m_displayName, localizedShellName(m_shellId)));
    updateElidedName();
    refreshStyle();
}

void ThemeChoiceCard::setActive(const bool active)
{
    if (m_active == active) return;
    m_active = active;
    refreshStyle();
}

void ThemeChoiceCard::setDarkMode(const bool dark)
{
    if (m_preview) m_preview->setDarkMode(dark);
    refreshStyle();
}

void ThemeChoiceCard::setDisplayName(const QString& displayName)
{
    m_displayName = displayName;
    setToolTip(displayName);
    m_badge->setText(localizedShellName(m_shellId));
    setAccessibleName(QStringLiteral("%1 (%2)").arg(m_displayName, localizedShellName(m_shellId)));
    updateElidedName();
}

void ThemeChoiceCard::refreshStyle()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.primary, 0.08);
    const QColor activeBg = theme::ThemeColorMath::blend(p.surfaceBg, p.primaryTint, 0.65);
    const int baseBw = std::max(1, m.borderWidth);
    const QColor nameColor = m_active
        ? theme::ThemeColorMath::ensureContrast(p.primaryTintText, activeBg, 4.5)
        : p.textPrimary;

    setStyleSheet(QStringLiteral(
        "QFrame[tbThemeCard=\"true\"] { background: %1; border: %2px solid %3; border-radius: %4px; }"
        "QFrame[tbThemeCard=\"true\"]:hover { background: %5; border-color: %6; }"
        "QFrame[tbThemeCard=\"true\"]:focus { background: %5; border: 2px solid %6; }")
        .arg(m_active ? activeBg.name() : p.surfaceBg.name())
        .arg(m_active ? 2 : baseBw)
        .arg(m_active ? p.primary.name() : p.border.name())
        .arg(m.radiusMd)
        .arg(hoverBg.name(), p.primary.name()));
    m_nameLabel->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(nameColor.name()));
    m_badge->setStyleSheet(QStringLiteral(
        "background: %1; color: %2; border: none; border-radius: %3px; padding: 1px 4px;")
        .arg(p.wellBg.name(), p.textSecondary.name())
        .arg(std::min(m.radiusSm, 4)));
}

void ThemeChoiceCard::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) m_pressed = true;
    QFrame::mousePressEvent(event);
}

void ThemeChoiceCard::mouseReleaseEvent(QMouseEvent* event)
{
    const bool fire = m_pressed && event->button() == Qt::LeftButton && rect().contains(event->pos());
    m_pressed = false;
    QFrame::mouseReleaseEvent(event);
    if (fire && onClicked) {
        const auto cb = onClicked;
        cb();
    }
}

void ThemeChoiceCard::keyPressEvent(QKeyEvent* event)
{
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)
        && !event->isAutoRepeat()) {
        event->accept();
        if (onClicked) {
            const auto cb = onClicked;
            cb();
        }
        return;
    }
    QFrame::keyPressEvent(event);
}

void ThemeChoiceCard::resizeEvent(QResizeEvent* event)
{
    QFrame::resizeEvent(event);
    updateElidedName();
}

void ThemeChoiceCard::updateElidedName()
{
    if (!m_nameLabel) return;
    const int avail = std::max(40, width() - 16);
    m_nameLabel->setText(QFontMetrics(m_nameLabel->font()).elidedText(m_displayName, Qt::ElideRight, avail));
}
