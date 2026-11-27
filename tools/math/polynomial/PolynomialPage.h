#pragma once

#include "tool/ToolPage.h"
#include "PolynomialSolver.h"
#include <array>

class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class QLabel;
class QTableWidget;

namespace poly {

class PolynomialPage : public ToolPage {
    Q_OBJECT
public:
    explicit PolynomialPage(QWidget* parent = nullptr);
    ~PolynomialPage() override = default;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void onDegreeChanged(int index);
    void solvePolynomial();

private:
    void setupUI(QWidget* content);
    void updateInputVisibility(int degree);
    void applyPreset(int degree, const QList<double>& coeffs);
    void retranslate();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};

    QLabel* m_degreeLabel{nullptr};
    ElaComboBox* m_degreeCombo{nullptr};
    ElaLineEdit* m_coeffA{nullptr};
    ElaLineEdit* m_coeffB{nullptr};
    ElaLineEdit* m_coeffC{nullptr};
    ElaLineEdit* m_coeffD{nullptr};
    ElaLineEdit* m_coeffE{nullptr};

    QLabel* m_labelA{nullptr};
    QLabel* m_labelB{nullptr};
    QLabel* m_labelC{nullptr};
    QLabel* m_labelD{nullptr};
    QLabel* m_labelE{nullptr};
    std::array<QWidget*, 5> m_coefficientTerms{};

    QLabel* m_presetsLabel{nullptr};
    QLabel* m_resHeaderLabel{nullptr};
    ElaPushButton* m_copyBtn{nullptr};

    QLabel* m_equationLabel{nullptr};
    QLabel* m_summaryLabel{nullptr};
    QLabel* m_discriminantLabel{nullptr};
    QTableWidget* m_rootsTable{nullptr};
};

} // namespace poly
