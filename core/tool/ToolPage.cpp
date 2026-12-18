#include "ToolPage.h"
#include <QEvent>

ToolPage::ToolPage(QWidget* parent)
    : QWidget(parent)
{
}

void ToolPage::onDeactivated()
{
}

void ToolPage::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        onLanguageChanged();
    }
}

void ToolPage::retranslate()
{
}

void ToolPage::onLanguageChanged()
{
    retranslate();
}
