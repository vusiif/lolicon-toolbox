#include "ElaPushButton.h"

#include "ElaApplication.h"
#include <QApplication>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>

#include "ElaTheme.h"
#include "private/ElaPushButtonPrivate.h"
Q_PROPERTY_CREATE_Q_CPP(ElaPushButton, int, BorderRadius)
Q_PROPERTY_REF_CREATE_Q_CPP(ElaPushButton, QColor, LightDefaultColor)
Q_PROPERTY_REF_CREATE_Q_CPP(ElaPushButton, QColor, DarkDefaultColor)
Q_PROPERTY_REF_CREATE_Q_CPP(ElaPushButton, QColor, LightHoverColor)
Q_PROPERTY_REF_CREATE_Q_CPP(ElaPushButton, QColor, DarkHoverColor)
Q_PROPERTY_REF_CREATE_Q_CPP(ElaPushButton, QColor, LightPressColor)
Q_PROPERTY_REF_CREATE_Q_CPP(ElaPushButton, QColor, DarkPressColor)
ElaPushButton::ElaPushButton(QWidget* parent)
    : QPushButton(parent), d_ptr(new ElaPushButtonPrivate())
{
    Q_D(ElaPushButton);
    d->q_ptr = this;
    d->_pBorderRadius = 3;
    d->_themeMode = eTheme->getThemeMode();
    d->_pLightDefaultColor = ElaThemeColor(ElaThemeType::Light, BasicBase);
    d->_pDarkDefaultColor = ElaThemeColor(ElaThemeType::Dark, BasicBase);
    d->_pLightHoverColor = ElaThemeColor(ElaThemeType::Light, BasicHover);
    d->_pDarkHoverColor = ElaThemeColor(ElaThemeType::Dark, BasicHover);
    d->_pLightPressColor = ElaThemeColor(ElaThemeType::Light, BasicPress);
    d->_pDarkPressColor = ElaThemeColor(ElaThemeType::Dark, BasicPress);
    d->_lightTextColor = ElaThemeColor(ElaThemeType::Light, BasicText);
    d->_darkTextColor = ElaThemeColor(ElaThemeType::Dark, BasicText);
    setMouseTracking(true);
    setFixedHeight(38);
    QFont font = this->font();
    font.setPixelSize(eApp->getFontPixelSize() + 2);
    setFont(font);
    setObjectName("ElaPushButton");
    setStyleSheet("#ElaPushButton{background-color:transparent;}");
    connect(eTheme, &ElaTheme::themeModeChanged, this, [=](ElaThemeType::ThemeMode themeMode) {
        d->_themeMode = themeMode;
    });
}

ElaPushButton::ElaPushButton(const QString& text, QWidget* parent)
    : ElaPushButton(parent)
{
    setText(text);
}

ElaPushButton::~ElaPushButton()
{
}

void ElaPushButton::setLightTextColor(const QColor& color)
{
    Q_D(ElaPushButton);
    d->_lightTextColor = color;
}

const QColor& ElaPushButton::getLightTextColor() const
{
    Q_D(const ElaPushButton);
    return d->_lightTextColor;
}

void ElaPushButton::setDarkTextColor(const QColor& color)
{
    Q_D(ElaPushButton);
    d->_darkTextColor = color;
}

const QColor& ElaPushButton::getDarkTextColor() const
{
    Q_D(const ElaPushButton);
    return d->_darkTextColor;
}

void ElaPushButton::mousePressEvent(QMouseEvent* event)
{
    Q_D(ElaPushButton);
    d->_isPressed = true;
    QPushButton::mousePressEvent(event);
}

void ElaPushButton::mouseReleaseEvent(QMouseEvent* event)
{
    Q_D(ElaPushButton);
    d->_isPressed = false;
    QPushButton::mouseReleaseEvent(event);
}

void ElaPushButton::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    Q_D(ElaPushButton);
    QPainter painter(this);
    painter.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing | QPainter::TextAntialiasing);

    const QVariant localStyle = property("tbButtonStyle");
    const QString buttonStyle = localStyle.isValid()
        ? localStyle.toString()
        : (qApp ? qApp->property("tbButtonStyle").toString() : QString());
    const bool noShadow = property("tbNoShadow").toBool()
        || (qApp && qApp->property("tbNoShadow").toBool())
        || buttonStyle == QLatin1String("flat")
        || buttonStyle == QLatin1String("industrial")
        || buttonStyle == QLatin1String("pill");
    const bool primaryFill = property("tbPrimaryFill").toBool();

    int radius = d->_pBorderRadius;
    if (qApp)
    {
        const QVariant globalRadius = qApp->property("tbButtonRadius");
        if (globalRadius.isValid())
        {
            radius = std::clamp(globalRadius.toInt(), 0, 20);
        }
    }

    QRect foregroundRect;
    if (!noShadow)
    {
        // 高性能阴影
        eTheme->drawEffectShadow(&painter, rect(), d->_shadowBorderWidth, radius);
        foregroundRect = QRect(d->_shadowBorderWidth, d->_shadowBorderWidth,
                               width() - 2 * d->_shadowBorderWidth, height() - 2 * d->_shadowBorderWidth);
    }
    else
    {
        foregroundRect = rect().adjusted(1, 1, -1, -1);
    }

    if (buttonStyle == QLatin1String("industrial"))
    {
        radius = std::min(radius, 2);
    }
    else if (buttonStyle == QLatin1String("pill"))
    {
        radius = std::max(radius, foregroundRect.height() / 2);
    }

    // 背景绘制
    painter.save();
    const QColor fillColor = isEnabled()
        ? (d->_themeMode == ElaThemeType::Light
               ? (d->_isPressed ? d->_pLightPressColor : (underMouse() ? d->_pLightHoverColor : d->_pLightDefaultColor))
               : (d->_isPressed ? d->_pDarkPressColor : (underMouse() ? d->_pDarkHoverColor : d->_pDarkDefaultColor)))
        : ElaThemeColor(d->_themeMode, BasicDisable);

    int borderWidth = 1;
    if (qApp)
    {
        const QVariant globalBw = qApp->property("tbBorderWidth");
        if (globalBw.isValid())
        {
            borderWidth = std::clamp(globalBw.toInt(), 1, 4);
        }
    }

    if (noShadow)
    {
        if (primaryFill)
        {
            painter.setPen(Qt::NoPen);
        }
        else if (buttonStyle == QLatin1String("industrial"))
        {
            const QColor borderColor = underMouse()
                ? ElaThemeColor(d->_themeMode, PrimaryNormal)
                : ElaThemeColor(d->_themeMode, BasicBorderDeep);
            painter.setPen(QPen(borderColor, borderWidth));
        }
        else
        {
            const QColor borderColor = underMouse()
                ? ElaThemeColor(d->_themeMode, BasicBorderHover)
                : ElaThemeColor(d->_themeMode, BasicBorder);
            painter.setPen(QPen(borderColor, borderWidth));
        }
    }
    else
    {
        if (d->_themeMode == ElaThemeType::Light)
        {
            painter.setPen(primaryFill ? QPen(Qt::NoPen) : QPen(ElaThemeColor(ElaThemeType::Light, BasicBorder), borderWidth));
        }
        else
        {
            painter.setPen(Qt::NoPen);
        }
    }
    painter.setBrush(fillColor);
    painter.drawRoundedRect(foregroundRect, radius, radius);

    // 底边线绘制 (仅 Fluent 默认风格绘制)
    if (!noShadow && !d->_isPressed)
    {
        const int lineLeft = foregroundRect.x() + radius;
        const int lineRight = foregroundRect.right() - radius;
        if (lineLeft < lineRight)
        {
            painter.setPen(ElaThemeColor(d->_themeMode, BasicBaseLine));
            painter.drawLine(lineLeft, height() - d->_shadowBorderWidth,
                             lineRight, height() - d->_shadowBorderWidth);
        }
    }
    // 文字绘制
    painter.setPen(isEnabled() ? (d->_themeMode == ElaThemeType::Light ? d->_lightTextColor : d->_darkTextColor)
                               : ElaThemeColor(d->_themeMode, BasicTextDisable));
    painter.drawText(foregroundRect, Qt::AlignCenter, text());
    painter.restore();
}
