#include "TimePage.h"
#include "UiTheme.h"

#include <ElaComboBox.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaSpinBox.h>
#include <ElaFlowLayout.h>
#include <ElaTheme.h>

#include <QApplication>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QClipboard>
#include <QEvent>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimeZone>
#include <QVBoxLayout>

namespace timecalc {

namespace {
constexpr std::array quickAddDays{1, 7, 30, 100, 365};

QFormLayout* wrappingForm()
{
    auto* form = new QFormLayout;
    form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(12);
    form->setVerticalSpacing(8);
    return form;
}
}

TimePage::TimePage(QWidget* parent) : ToolPage(parent) {
    setObjectName("timePage");

    auto* outerLayout = new QVBoxLayout(this);
    outerLayout->setContentsMargins(0, 0, 0, 0);

    auto* scroll = new ElaScrollArea(this);
    ui::styleToolScrollArea(scroll);
    outerLayout->addWidget(scroll);

    auto* content = new QWidget(scroll);
    scroll->setWidget(content);
    content->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);

    auto* contentLayout = new QVBoxLayout(content);
    contentLayout->setContentsMargins(20, 20, 20, 20);
    contentLayout->setSpacing(16);

    // Title & Hint
    m_title = ui::label({}, 18, ui::Tone::Primary, content);
    m_title->setWordWrap(true);
    m_hint = ui::label({}, 10, ui::Tone::Secondary, content);
    m_hint->setWordWrap(true);
    contentLayout->addWidget(m_title);
    contentLayout->addWidget(m_hint);

    // Tabs
    m_tabWidget = new QTabWidget(content);
    m_tabWidget->setObjectName("timeTabs");
    ui::styleTabWidget(m_tabWidget);

    auto* durationTab = new QWidget(m_tabWidget);
    durationTab->setAutoFillBackground(false);
    setupDurationTab(durationTab);
    m_tabWidget->addTab(durationTab, {});

    auto* timezoneTab = new QWidget(m_tabWidget);
    timezoneTab->setAutoFillBackground(false);
    setupTimezoneTab(timezoneTab);
    m_tabWidget->addTab(timezoneTab, {});

    auto* offsetTab = new QWidget(m_tabWidget);
    offsetTab->setAutoFillBackground(false);
    setupOffsetTab(offsetTab);
    m_tabWidget->addTab(offsetTab, {});

    contentLayout->addWidget(m_tabWidget);

    retranslate();

    // Initial triggers
    calculateDuration();
    convertTimezone();
    calculateDateOffset();
}

void TimePage::changeEvent(QEvent* event) {
    ToolPage::changeEvent(event);
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        calculateDuration();
        convertTimezone();
        calculateDateOffset();
        refreshWorldClock();
    }
}

void TimePage::retranslate() {
    m_title->setText(tr("Time & Date Calculator"));
    m_hint->setText(tr("Time span & business days calculation, global time zone conversion, and date arithmetic offset."));

    m_tabWidget->setTabText(0, ui::tabText(tr("Duration & Business Days")));
    m_tabWidget->setTabText(1, ui::tabText(tr("Timezone & World Clock")));
    m_tabWidget->setTabText(2, ui::tabText(tr("Date Offset & Arithmetic")));

    const QLocale calendarLocale(tr("en_US", "Locale for the date picker"));
    for (auto* edit : {m_startDateTimeEdit, m_endDateTimeEdit, m_sourceDateTimeEdit,
                       static_cast<QDateTimeEdit*>(m_offsetBaseDateEdit)}) {
        edit->setLocale(calendarLocale);
        edit->calendarWidget()->setLocale(calendarLocale);
    }

    // Duration Tab
    if (m_startLabel) m_startLabel->setText(tr("Start Date & Time:"));
    if (m_nowStartBtn) m_nowStartBtn->setText(tr("Now"));
    if (m_endLabel) m_endLabel->setText(tr("End Date & Time:"));
    if (m_nowEndBtn) m_nowEndBtn->setText(tr("Now"));
    if (m_swapDatesBtn) m_swapDatesBtn->setText(tr("⇅ Swap Dates"));
    if (m_includeEndDateCheck) m_includeEndDateCheck->setText(tr("Include end date (+1 inclusive day)"));
    if (m_quickAddLabel) m_quickAddLabel->setText(tr("Quick add to start:"));
    m_quickAddButtons.front()->setText(tr("+1 Day"));
    for (std::size_t i = 1; i < quickAddDays.size() - 1; ++i)
        m_quickAddButtons[i]->setText(tr("+%1 Days").arg(quickAddDays[i]));
    m_quickAddButtons.back()->setText(tr("+1 Year"));

    if (m_durResHeader) m_durResHeader->setText(tr("Duration & Workday Summary:"));
    if (m_copyDurBtn) m_copyDurBtn->setText(tr("📋 Copy Summary"));

    if (m_natDaysHeaderLabel) m_natDaysHeaderLabel->setText(tr("Natural Days:"));
    if (m_bizDaysHeaderLabel) m_bizDaysHeaderLabel->setText(tr("Business Days (Mon-Fri):"));
    if (m_wkndDaysHeaderLabel) m_wkndDaysHeaderLabel->setText(tr("Weekend Days (Sat-Sun):"));
    if (m_hoursHeaderLabel) m_hoursHeaderLabel->setText(tr("Total Hours:"));
    if (m_minsHeaderLabel) m_minsHeaderLabel->setText(tr("Total Minutes:"));
    if (m_secsHeaderLabel) m_secsHeaderLabel->setText(tr("Total Seconds:"));

    // Timezone Tab
    if (m_srcTzLabel) m_srcTzLabel->setText(tr("Source Timezone:"));
    if (m_srcTimeLabel) m_srcTimeLabel->setText(tr("Source Time:"));
    if (m_nowTzBtn) m_nowTzBtn->setText(tr("Now"));
    if (m_tgtTzLabel) m_tgtTzLabel->setText(tr("Target Timezone:"));
    if (m_swapTzBtn) m_swapTzBtn->setText(tr("⇄ Swap Zones"));
    if (m_copyTzBtn) m_copyTzBtn->setText(tr("📋 Copy Time"));

    if (m_worldHeaderLabel) m_worldHeaderLabel->setText(tr("Major World Cities Current Time:"));
    if (m_refreshWorldBtn) m_refreshWorldBtn->setText(tr("🔄 Refresh"));

    if (m_worldClockTable) {
        m_worldClockTable->setHorizontalHeaderLabels({
            tr("City / Region"), tr("Local Time"), tr("UTC Offset"), tr("Daylight Saving (DST)")
        });
    }

    // Offset Tab
    if (m_baseDateLabel) m_baseDateLabel->setText(tr("Base Date:"));
    if (m_todayBtn) m_todayBtn->setText(tr("Today"));
    if (m_offsetLabel) m_offsetLabel->setText(tr("Offset:"));
    if (m_offsetUnitCombo) {
        int cur = m_offsetUnitCombo->currentIndex();
        m_offsetUnitCombo->blockSignals(true);
        m_offsetUnitCombo->clear();
        m_offsetUnitCombo->addItem(tr("Natural Days"), static_cast<int>(DateOffsetUnit::Days));
        m_offsetUnitCombo->addItem(tr("Business Days (Skip Weekends)"), static_cast<int>(DateOffsetUnit::BusinessDays));
        m_offsetUnitCombo->addItem(tr("Weeks"), static_cast<int>(DateOffsetUnit::Weeks));
        m_offsetUnitCombo->addItem(tr("Months"), static_cast<int>(DateOffsetUnit::Months));
        m_offsetUnitCombo->addItem(tr("Years"), static_cast<int>(DateOffsetUnit::Years));
        m_offsetUnitCombo->setCurrentIndex(cur >= 0 ? cur : 0);
        m_offsetUnitCombo->blockSignals(false);
    }
    if (m_calcOffsetBtn) m_calcOffsetBtn->setText(tr("Calculate"));
    if (m_offsetResHeader) m_offsetResHeader->setText(tr("Calculated Target Date:"));
    if (m_copyOffsetBtn) m_copyOffsetBtn->setText(tr("📋 Copy Date"));
}

void TimePage::setupDurationTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    // Input Card
    auto* inputCard = new QFrame(tab);
    ui::styleCard(inputCard);
    auto* inputLayout = new QVBoxLayout(inputCard);
    inputLayout->setContentsMargins(16, 14, 16, 14);
    inputLayout->setSpacing(12);

    auto* dateForm = wrappingForm();
    auto* row1 = new QHBoxLayout;
    m_startLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    m_startDateTimeEdit = new QDateTimeEdit(QDateTime::currentDateTime(), inputCard);
    m_startDateTimeEdit->setObjectName("timeStartDateTime");
    m_startDateTimeEdit->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    m_startDateTimeEdit->setCalendarPopup(true);
    m_startDateTimeEdit->setMinimumWidth(180);
    row1->addWidget(m_startDateTimeEdit, 1);

    m_nowStartBtn = new ElaPushButton({}, inputCard);
    connect(m_nowStartBtn, &ElaPushButton::clicked, this, [this] {
        m_startDateTimeEdit->setDateTime(QDateTime::currentDateTime());
        calculateDuration();
    });
    row1->addWidget(m_nowStartBtn);
    dateForm->addRow(m_startLabel, row1);

    auto* row2 = new QHBoxLayout;
    m_endLabel = ui::label({}, 10, ui::Tone::Primary, inputCard);
    m_endDateTimeEdit = new QDateTimeEdit(QDateTime::currentDateTime().addDays(7), inputCard);
    m_endDateTimeEdit->setObjectName("timeEndDateTime");
    m_endDateTimeEdit->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    m_endDateTimeEdit->setCalendarPopup(true);
    m_endDateTimeEdit->setMinimumWidth(180);
    row2->addWidget(m_endDateTimeEdit, 1);

    m_nowEndBtn = new ElaPushButton({}, inputCard);
    connect(m_nowEndBtn, &ElaPushButton::clicked, this, [this] {
        m_endDateTimeEdit->setDateTime(QDateTime::currentDateTime());
        calculateDuration();
    });
    row2->addWidget(m_nowEndBtn);
    dateForm->addRow(m_endLabel, row2);
    inputLayout->addLayout(dateForm);

    auto* options = new ElaFlowLayout(0, 10, 6);
    options->setIsAnimation(false);
    m_swapDatesBtn = new ElaPushButton({}, inputCard);
    connect(m_swapDatesBtn, &ElaPushButton::clicked, this, [this] {
        auto dt1 = m_startDateTimeEdit->dateTime();
        m_startDateTimeEdit->setDateTime(m_endDateTimeEdit->dateTime());
        m_endDateTimeEdit->setDateTime(dt1);
        calculateDuration();
    });
    options->addWidget(m_swapDatesBtn);

    m_includeEndDateCheck = new QCheckBox({}, inputCard);
    m_includeEndDateCheck->setChecked(false);
    connect(m_includeEndDateCheck, &QCheckBox::toggled, this, &TimePage::calculateDuration);
    options->addWidget(m_includeEndDateCheck);
    inputLayout->addLayout(options);

    m_quickAddLabel = ui::label({}, 9, ui::Tone::Secondary, inputCard);
    m_quickAddLabel->setWordWrap(true);
    inputLayout->addWidget(m_quickAddLabel);
    auto* optRow = new ElaFlowLayout(0, 8, 6);
    optRow->setIsAnimation(false);

    for (std::size_t i = 0; i < quickAddDays.size(); ++i) {
        auto* button = new ElaPushButton(inputCard);
        button->setObjectName("timeQuickAdd");
        m_quickAddButtons[i] = button;
        connect(button, &ElaPushButton::clicked, this, [this, days = quickAddDays[i]] {
            m_endDateTimeEdit->setDateTime(m_startDateTimeEdit->dateTime().addDays(days));
        });
        optRow->addWidget(button);
    }

    inputLayout->addLayout(optRow);

    connect(m_startDateTimeEdit, &QDateTimeEdit::dateTimeChanged, this, &TimePage::calculateDuration);
    connect(m_endDateTimeEdit, &QDateTimeEdit::dateTimeChanged, this, &TimePage::calculateDuration);

    tabLayout->addWidget(inputCard);

    // Result Card
    auto* resultCard = new QFrame(tab);
    ui::styleCard(resultCard);
    auto* resLayout = new QVBoxLayout(resultCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(12);

    auto* resHeaderRow = new QHBoxLayout;
    m_durResHeader = ui::label({}, 11, ui::Tone::Primary, resultCard);
    m_durResHeader->setWordWrap(true);
    resHeaderRow->addWidget(m_durResHeader, 1);
    m_copyDurBtn = new ElaPushButton({}, resultCard);
    connect(m_copyDurBtn, &ElaPushButton::clicked, this, [this] {
        if (m_durationSummaryLabel) {
            qApp->clipboard()->setText(m_durationSummaryLabel->text());
        }
    });
    resHeaderRow->addWidget(m_copyDurBtn);
    resLayout->addLayout(resHeaderRow);

    m_durationSummaryLabel = ui::label("", 14, ui::Tone::Primary, resultCard);
    m_durationSummaryLabel->setObjectName("timeDurationSummary");
    {
        QFont f = m_durationSummaryLabel->font();
        f.setBold(true);
        m_durationSummaryLabel->setFont(f);
    }
    m_durationSummaryLabel->setWordWrap(true);
    resLayout->addWidget(m_durationSummaryLabel);

    auto* metrics = wrappingForm();

    m_natDaysHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_totalDaysLabel = ui::label("-", 10, ui::Tone::Primary, resultCard);
    metrics->addRow(m_natDaysHeaderLabel, m_totalDaysLabel);

    m_bizDaysHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_businessDaysLabel = ui::label("-", 10, ui::Tone::Success, resultCard);
    m_businessDaysLabel->setObjectName("timeBusinessDays");
    metrics->addRow(m_bizDaysHeaderLabel, m_businessDaysLabel);

    m_wkndDaysHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_weekendDaysLabel = ui::label("-", 10, ui::Tone::Primary, resultCard);
    metrics->addRow(m_wkndDaysHeaderLabel, m_weekendDaysLabel);

    m_hoursHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_totalHoursLabel = ui::label("-", 10, ui::Tone::Primary, resultCard);
    metrics->addRow(m_hoursHeaderLabel, m_totalHoursLabel);

    m_minsHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_totalMinutesLabel = ui::label("-", 10, ui::Tone::Primary, resultCard);
    metrics->addRow(m_minsHeaderLabel, m_totalMinutesLabel);

    m_secsHeaderLabel = ui::label({}, 10, ui::Tone::Secondary, resultCard);
    m_totalSecondsLabel = ui::label("-", 10, ui::Tone::Primary, resultCard);
    metrics->addRow(m_secsHeaderLabel, m_totalSecondsLabel);

    resLayout->addLayout(metrics);
    tabLayout->addWidget(resultCard);
    tabLayout->addStretch();
}

void TimePage::setupTimezoneTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    // Timezone converter card
    auto* convCard = new QFrame(tab);
    ui::styleCard(convCard);
    auto* convLayout = new QVBoxLayout(convCard);
    convLayout->setContentsMargins(16, 14, 16, 14);
    convLayout->setSpacing(12);

    auto majorZones = TimeCalculator::getMajorTimezones();

    auto* zoneForm = wrappingForm();
    m_srcTzLabel = ui::label({}, 10, ui::Tone::Primary, convCard);
    m_sourceTzCombo = new ElaComboBox(convCard);
    m_sourceTzCombo->setObjectName("timeSourceZone");
    m_sourceTzCombo->setMinimumContentsLength(14);
    m_sourceTzCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);

    for (const auto& tz : majorZones) {
        m_sourceTzCombo->addItem(tz.displayName, tz.id);
    }
    // Default to Asia/Shanghai
    int shIdx = m_sourceTzCombo->findData("Asia/Shanghai");
    if (shIdx >= 0) m_sourceTzCombo->setCurrentIndex(shIdx);

    zoneForm->addRow(m_srcTzLabel, m_sourceTzCombo);

    auto* sourceClock = new QHBoxLayout;
    m_srcTimeLabel = ui::label({}, 10, ui::Tone::Primary, convCard);
    m_sourceDateTimeEdit = new QDateTimeEdit(convCard);
    m_sourceDateTimeEdit->setObjectName("timeSourceDateTime");
    // The editor represents the selected source zone's wall-clock fields.
    m_sourceDateTimeEdit->setTimeZone(QTimeZone::UTC);
    const auto setSourceClockToNow = [this] {
        const QTimeZone sourceZone(m_sourceTzCombo->currentData().toByteArray());
        const QDateTime sourceNow = QDateTime::currentDateTime(sourceZone);
        if (sourceNow.isValid()) {
            m_sourceDateTimeEdit->setDateTime(QDateTime(sourceNow.date(), sourceNow.time(), QTimeZone::UTC));
        }
    };
    setSourceClockToNow();
    m_sourceDateTimeEdit->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
    m_sourceDateTimeEdit->setCalendarPopup(true);
    sourceClock->addWidget(m_sourceDateTimeEdit, 1);

    m_nowTzBtn = new ElaPushButton({}, convCard);
    connect(m_nowTzBtn, &ElaPushButton::clicked, this, [this, setSourceClockToNow] {
        setSourceClockToNow();
        convertTimezone();
    });
    sourceClock->addWidget(m_nowTzBtn);
    zoneForm->addRow(m_srcTimeLabel, sourceClock);

    m_tgtTzLabel = ui::label({}, 10, ui::Tone::Primary, convCard);
    m_targetTzCombo = new ElaComboBox(convCard);
    m_targetTzCombo->setObjectName("timeTargetZone");
    m_targetTzCombo->setMinimumContentsLength(14);
    m_targetTzCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    for (const auto& tz : majorZones) {
        m_targetTzCombo->addItem(tz.displayName, tz.id);
    }
    // Default to America/New_York
    int nyIdx = m_targetTzCombo->findData("America/New_York");
    if (nyIdx >= 0) m_targetTzCombo->setCurrentIndex(nyIdx);

    zoneForm->addRow(m_tgtTzLabel, m_targetTzCombo);
    convLayout->addLayout(zoneForm);

    m_swapTzBtn = new ElaPushButton({}, convCard);
    connect(m_swapTzBtn, &ElaPushButton::clicked, this, [this] {
        int idx1 = m_sourceTzCombo->currentIndex();
        m_sourceTzCombo->setCurrentIndex(m_targetTzCombo->currentIndex());
        m_targetTzCombo->setCurrentIndex(idx1);
        convertTimezone();
    });
    convLayout->addWidget(m_swapTzBtn, 0, Qt::AlignLeft);

    // Converted Output Display
    auto* convOutRow = new QHBoxLayout;
    m_targetDateTimeLabel = ui::label("-", 15, ui::Tone::Primary, convCard);
    m_targetDateTimeLabel->setObjectName("timeConvertedDateTime");
    {
        QFont f = m_targetDateTimeLabel->font();
        f.setBold(true);
        m_targetDateTimeLabel->setFont(f);
    }
    m_targetDateTimeLabel->setWordWrap(true);
    convOutRow->addWidget(m_targetDateTimeLabel, 1);

    m_tzDiffLabel = ui::label("-", 10, ui::Tone::Secondary, convCard);
    m_targetDstLabel = ui::label("", 9, ui::Tone::Secondary, convCard);
    m_targetDstLabel->setWordWrap(true);

    m_copyTzBtn = new ElaPushButton({}, convCard);
    connect(m_copyTzBtn, &ElaPushButton::clicked, this, [this] {
        if (m_targetDateTimeLabel) {
            qApp->clipboard()->setText(m_targetDateTimeLabel->text());
        }
    });
    convOutRow->addWidget(m_copyTzBtn);
    convLayout->addLayout(convOutRow);
    convLayout->addWidget(m_tzDiffLabel);
    convLayout->addWidget(m_targetDstLabel);

    connect(m_sourceTzCombo, &ElaComboBox::currentIndexChanged, this, &TimePage::convertTimezone);
    connect(m_targetTzCombo, &ElaComboBox::currentIndexChanged, this, &TimePage::convertTimezone);
    connect(m_sourceDateTimeEdit, &QDateTimeEdit::dateTimeChanged, this, &TimePage::convertTimezone);

    tabLayout->addWidget(convCard);

    // World Clock Board Card
    auto* worldCard = new QFrame(tab);
    ui::styleCard(worldCard);
    auto* worldLayout = new QVBoxLayout(worldCard);
    worldLayout->setContentsMargins(16, 14, 16, 14);
    worldLayout->setSpacing(10);

    auto* worldHeader = new QHBoxLayout;
    m_worldHeaderLabel = ui::label({}, 11, ui::Tone::Primary, worldCard);
    m_worldHeaderLabel->setWordWrap(true);
    worldHeader->addWidget(m_worldHeaderLabel, 1);
    m_refreshWorldBtn = new ElaPushButton({}, worldCard);
    connect(m_refreshWorldBtn, &ElaPushButton::clicked, this, &TimePage::refreshWorldClock);
    worldHeader->addWidget(m_refreshWorldBtn);
    worldLayout->addLayout(worldHeader);

    m_worldClockTable = new QTableWidget(worldCard);
    m_worldClockTable->setObjectName("timeWorldClocks");
    ui::styleTableWidget(m_worldClockTable);
    m_worldClockTable->setColumnCount(4);
    m_worldClockTable->horizontalHeader()->setMinimumSectionSize(85);
    m_worldClockTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_worldClockTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_worldClockTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_worldClockTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_worldClockTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_worldClockTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_worldClockTable->setMinimumHeight(240);
    worldLayout->addWidget(m_worldClockTable);

    tabLayout->addWidget(worldCard);
    tabLayout->addStretch();

    refreshWorldClock();
}

void TimePage::setupOffsetTab(QWidget* tab) {
    auto* tabLayout = new QVBoxLayout(tab);
    tabLayout->setContentsMargins(12, 12, 12, 12);
    tabLayout->setSpacing(14);

    auto* offsetCard = new QFrame(tab);
    ui::styleCard(offsetCard);
    auto* offLayout = new QVBoxLayout(offsetCard);
    offLayout->setContentsMargins(16, 14, 16, 14);
    offLayout->setSpacing(12);

    auto* offsetForm = wrappingForm();
    auto* row1 = new QHBoxLayout;
    m_baseDateLabel = ui::label({}, 10, ui::Tone::Primary, offsetCard);
    m_offsetBaseDateEdit = new QDateEdit(QDate::currentDate(), offsetCard);
    m_offsetBaseDateEdit->setObjectName("timeOffsetDate");
    m_offsetBaseDateEdit->setDisplayFormat("yyyy-MM-dd");
    m_offsetBaseDateEdit->setCalendarPopup(true);
    m_offsetBaseDateEdit->setMinimumWidth(140);
    row1->addWidget(m_offsetBaseDateEdit, 1);

    m_todayBtn = new ElaPushButton({}, offsetCard);
    connect(m_todayBtn, &ElaPushButton::clicked, this, [this] {
        m_offsetBaseDateEdit->setDate(QDate::currentDate());
        calculateDateOffset();
    });
    row1->addWidget(m_todayBtn);
    offsetForm->addRow(m_baseDateLabel, row1);

    auto* row2 = new QHBoxLayout;
    m_offsetLabel = ui::label({}, 10, ui::Tone::Primary, offsetCard);

    m_offsetSpinBox = new ElaSpinBox(offsetCard);
    m_offsetSpinBox->setRange(-99999, 99999);
    m_offsetSpinBox->setValue(30);
    m_offsetSpinBox->setMinimumWidth(90);
    row2->addWidget(m_offsetSpinBox);

    m_offsetUnitCombo = new ElaComboBox(offsetCard);
    m_offsetUnitCombo->setMinimumContentsLength(14);
    m_offsetUnitCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    row2->addWidget(m_offsetUnitCombo, 1);
    offsetForm->addRow(m_offsetLabel, row2);
    offLayout->addLayout(offsetForm);

    m_calcOffsetBtn = new ElaPushButton({}, offsetCard);
    ui::primaryButton(m_calcOffsetBtn);
    connect(m_calcOffsetBtn, &ElaPushButton::clicked, this, &TimePage::calculateDateOffset);
    offLayout->addWidget(m_calcOffsetBtn, 0, Qt::AlignLeft);

    connect(m_offsetBaseDateEdit, &QDateEdit::dateChanged, this, &TimePage::calculateDateOffset);
    connect(m_offsetSpinBox, &ElaSpinBox::valueChanged, this, &TimePage::calculateDateOffset);
    connect(m_offsetUnitCombo, &ElaComboBox::currentIndexChanged, this, &TimePage::calculateDateOffset);

    tabLayout->addWidget(offsetCard);

    // Target Result Card
    auto* resCard = new QFrame(tab);
    ui::styleCard(resCard);
    auto* resLayout = new QVBoxLayout(resCard);
    resLayout->setContentsMargins(16, 14, 16, 14);
    resLayout->setSpacing(12);

    auto* resHeader = new QHBoxLayout;
    m_offsetResHeader = ui::label({}, 11, ui::Tone::Primary, resCard);
    m_offsetResHeader->setWordWrap(true);
    resHeader->addWidget(m_offsetResHeader, 1);
    m_copyOffsetBtn = new ElaPushButton({}, resCard);
    connect(m_copyOffsetBtn, &ElaPushButton::clicked, this, [this] {
        if (m_offsetResultDateLabel) {
            qApp->clipboard()->setText(m_offsetResultDateLabel->text());
        }
    });
    resHeader->addWidget(m_copyOffsetBtn);
    resLayout->addLayout(resHeader);

    auto* dateRow = new QHBoxLayout;
    m_offsetResultDateLabel = ui::label("-", 18, ui::Tone::Primary, resCard);
    {
        QFont f = m_offsetResultDateLabel->font();
        f.setBold(true);
        m_offsetResultDateLabel->setFont(f);
    }
    dateRow->addWidget(m_offsetResultDateLabel);

    m_offsetResultDayOfWeekLabel = ui::label("-", 12, ui::Tone::Secondary, resCard);
    m_offsetResultDayOfWeekLabel->setWordWrap(true);
    dateRow->addWidget(m_offsetResultDayOfWeekLabel);
    dateRow->addStretch();
    resLayout->addLayout(dateRow);

    m_offsetResultDetailsLabel = ui::label("-", 10, ui::Tone::Secondary, resCard);
    m_offsetResultDetailsLabel->setWordWrap(true);
    resLayout->addWidget(m_offsetResultDetailsLabel);

    tabLayout->addWidget(resCard);
    tabLayout->addStretch();
}

void TimePage::calculateDuration() {
    if (!m_startDateTimeEdit || !m_endDateTimeEdit || !m_durationSummaryLabel) return;

    auto start = m_startDateTimeEdit->dateTime();
    auto end = m_endDateTimeEdit->dateTime();
    bool incEnd = m_includeEndDateCheck->isChecked();

    auto res = TimeCalculator::calculateDuration(start, end, incEnd);

    m_durationSummaryLabel->setText(res.detailedSummary);
    m_totalDaysLabel->setText(QString::number(res.totalDays));
    const qint64 spanDays = res.businessDays + res.weekendDays;
    const double businessPct = spanDays > 0 ? (res.businessDays * 100.0) / spanDays : 0.0;
    m_businessDaysLabel->setText(tr("%1 days (%2%)")
        .arg(res.businessDays)
        .arg(QString::number(businessPct, 'f', 1)));
    m_weekendDaysLabel->setText(QString::number(res.weekendDays));
    m_totalHoursLabel->setText(QString::number(res.totalHours));
    m_totalMinutesLabel->setText(QString::number(res.totalMinutes));
    m_totalSecondsLabel->setText(QString::number(res.totalSeconds));
}

void TimePage::convertTimezone() {
    if (!m_sourceTzCombo || !m_targetTzCombo || !m_sourceDateTimeEdit || !m_targetDateTimeLabel) return;

    QByteArray srcTz = m_sourceTzCombo->currentData().toByteArray();
    QByteArray tgtTz = m_targetTzCombo->currentData().toByteArray();
    QDateTime srcDt = m_sourceDateTimeEdit->dateTime();

    auto res = TimeCalculator::convertTimezone(srcDt, srcTz, tgtTz);
    m_targetDateTimeLabel->setText(res.targetDateTime.toString("yyyy-MM-dd HH:mm:ss"));
    QString sign = res.timeDifferenceHours >= 0 ? "+" : "";
    m_tzDiffLabel->setText(QString("Δ = %1%2 h").arg(sign).arg(res.timeDifferenceHours, 0, 'f', 1));
    m_targetDstLabel->setText(res.summary);
}

void TimePage::calculateDateOffset() {
    if (!m_offsetBaseDateEdit || !m_offsetSpinBox || !m_offsetUnitCombo || !m_offsetResultDateLabel) return;

    QDate base = m_offsetBaseDateEdit->date();
    int val = m_offsetSpinBox->value();
    auto unit = static_cast<DateOffsetUnit>(m_offsetUnitCombo->currentData().toInt());

    auto res = TimeCalculator::calculateDateOffset(base, val, unit);

    m_offsetResultDateLabel->setText(res.targetDate.toString("yyyy-MM-dd"));
    m_offsetResultDayOfWeekLabel->setText(res.dayOfWeekName);
    m_offsetResultDetailsLabel->setText(res.summary);
}

void TimePage::refreshWorldClock() {
    if (!m_worldClockTable) return;

    auto clocks = TimeCalculator::getMajorTimezones();
    m_worldClockTable->setRowCount(clocks.size());

    for (int i = 0; i < clocks.size(); ++i) {
        const auto& c = clocks[i];
        auto* city = new QTableWidgetItem(c.displayName);
        city->setToolTip(c.displayName);
        m_worldClockTable->setItem(i, 0, city);
        m_worldClockTable->setItem(i, 1, new QTableWidgetItem(c.localTime.toString("yyyy-MM-dd HH:mm:ss")));
        int hours = c.offsetFromUtcSeconds / 3600;
        int mins = std::abs((c.offsetFromUtcSeconds % 3600) / 60);
        QString offsetStr = QString("UTC%1%2:%3")
            .arg(hours >= 0 ? "+" : "-")
            .arg(std::abs(hours), 2, 10, QChar('0'))
            .arg(mins, 2, 10, QChar('0'));
        m_worldClockTable->setItem(i, 2, new QTableWidgetItem(offsetStr));
        m_worldClockTable->setItem(i, 3, new QTableWidgetItem(c.isDaylightTime ? tr("Yes (DST)") : tr("Standard")));
    }
}

} // namespace timecalc
