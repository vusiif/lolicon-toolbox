#pragma once

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QString>

namespace timecalc {

enum class DateOffsetUnit {
    Days,
    BusinessDays,
    Weeks,
    Months,
    Years
};

struct DurationResult {
    qint64 totalDays{0};
    qint64 totalHours{0};
    qint64 totalMinutes{0};
    qint64 totalSeconds{0};
    qint64 businessDays{0};
    qint64 weekendDays{0};
    int weeks{0};
    int remainingDays{0};
    int hours{0};
    int minutes{0};
    int seconds{0};
    bool isNegative{false};
    QString detailedSummary;
};

struct TimezoneInfo {
    QByteArray id;
    QString displayName;
    int offsetFromUtcSeconds{0};
    bool hasDaylightTime{false};
    bool isDaylightTime{false};
    QDateTime localTime;
};

struct TimezoneConversionResult {
    QDateTime sourceDateTime;
    QByteArray sourceTzId;
    QDateTime targetDateTime;
    QByteArray targetTzId;
    double timeDifferenceHours{0.0};
    bool isTargetAhead{true};
    QString summary;
};

struct DateOffsetResult {
    QDate baseDate;
    int offsetValue{0};
    DateOffsetUnit unit{DateOffsetUnit::Days};
    QDate targetDate;
    int dayOfWeek{1}; // 1 = Monday, 7 = Sunday
    QString dayOfWeekName;
    bool isLeapYear{false};
    qint64 daysFromToday{0};
    QString summary;
};

} // namespace timecalc
