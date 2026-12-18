#pragma once

#include <QWidget>

class ToolPage : public QWidget
{
    Q_OBJECT

public:
    explicit ToolPage(QWidget* parent = nullptr);
    ~ToolPage() override = default;

    virtual void onDeactivated();

protected:
    void changeEvent(QEvent* event) override;
    virtual void retranslate();
    virtual void onLanguageChanged();
};
