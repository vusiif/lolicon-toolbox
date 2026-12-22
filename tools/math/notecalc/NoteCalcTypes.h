#pragma once

#include <QDate>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace notecalc {

enum class PercentMode {
    Business,
    Math,
};

enum class Dimension {
    None,
    Length,
    Mass,
    Area,
    Volume,
    Temperature,
    Time,
    Data,
    Speed,
    Currency,
};

enum class ValueKind {
    Blank,
    Number,
    Percent,
    Quantity,
    Currency,
    Date,
    Duration,
    Error,
};

enum class CalendarUnit {
    None,
    Months,
    Years,
    Workdays,
};

struct Value {
    ValueKind kind = ValueKind::Blank;
    double number = 0.0;
    Dimension dimension = Dimension::None;
    QString unitId;
    QDate date;
    CalendarUnit calendarUnit = CalendarUnit::None;
    int calendarCount = 0;
    QString error;

    bool isBlank() const { return kind == ValueKind::Blank; }
    bool isError() const { return kind == ValueKind::Error; }
    bool isValidValue() const { return kind != ValueKind::Blank && kind != ValueKind::Error; }
    bool isNumericLike() const {
        return kind == ValueKind::Number
            || kind == ValueKind::Percent
            || kind == ValueKind::Quantity
            || kind == ValueKind::Currency;
    }

    static Value makeBlank() { return {}; }

    static Value makeNumber(double v) {
        Value out;
        out.kind = ValueKind::Number;
        out.number = v;
        return out;
    }

    static Value makePercent(double fraction) {
        Value out;
        out.kind = ValueKind::Percent;
        out.number = fraction;
        return out;
    }

    static Value makeQuantity(double v, Dimension dim, QString unit) {
        Value out;
        out.kind = ValueKind::Quantity;
        out.number = v;
        out.dimension = dim;
        out.unitId = std::move(unit);
        return out;
    }

    static Value makeCurrency(double v, QString code) {
        Value out;
        out.kind = ValueKind::Currency;
        out.number = v;
        out.dimension = Dimension::Currency;
        out.unitId = std::move(code);
        return out;
    }

    static Value makeDate(QDate d) {
        Value out;
        out.kind = ValueKind::Date;
        out.date = d;
        return out;
    }

    static Value makeCalendarDuration(int count, CalendarUnit unit) {
        Value out;
        out.kind = ValueKind::Duration;
        out.calendarCount = count;
        out.calendarUnit = unit;
        return out;
    }

    static Value makeError(QString message) {
        Value out;
        out.kind = ValueKind::Error;
        out.error = std::move(message);
        return out;
    }
};

struct EvalOptions {
    PercentMode percentMode = PercentMode::Business;
    int precision = -1; // -1 = auto (12 significant digits, trimmed)
    bool thousandsSeparator = true;
    QDate referenceDate; // Invalid -> QDate::currentDate()
    QHash<QString, double> baseCurrencyUnitsPerUsd; // Optional live/cached rates merged over defaults
};

struct UserFunction {
    QString name;
    QStringList params;
    QString body;
};

struct ExchangeRateCache {
    QHash<QString, double> unitsPerUsd;
    QString source;
    QString updatedAtIso;
    bool isLive = false;
};

struct RateRule {
    QString fromCode;
    QString toCode;
    double rate = 1.0;
};

struct LineResult {
    int lineIndex = 0;
    Value value;
    QString formatted;
    QString copyText;
    QString tooltip;
    QString assignedVar;
    QString labelPrefix;
    bool isCommentOrHeading = false;
    bool isRateDefinition = false;
    bool isFunctionDefinition = false;
    bool isTableRow = false;
    bool isBlockSummary = false;
    bool hasResult = false;
    bool isError = false;
};

struct DocumentSummary {
    int numericCount = 0;
    double sum = 0.0;
    double average = 0.0;
    bool uniformUnit = true;
    ValueKind valueKind = ValueKind::Number;
    Dimension dimension = Dimension::None;
    QString unitId;
    QString formattedSum;
    QString formattedAvg;
};

struct DocumentResult {
    QList<LineResult> lines;
    DocumentSummary summary;
    QHash<QString, Value> variables;
    QHash<QString, UserFunction> functions;
    QHash<QString, double> currencyUnitsPerUsd;
};

struct PadDocument {
    QString id;
    QString title;
    QString content;
    bool pinned = false;
    qint64 updatedAtMs = 0;
};

struct NotebookState {
    int schemaVersion = 1;
    QString activePadId;
    EvalOptions options;
    QList<PadDocument> pads;
};

} // namespace notecalc

Q_DECLARE_METATYPE(notecalc::ExchangeRateCache)
