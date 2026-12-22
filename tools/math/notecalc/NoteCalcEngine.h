#pragma once

#include "NoteCalcTypes.h"
#include <QString>

namespace notecalc {

class NoteCalcEngine {
public:
    static DocumentResult evaluateDocument(const QString& text, const EvalOptions& options = {});
    static DocumentSummary computeSummary(const QList<LineResult>& lines,
                                          const EvalOptions& options,
                                          const QHash<QString, double>& currencyUnitsPerUsd,
                                          int startLine = 0,
                                          int endLine = -1);

    static QString formatNumber(double value, int precision, bool thousandsSeparator);
    static QString formatValue(const Value& value, const EvalOptions& options);
    static QString formatTooltip(const Value& value, const EvalOptions& options);

    static qint64 calculateWorkdays(const QDate& startDate, const QDate& endDate, bool includeEndDate = false);
    static QDate addWorkdays(const QDate& baseDate, int offset);
};

} // namespace notecalc
