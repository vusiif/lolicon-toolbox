#include "TimeCalculator.h"

#include <QDateTime>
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

    if (cur <= endLimit) {
        if (customHolidays.isEmpty() && customWorkdays.isEmpty()) {
            const qint64 totalDays = cur.daysTo(endLimit) + 1;
            const qint64 fullWeeks = totalDays / 7;
            const int remDays = static_cast<int>(totalDays % 7);
            const int startDow = cur.dayOfWeek();
            businessDays = fullWeeks * 5;
            for (int i = 0; i < remDays; ++i) {
                const int dow = ((startDow - 1 + i) % 7) + 1;
                if (dow <= 5) {
                    ++businessDays;
                }
            }
        } else {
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
        }
    }

    return inverted ? -businessDays : businessDays;
}

DurationResult TimeCalculator::calculateDuration(const QDateTime& start,
                                                const QDateTime& end,
                                                bool includeEndDate) {
    DurationResult res;
    if (!start.isValid() || !end.isValid()) {
        res.detailedSummary = tr("Invalid date/time");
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
        result.summary = tr("Invalid source datetime");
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
        diffText = tr("Same time zone (0 hours difference)");
    } else {
        double absHours = std::abs(result.timeDifferenceHours);
        const auto hours = QString::number(absHours, 'f', std::floor(absHours) == absHours ? 0 : 1);
        diffText = (result.isTargetAhead ? tr("Ahead by %1 hours (+)") : tr("Behind by %1 hours (-)")).arg(hours);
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
        result.summary = tr("Invalid base date");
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
        qint64 remaining = std::abs(static_cast<qint64>(offset));
        const int step = (offset >= 0) ? 1 : -1;
        if (customHolidays.isEmpty() && customWorkdays.isEmpty()) {
            // Advance past any weekend until we land on a weekday (at most 2 steps),
            // after which each full week of 7 calendar days covers 5 business days.
            while (remaining > 0 && target.dayOfWeek() >= 6) {
                target = target.addDays(step);
                if (target.dayOfWeek() <= 5) {
                    --remaining;
                }
            }
            if (remaining > 0) {
                const qint64 fullWeeks = remaining / 5;
                target = target.addDays(fullWeeks * 7 * step);
                remaining %= 5;
                while (remaining > 0) {
                    target = target.addDays(step);
                    if (target.dayOfWeek() <= 5) {
                        --remaining;
                    }
                }
            }
        } else {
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
    case DateOffsetUnit::Days: unitName = tr("natural days"); break;
    case DateOffsetUnit::BusinessDays: unitName = tr("business days"); break;
    case DateOffsetUnit::Weeks: unitName = tr("weeks"); break;
    case DateOffsetUnit::Months: unitName = tr("months"); break;
    case DateOffsetUnit::Years: unitName = tr("years"); break;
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
    case 1: return tr("Monday");
    case 2: return tr("Tuesday");
    case 3: return tr("Wednesday");
    case 4: return tr("Thursday");
    case 5: return tr("Friday");
    case 6: return tr("Saturday");
    case 7: return tr("Sunday");
    default: return tr("Unknown");
    }
}

QString TimeCalculator::formatDuration(const DurationResult& res) {
    QStringList parts;
    if (res.weeks > 0) {
        parts << (res.weeks == 1 ? tr("%1 week") : tr("%1 weeks")).arg(res.weeks);
    }
    if (res.remainingDays > 0 || (res.weeks == 0 && res.totalDays > 0)) {
        int d = (res.weeks > 0) ? res.remainingDays : static_cast<int>(res.totalDays);
        if (d > 0) {
            parts << (d == 1 ? tr("%1 day") : tr("%1 days")).arg(d);
        }
    }
    if (res.hours > 0) {
        parts << (res.hours == 1 ? tr("%1 hr") : tr("%1 hrs")).arg(res.hours);
    }
    if (res.minutes > 0) {
        parts << (res.minutes == 1 ? tr("%1 min") : tr("%1 mins")).arg(res.minutes);
    }
    if (res.seconds > 0 || parts.isEmpty()) {
        parts << (res.seconds > 1 ? tr("%1 secs") : tr("%1 sec")).arg(res.seconds);
    }

    QString durationStr = parts.join(" ");
    if (res.isNegative) {
        durationStr = tr("- (Past) %1").arg(durationStr);
    }
    return durationStr;
}

} // namespace timecalc
