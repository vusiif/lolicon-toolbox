#pragma once

#include "tool/ToolPage.h"
#include "VaultTypes.h"

class ElaPushButton;
class ElaLineEdit;
class ElaTabWidget;
class QLabel;

namespace vault {

class VaultPage : public ToolPage {
    Q_OBJECT

public:
    explicit VaultPage(QWidget* parent = nullptr);
    ~VaultPage() override = default;

protected:
    void changeEvent(QEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void chooseSourceFile();
    void chooseDestRpxFile();
    void generateRandomPassword();
    void onPasswordChanged(const QString& pwd);
    void runEncrypt();

    void chooseRpxFile();
    void chooseDecOutputDir();
    void runDecrypt();

private:
    void retranslate();
    void updateEncryptControls();
    void updateDecryptControls();
    void loadEncryptSource(const QString& path);
    void loadDecryptRpx(const QString& path);

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};

    ElaTabWidget* m_tabWidget{nullptr};

    // Tab 1: Encrypt Pack
    QLabel* m_srcFileLabel{nullptr};
    QLabel* m_srcInfoLabel{nullptr};
    ElaPushButton* m_srcBrowseBtn{nullptr};
    ElaLineEdit* m_encPasswordEdit{nullptr};
    ElaLineEdit* m_encConfirmEdit{nullptr};
    ElaPushButton* m_randomPwdBtn{nullptr};
    QLabel* m_pwdStrengthLabel{nullptr};
    ElaLineEdit* m_destRpxEdit{nullptr};
    ElaPushButton* m_destBrowseBtn{nullptr};
    ElaPushButton* m_encryptBtn{nullptr};

    // Tab 2: Decrypt Extract
    QLabel* m_rpxFileLabel{nullptr};
    QLabel* m_rpxInfoLabel{nullptr};
    ElaPushButton* m_rpxBrowseBtn{nullptr};
    QLabel* m_containerInfoCard{nullptr};
    ElaLineEdit* m_decPasswordEdit{nullptr};
    ElaLineEdit* m_decOutputDirEdit{nullptr};
    ElaPushButton* m_decOutputDirBrowseBtn{nullptr};
    ElaPushButton* m_decryptBtn{nullptr};

    QLabel* m_statusLabel{nullptr};

    QString m_sourceFilePath;
    QString m_rpxFilePath;
    RpxHeader m_inspectedHeader;
};

} // namespace vault
