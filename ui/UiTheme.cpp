#include "UiTheme.h"
#include <ElaTheme.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <QApplication>
#include <QLabel>
#include <QFrame>
#include <QPalette>
#include <QStyle>
#include <QTabWidget>
#include <QTabBar>
#include <QScrollArea>
#include <QTableWidget>
#include <QHeaderView>
#include <QVBoxLayout>

namespace {
QColor color(const ElaThemeType::ThemeColor role) { return eTheme->getThemeColor(eTheme->getThemeMode(), role); }

void refreshLabel(QLabel* label)
{
    const auto tone = static_cast<ui::Tone>(label->property("tone").toInt());
    QColor foreground = color(ElaThemeType::BasicText);
    if (tone == ui::Tone::Secondary) foreground = color(ElaThemeType::BasicDetailsText);
    if (tone == ui::Tone::Danger) foreground = color(ElaThemeType::StatusDanger);
    if (tone == ui::Tone::Success) foreground = eTheme->getThemeMode() == ElaThemeType::Light ? QColor("#0F7B0F") : QColor("#6CCB5F");
    auto palette = label->palette();
    palette.setColor(QPalette::WindowText, foreground);
    label->setPalette(palette);
    label->update();
}

void applyGlobalStyleSheet()
{
    const bool isDark = eTheme->getThemeMode() == ElaThemeType::Dark;

    const QString basicBorder = color(ElaThemeType::BasicBorder).name();
    const QString basicText = color(ElaThemeType::BasicText).name();
    const QString basicDetailsText = color(ElaThemeType::BasicDetailsText).name();
    const QString primaryNormal = color(ElaThemeType::PrimaryNormal).name();
    const QString selectedText = color(ElaThemeType::BasicTextInvert).name();
    const QString inputBase = color(ElaThemeType::BasicBase).name();
    const QString cardBg = color(ElaThemeType::PopupBase).name();

    const QString tabUnselectedBg = isDark ? "#232328" : "#EBECEF";
    const QString tabHoverBg = isDark ? "#2D2D34" : "#F4F5F7";
    const QString tabSelectedBg = isDark ? "#2A2A30" : "#FFFFFF";
    const QString tableAltRowBg = isDark ? "rgba(255, 255, 255, 0.03)" : "rgba(0, 0, 0, 0.02)";
    const QString headerBg = isDark ? "#202025" : "#F0F1F5";
    const QString scrollTrack = isDark ? "#1A1A1E" : "#F0F0F2";
    const QString scrollThumb = isDark ? "#404048" : "#C4C6CC";

    QString qss = QString(R"(
        /* Global Cards */
        QFrame[card="true"] {
            background: %14;
            border: 1px solid %1;
            border-radius: 8px;
        }

        /* Global TabWidget & TabBar */
        QTabWidget {
            background: transparent;
        }
        QTabWidget::pane {
            border: 1px solid %1;
            background: transparent;
            border-radius: 8px;
            top: -1px;
        }
        QTabBar {
            background: transparent;
            qproperty-drawBase: 0;
        }
        QTabBar::tab {
            background: %2;
            color: %3;
            border: 1px solid %1;
            border-bottom: 2px solid transparent;
            border-top-left-radius: 6px;
            border-top-right-radius: 6px;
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
            border: 1px solid %1;
            border-radius: 6px;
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
            border: 1px solid %1;
            border-radius: 6px;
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
            border-radius: 4px;
        }
        QScrollBar::handle:vertical {
            background: %11;
            min-height: 24px;
            border-radius: 4px;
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
            border-radius: 4px;
        }
        QScrollBar::handle:horizontal {
            background: %11;
            min-width: 24px;
            border-radius: 4px;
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
    .arg(cardBg);               // %14

    qApp->setStyleSheet(qss);
}

void applyPalette()
{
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
}
}

void ui::initializeTheme(const QObject* lifetime)
{
    applyPalette();
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, lifetime, applyPalette);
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
    QObject::connect(eTheme, &ElaTheme::themeModeChanged, result, [result] { refreshLabel(result); });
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

void ui::primaryButton(ElaPushButton* button)
{
    button->setLightDefaultColor(ElaThemeColor(ElaThemeType::Light, PrimaryNormal));
    button->setLightHoverColor(ElaThemeColor(ElaThemeType::Light, PrimaryHover));
    button->setLightPressColor(ElaThemeColor(ElaThemeType::Light, PrimaryPress));
    button->setLightTextColor(ElaThemeColor(ElaThemeType::Light, BasicTextInvert));
    button->setDarkDefaultColor(ElaThemeColor(ElaThemeType::Dark, PrimaryNormal));
    button->setDarkHoverColor(ElaThemeColor(ElaThemeType::Dark, PrimaryHover));
    button->setDarkPressColor(ElaThemeColor(ElaThemeType::Dark, PrimaryPress));
    button->setDarkTextColor(ElaThemeColor(ElaThemeType::Dark, BasicTextInvert));
    button->update();
}

void ui::styleSegmentedButton(ElaPushButton* button, const bool selected)
{
    if (!button) return;
    for (const auto mode : {ElaThemeType::Light, ElaThemeType::Dark}) {
        const auto base = eTheme->getThemeColor(mode, selected ? ElaThemeType::PrimaryNormal : ElaThemeType::BasicBase);
        const auto hover = eTheme->getThemeColor(mode, selected ? ElaThemeType::PrimaryHover : ElaThemeType::BasicHover);
        const auto press = eTheme->getThemeColor(mode, selected ? ElaThemeType::PrimaryPress : ElaThemeType::BasicPress);
        const auto text = eTheme->getThemeColor(mode, selected ? ElaThemeType::BasicTextInvert : ElaThemeType::BasicText);
        if (mode == ElaThemeType::Light) {
            button->setLightDefaultColor(base);
            button->setLightHoverColor(hover);
            button->setLightPressColor(press);
            button->setLightTextColor(text);
        } else {
            button->setDarkDefaultColor(base);
            button->setDarkHoverColor(hover);
            button->setDarkPressColor(press);
            button->setDarkTextColor(text);
        }
    }
    button->update();
}
