#include "HomeHeaderChrome.h"

#include "UiTheme.h"
#include "theme/ThemeColorMath.h"

#include <ElaFlowLayout.h>

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>

HomeHeaderChrome::HomeHeaderChrome(QWidget* parent)
    : QWidget(parent)
{
    setStyleSheet(QStringLiteral("background: transparent;"));
    setMinimumWidth(0);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(12);

    // 1. Bento Hero Banner (shown in "bento" home layout)
    m_bentoHero = new QFrame(this);
    m_bentoHero->setObjectName(QStringLiteral("homeBentoHero"));
    m_bentoHero->setMinimumWidth(0);
    auto* heroOuter = new QVBoxLayout(m_bentoHero);
    heroOuter->setContentsMargins(18, 16, 18, 16);
    heroOuter->setSpacing(10);

    auto* heroTop = new QHBoxLayout;
    heroTop->setSpacing(12);
    m_heroIcon = new QLabel(m_bentoHero);
    m_heroIcon->setFixedSize(40, 40);
    m_heroIcon->setAlignment(Qt::AlignCenter);
    heroTop->addWidget(m_heroIcon, 0, Qt::AlignVCenter);

    auto* heroTextCol = new QVBoxLayout;
    heroTextCol->setSpacing(3);
    m_heroTitle = new QLabel(m_bentoHero);
    m_heroTitle->setTextFormat(Qt::PlainText);
    m_heroTitle->setWordWrap(true);
    m_heroSubtitle = new QLabel(m_bentoHero);
    m_heroSubtitle->setTextFormat(Qt::PlainText);
    m_heroSubtitle->setWordWrap(true);
    heroTextCol->addWidget(m_heroTitle);
    heroTextCol->addWidget(m_heroSubtitle);
    heroTop->addLayout(heroTextCol, 1);
    heroOuter->addLayout(heroTop);

    auto* heroActionHost = new QWidget(m_bentoHero);
    heroActionHost->setStyleSheet(QStringLiteral("background: transparent;"));
    auto* heroActions = new ElaFlowLayout(heroActionHost, 0, 8, 8);
    heroActions->setContentsMargins(0, 0, 0, 0);
    m_heroBadge = new QLabel(heroActionHost);
    m_heroBadge->setTextFormat(Qt::PlainText);
    m_heroBadge->setFont(ui::monoFont(8, true));
    m_heroBadge->setMinimumHeight(26);
    m_heroBadge->setAlignment(Qt::AlignCenter);
    m_heroStudioBtn = new QPushButton(heroActionHost);
    m_heroStudioBtn->setObjectName(QStringLiteral("homeHeroStudioBtn"));
    m_heroStudioBtn->setFixedHeight(30);
    m_heroStudioBtn->setCursor(Qt::PointingHandCursor);
    connect(m_heroStudioBtn, &QPushButton::clicked, this, &HomeHeaderChrome::openThemeStudioRequested);
    heroActions->addWidget(m_heroStudioBtn);
    heroActions->addWidget(m_heroBadge);
    heroOuter->addWidget(heroActionHost);
    m_bentoHero->hide();
    root->addWidget(m_bentoHero);

    // 2. Workbench Telemetry Strip (shown in "workbench" home layout)
    m_workbenchStrip = new QFrame(this);
    m_workbenchStrip->setObjectName(QStringLiteral("homeWorkbenchStrip"));
    m_workbenchStrip->setMinimumWidth(0);
    auto* wbRow = new QHBoxLayout(m_workbenchStrip);
    wbRow->setContentsMargins(12, 8, 12, 8);
    wbRow->setSpacing(10);
    m_wbDot = new QLabel(QStringLiteral("●"), m_workbenchStrip);
    m_wbDot->setFont(ui::monoFont(9, true));
    wbRow->addWidget(m_wbDot, 0);
    m_wbTitle = new QLabel(m_workbenchStrip);
    m_wbTitle->setTextFormat(Qt::PlainText);
    m_wbTitle->setFont(ui::monoFont(9, true));
    wbRow->addWidget(m_wbTitle, 0);
    m_wbStats = new QLabel(m_workbenchStrip);
    m_wbStats->setTextFormat(Qt::PlainText);
    m_wbStats->setFont(ui::monoFont(8, false));
    m_wbStats->setWordWrap(true);
    wbRow->addWidget(m_wbStats, 1);
    m_workbenchStrip->hide();
    root->addWidget(m_workbenchStrip);

    // 3. Standard / Editorial Masthead Title + Subtitle
    m_titleLabel = ui::label({}, 20, ui::Tone::Primary, this);
    m_titleLabel->setWordWrap(true);
    root->addWidget(m_titleLabel);

    m_subtitleLabel = ui::label({}, 10, ui::Tone::Secondary, this);
    m_subtitleLabel->setWordWrap(true);
    root->addWidget(m_subtitleLabel);

    m_editorialRule = new QFrame(this);
    m_editorialRule->setFixedHeight(1);
    m_editorialRule->hide();
    root->addWidget(m_editorialRule);
}

void HomeHeaderChrome::setLayoutMode(const QString& mode)
{
    m_layoutMode = mode;
    const bool isBento = (m_layoutMode == QLatin1String("bento"));
    const bool isWorkbench = (m_layoutMode == QLatin1String("workbench"));
    const bool isChapters = (m_layoutMode == QLatin1String("chapters"));

    m_bentoHero->setVisible(isBento);
    m_workbenchStrip->setVisible(isWorkbench);
    m_titleLabel->setVisible(!isBento && !isWorkbench);
    m_subtitleLabel->setVisible(!isBento && !isWorkbench);
    m_editorialRule->setVisible(isChapters);
}

void HomeHeaderChrome::setSubtitleCounts(const int visibleCount, const int totalCount,
                                         const int groupCount, const bool filtered,
                                         const bool compactViewport)
{
    const QString text = filtered
        ? tr("Showing %1 of %2 tools").arg(visibleCount).arg(totalCount)
        : tr("Search, filter, and launch all %1 local tools.").arg(totalCount);
    m_subtitleLabel->setText(text);
    m_heroSubtitle->setText(text);
    m_heroBadge->setText(tr("%1 TOOLS · %2 GROUPS").arg(totalCount).arg(groupCount));
    m_wbStats->setText(compactViewport
        ? tr("%1 tools · %2 groups").arg(totalCount).arg(groupCount)
        : tr("%1 modules · %2 categories · Local offline").arg(totalCount).arg(groupCount));
}

void HomeHeaderChrome::retranslate()
{
    m_titleLabel->setText(tr("Toolbox"));
    m_heroTitle->setText(tr("Toolbox"));
    m_heroStudioBtn->setText(tr("Theme Studio"));
    m_wbTitle->setText(tr("WORKBENCH"));
}

void HomeHeaderChrome::refreshThemeStyles()
{
    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    const int bw = std::max(1, m.borderWidth);
    const qreal dpr = std::max<qreal>(1.0, devicePixelRatioF());

    const QColor heroBg = theme::ThemeColorMath::blend(p.surfaceBg, p.primaryTint, 0.72);
    const QColor heroBorder = theme::ThemeColorMath::blend(p.border, p.primary, 0.35);
    const int heroR = std::max(10, m.radiusLg);
    const int badgeR = (m.buttonStyle == QLatin1String("pill")) ? 13 : std::min(m.radiusSm, 6);
    const int pillR = (m.buttonStyle == QLatin1String("pill")) ? 15 : m.radiusMd;
    m_bentoHero->setStyleSheet(QStringLiteral(
        "QFrame#homeBentoHero { background: %1; border: %2px solid %3; border-radius: %4px; }")
        .arg(heroBg.name()).arg(bw).arg(heroBorder.name()).arg(heroR));
    m_heroIcon->setPixmap(ui::appIcon().pixmap(QSize(38, 38), dpr));
    m_heroTitle->setFont(ui::headingFont(18, true));
    m_heroTitle->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(p.textPrimary.name()));
    m_heroSubtitle->setStyleSheet(QStringLiteral("background: transparent; border: none; color: %1;").arg(p.textSecondary.name()));
    m_heroBadge->setStyleSheet(QStringLiteral(
        "background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 10px;")
        .arg(p.surfaceBg.name(), p.primaryTintText.name()).arg(bw).arg(heroBorder.name()).arg(badgeR));
    m_heroStudioBtn->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; border: %3px solid %4; border-radius: %5px; padding: 0 14px; font-weight: 600; }"
        "QPushButton:hover { background: %6; color: %7; border-color: %8; }"
        "QPushButton:focus { border: 2px solid %8; }")
        .arg(p.surfaceBg.name(), p.textPrimary.name()).arg(bw).arg(p.borderStrong.name()).arg(pillR)
        .arg(p.primaryTint.name(), p.primaryTintText.name(), p.primary.name()));

    m_workbenchStrip->setStyleSheet(QStringLiteral(
        "QFrame#homeWorkbenchStrip { background: %1; border: %2px solid %3; border-radius: %4px; }")
        .arg(p.wellBg.name()).arg(bw).arg(p.border.name()).arg(m.radiusSm));
    m_wbDot->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.primary.name()));
    m_wbTitle->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.textPrimary.name()));
    m_wbStats->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(p.textSecondary.name()));

    const bool isChapters = (m_layoutMode == QLatin1String("chapters"));
    m_titleLabel->setFont(ui::headingFont(isChapters ? 24 : 20, true));
    m_editorialRule->setStyleSheet(QStringLiteral("background: %1; border: none;").arg(p.borderStrong.name()));
}
