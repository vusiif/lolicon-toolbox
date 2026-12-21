#include "UiTheme.h"
#include "theme/ThemeColorMath.h"
#include "theme/ThemeManager.h"
#include <ElaTheme.h>
#include <ElaComboBox.h>
#include <ElaDoubleSpinBox.h>
#include <ElaIconButton.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaSpinBox.h>
#include <QApplication>
#include <QLineEdit>
#include <algorithm>
#include <QFont>
#include <QFontDatabase>
#include <QLabel>
#include <QFrame>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QStyle>
#include <QTabWidget>
#include <QTabBar>
#include <QScrollArea>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>
#include <QWidget>

namespace {
class ThemeBroadcaster : public QObject {
public:
    explicit ThemeBroadcaster(QObject* parent = nullptr) : QObject(parent) {}
    void notifyAll() {
        QList<Entry> snapshot;
        snapshot.reserve(m_listeners.size());
        for (auto it = m_listeners.begin(); it != m_listeners.end();) {
            if (!it->receiver) {
                it = m_listeners.erase(it);
                continue;
            }
            snapshot.append(*it);
            ++it;
        }
        for (const auto& entry : snapshot) {
            if (entry.receiver && entry.callback) entry.callback();
        }
    }
    void addListener(QObject* receiver, std::function<void()> cb) {
        if (!receiver || !cb) return;
        m_listeners.append({QPointer<QObject>(receiver), std::move(cb)});
    }
private:
    struct Entry {
        QPointer<QObject> receiver;
        std::function<void()> callback;
    };
    QList<Entry> m_listeners;
};

ThemeBroadcaster& broadcaster() {
    static ThemeBroadcaster instance;
    return instance;
}

ThemeBroadcaster& progressStyleBroadcaster() {
    static ThemeBroadcaster instance;
    return instance;
}

QString& activeProgressBarStyle() {
    static QString styleId = QStringLiteral("random");
    return styleId;
}

QPointer<theme::ThemeManager> g_themeManager;

theme::ThemePalette currentPalette(const bool dark) {
    if (g_themeManager) return g_themeManager->effectivePalette(dark);
    return dark ? theme::ThemePalette::classicDark() : theme::ThemePalette::classicLight();
}

theme::ThemeMetrics currentMetrics() {
    if (g_themeManager) return g_themeManager->activeTheme().metrics;
    return theme::ThemeMetrics{};
}

QColor color(const ElaThemeType::ThemeColor role) {
    return eTheme->getThemeColor(eTheme->getThemeMode(), role);
}

void syncElaThemeMode(const ElaThemeType::ThemeMode mode, const theme::ThemePalette& p)
{
    const bool isDark = mode == ElaThemeType::Dark;
    const QColor hoverBg = theme::ThemeColorMath::blend(p.surfaceBg, p.textPrimary, isDark ? 0.08 : 0.05);
    const QColor pressBg = theme::ThemeColorMath::blend(p.surfaceBg, p.textPrimary, isDark ? 0.14 : 0.09);
    const QColor primaryPress = theme::ThemeColorMath::blend(p.primaryHover, Qt::black, 0.12);
    const QColor disabledText = theme::ThemeColorMath::blend(p.textMuted, p.surfaceBg, 0.40);
    const QColor selectedAlpha = QColor(p.primary.red(), p.primary.green(), p.primary.blue(), isDark ? 52 : 34);
    const QColor selectedHoverAlpha = QColor(p.primary.red(), p.primary.green(), p.primary.blue(), isDark ? 72 : 48);
    const QColor hoverAlpha = QColor(p.textPrimary.red(), p.textPrimary.green(), p.textPrimary.blue(), isDark ? 18 : 14);
    const QColor pressAlpha = QColor(p.textPrimary.red(), p.textPrimary.green(), p.textPrimary.blue(), isDark ? 28 : 22);
    const QColor baseAlpha = p.surfaceBg;
    const QColor disableBg = theme::ThemeColorMath::blend(p.surfaceBg, p.wellBg, 0.55);

    eTheme->setThemeColor(mode, ElaThemeType::WindowBase, p.shellBg);
    eTheme->setThemeColor(mode, ElaThemeType::WindowCentralStackBase, p.canvasBg);
    eTheme->setThemeColor(mode, ElaThemeType::PopupBase, p.surfaceBg);
    eTheme->setThemeColor(mode, ElaThemeType::PopupHover, hoverBg);
    eTheme->setThemeColor(mode, ElaThemeType::PopupBorder, p.border);
    eTheme->setThemeColor(mode, ElaThemeType::PopupBorderHover, p.borderStrong);
    eTheme->setThemeColor(mode, ElaThemeType::DialogBase, p.surfaceBg);
    eTheme->setThemeColor(mode, ElaThemeType::DialogLayoutArea, p.wellBg);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBase, p.surfaceBg);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBaseAlpha, baseAlpha);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBaseDeep, p.wellBg);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBaseLine, p.border);
    eTheme->setThemeColor(mode, ElaThemeType::BasicHemline, p.borderStrong);
    eTheme->setThemeColor(mode, ElaThemeType::BasicDisable, disableBg);
    eTheme->setThemeColor(mode, ElaThemeType::BasicHover, hoverBg);
    eTheme->setThemeColor(mode, ElaThemeType::BasicPress, pressBg);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBorder, p.border);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBorderDeep, p.borderStrong);
    eTheme->setThemeColor(mode, ElaThemeType::BasicBorderHover, p.borderStrong);
    eTheme->setThemeColor(mode, ElaThemeType::BasicText, p.textPrimary);
    eTheme->setThemeColor(mode, ElaThemeType::BasicTextInvert, p.primaryText);
    eTheme->setThemeColor(mode, ElaThemeType::BasicDetailsText, p.textSecondary);
    eTheme->setThemeColor(mode, ElaThemeType::BasicTextNoFocus, p.textSecondary);
    eTheme->setThemeColor(mode, ElaThemeType::BasicTextCategory, p.textMuted);
    eTheme->setThemeColor(mode, ElaThemeType::BasicTextDisable, disabledText);
    eTheme->setThemeColor(mode, ElaThemeType::BasicTextPress, p.textPrimary);
    eTheme->setThemeColor(mode, ElaThemeType::PrimaryNormal, p.primary);
    eTheme->setThemeColor(mode, ElaThemeType::PrimaryHover, p.primaryHover);
    eTheme->setThemeColor(mode, ElaThemeType::PrimaryPress, primaryPress);
    eTheme->setThemeColor(mode, ElaThemeType::BasicIndicator, p.primary);
    eTheme->setThemeColor(mode, ElaThemeType::BasicChute,
                          theme::ThemeColorMath::blend(p.wellBg, p.borderStrong, isDark ? 0.35 : 0.45));
    eTheme->setThemeColor(mode, ElaThemeType::BasicHoverAlpha, hoverAlpha);
    eTheme->setThemeColor(mode, ElaThemeType::BasicPressAlpha, pressAlpha);
    eTheme->setThemeColor(mode, ElaThemeType::BasicSelectedAlpha, selectedAlpha);
    eTheme->setThemeColor(mode, ElaThemeType::BasicSelectedHoverAlpha, selectedHoverAlpha);
    eTheme->setThemeColor(mode, ElaThemeType::ScrollBarHandle, p.borderStrong);
    eTheme->setThemeColor(mode, ElaThemeType::StatusDanger, p.danger);
}

void refreshLabel(QLabel* label)
{
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    const auto p = currentPalette(isDark);
    const auto tone = static_cast<ui::Tone>(label->property("tone").toInt());
    QColor foreground = p.textPrimary;
    if (tone == ui::Tone::Secondary) foreground = p.textSecondary;
    if (tone == ui::Tone::Danger) foreground = p.danger;
    if (tone == ui::Tone::Success) foreground = p.success;
    auto palette = label->palette();
    palette.setColor(QPalette::WindowText, foreground);
    label->setPalette(palette);
    label->update();
}

void applyGlobalStyleSheet()
{
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;
    const auto p = currentPalette(isDark);
    const auto m = currentMetrics();

    const QString basicBorder = p.border.name();
    const QString basicText = p.textPrimary.name();
    const QString basicDetailsText = p.textSecondary.name();
    const QString primaryNormal = p.primary.name();
    const QString selectedText = p.primaryText.name();
    const QString inputBase = p.surfaceBg.name();
    const QString cardBg = p.surfaceBg.name();

    const QString tabUnselectedBg = p.wellBg.name();
    const QString tabHoverBg = theme::ThemeColorMath::blend(p.wellBg, p.surfaceBg, 0.5).name();
    const QString tabSelectedBg = p.surfaceBg.name();
    const QString tableAltRowBg = isDark ? "rgba(255, 255, 255, 0.03)" : "rgba(0, 0, 0, 0.02)";
    const QString headerBg = p.wellBg.name();
    const QString scrollTrack = p.shellBg.name();
    const QString scrollThumb = p.borderStrong.name();

    QString qss = QString(R"(
        /* Global Cards */
        QFrame[card="true"] {
            background: %14;
            border: %18px solid %1;
            border-radius: %17px;
        }

        /* Global TabWidget & TabBar */
        QTabWidget {
            background: transparent;
        }
        QTabWidget::pane {
            border: %18px solid %1;
            background: transparent;
            border-radius: %17px;
            top: -1px;
        }
        QTabBar {
            background: transparent;
            qproperty-drawBase: 0;
        }
        QTabBar::tab {
            background: %2;
            color: %3;
            border: %18px solid %1;
            border-bottom: 2px solid transparent;
            border-top-left-radius: %16px;
            border-top-right-radius: %16px;
            padding: 7px 12px;
            margin-right: 4px;
            font-size: 13px;
            font-weight: 500;
        }
        QTabBar::tab:hover {
            background: %4;
            color: %5;
        }
        QTabBar::tab:selected {
            background: %6;
            color: %5;
            border-bottom: 2px solid %7;
            font-weight: bold;
        }
        QTabBar::tab:!selected {
            margin-top: 2px;
        }

        /* Global TableWidget & TableView */
        QTableWidget, QTableView {
            background-color: transparent;
            alternate-background-color: %8;
            color: %5;
            gridline-color: %1;
            border: %18px solid %1;
            border-radius: %16px;
            selection-background-color: %7;
            selection-color: %12;
        }
        QTableWidget::item, QTableView::item {
            padding: 4px 8px;
            border: none;
            color: %5;
        }
        QTableWidget::item:selected, QTableView::item:selected {
            background-color: %7;
            color: %12;
        }
        QHeaderView {
            background: transparent;
        }
        QHeaderView::section {
            background-color: %9;
            color: %5;
            padding: 5px 8px;
            border: none;
            border-right: 1px solid %1;
            border-bottom: 1px solid %1;
            font-weight: bold;
            font-size: 12px;
        }
        QTableCornerButton::section {
            background-color: %9;
            border: none;
            border-right: 1px solid %1;
            border-bottom: 1px solid %1;
        }

        QDateTimeEdit {
            background-color: %13;
            color: %5;
            border: %18px solid %1;
            border-radius: %16px;
            padding: 4px 8px;
        }
        QDateTimeEdit:focus {
            border-color: %7;
        }
        QDateTimeEdit QLineEdit {
            background-color: transparent;
            color: %5;
        }
        QCalendarWidget QTableView {
            background-color: %13;
            border: none;
            border-radius: 0;
        }
        /* Calendar cells are measured without the data table padding. */
        QCalendarWidget QTableView::item {
            padding: 0;
        }

        /* Modern Flat ScrollBar */
        QScrollBar:vertical {
            background: %10;
            width: 8px;
            margin: 0px;
            border-radius: %15px;
        }
        QScrollBar::handle:vertical {
            background: %11;
            min-height: 24px;
            border-radius: %15px;
        }
        QScrollBar::handle:vertical:hover {
            background: %7;
        }
        QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
            height: 0px;
        }
        /* Unstyled, these show Qt's dotted page pattern over the track. */
        QScrollBar::add-page, QScrollBar::sub-page {
            background: none;
        }
        QScrollBar:horizontal {
            background: %10;
            height: 8px;
            margin: 0px;
            border-radius: %15px;
        }
        QScrollBar::handle:horizontal {
            background: %11;
            min-width: 24px;
            border-radius: %15px;
        }
        QScrollBar::handle:horizontal:hover {
            background: %7;
        }
        QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
            width: 0px;
        }
    )")
    .arg(basicBorder)           // %1
    .arg(tabUnselectedBg)       // %2
    .arg(basicDetailsText)      // %3
    .arg(tabHoverBg)            // %4
    .arg(basicText)             // %5
    .arg(tabSelectedBg)         // %6
    .arg(primaryNormal)         // %7
    .arg(tableAltRowBg)         // %8
    .arg(headerBg)              // %9
    .arg(scrollTrack)           // %10
    .arg(scrollThumb)           // %11
    .arg(selectedText)          // %12
    .arg(inputBase)             // %13
    .arg(cardBg)                // %14
    .arg(m.radiusSm)            // %15
    .arg(m.radiusMd)            // %16
    .arg(m.radiusLg)            // %17
    .arg(m.borderWidth);        // %18

    if (g_themeManager) {
        const QString extra = g_themeManager->effectiveOverrideQss(isDark);
        if (!extra.isEmpty()) {
            qss += QStringLiteral("\n/* Theme package override.qss */\n");
            qss += extra;
        }
    }

    static QString lastQss;
    if (qss != lastQss) {
        lastQss = qss;
        qApp->setStyleSheet(qss);
    }
}

namespace {
bool setWidgetTextPalette(QWidget* widget, const QColor& text, const QColor& placeholder)
{
    if (!widget) return false;
    QPalette pal = widget->palette();
    if (pal.color(QPalette::Text) == text && pal.color(QPalette::PlaceholderText) == placeholder) {
        return false;
    }
    pal.setColor(QPalette::Text, text);
    pal.setColor(QPalette::PlaceholderText, placeholder);
    widget->setPalette(pal);
    return true;
}

bool setButtonColorsIfChanged(ElaPushButton* btn,
                              const QColor& lBase, const QColor& lHover, const QColor& lPress, const QColor& lText,
                              const QColor& dBase, const QColor& dHover, const QColor& dPress, const QColor& dText)
{
    bool changed = false;
    if (btn->getLightDefaultColor() != lBase) { btn->setLightDefaultColor(lBase); changed = true; }
    if (btn->getLightHoverColor() != lHover) { btn->setLightHoverColor(lHover); changed = true; }
    if (btn->getLightPressColor() != lPress) { btn->setLightPressColor(lPress); changed = true; }
    if (btn->getLightTextColor() != lText) { btn->setLightTextColor(lText); changed = true; }
    if (btn->getDarkDefaultColor() != dBase) { btn->setDarkDefaultColor(dBase); changed = true; }
    if (btn->getDarkHoverColor() != dHover) { btn->setDarkHoverColor(dHover); changed = true; }
    if (btn->getDarkPressColor() != dPress) { btn->setDarkPressColor(dPress); changed = true; }
    if (btn->getDarkTextColor() != dText) { btn->setDarkTextColor(dText); changed = true; }
    return changed;
}
}

void applyPalette()
{
    if (g_themeManager) {
        syncElaThemeMode(ElaThemeType::Light, g_themeManager->effectivePalette(false));
        syncElaThemeMode(ElaThemeType::Dark, g_themeManager->effectivePalette(true));
    }

    auto palette = qApp->palette();
    palette.setColor(QPalette::Window, color(ElaThemeType::WindowBase));
    palette.setColor(QPalette::WindowText, color(ElaThemeType::BasicText));
    palette.setColor(QPalette::Base, color(ElaThemeType::BasicBase));
    palette.setColor(QPalette::Text, color(ElaThemeType::BasicText));
    palette.setColor(QPalette::Button, color(ElaThemeType::BasicBase));
    palette.setColor(QPalette::ButtonText, color(ElaThemeType::BasicText));
    palette.setColor(QPalette::Mid, color(ElaThemeType::BasicBorder));
    palette.setColor(QPalette::Highlight, color(ElaThemeType::PrimaryNormal));
    palette.setColor(QPalette::HighlightedText, color(ElaThemeType::BasicTextInvert));
    palette.setColor(QPalette::PlaceholderText, color(ElaThemeType::BasicDetailsText));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, color(ElaThemeType::BasicTextDisable));
    qApp->setPalette(palette);

    applyGlobalStyleSheet();

    const auto m = currentMetrics();
    const bool noShadow = (m.shadowStyle == QLatin1String("none"))
        || (m.buttonStyle == QLatin1String("flat"))
        || (m.buttonStyle == QLatin1String("industrial"))
        || (m.buttonStyle == QLatin1String("pill"));
    const int btnRadius = (m.buttonStyle == QLatin1String("industrial"))
        ? std::min(m.radiusSm, 2)
        : (m.buttonStyle == QLatin1String("pill") ? 18 : m.radiusMd);
    const int inputRadius = (m.buttonStyle == QLatin1String("industrial"))
        ? std::min(m.radiusSm, 2)
        : m.radiusMd;

    const int borderWidth = std::max(1, m.borderWidth);
    if (qApp) {
        qApp->setProperty("tbButtonStyle", m.buttonStyle);
        qApp->setProperty("tbNoShadow", noShadow);
        qApp->setProperty("tbButtonRadius", btnRadius);
        qApp->setProperty("tbInputRadius", inputRadius);
        qApp->setProperty("tbBorderWidth", borderWidth);
    }

    // Hot-refresh live Ela widgets so switching themes never leaves stale
    // constructor-copied colors, palettes, or radii behind.
    const QColor lBase = ElaThemeColor(ElaThemeType::Light, BasicBase);
    const QColor lHover = ElaThemeColor(ElaThemeType::Light, BasicHover);
    const QColor lPress = ElaThemeColor(ElaThemeType::Light, BasicPress);
    const QColor lText = ElaThemeColor(ElaThemeType::Light, BasicText);
    const QColor lHoverAlpha = ElaThemeColor(ElaThemeType::Light, BasicHoverAlpha);
    const QColor dBase = ElaThemeColor(ElaThemeType::Dark, BasicBase);
    const QColor dHover = ElaThemeColor(ElaThemeType::Dark, BasicHover);
    const QColor dPress = ElaThemeColor(ElaThemeType::Dark, BasicPress);
    const QColor dText = ElaThemeColor(ElaThemeType::Dark, BasicText);
    const QColor dHoverAlpha = ElaThemeColor(ElaThemeType::Dark, BasicHoverAlpha);
    const QColor curText = color(ElaThemeType::BasicText);
    const QColor curPlaceholder = color(ElaThemeType::BasicDetailsText);

    for (auto* w : QApplication::allWidgets()) {
        if (!w) continue;
        if (auto* btn = qobject_cast<ElaPushButton*>(w)) {
            bool changed = false;
            if (btn->getBorderRadius() != btnRadius) {
                btn->setBorderRadius(btnRadius);
                changed = true;
            }
            if (!btn->property("tbPrimaryBound").toBool() && !btn->property("tbSegBound").toBool()) {
                if (btn->property("tbPrimaryFill").toBool()) {
                    btn->setProperty("tbPrimaryFill", false);
                    changed = true;
                }
                changed |= setButtonColorsIfChanged(btn, lBase, lHover, lPress, lText, dBase, dHover, dPress, dText);
            }
            if (changed) btn->update();
        } else if (auto* iconBtn = qobject_cast<ElaIconButton*>(w)) {
            bool changed = false;
            if (iconBtn->getLightHoverColor() != lHoverAlpha) { iconBtn->setLightHoverColor(lHoverAlpha); changed = true; }
            if (iconBtn->getDarkHoverColor() != dHoverAlpha) { iconBtn->setDarkHoverColor(dHoverAlpha); changed = true; }
            if (iconBtn->getLightIconColor() != lText) { iconBtn->setLightIconColor(lText); changed = true; }
            if (iconBtn->getDarkIconColor() != dText) { iconBtn->setDarkIconColor(dText); changed = true; }
            if (iconBtn->getLightHoverIconColor() != lText) { iconBtn->setLightHoverIconColor(lText); changed = true; }
            if (iconBtn->getDarkHoverIconColor() != dText) { iconBtn->setDarkHoverIconColor(dText); changed = true; }
            if (changed) iconBtn->update();
        } else if (auto* combo = qobject_cast<ElaComboBox*>(w)) {
            bool changed = false;
            if (combo->getBorderRadius() != inputRadius) {
                combo->setBorderRadius(inputRadius);
                changed = true;
            }
            if (combo->isEditable() && combo->lineEdit()) {
                changed |= setWidgetTextPalette(combo->lineEdit(), curText, curPlaceholder);
            }
            if (changed) combo->update();
        } else if (auto* edit = qobject_cast<ElaLineEdit*>(w)) {
            if (edit->getBorderRadius() != inputRadius) {
                edit->setBorderRadius(inputRadius);
                edit->update();
            }
        } else if (auto* plain = qobject_cast<ElaPlainTextEdit*>(w)) {
            if (setWidgetTextPalette(plain, curText, curPlaceholder)) {
                plain->update();
            }
        } else if (auto* dspin = qobject_cast<ElaDoubleSpinBox*>(w)) {
            if (setWidgetTextPalette(dspin, curText, curPlaceholder)) {
                dspin->update();
            }
            if (dspin->findChild<QLineEdit*>()) {
                setWidgetTextPalette(dspin->findChild<QLineEdit*>(), curText, curPlaceholder);
            }
        } else if (auto* spin = qobject_cast<ElaSpinBox*>(w)) {
            if (setWidgetTextPalette(spin, curText, curPlaceholder)) {
                spin->update();
            }
            if (spin->findChild<QLineEdit*>()) {
                setWidgetTextPalette(spin->findChild<QLineEdit*>(), curText, curPlaceholder);
            }
        }
    }

    broadcaster().notifyAll();
    for (auto* w : QApplication::topLevelWidgets()) {
        if (w) w->update();
    }
}
}

void ui::initializeTheme(const QObject* lifetime, theme::ThemeManager* manager)
{
    g_themeManager = manager;
    applyPalette();
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, lifetime, applyPalette);
    if (manager) {
        QObject::connect(manager, &theme::ThemeManager::activeThemeChanged, lifetime, applyPalette);
    }
}

theme::ThemeManager* ui::themeManager()
{
    return g_themeManager.data();
}

theme::ThemePalette ui::activePalette()
{
    return currentPalette(eTheme->getThemeMode() == ElaThemeType::Dark);
}

theme::ThemeMetrics ui::activeMetrics()
{
    return currentMetrics();
}

QFont ui::headingFont(const int pointSize, const bool bold)
{
    const QString typo = currentMetrics().typography;
    QFont f = qApp ? qApp->font() : QFont();
    if (typo == QLatin1String("serif")) {
        f.setFamilies({QStringLiteral("Georgia"), QStringLiteral("Noto Serif SC"),
                       QStringLiteral("Source Han Serif SC"), QStringLiteral("SimSun"),
                       QStringLiteral("Times New Roman")});
        f.setStyleHint(QFont::Serif);
    } else if (typo == QLatin1String("mono")) {
        f.setFamilies({QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"),
                       QStringLiteral("Sarasa Fixed SC"), QStringLiteral("Courier New")});
        f.setStyleHint(QFont::Monospace);
    } else {
        f.setStyleHint(QFont::SansSerif);
    }
    f.setPointSize(pointSize);
    f.setBold(bold);
    return f;
}

QFont ui::monoFont(const int pointSize, const bool bold)
{
    QFont f;
    f.setFamilies({QStringLiteral("Cascadia Mono"), QStringLiteral("Consolas"),
                   QStringLiteral("Sarasa Fixed SC"), QStringLiteral("Courier New")});
    f.setStyleHint(QFont::Monospace);
    f.setPointSize(pointSize);
    f.setBold(bold);
    return f;
}

QIcon ui::appIcon(const QColor& accent)
{
    const theme::ThemePalette p = activePalette();
    const QColor bg = accent.isValid() ? accent : p.primary;
    const QColor fg = p.primaryText.isValid() ? p.primaryText : QColor(Qt::white);
    const QColor fgSoft(fg.red(), fg.green(), fg.blue(), 190);

    QIcon icon;
    for (const int sz : {16, 24, 32, 48, 64}) {
        QPixmap pm(sz, sz);
        pm.fill(Qt::transparent);
        QPainter painter(&pm);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const qreal s = static_cast<qreal>(sz);
        const qreal pad = s * 0.06;
        const qreal box = s - pad * 2.0;
        const qreal radius = s * 0.22;

        painter.setPen(Qt::NoPen);
        painter.setBrush(bg);
        painter.drawRoundedRect(QRectF(pad, pad, box, box), radius, radius);

        // 2x2 precision geometric toolbox mark (top-right block slightly offset)
        const qreal cell = box * 0.28;
        const qreal gap = box * 0.11;
        const qreal origin = pad + (box - (cell * 2.0 + gap)) * 0.5;
        const qreal cellR = std::max(1.0, s * 0.055);

        painter.setBrush(fg);
        painter.drawRoundedRect(QRectF(origin, origin, cell, cell), cellR, cellR);
        painter.drawRoundedRect(QRectF(origin, origin + cell + gap, cell, cell), cellR, cellR);
        painter.drawRoundedRect(QRectF(origin + cell + gap, origin + cell + gap, cell, cell), cellR, cellR);

        painter.setBrush(fgSoft);
        const qreal shift = box * 0.04;
        painter.drawRoundedRect(QRectF(origin + cell + gap + shift, origin - shift, cell, cell), cellR, cellR);
        painter.end();
        icon.addPixmap(pm);
    }
    return icon;
}

void ui::refreshTheme()
{
    applyPalette();
}

void ui::onThemeChanged(QObject* receiver, std::function<void()> callback)
{
    broadcaster().addListener(receiver, std::move(callback));
}

QString ui::progressBarStyle()
{
    return activeProgressBarStyle();
}

void ui::setProgressBarStyle(const QString& styleId)
{
    const QString normalized = styleId.trimmed().isEmpty() ? QStringLiteral("random") : styleId.trimmed();
    if (activeProgressBarStyle() == normalized) return;
    activeProgressBarStyle() = normalized;
    progressStyleBroadcaster().notifyAll();
}

void ui::onProgressBarStyleChanged(QObject* receiver, std::function<void()> callback)
{
    progressStyleBroadcaster().addListener(receiver, std::move(callback));
}

QLabel* ui::label(const QString& text, const int size, const Tone tone, QWidget* parent)
{
    auto* result = new QLabel(text, parent);
    result->setTextFormat(Qt::PlainText);
    QFont font = result->font();
    font.setPointSize(size);
    result->setFont(font);
    result->setWordWrap(true);
    setTone(result, tone);
    onThemeChanged(result, [result] { refreshLabel(result); });
    return result;
}

void ui::setTone(QLabel* label, Tone tone) { label->setProperty("tone", static_cast<int>(tone)); refreshLabel(label); }

void ui::styleCard(QFrame* card)
{
    card->setProperty("card", true);
    if (auto* st = card->style()) {
        st->unpolish(card);
        st->polish(card);
    }
}

QFrame* ui::makeCard(QWidget* parent)
{
    auto* frame = new QFrame(parent);
    styleCard(frame);
    return frame;
}

void ui::styleToolScrollArea(QScrollArea* area)
{
    area->setFrameShape(QFrame::NoFrame);
    area->setWidgetResizable(true);
    area->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
}

ui::ScrollPage ui::makeToolPageScroll(QWidget* page, const QMargins& margins, const int spacing)
{
    auto* outer = new QVBoxLayout(page);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new ElaScrollArea(page);
    styleToolScrollArea(scroll);
    outer->addWidget(scroll);
    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    // QScrollArea::setWidget() enables autoFillBackground on the widget; reset after attachment.
    content->setAutoFillBackground(false);
    if (auto* viewport = scroll->viewport()) viewport->setAutoFillBackground(false);
    auto* layout = new QVBoxLayout(content);
    layout->setContentsMargins(margins);
    layout->setSpacing(spacing);
    return {scroll, content, layout};
}

void ui::styleTabWidget(QTabWidget* tabWidget)
{
    tabWidget->setDocumentMode(false);
    tabWidget->setTabsClosable(false);
    tabWidget->setMovable(false);
    tabWidget->setUsesScrollButtons(true);
    tabWidget->setElideMode(Qt::ElideNone);
    auto* bar = tabWidget->tabBar();
    bar->setExpanding(false);
    bar->setCursor(Qt::PointingHandCursor);
}

void ui::styleTableWidget(QTableWidget* tableWidget)
{
    tableWidget->setFrameShape(QFrame::NoFrame);
    tableWidget->setAlternatingRowColors(true);
    tableWidget->setShowGrid(true);
    tableWidget->verticalHeader()->setVisible(false);
}

QString ui::tabText(const QString& text) { return QString(text).replace('&', "&&"); }

void ui::setButtonText(ElaPushButton* button, const QString& text)
{
    button->setText(text);
    // Room for the rounded border on both sides, as on Ela's buttons without '&'.
    constexpr int padding = 32;
    button->setMinimumWidth(button->fontMetrics().horizontalAdvance(text) + padding);
}

namespace {
void applyPrimaryButtonColors(ElaPushButton* button)
{
    if (!button) return;
    bool changed = false;
    if (!button->property("tbPrimaryFill").toBool()) {
        button->setProperty("tbPrimaryFill", true);
        changed = true;
    }
    changed |= setButtonColorsIfChanged(
        button,
        ElaThemeColor(ElaThemeType::Light, PrimaryNormal),
        ElaThemeColor(ElaThemeType::Light, PrimaryHover),
        ElaThemeColor(ElaThemeType::Light, PrimaryPress),
        ElaThemeColor(ElaThemeType::Light, BasicTextInvert),
        ElaThemeColor(ElaThemeType::Dark, PrimaryNormal),
        ElaThemeColor(ElaThemeType::Dark, PrimaryHover),
        ElaThemeColor(ElaThemeType::Dark, PrimaryPress),
        ElaThemeColor(ElaThemeType::Dark, BasicTextInvert));
    if (changed) button->update();
}

void applySegmentedButtonColors(ElaPushButton* button, const bool selected)
{
    if (!button) return;
    bool changed = false;
    if (button->property("tbPrimaryFill").toBool() != selected) {
        button->setProperty("tbPrimaryFill", selected);
        changed = true;
    }
    changed |= setButtonColorsIfChanged(
        button,
        eTheme->getThemeColor(ElaThemeType::Light, selected ? ElaThemeType::PrimaryNormal : ElaThemeType::BasicBase),
        eTheme->getThemeColor(ElaThemeType::Light, selected ? ElaThemeType::PrimaryHover : ElaThemeType::BasicHover),
        eTheme->getThemeColor(ElaThemeType::Light, selected ? ElaThemeType::PrimaryPress : ElaThemeType::BasicPress),
        eTheme->getThemeColor(ElaThemeType::Light, selected ? ElaThemeType::BasicTextInvert : ElaThemeType::BasicText),
        eTheme->getThemeColor(ElaThemeType::Dark, selected ? ElaThemeType::PrimaryNormal : ElaThemeType::BasicBase),
        eTheme->getThemeColor(ElaThemeType::Dark, selected ? ElaThemeType::PrimaryHover : ElaThemeType::BasicHover),
        eTheme->getThemeColor(ElaThemeType::Dark, selected ? ElaThemeType::PrimaryPress : ElaThemeType::BasicPress),
        eTheme->getThemeColor(ElaThemeType::Dark, selected ? ElaThemeType::BasicTextInvert : ElaThemeType::BasicText));
    if (changed) button->update();
}
}

void ui::primaryButton(ElaPushButton* button)
{
    if (!button) return;
    applyPrimaryButtonColors(button);
    if (!button->property("tbPrimaryBound").toBool()) {
        button->setProperty("tbPrimaryBound", true);
        onThemeChanged(button, [button] { applyPrimaryButtonColors(button); });
    }
}

void ui::styleSegmentedButton(ElaPushButton* button, const bool selected)
{
    if (!button) return;
    button->setProperty("tbSegSelected", selected);
    applySegmentedButtonColors(button, selected);
    if (!button->property("tbSegBound").toBool()) {
        button->setProperty("tbSegBound", true);
        onThemeChanged(button, [button] {
            applySegmentedButtonColors(button, button->property("tbSegSelected").toBool());
        });
    }
}
