#pragma once

#include "NoteCalcTypes.h"
#include <QHash>
#include <QString>
#include <optional>

namespace notecalc {

struct UnitInfo {
    QString id;          // Canonical ID, e.g. "km", "C", "day", "GB"
    QString display;     // Display suffix, e.g. "km", "°C", "days", "GB"
    QString singular;    // Optional singular display, e.g. "day"
    Dimension dimension = Dimension::None;
    double toBaseFactor = 1.0; // Linear factor to dimension base (ignored for Temperature)
};

class UnitRegistry {
public:
    static std::optional<UnitInfo> lookupUnit(const QString& token);
    static std::optional<QString> lookupCurrencyCode(const QString& token,
                                                     const QHash<QString, double>* extraRates = nullptr);
    static std::optional<QString> lookupPrefixCurrencySymbol(const QString& text, int pos, int* consumedLen);
    static std::optional<CalendarUnit> lookupCalendarUnit(const QString& token);

    static QString displayUnit(const QString& unitId, double amount);
    static QString dimensionName(Dimension dim);

    // Physical/Data/Time unit conversion (handles affine temperature as well).
    static bool convertQuantity(double value,
                                const QString& fromUnitId,
                                const QString& toUnitId,
                                double* outValue,
                                QString* error = nullptr);

    // Convert temperature delta (difference) without affine offset.
    static bool convertTemperatureDelta(double delta,
                                        const QString& fromUnitId,
                                        const QString& toUnitId,
                                        double* outDelta);

    // Currency conversion using unitsPerUsd map (e.g., USD=1.0, CNY=7.25).
    static QHash<QString, double> defaultCurrencyUnitsPerUsd();
    static bool applyRateOverride(QHash<QString, double>& unitsPerUsd,
                                  const QString& fromCode,
                                  const QString& toCode,
                                  double rate);
    static bool convertCurrency(double amount,
                                const QString& fromCode,
                                const QString& toCode,
                                const QHash<QString, double>& unitsPerUsd,
                                double* outAmount,
                                QString* error = nullptr);
};

} // namespace notecalc
