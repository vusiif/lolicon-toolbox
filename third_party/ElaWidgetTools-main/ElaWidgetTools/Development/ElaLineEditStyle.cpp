#include "ElaLineEditStyle.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>
#include <QtMath>
#include <algorithm>

#include "ElaTheme.h"
ElaLineEditStyle::ElaLineEditStyle(QStyle* style)
{
    _themeMode = eTheme->getThemeMode();
    connect(eTheme, &ElaTheme::themeModeChanged, this, [=](ElaThemeType::ThemeMode themeMode) {
        _themeMode = themeMode;
    });
}

ElaLineEditStyle::~ElaLineEditStyle()
{
}

void ElaLineEditStyle::drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const
{
    switch (element)
    {
    case PE_PanelLineEdit:
    {
        if (const QStyleOptionFrame* fopt = qstyleoption_cast<const QStyleOptionFrame*>(option))
        {
            QRect lineEditRect = fopt->rect;
            int editRadius = 6;
            if (qApp)
            {
                const QVariant globalR = qApp->property("tbInputRadius");
                if (globalR.isValid()) editRadius = std::clamp(globalR.toInt(), 0, 12);
            }
            int borderWidth = 1;
            if (qApp)
            {
                const QVariant globalBw = qApp->property("tbBorderWidth");
                if (globalBw.isValid()) borderWidth = std::clamp(globalBw.toInt(), 1, 4);
            }
            painter->save();
            painter->setRenderHints(QPainter::Antialiasing);
            // 边框绘制
            painter->setPen(QPen(ElaThemeColor(_themeMode, BasicBorder), borderWidth));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(lineEditRect.adjusted(1, 1, -1, -1), editRadius, editRadius);
            painter->setPen(Qt::NoPen);
            //  背景绘制
            if (fopt->state & QStyle::State_HasFocus)
            {
                painter->setBrush(ElaThemeColor(_themeMode, DialogBase));
            }
            else if (fopt->state & QStyle::State_MouseOver)
            {
                painter->setBrush(ElaThemeColor(_themeMode, BasicHoverAlpha));
            }
            else
            {
                painter->setBrush(ElaThemeColor(_themeMode, BasicBaseAlpha));
            }
            painter->drawRoundedRect(QRectF(lineEditRect.x() + 1.5, lineEditRect.y() + 1.5, lineEditRect.width() - 3, lineEditRect.height() - 3), editRadius, editRadius);

            // 底边线绘制
            if (!(qApp && qApp->property("tbNoShadow").toBool()) && editRadius >= 4 && lineEditRect.width() > editRadius * 2)
            {
                const qreal x = lineEditRect.x();
                const qreal r = lineEditRect.x() + lineEditRect.width();
                const qreal b = lineEditRect.y() + lineEditRect.height();
                const qreal er = editRadius;
                painter->setBrush(ElaThemeColor(_themeMode, BasicHemline));
                QPainterPath path;
                path.moveTo(x + er, b);
                path.lineTo(r - er, b);
                path.arcTo(QRectF(r - er * 2, b - er * 2, er * 2, er * 2), -90, 45);
                path.lineTo(x + er - (er / 2.0) * std::sqrt(2), b - (er - (er / 2.0) * std::sqrt(2)));
                path.arcTo(QRectF(x, b - er * 2, er * 2, er * 2), 225, 45);
                path.closeSubpath();
                painter->drawPath(path);
            }
            painter->restore();
        }
        return;
    }
    default:
    {
        break;
    }
    }
    QProxyStyle::drawPrimitive(element, option, painter, widget);
}
