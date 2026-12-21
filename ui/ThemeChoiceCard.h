#pragma once

#include "theme/ThemeManifest.h"

#include <QFrame>
#include <QString>
#include <functional>

class QLabel;

namespace ui {
class ThemePreviewWidget;
}

class ThemeChoiceCard : public QFrame {
    Q_OBJECT

public:
    ThemeChoiceCard(const theme::ThemeManifest& manifest, const QString& displayName,
                    bool active, bool darkMode, QWidget* parent = nullptr);

    const QString& themeId() const { return m_themeId; }
    void setActive(bool active);
    void setDarkMode(bool dark);
    void setDisplayName(const QString& displayName);
    void refreshStyle();

    std::function<void()> onClicked;

    static QString localizedShellName(const QString& shellId);

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateElidedName();

    QString m_themeId;
    QString m_displayName;
    QString m_shellId;
    bool m_active = false;
    bool m_pressed = false;
    ui::ThemePreviewWidget* m_preview = nullptr;
    QLabel* m_nameLabel = nullptr;
    QLabel* m_badge = nullptr;
};
