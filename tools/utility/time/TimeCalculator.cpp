#include "TimeCalculator.h"

#include <QDateTime>
#include <QLocale>
#include <QTimeZone>
#include <cmath>

namespace timecalc {

qint64 TimeCalculator::calculateBusinessDays(const QDate& startDate,
                                             const QDate& endDate,
                                             bool includeEndDate,
                                             const QSet<QDate>& customHolidays,
                                             const QSet<QDate>& customWorkdays) {
    if (!startDate.isValid() || !endDate.isValid()) {
        return 0;
    }

    bool inverted = false;
    QDate cur = startDate;
    QDate target = endDate;
    if (cur > target) {
        std::swap(cur, target);
        inverted = true;
    }

    qint64 businessDays = 0;
    QDate endLimit = includeEndDate ? target : target.addDays(-1);

    while (cur <= endLimit) {
        int dow = cur.dayOfWeek(); // 1 = Monday, 7 = Sunday
        bool isWeekend = (dow == 6 || dow == 7);

        if (customWorkdays.contains(cur)) {
            // Marked explicitly as workday (e.g. shift/makeup workday)
            ++businessDays;
        } else if (customHolidays.contains(cur)) {
            // Marked explicitly as holiday
        } else if (!isWeekend) {
            ++businessDays;
        }
        cur = cur.addDays(1);
    }

    return inverted ? -businessDays : businessDays;
}

DurationResult TimeCalculator::calculateDuration(const QDateTime& start,
                                                const QDateTime& end,
                                                bool includeEndDate) {
    DurationResult res;
    if (!start.isValid() || !end.isValid()) {
        res.detailedSummary = "Invalid date/time";
        return res;
    }

    qint64 totalSecs = start.secsTo(end);
    if (totalSecs < 0) {
        res.isNegative = true;
        totalSecs = -totalSecs;
    }

    res.totalSeconds = totalSecs;
    res.totalMinutes = totalSecs / 60;
    res.totalHours = totalSecs / 3600;
    res.totalDays = totalSecs / 86400;

    res.weeks = static_cast<int>(res.totalDays / 7);
    res.remainingDays = static_cast<int>(res.totalDays % 7);
    res.hours = static_cast<int>((totalSecs % 86400) / 3600);
    res.minutes = static_cast<int>((totalSecs % 3600) / 60);
    res.seconds = static_cast<int>(totalSecs % 60);

    QDate d1 = start.date();
    QDate d2 = end.date();
    if (d1 > d2) {
        std::swap(d1, d2);
    }

    qint64 totalCalDays = d1.daysTo(d2);
    if (includeEndDate) {
        totalCalDays += 1;
    }

    res.businessDays = std::abs(calculateBusinessDays(d1, d2, includeEndDate));
    res.weekendDays = (totalCalDays >= res.businessDays) ? (totalCalDays - res.businessDays) : 0;

    res.detailedSummary = formatDuration(res);
    return res;
}

TimezoneConversionResult TimeCalculator::convertTimezone(const QDateTime& sourceDt,
                                                         const QByteArray& sourceTzId,
                                                         const QByteArray& targetTzId) {
    TimezoneConversionResult result;
    if (!sourceDt.isValid()) {
        result.summary = "Invalid source datetime";
        return result;
    }

    QTimeZone srcTz(sourceTzId);
    if (!srcTz.isValid()) {
        srcTz = QTimeZone::utc();
    }
    QTimeZone dstTz(targetTzId);
    if (!dstTz.isValid()) {
        dstTz = QTimeZone::utc();
    }

    QDateTime srcWithTz(sourceDt.date(), sourceDt.time(), srcTz);
    QDateTime dstDt = srcWithTz.toTimeZone(dstTz);

    result.sourceDateTime = srcWithTz;
    result.sourceTzId = srcTz.id();
    result.targetDateTime = dstDt;
    result.targetTzId = dstTz.id();

    int srcOffsetSecs = srcTz.offsetFromUtc(srcWithTz);
    int dstOffsetSecs = dstTz.offsetFromUtc(dstDt);
    int diffSecs = dstOffsetSecs - srcOffsetSecs;

    result.timeDifferenceHours = static_cast<double>(diffSecs) / 3600.0;
    result.isTargetAhead = (diffSecs >= 0);

    QString diffText;
    if (diffSecs == 0) {
        diffText = "Same time zone (0 hours difference)";
    } else {
        double absHours = std::abs(result.timeDifferenceHours);
        diffText = QString("%1 %2 hours %3")
            .arg(result.isTargetAhead ? "Ahead by" : "Behind by")
            .arg(QString::number(absHours, 'f', (std::floor(absHours) == absHours) ? 0 : 1))
            .arg(result.isTargetAhead ? "(+)" : "(-)");
    }

    result.summary = QString("%1 -> %2 (%3)")
        .arg(srcWithTz.toString("yyyy-MM-dd HH:mm:ss"))
        .arg(dstDt.toString("yyyy-MM-dd HH:mm:ss"))
        .arg(diffText);

    return result;
}

QList<TimezoneInfo> TimeCalculator::getMajorTimezones(const QDateTime& refUtcTime) {
    struct TzMeta {
        const char* id;
        const char* label;
    };

    static const TzMeta majorList[] = {
        {"UTC", "UTC (Coordinated Universal Time)"},
        {"Asia/Shanghai", "Beijing, Shanghai, Hong Kong, Taipei (UTC+8)"},
        {"Asia/Tokyo", "Tokyo, Osaka, Seoul (UTC+9)"},
        {"Asia/Singapore", "Singapore, Kuala Lumpur (UTC+8)"},
        {"Asia/Dubai", "Dubai, Abu Dhabi (UTC+4)"},
        {"Asia/Kolkata", "Mumbai, New Delhi, Kolkata (UTC+5:30)"},
        {"Asia/Bangkok", "Bangkok, Hanoi, Jakarta (UTC+7)"},
        {"Europe/London", "London, Dublin, Lisbon (UTC+0/+1)"},
        {"Europe/Paris", "Paris, Berlin, Rome, Madrid (UTC+1/+2)"},
        {"Europe/Moscow", "Moscow, St. Petersburg (UTC+3)"},
        {"America/New_York", "New York, Washington D.C., Toronto (UTC-5/-4)"},
        {"America/Chicago", "Chicago, Houston, Mexico City (UTC-6/-5)"},
        {"America/Denver", "Denver, Phoenix, Salt Lake City (UTC-7)"},
        {"America/Los_Angeles", "Los Angeles, San Francisco, Vancouver (UTC-8/-7)"},
        {"America/Sao_Paulo", "São Paulo, Rio de Janeiro (UTC-3)"},
        {"Australia/Sydney", "Sydney, Melbourne, Canberra (UTC+10/+11)"},
        {"Pacific/Auckland", "Auckland, Wellington (UTC+12/+13)"}
    };

    QDateTime utc = refUtcTime.isValid() ? refUtcTime : QDateTime::currentDateTimeUtc();
    if (utc.timeSpec() != Qt::TimeZone || utc.timeZone() != QTimeZone::utc()) {
        utc = QDateTime(utc.date(), utc.time(), QTimeZone::utc());
    }

    QList<TimezoneInfo> result;
    result.reserve(static_cast<qsizetype>(std::size(majorList)));

    for (const auto& item : majorList) {
        QTimeZone tz(item.id);
        if (!tz.isValid()) {
            continue;
        }

        TimezoneInfo info;
        info.id = item.id;
        info.displayName = item.label;
        info.localTime = utc.toTimeZone(tz);
        info.offsetFromUtcSeconds = tz.offsetFromUtc(info.localTime);
        info.hasDaylightTime = tz.hasDaylightTime();
        info.isDaylightTime = tz.isDaylightTime(info.localTime);
        result.append(info);
    }

    return result;
}

DateOffsetResult TimeCalculator::calculateDateOffset(const QDate& baseDate,
                                                     int offset,
                                                     DateOffsetUnit unit,
                                                     const QSet<QDate>& customHolidays,
                                                     const QSet<QDate>& customWorkdays) {
    DateOffsetResult result;
    if (!baseDate.isValid()) {
        result.summary = "Invalid base date";
        return result;
    }

    result.baseDate = baseDate;
    result.offsetValue = offset;
    result.unit = unit;

    QDate target = baseDate;

    switch (unit) {
    case DateOffsetUnit::Days:
        target = baseDate.addDays(offset);
        break;
    case DateOffsetUnit::Weeks:
        target = baseDate.addDays(static_cast<qint64>(offset) * 7);
        break;
    case DateOffsetUnit::Months:
        target = baseDate.addMonths(offset);
        break;
    case DateOffsetUnit::Years:
        target = baseDate.addYears(offset);
        break;
    case DateOffsetUnit::BusinessDays: {
        int remaining = std::abs(offset);
        int step = (offset >= 0) ? 1 : -1;
        while (remaining > 0) {
            target = target.addDays(step);
            int dow = target.dayOfWeek();
            bool isWeekend = (dow == 6 || dow == 7);
            bool isWorkday = false;

            if (customWorkdays.contains(target)) {
                isWorkday = true;
            } else if (customHolidays.contains(target)) {
                isWorkday = false;
            } else if (!isWeekend) {
                isWorkday = true;
            }

            if (isWorkday) {
                --remaining;
            }
        }
        break;
    }
    }

    result.targetDate = target;
    result.dayOfWeek = target.dayOfWeek();
    result.dayOfWeekName = dayOfWeekString(result.dayOfWeek);
    result.isLeapYear = QDate::isLeapYear(target.year());
    result.daysFromToday = QDate::currentDate().daysTo(target);

    QString unitName;
    switch (unit) {
    case DateOffsetUnit::Days: unitName = "natural days"; break;
    case DateOffsetUnit::BusinessDays: unitName = "business days"; break;
    case DateOffsetUnit::Weeks: unitName = "weeks"; break;
    case DateOffsetUnit::Months: unitName = "months"; break;
    case DateOffsetUnit::Years: unitName = "years"; break;
    }

    result.summary = QString("%1 %2 %3 %4 = %5 (%6)")
        .arg(baseDate.toString("yyyy-MM-dd"))
        .arg((offset >= 0) ? "+" : "-")
        .arg(std::abs(offset))
        .arg(unitName)
        .arg(target.toString("yyyy-MM-dd"))
        .arg(result.dayOfWeekName);

    return result;
}

QString TimeCalculator::dayOfWeekString(int dayOfWeek) {
    switch (dayOfWeek) {
    case 1: return "Monday (周一)";
    case 2: return "Tuesday (周二)";
    case 3: return "Wednesday (周三)";
    case 4: return "Thursday (周四)";
    case 5: return "Friday (周五)";
    case 6: return "Saturday (周六)";
    case 7: return "Sunday (周日)";
    default: return "Unknown";
    }
}

QString TimeCalculator::formatDuration(const DurationResult& res) {
    QStringList parts;
    if (res.weeks > 0) {
        parts << QString("%1 week%2").arg(res.weeks).arg(res.weeks > 1 ? "s" : "");
    }
    if (res.remainingDays > 0 || (res.weeks == 0 && res.totalDays > 0)) {
        int d = (res.weeks > 0) ? res.remainingDays : static_cast<int>(res.totalDays);
        if (d > 0) {
            parts << QString("%1 day%2").arg(d).arg(d > 1 ? "s" : "");
        }
    }
    if (res.hours > 0) {
        parts << QString("%1 hr%2").arg(res.hours).arg(res.hours > 1 ? "s" : "");
    }
    if (res.minutes > 0) {
        parts << QString("%1 min%2").arg(res.minutes).arg(res.minutes > 1 ? "s" : "");
    }
    if (res.seconds > 0 || parts.isEmpty()) {
        parts << QString("%1 sec%2").arg(res.seconds).arg(res.seconds > 1 ? "s" : "");
    }

    QString durationStr = parts.join(" ");
    if (res.isNegative) {
        durationStr.prepend("- (Past) ");
    }
    return durationStr;
}

} // namespace timecalc
