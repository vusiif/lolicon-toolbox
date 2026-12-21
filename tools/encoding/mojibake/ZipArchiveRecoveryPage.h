#pragma once
#include "ZipArchiveRecovery.h"
#include <QFutureWatcher>
#include <QTimer>
#include <QWidget>
#include <array>

class ElaComboBox;
class ElaLineEdit;
class ElaPlainTextEdit;
namespace ui { class FunProgressBar; }
class ElaPushButton;
class ElaTreeView;
class QDragEnterEvent;
class QDropEvent;
class QLabel;
class QStandardItem;
class QStandardItemModel;

class ZipArchiveRecoveryPage : public QWidget {
    Q_OBJECT
public:
    explicit ZipArchiveRecoveryPage(QWidget* parent = nullptr);
    ~ZipArchiveRecoveryPage() override;
    void openArchive(const QString& path);
    void extractTo(const QString& destination);

protected:
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    void retranslate();
    void rebuildTree();
    void refreshPlan();
    void refresh();
    void selectEntry(int index);
    void setName(const QString& name, int candidateIndex = -1);
    bool busy() const;
    QString encodingLabel(const mojibake::ZipEntry& entry) const;

    QLabel *m_title, *m_description, *m_path, *m_status, *m_planLabel, *m_summary, *m_nameLabel, *m_folderEncLabel;
    ElaPushButton *m_open, *m_rescan, *m_cancel, *m_applyRecommended, *m_applyFolderEncoding;
    ElaPushButton *m_applyName, *m_resetName, *m_export;
    ElaComboBox* m_folderEncoding;
    ui::FunProgressBar* m_progress;
    ElaTreeView* m_tree;
    QStandardItemModel* m_model;
    ElaLineEdit* m_name;
    ElaPlainTextEdit* m_details;
    std::array<ElaPushButton*, 5> m_candidates;
    QList<QStandardItem*> m_rows;

    mojibake::ZipPlan m_plan;
    mojibake::ZipExtractResult m_extractResult;
    int m_selected = -1;
    QString m_archivePath;
    mojibake::Cancellation m_cancelToken;
    mojibake::ZipProgressPtr m_scanProgress;
    mojibake::ZipProgressPtr m_extractProgress;
    QFutureWatcher<mojibake::ZipPlan> m_scan;
    QFutureWatcher<mojibake::ZipExtractResult> m_extract;
    bool m_scanning = false;
    bool m_extracting = false;
    QTimer m_timer;
};
