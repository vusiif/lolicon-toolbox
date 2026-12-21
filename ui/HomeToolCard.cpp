#include "HomeToolCard.h"

#include "UiTheme.h"
#include "theme/ThemeColorMath.h"

#include <ElaIcon.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

namespace {

QString translatedToolName(const QString& name)
{
    return QCoreApplication::translate("Tools", name.toUtf8().constData());
}

QString translatedToolDescription(const QString& description)
{
    return description.isEmpty()
        ? QString()
        : QCoreApplication::translate("ToolDescriptions", description.toUtf8().constData());
}

}  // namespace

HomeToolCard::HomeToolCard(const HomeToolEntry& entry, const bool pinned,
                           const QString& objectNamePrefix, const QString& viewMode,
                           QWidget* parent)
    : QFrame(parent), m_entry(entry), m_pinned(pinned), m_viewMode(viewMode)
{
    setObjectName(objectNamePrefix + entry.descriptor.id);
    setProperty("cardKind", QStringLiteral("homeToolCard"));
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    setMinimumWidth(0);

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(14, 14, 14, 14);
    m_layout->setSpacing(8);

    auto* header = new QHBoxLayout;
    header->setSpacing(10);

    m_iconBadge = new QLabel(this);
    m_iconBadge->setFixedSize(34, 34);
    m_iconBadge->setAlignment(Qt::AlignCenter);
    m_iconBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    header->addWidget(m_iconBadge, 0, Qt::AlignTop);

    m_indexBadge = new QLabel(this);
    m_indexBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_indexBadge->setAlignment(Qt::AlignCenter);
    m_indexBadge->setFont(ui::monoFont(8, true));
    m_indexBadge->setText(QStringLiteral("%1").arg(m_entry.globalIndex, 2, 10, QLatin1Char('0')));
    m_indexBadge->setFixedHeight(22);
    header->addWidget(m_indexBadge, 0, Qt::AlignVCenter);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setTextFormat(Qt::PlainText);
    m_titleLabel->setWordWrap(true);
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    header->addWidget(m_titleLabel, 1, Qt::AlignVCenter);

    m_pinButton = new QToolButton(this);
    if (objectNamePrefix == QLatin1String("homeCard_")) {
        m_pinButton->setObjectName(QStringLiteral("homePin_") + entry.descriptor.id);
    }
    m_pinButton->setFixedSize(26, 26);
    m_pinButton->setAutoRaise(true);
    m_pinButton->setFocusPolicy(Qt::StrongFocus);
    m_pinButton->setCursor(Qt::PointingHandCursor);
    header->addWidget(m_pinButton, 0, Qt::AlignTop);

    m_layout->addLayout(header);

    m_descLabel = ui::label({}, 9, ui::Tone::Secondary, this);
    m_descLabel->setTextFormat(Qt::PlainText);
    m_descLabel->setWordWrap(true);
    m_descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
    m_layout->addWidget(m_descLabel);
    m_layout->addStretch(1);

    retranslate();
    applyViewModeLayout();
    refreshTheme();
}

void HomeToolCard::setViewMode(const QString& mode)
{
    if (m_viewMode == mode) return;
    m_viewMode = mode;
    applyViewModeLayout();
    refreshTheme();
}

void HomeToolCard::setPinned(const bool pinned)
{
    if (m_pinned == pinned) return;
    m_pinned = pinned;
    updatePinVisuals();
}

void HomeToolCard::retranslate()
{
    const QString title = translatedToolName(m_entry.descriptor.name);
    const QString desc = translatedToolDescription(m_entry.descriptor.description);
    m_titleLabel->setText(title);
    m_descLabel->setText(desc);
    m_descLabel->setVisible(!desc.isEmpty());
    setAccessibleName(desc.isEmpty() ? title : QStringLiteral("%1 - %2").arg(title, desc));
    updatePinVisuals();
}

void HomeToolCard::refreshTheme()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    const bool isMatrix = (m_viewMode == QLatin1String("matrix"));
    const bool isChapters = (m_viewMode == QLatin1String("chapters"));
    const bool isWorkbench = (m_viewMode == QLatin1String("workbench"));
    const bool isBento = (m_viewMode == QLatin1String("bento"));

    const QColor bg = p.surfaceBg;
    const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.textPrimary, isDark ? 0.06 : 0.03);
    const QColor border = isMatrix ? p.borderStrong : p.border;
    const QColor accent = p.primary;
    const QColor badgeBg = isDark ? QColor(accent.red(), accent.green(), accent.blue(), 38)
                                  : QColor(accent.red(), accent.green(), accent.blue(), 24);
    const int bw = std::max(1, m.borderWidth);
    const int focusBw = std::max(2, bw + 1);
    const int radius = isMatrix ? std::min(m.radiusSm, 2)
        : (isBento ? std::max(12, m.radiusLg)
        : (isWorkbench ? std::min(m.radiusMd, 5) : m.radiusLg));
    const int iconRadius = isMatrix ? std::min(m.radiusSm, 2)
        : (isBento ? std::max(9, m.radiusMd) : m.radiusMd);

    if (isChapters) {
        setStyleSheet(QStringLiteral(
            "QFrame[cardKind=\"homeToolCard\"] { background: %1; border: %5px solid %2; "
            "border-left: 3px solid %6; border-radius: %7px; }"
            "QFrame[cardKind=\"homeToolCard\"]:hover { background: %3; border: %5px solid %4; border-left: 3px solid %4; }"
            "QFrame[cardKind=\"homeToolCard\"]:focus { background: %3; border: %8px solid %4; border-left: 3px solid %4; }")
            .arg(bg.name(), border.name(), hoverBg.name(), accent.name())
            .arg(bw)
            .arg(p.borderStrong.name())
            .arg(radius)
            .arg(focusBw));
    } else {
        setStyleSheet(QStringLiteral(
            "QFrame[cardKind=\"homeToolCard\"] { background: %1; border: %5px solid %2; border-radius: %6px; }"
            "QFrame[cardKind=\"homeToolCard\"]:hover { background: %3; border: %5px solid %4; }"
            "QFrame[cardKind=\"homeToolCard\"]:focus { background: %3; border: %7px solid %4; }")
            .arg(bg.name(), border.name(), hoverBg.name(), accent.name())
            .arg(bw)
            .arg(radius)
            .arg(focusBw));
    }

    m_iconBadge->setStyleSheet(QStringLiteral("background: rgba(%1, %2, %3, %4); border: none; border-radius: %5px;")
        .arg(badgeBg.red()).arg(badgeBg.green()).arg(badgeBg.blue()).arg(badgeBg.alpha()).arg(iconRadius));
    const auto iconName = m_entry.descriptor.icon == ElaIconType::None ? ElaIconType::Grid2 : m_entry.descriptor.icon;
    const int iconPx = (m_viewMode == QLatin1String("list") || isWorkbench) ? 14 : 16;
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());
    const int pixSize = iconPx + 2;
    m_iconBadge->setPixmap(
        ElaIcon::getInstance()->getElaIcon(iconName, iconPx, accent).pixmap(QSize(pixSize, pixSize), dpr));

    if (isMatrix) {
        m_indexBadge->setText(QStringLiteral("%1").arg(m_entry.globalIndex, 2, 10, QLatin1Char('0')));
        m_indexBadge->setStyleSheet(QStringLiteral(
            "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 5px;")
            .arg(p.primaryTint.name(), p.primaryTintText.name())
            .arg(bw)
            .arg(p.primary.name())
            .arg(std::min(m.radiusSm, 2)));
    } else if (isWorkbench) {
        m_indexBadge->setText(QStringLiteral("#%1").arg(m_entry.globalIndex, 2, 10, QLatin1Char('0')));
        m_indexBadge->setStyleSheet(QStringLiteral(
            "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 4px;")
            .arg(p.wellBg.name(), p.textMuted.name())
            .arg(bw)
            .arg(p.border.name())
            .arg(std::min(m.radiusSm, 3)));
    }

    if (isChapters) {
        m_titleLabel->setFont(ui::headingFont(11, true));
    } else if (isWorkbench) {
        m_titleLabel->setFont(ui::monoFont(10, true));
    } else {
        QFont tf = qApp ? qApp->font() : QFont();
        tf.setPointSize(isBento ? 11 : 10);
        tf.setBold(true);
        m_titleLabel->setFont(tf);
    }
    m_titleLabel->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(p.textPrimary.name()));
    ui::setTone(m_descLabel, ui::Tone::Secondary);
    m_descLabel->setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    updatePinVisuals();
}

void HomeToolCard::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) m_pressed = true;
    QFrame::mousePressEvent(event);
}

void HomeToolCard::mouseReleaseEvent(QMouseEvent* event)
{
    const bool trigger = m_pressed && event->button() == Qt::LeftButton && rect().contains(event->pos());
    m_pressed = false;
    QFrame::mouseReleaseEvent(event);
    if (trigger && onActivated) {
        const auto callback = onActivated;
        callback();
    }
}

void HomeToolCard::keyPressEvent(QKeyEvent* event)
{
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space)
        && !event->isAutoRepeat()) {
        event->accept();
        if (onActivated) {
            const auto callback = onActivated;
            callback();
        }
        return;
    }
    QFrame::keyPressEvent(event);
}

void HomeToolCard::applyViewModeLayout()
{
    const bool isList = (m_viewMode == QLatin1String("list"));
    const bool isMatrix = (m_viewMode == QLatin1String("matrix"));
    const bool isChapters = (m_viewMode == QLatin1String("chapters"));
    const bool isWorkbench = (m_viewMode == QLatin1String("workbench"));
    const bool isBento = (m_viewMode == QLatin1String("bento"));

    if (isList) {
        m_layout->setContentsMargins(12, 8, 12, 8);
        m_layout->setSpacing(3);
        m_iconBadge->setFixedSize(26, 26);
    } else if (isWorkbench) {
        m_layout->setContentsMargins(11, 10, 11, 10);
        m_layout->setSpacing(5);
        m_iconBadge->setFixedSize(28, 28);
    } else if (isChapters) {
        m_layout->setContentsMargins(18, 16, 18, 16);
        m_layout->setSpacing(9);
        m_iconBadge->setFixedSize(34, 34);
    } else if (isBento) {
        m_layout->setContentsMargins(16, 16, 16, 16);
        m_layout->setSpacing(9);
        m_iconBadge->setFixedSize(36, 36);
    } else if (isMatrix) {
        m_layout->setContentsMargins(11, 11, 11, 11);
        m_layout->setSpacing(6);
        m_iconBadge->setFixedSize(28, 28);
    } else {
        m_layout->setContentsMargins(14, 14, 14, 14);
        m_layout->setSpacing(8);
        m_iconBadge->setFixedSize(34, 34);
    }
    m_indexBadge->setVisible((isMatrix || isWorkbench) && m_entry.globalIndex > 0);
}

void HomeToolCard::updatePinVisuals()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const QColor pinColor = m_pinned ? p.primary : p.textSecondary;
    const int pinRadius = std::min(m.radiusSm, 6);
    const QString tip = m_pinned
        ? QCoreApplication::translate("HomePage", "Unpin")
        : QCoreApplication::translate("HomePage", "Pin to top");
    m_pinButton->setIcon(ElaIcon::getInstance()->getElaIcon(ElaIconType::Thumbtack, 13, pinColor));
    m_pinButton->setIconSize(QSize(14, 14));
    m_pinButton->setToolTip(tip);
    m_pinButton->setAccessibleName(QStringLiteral("%1: %2").arg(tip, m_titleLabel->text()));
    m_pinButton->setStyleSheet(m_pinned
        ? QStringLiteral(
              "QToolButton { background: rgba(%1, %2, %3, 36); border: 1px solid transparent; border-radius: %4px; }"
              "QToolButton:hover { background: rgba(%1, %2, %3, 56); }"
              "QToolButton:focus { border: 1px solid %5; }")
              .arg(pinColor.red()).arg(pinColor.green()).arg(pinColor.blue())
              .arg(pinRadius).arg(p.primary.name())
        : QStringLiteral(
              "QToolButton { background: transparent; border: 1px solid transparent; border-radius: %1px; }"
              "QToolButton:hover { background: rgba(128, 128, 128, 36); }"
              "QToolButton:focus { border: 1px solid %2; }")
              .arg(pinRadius).arg(p.primary.name()));
}
