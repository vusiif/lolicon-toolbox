#include "ElaSpinBoxStyle.h"

#include "ElaApplication.h"
#include "ElaTheme.h"
#include <QApplication>
#include <QDebug>
#include <QPainter>
#include <QPainterPath>
#include <QStyleOptionSpinBox>
#include <algorithm>
#include <cmath>
ElaSpinBoxStyle::ElaSpinBoxStyle(QStyle* style)
{
    _pButtonMode = ElaSpinBoxType::Inline;
    _themeMode = eTheme->getThemeMode();
    connect(eTheme, &ElaTheme::themeModeChanged, this, [=](ElaThemeType::ThemeMode themeMode) {
        _themeMode = themeMode;
    });
}

ElaSpinBoxStyle::~ElaSpinBoxStyle()
{
}

void ElaSpinBoxStyle::drawComplexControl(ComplexControl control, const QStyleOptionComplex* option, QPainter* painter, const QWidget* widget) const
{
    switch (control)
    {
    case QStyle::CC_SpinBox:
    {
        const QStyleOptionSpinBox* sopt = qstyleoption_cast<const QStyleOptionSpinBox*>(option);
        if (!sopt)
        {
            break;
        }
        painter->save();
        painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
        //背景
        QRect spinBoxRect = sopt->rect.adjusted(1, 1, -1, -1);
        int inputRadius = 4;
        int borderWidth = 1;
        bool noShadow = false;
        if (qApp)
        {
            const QVariant globalR = qApp->property("tbInputRadius");
            if (globalR.isValid()) inputRadius = std::clamp(globalR.toInt(), 0, 12);
            const QVariant globalBw = qApp->property("tbBorderWidth");
            if (globalBw.isValid()) borderWidth = std::clamp(globalBw.toInt(), 1, 4);
            noShadow = qApp->property("tbNoShadow").toBool();
        }
        painter->setPen(QPen(ElaThemeColor(_themeMode, BasicBorder), borderWidth));
        bool isEnable = sopt->state.testFlag(QStyle::State_Enabled);
        if (isEnable)
        {
            if (sopt->state & QStyle::State_MouseOver)
            {
                painter->setBrush(ElaThemeColor(_themeMode, BasicHover));
            }
            else
            {
                painter->setBrush(ElaThemeColor(_themeMode, BasicBase));
            }
        }
        else
        {
            painter->setBrush(ElaThemeColor(_themeMode, BasicDisable));
        }
        painter->drawRoundedRect(spinBoxRect, inputRadius, inputRadius);
        //添加按钮
        QRect addLineRect = subControlRect(control, sopt, SC_ScrollBarAddLine, widget);
        //减少按钮
        QRect subLineRect = subControlRect(control, sopt, SC_ScrollBarSubLine, widget);
        if (isEnable)
        {
            const int btnR = std::min(inputRadius, 4);
            //添加按钮
            if (sopt->activeSubControls == SC_ScrollBarAddLine)
            {
                painter->setPen(Qt::NoPen);
                if (sopt->state & QStyle::State_Sunken && sopt->state & QStyle::State_MouseOver)
                {
                    painter->setBrush(ElaThemeColor(_themeMode, BasicPressAlpha));
                }
                else
                {
                    if (sopt->state & QStyle::State_MouseOver)
                    {
                        painter->setBrush(ElaThemeColor(_themeMode, BasicHoverAlpha));
                    }
                }
                painter->drawRoundedRect(addLineRect, btnR, btnR);
            }
            //减少按钮
            if (sopt->activeSubControls == SC_ScrollBarSubLine)
            {
                painter->setPen(Qt::NoPen);
                if (sopt->state & QStyle::State_Sunken && sopt->state & QStyle::State_MouseOver)
                {
                    painter->setBrush(ElaThemeColor(_themeMode, BasicPressAlpha));
                }
                else
                {
                    if (sopt->state & QStyle::State_MouseOver)
                    {
                        painter->setBrush(ElaThemeColor(_themeMode, BasicHoverAlpha));
                    }
                }
                painter->drawRoundedRect(subLineRect, btnR, btnR);
            }
        }
        //底边线
        if (!noShadow && inputRadius >= 4 && spinBoxRect.width() > inputRadius * 2)
        {
            const qreal x = spinBoxRect.x();
            const qreal r = spinBoxRect.x() + spinBoxRect.width();
            const qreal b = spinBoxRect.y() + spinBoxRect.height();
            const qreal er = std::min(inputRadius, 4);
            painter->setPen(Qt::NoPen);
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

        //添加图标
        QFont iconFont = QFont("ElaAwesome");
        iconFont.setPixelSize(eApp->getFontPixelSize() + 4);
        painter->setFont(iconFont);
        painter->setPen(isEnable ? ElaThemeColor(_themeMode, BasicText) : ElaThemeColor(_themeMode, BasicTextDisable));
        painter->drawText(addLineRect, Qt::AlignCenter, _pButtonMode == ElaSpinBoxType::PMSide ? QChar(static_cast<ushort>(ElaIconType::Plus)) : QChar(static_cast<ushort>(ElaIconType::AngleUp)));
        //减小图标
        painter->drawText(subLineRect, Qt::AlignCenter, _pButtonMode == ElaSpinBoxType::PMSide ? QChar(static_cast<ushort>(ElaIconType::Minus)) : QChar(static_cast<ushort>(ElaIconType::AngleDown)));
        painter->restore();
        return;
    }
    default:
    {
        break;
    }
    }
    QProxyStyle::drawComplexControl(control, option, painter, widget);
}

QRect ElaSpinBoxStyle::subControlRect(ComplexControl cc, const QStyleOptionComplex* opt, SubControl sc, const QWidget* widget) const
{
    QRect rect = QProxyStyle::subControlRect(cc, opt, sc, widget);
    switch (cc)
    {
    case CC_SpinBox:
    {
        switch (sc)
        {
        case SC_ScrollBarAddLine:
        {
            //增加按钮
            QRect spinBoxRect = QProxyStyle::subControlRect(cc, opt, SC_SpinBoxFrame, widget).adjusted(1, 1, -1, -1);
            switch (_pButtonMode)
            {
            case ElaSpinBoxType::Inline:
            {
                return QRect(spinBoxRect.width() - spinBoxRect.height(), spinBoxRect.y(), spinBoxRect.height(), spinBoxRect.height()).adjusted(3, 4, -3, -5);
            }
            case ElaSpinBoxType::Compact:
            {
                return QRect(spinBoxRect.width() - spinBoxRect.height(), spinBoxRect.y(), spinBoxRect.height(), spinBoxRect.height() / 2).adjusted(3, 4, -3, 0);
            }
            case ElaSpinBoxType::Side:
            case ElaSpinBoxType::PMSide:
            {
                return QRect(spinBoxRect.width() - spinBoxRect.height(), spinBoxRect.y(), spinBoxRect.height(), spinBoxRect.height()).adjusted(3, 4, -3, -5);
            }
            }
        }
        case SC_ScrollBarSubLine:
        {
            //减少按钮
            QRect spinBoxRect = QProxyStyle::subControlRect(cc, opt, SC_SpinBoxFrame, widget).adjusted(1, 1, -1, -1);
            switch (_pButtonMode)
            {
            case ElaSpinBoxType::Inline:
            {
                return QRect(spinBoxRect.width() - 2 * spinBoxRect.height(), spinBoxRect.y(), spinBoxRect.height(), spinBoxRect.height()).adjusted(6, 4, 0, -5);
            }
            case ElaSpinBoxType::Compact:
            {
                return QRect(spinBoxRect.width() - spinBoxRect.height(), spinBoxRect.center().y(), spinBoxRect.height(), spinBoxRect.height() / 2).adjusted(3, 0, -3, -5);
            }
            case ElaSpinBoxType::Side:
            case ElaSpinBoxType::PMSide:
            {
                return QRect(spinBoxRect.x(), spinBoxRect.y(), spinBoxRect.height(), spinBoxRect.height()).adjusted(3, 4, -3, -5);
            }
            }
        }
        case SC_SpinBoxEditField:
        {
            QRect spinBoxRect = QProxyStyle::subControlRect(cc, opt, SC_SpinBoxFrame, widget);
            switch (_pButtonMode)
            {
            case ElaSpinBoxType::Inline:
            {
                return {spinBoxRect.x(), spinBoxRect.y(), spinBoxRect.width() - 2 * spinBoxRect.height() + 6, spinBoxRect.height()};
            }
            case ElaSpinBoxType::Compact:
            {
                return {spinBoxRect.x(), spinBoxRect.y(), spinBoxRect.width() - spinBoxRect.height() + 3, spinBoxRect.height()};
            }
            case ElaSpinBoxType::Side:
            case ElaSpinBoxType::PMSide:
            {
                return {spinBoxRect.height(), spinBoxRect.y(), spinBoxRect.width() - 2 * spinBoxRect.height(), spinBoxRect.height()};
            }
            }
        }
        default:
        {
            break;
        }
        }
        break;
    }
    default:
    {
        break;
    }
    }
    return rect;
}
