#include "ElaPlainTextEditStyle.h"

#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOption>
#include <QtMath>
#include <algorithm>

#include "ElaTheme.h"
ElaPlainTextEditStyle::ElaPlainTextEditStyle(QStyle* style)
{
    _pExpandMarkWidth = 0;
    _themeMode = eTheme->getThemeMode();
    connect(eTheme, &ElaTheme::themeModeChanged, this, [=](ElaThemeType::ThemeMode themeMode) {
        _themeMode = themeMode;
    });
}

ElaPlainTextEditStyle::~ElaPlainTextEditStyle()
{
}

void ElaPlainTextEditStyle::drawControl(ControlElement element, const QStyleOption* option, QPainter* painter, const QWidget* widget) const
{
    switch (element)
    {
    case QStyle::CE_ShapedFrame:
    {
        if (const QStyleOptionFrame* fopt = qstyleoption_cast<const QStyleOptionFrame*>(option))
        {
            //背景绘制
            QRect editRect = option->rect;
            int editRadius = 6;
            int borderWidth = 1;
            bool noShadow = false;
            if (qApp)
            {
                const QVariant globalR = qApp->property("tbInputRadius");
                if (globalR.isValid()) editRadius = std::clamp(globalR.toInt(), 0, 12);
                const QVariant globalBw = qApp->property("tbBorderWidth");
                if (globalBw.isValid()) borderWidth = std::clamp(globalBw.toInt(), 1, 4);
                noShadow = qApp->property("tbNoShadow").toBool();
            }
            painter->save();
            painter->setRenderHints(QPainter::Antialiasing);
            // 边框绘制
            painter->setPen(QPen(ElaThemeColor(_themeMode, BasicBorder), borderWidth));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(editRect.adjusted(1, 1, -1, -1), editRadius, editRadius);
            painter->setPen(Qt::NoPen);

            // 背景绘制
            painter->setBrush(ElaThemeColor(_themeMode, BasicBaseAlpha));
            painter->drawRoundedRect(QRectF(editRect.x() + 1.5, editRect.y() + 1.5, editRect.width() - 3, editRect.height() - 3), editRadius, editRadius);

            // 底边线绘制
            if (!noShadow && editRadius >= 4 && editRect.width() > editRadius * 2)
            {
                const qreal x = editRect.x();
                const qreal r = editRect.x() + editRect.width();
                const qreal b = editRect.y() + editRect.height();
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

            //焦点指示器
            painter->setPen(Qt::NoPen);
            painter->setBrush(ElaThemeColor(_themeMode, PrimaryNormal));
            painter->drawRoundedRect(QRectF(editRect.x() + editRect.width() / 2.0 - _pExpandMarkWidth, editRect.y() + editRect.height() - 2.5, _pExpandMarkWidth * 2, 2.5), 2, 2);

            painter->restore();
        }
        return;
    }
    default:
    {
        break;
    }
    }
    QProxyStyle::drawControl(element, option, painter, widget);
}
