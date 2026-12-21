#pragma once

#include <QWidget>

class QFrame;
class QLabel;
class QPushButton;
class QVBoxLayout;

// Owns mode-specific header chrome for HomePage (Bento Hero, Workbench strip,
// standard/editorial masthead title, subtitle, and editorial divider rule).
class HomeHeaderChrome : public QWidget {
    Q_OBJECT

public:
    explicit HomeHeaderChrome(QWidget* parent = nullptr);

    void setLayoutMode(const QString& mode);
    void setSubtitleCounts(int visibleCount, int totalCount, int groupCount, bool filtered, bool compactViewport);
    void retranslate();
    void refreshThemeStyles();

signals:
    void openThemeStudioRequested();

private:
    QString m_layoutMode = QStringLiteral("cards");

    QFrame* m_bentoHero = nullptr;
    QLabel* m_heroIcon = nullptr;
    QLabel* m_heroTitle = nullptr;
    QLabel* m_heroSubtitle = nullptr;
    QLabel* m_heroBadge = nullptr;
    QPushButton* m_heroStudioBtn = nullptr;

    QFrame* m_workbenchStrip = nullptr;
    QLabel* m_wbDot = nullptr;
    QLabel* m_wbTitle = nullptr;
    QLabel* m_wbStats = nullptr;

    QLabel* m_titleLabel = nullptr;
    QLabel* m_subtitleLabel = nullptr;
    QFrame* m_editorialRule = nullptr;
};
