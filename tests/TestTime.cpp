#include <QTest>
#include "TimeCalculator.h"
#include "TimeTypes.h"

using namespace timecalc;

class TestTime : public QObject {
    Q_OBJECT

private slots:
    void testDurationCalculation();
    void testBusinessDaysNormal();
    void testBusinessDaysCustomHolidays();
    void testTimezoneConversion();
    void testMajorTimezonesList();
    void testDateOffsetDays();
    void testDateOffsetBusinessDays();
};

void TestTime::testDurationCalculation() {
    QDateTime start(QDate(2026, 1, 1), QTime(10, 0, 0), Qt::UTC);
    QDateTime end(QDate(2026, 1, 11), QTime(14, 30, 45), Qt::UTC);

    auto res = TimeCalculator::calculateDuration(start, end, false);
    QCOMPARE(res.isNegative, false);
    QCOMPARE(res.totalDays, 10);
    QCOMPARE(res.weeks, 1);
    QCOMPARE(res.remainingDays, 3);
    QCOMPARE(res.hours, 4);
    QCOMPARE(res.minutes, 30);
    QCOMPARE(res.seconds, 45);

    // Inverted range
    auto resInv = TimeCalculator::calculateDuration(end, start, false);
    QCOMPARE(resInv.isNegative, true);
    QCOMPARE(resInv.totalDays, 10);
}

void TestTime::testBusinessDaysNormal() {
    // 2026-01-05 is Monday, 2026-01-09 is Friday
    QDate mon(2026, 1, 5);
    QDate fri(2026, 1, 9);
    QDate nextMon(2026, 1, 12);

    // [Mon, Fri) -> Mon, Tue, Wed, Thu = 4 business days
    qint64 bDays1 = TimeCalculator::calculateBusinessDays(mon, fri, false);
    QCOMPARE(bDays1, 4);

    // [Mon, Fri] inclusive -> 5 business days
    qint64 bDays2 = TimeCalculator::calculateBusinessDays(mon, fri, true);
    QCOMPARE(bDays2, 5);

    // [Fri, nextMon] inclusive -> Fri, Sat (skip), Sun (skip), Mon = 2 business days
    qint64 bDays3 = TimeCalculator::calculateBusinessDays(fri, nextMon, true);
    QCOMPARE(bDays3, 2);
}

void TestTime::testBusinessDaysCustomHolidays() {
    QDate mon(2026, 1, 5);
    QDate fri(2026, 1, 9);

    // Tuesday is a holiday
    QSet<QDate> holidays = { QDate(2026, 1, 6) };
    // Saturday is a makeup workday
    QSet<QDate> workdays = { QDate(2026, 1, 10) };

    // [Mon, Sat] with Tuesday holiday and Saturday workday
    qint64 bDays = TimeCalculator::calculateBusinessDays(mon, QDate(2026, 1, 10), true, holidays, workdays);
    // Mon (1), Tue (holiday, 0), Wed (1), Thu (1), Fri (1), Sat (makeup, 1) = 5
    QCOMPARE(bDays, 5);
}

void TestTime::testTimezoneConversion() {
    // 2026-01-15 12:00:00 in Beijing (UTC+8)
    QDateTime dt(QDate(2026, 1, 15), QTime(12, 0, 0));
    auto res = TimeCalculator::convertTimezone(dt, "Asia/Shanghai", "UTC");

    QCOMPARE(res.sourceTzId, QByteArray("Asia/Shanghai"));
    QCOMPARE(res.targetTzId, QByteArray("UTC"));
    QCOMPARE(res.timeDifferenceHours, -8.0);
    QCOMPARE(res.isTargetAhead, false);
    QCOMPARE(res.targetDateTime.date(), QDate(2026, 1, 15));
    QCOMPARE(res.targetDateTime.time(), QTime(4, 0, 0));
}

void TestTime::testMajorTimezonesList() {
    auto list = TimeCalculator::getMajorTimezones();
    QVERIFY(!list.isEmpty());

    bool hasShanghai = false;
    bool hasUtc = false;
    for (const auto& item : list) {
        if (item.id == "Asia/Shanghai") hasShanghai = true;
        if (item.id == "UTC") hasUtc = true;
    }
    QVERIFY(hasShanghai);
    QVERIFY(hasUtc);
}

void TestTime::testDateOffsetDays() {
    QDate base(2026, 2, 25);
    auto res = TimeCalculator::calculateDateOffset(base, 5, DateOffsetUnit::Days);
    // 2026 is non-leap year (Feb has 28 days), so 25 + 5 = March 2
    QCOMPARE(res.targetDate, QDate(2026, 3, 2));
    QCOMPARE(res.isLeapYear, false);

    // Leap year test: 2024
    QDate leapBase(2024, 2, 25);
    auto resLeap = TimeCalculator::calculateDateOffset(leapBase, 5, DateOffsetUnit::Days);
    // 2024 has Feb 29, so 25 + 5 = March 1
    QCOMPARE(resLeap.targetDate, QDate(2024, 3, 1));
    QCOMPARE(resLeap.isLeapYear, true);
}

void TestTime::testDateOffsetBusinessDays() {
    // 2026-01-09 is Friday
    QDate fri(2026, 1, 9);
    // +1 business day should skip Sat (10), Sun (11) -> land on Mon (12)
    auto res1 = TimeCalculator::calculateDateOffset(fri, 1, DateOffsetUnit::BusinessDays);
    QCOMPARE(res1.targetDate, QDate(2026, 1, 12));
    QCOMPARE(res1.dayOfWeek, 1); // Monday

    // -1 business day from Monday (12) should land on Friday (9)
    auto resNeg = TimeCalculator::calculateDateOffset(QDate(2026, 1, 12), -1, DateOffsetUnit::BusinessDays);
    QCOMPARE(resNeg.targetDate, QDate(2026, 1, 9));
    QCOMPARE(resNeg.dayOfWeek, 5); // Friday
}

QTEST_MAIN(TestTime)
#include "TestTime.moc"
