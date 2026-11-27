#pragma once

#include "TimeTypes.h"
#include <QCoreApplication>
#include <QList>
#include <QSet>
#include <QString>

namespace timecalc {

class TimeCalculator {
    Q_DECLARE_TR_FUNCTIONS(timecalc::TimeCalculator)

public:
    static DurationResult calculateDuration(const QDateTime& start,
                                           const QDateTime& end,
                                           bool includeEndDate = false);

    static qint64 calculateBusinessDays(const QDate& startDate,
                                        const QDate& endDate,
                                        bool includeEndDate = false,
                                        const QSet<QDate>& customHolidays = {},
                                        const QSet<QDate>& customWorkdays = {});

    static TimezoneConversionResult convertTimezone(const QDateTime& sourceDt,
                                                    const QByteArray& sourceTzId,
                                                    const QByteArray& targetTzId);

    static QList<TimezoneInfo> getMajorTimezones(const QDateTime& refUtcTime = QDateTime::currentDateTimeUtc());

    static DateOffsetResult calculateDateOffset(const QDate& baseDate,
                                               int offset,
                                               DateOffsetUnit unit,
                                               const QSet<QDate>& customHolidays = {},
                                               const QSet<QDate>& customWorkdays = {});

    static QString dayOfWeekString(int dayOfWeek);
    static QString formatDuration(const DurationResult& res);
};

} // namespace timecalc
