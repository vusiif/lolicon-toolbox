#pragma once

#include "theme/ThemeManifest.h"

#include <QWidget>

namespace ui {

class ThemePreviewWidget : public QWidget {
    Q_OBJECT

public:
    explicit ThemePreviewWidget(bool darkMode, QWidget* parent = nullptr, bool compact = false);

    void setManifest(const theme::ThemeManifest& manifest, const QString& accentId = {});
    void setDarkMode(bool darkMode);
    bool isDarkMode() const { return m_darkMode; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    theme::ThemeManifest m_manifest;
    QString m_accentId;
    bool m_darkMode = false;
    bool m_compact = false;
};

}  // namespace ui
