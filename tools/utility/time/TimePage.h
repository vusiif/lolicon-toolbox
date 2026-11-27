#pragma once

#include "tool/ToolPage.h"
#include "TimeCalculator.h"
#include <QDateTimeEdit>
#include <array>

class ElaComboBox;
class ElaLineEdit;
class ElaPushButton;
class ElaSpinBox;
class QCheckBox;
class QLabel;
class QTabWidget;
class QTableWidget;

namespace timecalc {

class TimePage : public ToolPage {
    Q_OBJECT
public:
    explicit TimePage(QWidget* parent = nullptr);
    ~TimePage() override = default;

protected:
    void changeEvent(QEvent* event) override;

private slots:
    void calculateDuration();
    void convertTimezone();
    void calculateDateOffset();
    void refreshWorldClock();

private:
    void setupDurationTab(QWidget* tab);
    void setupTimezoneTab(QWidget* tab);
    void setupOffsetTab(QWidget* tab);
    void retranslate();

    QLabel* m_title{nullptr};
    QLabel* m_hint{nullptr};
    QTabWidget* m_tabWidget{nullptr};

    // Duration Tab
    QLabel* m_startLabel{nullptr};
    ElaPushButton* m_nowStartBtn{nullptr};
    QLabel* m_endLabel{nullptr};
    ElaPushButton* m_nowEndBtn{nullptr};
    ElaPushButton* m_swapDatesBtn{nullptr};
    QLabel* m_quickAddLabel{nullptr};
    std::array<ElaPushButton*, 5> m_quickAddButtons{};
    QDateTimeEdit* m_startDateTimeEdit{nullptr};
    QDateTimeEdit* m_endDateTimeEdit{nullptr};
    QCheckBox* m_includeEndDateCheck{nullptr};
    QLabel* m_durResHeader{nullptr};
    ElaPushButton* m_copyDurBtn{nullptr};
    QLabel* m_durationSummaryLabel{nullptr};
    QLabel* m_natDaysHeaderLabel{nullptr};
    QLabel* m_totalDaysLabel{nullptr};
    QLabel* m_bizDaysHeaderLabel{nullptr};
    QLabel* m_businessDaysLabel{nullptr};
    QLabel* m_wkndDaysHeaderLabel{nullptr};
    QLabel* m_weekendDaysLabel{nullptr};
    QLabel* m_hoursHeaderLabel{nullptr};
    QLabel* m_totalHoursLabel{nullptr};
    QLabel* m_minsHeaderLabel{nullptr};
    QLabel* m_totalMinutesLabel{nullptr};
    QLabel* m_secsHeaderLabel{nullptr};
    QLabel* m_totalSecondsLabel{nullptr};

    // Timezone Tab
    QLabel* m_srcTzLabel{nullptr};
    QLabel* m_srcTimeLabel{nullptr};
    ElaPushButton* m_nowTzBtn{nullptr};
    QLabel* m_tgtTzLabel{nullptr};
    ElaPushButton* m_swapTzBtn{nullptr};
    ElaComboBox* m_sourceTzCombo{nullptr};
    QDateTimeEdit* m_sourceDateTimeEdit{nullptr};
    ElaComboBox* m_targetTzCombo{nullptr};
    QLabel* m_targetDateTimeLabel{nullptr};
    QLabel* m_tzDiffLabel{nullptr};
    QLabel* m_targetDstLabel{nullptr};
    ElaPushButton* m_copyTzBtn{nullptr};
    QLabel* m_worldHeaderLabel{nullptr};
    ElaPushButton* m_refreshWorldBtn{nullptr};
    QTableWidget* m_worldClockTable{nullptr};

    // Offset Tab
    QLabel* m_baseDateLabel{nullptr};
    ElaPushButton* m_todayBtn{nullptr};
    QLabel* m_offsetLabel{nullptr};
    ElaPushButton* m_calcOffsetBtn{nullptr};
    QDateEdit* m_offsetBaseDateEdit{nullptr};
    ElaSpinBox* m_offsetSpinBox{nullptr};
    ElaComboBox* m_offsetUnitCombo{nullptr};
    QLabel* m_offsetResHeader{nullptr};
    ElaPushButton* m_copyOffsetBtn{nullptr};
    QLabel* m_offsetResultDateLabel{nullptr};
    QLabel* m_offsetResultDayOfWeekLabel{nullptr};
    QLabel* m_offsetResultDetailsLabel{nullptr};
};

} // namespace timecalc
