#include "NoteCalcUnits.h"

#include <QMap>
#include <cmath>

namespace notecalc {

namespace {

struct UnitTableData {
    QHash<QString, UnitInfo> byId;
    QHash<QString, QString> aliasToId;          // case-sensitive first
    QHash<QString, QString> lowerAliasToId;     // case-insensitive fallback
    QHash<QString, QString> currencyAliasToCode;
    QHash<QString, QString> lowerCurrencyAliasToCode;
    QHash<QString, double> defaultRates;
};

const UnitTableData& tableData() {
    static const UnitTableData data = [] {
        UnitTableData d;

        auto addUnit = [&](const QString& id,
                           const QString& display,
                           const QString& singular,
                           Dimension dim,
                           double factor,
                           std::initializer_list<const char*> exactAliases,
                           std::initializer_list<const char*> ciAliases) {
            UnitInfo info;
            info.id = id;
            info.display = display;
            info.singular = singular.isEmpty() ? display : singular;
            info.dimension = dim;
            info.toBaseFactor = factor;
            d.byId.insert(id, info);
            d.aliasToId.insert(id, id);
            for (const char* a : exactAliases) {
                d.aliasToId.insert(QString::fromUtf8(a), id);
            }
            for (const char* a : ciAliases) {
                d.lowerAliasToId.insert(QString::fromUtf8(a).toLower(), id);
            }
        };

        // Length (base: m)
        addUnit("mm", "mm", "mm", Dimension::Length, 0.001, {"毫米"}, {"mm", "millimeter", "millimeters", "millimetre", "millimetres"});
        addUnit("cm", "cm", "cm", Dimension::Length, 0.01, {"厘米", "公分"}, {"cm", "centimeter", "centimeters", "centimetre", "centimetres"});
        addUnit("m", "m", "m", Dimension::Length, 1.0, {"m", "米"}, {"meter", "meters", "metre", "metres"});
        addUnit("km", "km", "km", Dimension::Length, 1000.0, {"千米", "公里"}, {"km", "kilometer", "kilometers", "kilometre", "kilometres"});
        addUnit("in", "in", "in", Dimension::Length, 0.0254, {"英寸", "寸"}, {"inch", "inches"});
        addUnit("ft", "ft", "ft", Dimension::Length, 0.3048, {"英尺", "尺"}, {"ft", "foot", "feet"});
        addUnit("yd", "yd", "yd", Dimension::Length, 0.9144, {"码"}, {"yd", "yard", "yards"});
        addUnit("mi", "mi", "mi", Dimension::Length, 1609.344, {"英里", "迈"}, {"mi", "mile", "miles"});

        // Mass (base: kg)
        addUnit("mg", "mg", "mg", Dimension::Mass, 1e-6, {"毫克"}, {"mg", "milligram", "milligrams"});
        addUnit("g", "g", "g", Dimension::Mass, 0.001, {"g", "克"}, {"gram", "grams"});
        addUnit("kg", "kg", "kg", Dimension::Mass, 1.0, {"千克", "公斤"}, {"kg", "kilogram", "kilograms"});
        addUnit("jin", "斤", "斤", Dimension::Mass, 0.5, {"斤", "市斤"}, {"jin"});
        addUnit("t", "t", "t", Dimension::Mass, 1000.0, {"t", "吨"}, {"ton", "tons", "tonne", "tonnes"});
        addUnit("oz", "oz", "oz", Dimension::Mass, 0.028349523125, {"盎司"}, {"oz", "ounce", "ounces"});
        addUnit("lb", "lb", "lb", Dimension::Mass, 0.45359237, {"磅"}, {"lb", "lbs", "pound", "pounds"});

        // Area (base: m2)
        addUnit("mm2", "mm²", "mm²", Dimension::Area, 1e-6, {"mm²", "平方毫米"}, {"mm2", "sqmm"});
        addUnit("cm2", "cm²", "cm²", Dimension::Area, 1e-4, {"cm²", "平方厘米"}, {"cm2", "sqcm"});
        addUnit("m2", "m²", "m²", Dimension::Area, 1.0, {"m²", "㎡", "平方米", "平米"}, {"m2", "sqm"});
        addUnit("km2", "km²", "km²", Dimension::Area, 1e6, {"km²", "平方千米", "平方公里"}, {"km2", "sqkm"});
        addUnit("ha", "ha", "ha", Dimension::Area, 1e4, {"公顷"}, {"ha", "hectare", "hectares"});
        addUnit("sqft", "sqft", "sqft", Dimension::Area, 0.09290304, {"ft²", "平方英尺"}, {"sqft", "ft2"});
        addUnit("acre", "acre", "acre", Dimension::Area, 4046.8564224, {"英亩"}, {"acre", "acres"});

        // Volume (base: L)
        addUnit("ml", "ml", "ml", Dimension::Volume, 0.001, {"毫升"}, {"ml", "milliliter", "milliliters", "millilitre", "millilitres"});
        addUnit("L", "L", "L", Dimension::Volume, 1.0, {"L", "l", "升"}, {"liter", "liters", "litre", "litres"});
        addUnit("m3", "m³", "m³", Dimension::Volume, 1000.0, {"m³", "立方米", "方"}, {"m3"});
        addUnit("floz", "floz", "floz", Dimension::Volume, 0.0295735295625, {"液盎司"}, {"floz"});
        addUnit("cup", "cup", "cup", Dimension::Volume, 0.2365882365, {"杯"}, {"cup", "cups"});
        addUnit("gal", "gal", "gal", Dimension::Volume, 3.785411784, {"加仑"}, {"gal", "gallon", "gallons"});

        // Temperature (affine, base: K)
        addUnit("C", "°C", "°C", Dimension::Temperature, 1.0, {"C", "°C", "℃", "摄氏度"}, {"celsius", "degc"});
        addUnit("F", "°F", "°F", Dimension::Temperature, 1.0, {"F", "°F", "℉", "华氏度"}, {"fahrenheit", "degf"});
        addUnit("K", "K", "K", Dimension::Temperature, 1.0, {"K", "开尔文"}, {"kelvin"});

        // Time (base: s)
        addUnit("ms", "ms", "ms", Dimension::Time, 0.001, {"毫秒"}, {"ms", "millisecond", "milliseconds"});
        addUnit("s", "s", "s", Dimension::Time, 1.0, {"s", "秒"}, {"sec", "secs", "second", "seconds"});
        addUnit("min", "min", "min", Dimension::Time, 60.0, {"分钟", "分"}, {"min", "mins", "minute", "minutes"});
        addUnit("h", "h", "h", Dimension::Time, 3600.0, {"h", "小时", "时"}, {"hr", "hrs", "hour", "hours"});
        addUnit("day", "days", "day", Dimension::Time, 86400.0, {"d", "天", "日"}, {"day", "days"});
        addUnit("week", "weeks", "week", Dimension::Time, 604800.0, {"周", "星期"}, {"wk", "wks", "week", "weeks"});

        // Data storage (base: B)
        addUnit("B", "B", "B", Dimension::Data, 1.0, {"B", "字节"}, {"byte", "bytes"});
        addUnit("KB", "KB", "KB", Dimension::Data, 1e3, {}, {"kb"});
        addUnit("MB", "MB", "MB", Dimension::Data, 1e6, {}, {"mb"});
        addUnit("GB", "GB", "GB", Dimension::Data, 1e9, {}, {"gb"});
        addUnit("TB", "TB", "TB", Dimension::Data, 1e12, {}, {"tb"});
        addUnit("KiB", "KiB", "KiB", Dimension::Data, 1024.0, {}, {"kib"});
        addUnit("MiB", "MiB", "MiB", Dimension::Data, 1048576.0, {}, {"mib"});
        addUnit("GiB", "GiB", "GiB", Dimension::Data, 1073741824.0, {}, {"gib"});
        addUnit("TiB", "TiB", "TiB", Dimension::Data, 1099511627776.0, {}, {"tib"});

        // Speed (base: m/s)
        addUnit("m/s", "m/s", "m/s", Dimension::Speed, 1.0, {"米/秒"}, {"m/s", "mps"});
        addUnit("km/h", "km/h", "km/h", Dimension::Speed, 1000.0 / 3600.0, {"千米/时", "公里/时"}, {"km/h", "kmh", "kph"});
        addUnit("mph", "mph", "mph", Dimension::Speed, 1609.344 / 3600.0, {"英里/时"}, {"mph"});

        // Currencies (30 major currencies, offline reference rates: units per 1 USD)
        auto addCurrency = [&](const char* code,
                               double unitsPerUsd,
                               std::initializer_list<const char*> exactAliases,
                               std::initializer_list<const char*> ciAliases) {
            const QString c = QString::fromLatin1(code);
            d.defaultRates.insert(c, unitsPerUsd);
            d.currencyAliasToCode.insert(c, c);
            d.lowerCurrencyAliasToCode.insert(c.toLower(), c);
            for (const char* a : exactAliases) {
                d.currencyAliasToCode.insert(QString::fromUtf8(a), c);
            }
            for (const char* a : ciAliases) {
                d.lowerCurrencyAliasToCode.insert(QString::fromUtf8(a).toLower(), c);
            }
        };

        addCurrency("USD", 1.0,    {"$", "US$", "美元", "美金", "美刀"}, {"usd", "dollar", "dollars"});
        addCurrency("CNY", 7.20,   {"¥", "￥", "元", "人民币", "块"}, {"cny", "rmb", "yuan"});
        addCurrency("EUR", 0.92,   {"€", "欧元"}, {"eur", "euro", "euros"});
        addCurrency("JPY", 152.0,  {"日元", "円"}, {"jpy", "yen"});
        addCurrency("GBP", 0.79,   {"£", "英镑"}, {"gbp", "sterling"});
        addCurrency("HKD", 7.78,   {"HK$", "港币", "港元"}, {"hkd"});
        addCurrency("TWD", 32.3,   {"NT$", "台币", "新台币", "新台幣"}, {"twd"});
        addCurrency("KRW", 1380.0, {"₩", "韩元", "韓元"}, {"krw", "won"});
        addCurrency("AUD", 1.53,   {"A$", "AU$", "澳元", "澳币"}, {"aud"});
        addCurrency("CAD", 1.39,   {"C$", "CA$", "加元", "加币"}, {"cad"});
        addCurrency("SGD", 1.34,   {"S$", "SG$", "新元", "新加坡元"}, {"sgd"});
        addCurrency("CHF", 0.88,   {"瑞郎", "瑞士法郎"}, {"chf"});
        addCurrency("NZD", 1.68,   {"NZ$", "纽元"}, {"nzd"});
        addCurrency("SEK", 10.8,   {"瑞典克朗"}, {"sek"});
        addCurrency("NOK", 11.0,   {"挪威克朗"}, {"nok"});
        addCurrency("DKK", 6.86,   {"丹麦克朗"}, {"dkk"});
        addCurrency("PLN", 4.02,   {"兹罗提"}, {"pln"});
        addCurrency("CZK", 23.4,   {"捷克克朗"}, {"czk"});
        addCurrency("HUF", 378.0,  {"福林"}, {"huf"});
        addCurrency("RUB", 96.0,   {"₽", "卢布"}, {"rub", "ruble", "rubles"});
        addCurrency("INR", 84.4,   {"₹", "卢比", "印度卢比"}, {"inr", "rupee", "rupees"});
        addCurrency("BRL", 5.75,   {"R$", "雷亚尔"}, {"brl"});
        addCurrency("MXN", 20.1,   {"墨西哥比索"}, {"mxn"});
        addCurrency("ZAR", 18.0,   {"兰特"}, {"zar"});
        addCurrency("TRY", 34.4,   {"₺", "里拉"}, {"try"});
        addCurrency("THB", 34.5,   {"฿", "泰铢"}, {"thb"});
        addCurrency("MYR", 4.44,   {"RM", "林吉特", "马币"}, {"myr"});
        addCurrency("IDR", 15800.0,{"印尼盾"}, {"idr"});
        addCurrency("PHP", 58.6,   {"₱", "比索"}, {"php"});
        addCurrency("VND", 25300.0,{"₫", "越南盾"}, {"vnd"});
        addCurrency("AED", 3.6725, {"迪拉姆"}, {"aed"});
        addCurrency("SAR", 3.75,   {"沙特里亚尔"}, {"sar"});

        return d;
    }();
    return data;
}

double toKelvin(double value, const QString& unitId) {
    if (unitId == QLatin1String("C")) return value + 273.15;
    if (unitId == QLatin1String("F")) return (value - 32.0) * (5.0 / 9.0) + 273.15;
    return value; // K
}

double fromKelvin(double kelvin, const QString& unitId) {
    if (unitId == QLatin1String("C")) return kelvin - 273.15;
    if (unitId == QLatin1String("F")) return (kelvin - 273.15) * (9.0 / 5.0) + 32.0;
    return kelvin; // K
}

} // namespace

std::optional<UnitInfo> UnitRegistry::lookupUnit(const QString& token) {
    const auto& d = tableData();
    auto it = d.aliasToId.find(token);
    if (it != d.aliasToId.end()) {
        return d.byId.value(*it);
    }
    auto ci = d.lowerAliasToId.find(token.toLower());
    if (ci != d.lowerAliasToId.end()) {
        return d.byId.value(*ci);
    }
    return std::nullopt;
}

std::optional<QString> UnitRegistry::lookupCurrencyCode(const QString& token,
                                                        const QHash<QString, double>* extraRates) {
    const auto& d = tableData();
    auto it = d.currencyAliasToCode.find(token);
    if (it != d.currencyAliasToCode.end()) {
        return *it;
    }
    auto ci = d.lowerCurrencyAliasToCode.find(token.toLower());
    if (ci != d.lowerCurrencyAliasToCode.end()) {
        return *ci;
    }
    if (extraRates && token.size() == 3) {
        const QString upper = token.toUpper();
        if (upper.at(0) >= QLatin1Char('A') && upper.at(0) <= QLatin1Char('Z')
            && upper.at(1) >= QLatin1Char('A') && upper.at(1) <= QLatin1Char('Z')
            && upper.at(2) >= QLatin1Char('A') && upper.at(2) <= QLatin1Char('Z')
            && extraRates->contains(upper)) {
            return upper;
        }
    }
    return std::nullopt;
}

std::optional<QString> UnitRegistry::lookupPrefixCurrencySymbol(const QString& text, int pos, int* consumedLen) {
    if (pos >= text.size()) return std::nullopt;
    const QChar first = text.at(pos);
    // Fast reject common ASCII digits, operators, whitespace, and CJK characters
    if (first.isDigit() || first.isSpace() || first == QLatin1Char('+') || first == QLatin1Char('-')
        || first == QLatin1Char('*') || first == QLatin1Char('/') || first == QLatin1Char('(')
        || first == QLatin1Char(')') || (first.unicode() >= 0x4E00 && first.unicode() <= 0x9FFF)) {
        return std::nullopt;
    }
    struct PrefixSym {
        QString sym;
        QString code;
    };
    static const QList<PrefixSym> symbols = {
        {QStringLiteral("NT$"), QStringLiteral("TWD")}, {QStringLiteral("HK$"), QStringLiteral("HKD")},
        {QStringLiteral("US$"), QStringLiteral("USD")}, {QStringLiteral("AU$"), QStringLiteral("AUD")},
        {QStringLiteral("CA$"), QStringLiteral("CAD")}, {QStringLiteral("SG$"), QStringLiteral("SGD")},
        {QStringLiteral("NZ$"), QStringLiteral("NZD")}, {QStringLiteral("A$"), QStringLiteral("AUD")},
        {QStringLiteral("C$"), QStringLiteral("CAD")},  {QStringLiteral("S$"), QStringLiteral("SGD")},
        {QStringLiteral("R$"), QStringLiteral("BRL")},  {QStringLiteral("$"), QStringLiteral("USD")},
        {QStringLiteral("¥"), QStringLiteral("CNY")},   {QStringLiteral("￥"), QStringLiteral("CNY")},
        {QStringLiteral("€"), QStringLiteral("EUR")},   {QStringLiteral("£"), QStringLiteral("GBP")},
        {QStringLiteral("₩"), QStringLiteral("KRW")},   {QStringLiteral("₹"), QStringLiteral("INR")},
        {QStringLiteral("₽"), QStringLiteral("RUB")},   {QStringLiteral("฿"), QStringLiteral("THB")},
        {QStringLiteral("₺"), QStringLiteral("TRY")},   {QStringLiteral("₱"), QStringLiteral("PHP")},
        {QStringLiteral("₫"), QStringLiteral("VND")},
    };
    const QStringView view(text);
    for (const auto& s : symbols) {
        if (s.sym.at(0) != first || pos + s.sym.size() > text.size()) continue;
        if (view.mid(pos, s.sym.size()) == s.sym) {
            if (pos > 0 && s.sym.at(0).isLetter() && text.at(pos - 1).isLetterOrNumber()) {
                continue;
            }
            if (consumedLen) *consumedLen = static_cast<int>(s.sym.size());
            return s.code;
        }
    }
    return std::nullopt;
}

std::optional<CalendarUnit> UnitRegistry::lookupCalendarUnit(const QString& token) {
    const QString lower = token.toLower();
    if (lower == QLatin1String("month") || lower == QLatin1String("months") || lower == QLatin1String("mo")
        || token == QStringLiteral("月") || token == QStringLiteral("个月") || token == QStringLiteral("個月")) {
        return CalendarUnit::Months;
    }
    if (lower == QLatin1String("year") || lower == QLatin1String("years") || lower == QLatin1String("yr")
        || lower == QLatin1String("yrs") || token == QStringLiteral("年")) {
        return CalendarUnit::Years;
    }
    if (lower == QLatin1String("workday") || lower == QLatin1String("workdays")
        || lower == QLatin1String("businessday") || lower == QLatin1String("businessdays")
        || token == QStringLiteral("工作日")) {
        return CalendarUnit::Workdays;
    }
    return std::nullopt;
}

QString UnitRegistry::displayUnit(const QString& unitId, double amount) {
    const auto& d = tableData();
    auto it = d.byId.find(unitId);
    if (it == d.byId.end()) {
        return unitId;
    }
    const bool isSingular = std::abs(std::abs(amount) - 1.0) < 1e-12;
    return isSingular ? it->singular : it->display;
}

QString UnitRegistry::dimensionName(Dimension dim) {
    switch (dim) {
    case Dimension::None: return QStringLiteral("number");
    case Dimension::Length: return QStringLiteral("length");
    case Dimension::Mass: return QStringLiteral("mass");
    case Dimension::Area: return QStringLiteral("area");
    case Dimension::Volume: return QStringLiteral("volume");
    case Dimension::Temperature: return QStringLiteral("temperature");
    case Dimension::Time: return QStringLiteral("time");
    case Dimension::Data: return QStringLiteral("data");
    case Dimension::Speed: return QStringLiteral("speed");
    case Dimension::Currency: return QStringLiteral("currency");
    }
    return QStringLiteral("unknown");
}

bool UnitRegistry::convertQuantity(double value,
                                   const QString& fromUnitId,
                                   const QString& toUnitId,
                                   double* outValue,
                                   QString* error) {
    const auto& d = tableData();
    auto fromIt = d.byId.find(fromUnitId);
    auto toIt = d.byId.find(toUnitId);
    if (fromIt == d.byId.end() || toIt == d.byId.end()) {
        if (error) *error = QStringLiteral("Unknown unit: %1 -> %2").arg(fromUnitId, toUnitId);
        return false;
    }
    if (fromIt->dimension != toIt->dimension) {
        if (error) {
            *error = QStringLiteral("Incompatible units: %1 (%2) and %3 (%4)")
                         .arg(fromIt->display, dimensionName(fromIt->dimension),
                              toIt->display, dimensionName(toIt->dimension));
        }
        return false;
    }
    if (fromIt->id == toIt->id) {
        if (outValue) *outValue = value;
        return true;
    }
    if (fromIt->dimension == Dimension::Temperature) {
        const double k = toKelvin(value, fromIt->id);
        if (outValue) *outValue = fromKelvin(k, toIt->id);
        return true;
    }
    const double base = value * fromIt->toBaseFactor;
    if (outValue) *outValue = base / toIt->toBaseFactor;
    return true;
}

bool UnitRegistry::convertTemperatureDelta(double delta,
                                           const QString& fromUnitId,
                                           const QString& toUnitId,
                                           double* outDelta) {
    const auto scaleOf = [](const QString& id) -> double {
        if (id == QLatin1String("F")) return 5.0 / 9.0;
        if (id == QLatin1String("C") || id == QLatin1String("K")) return 1.0;
        return 0.0;
    };
    const double sFrom = scaleOf(fromUnitId);
    const double sTo = scaleOf(toUnitId);
    if (sFrom == 0.0 || sTo == 0.0) return false;
    if (outDelta) *outDelta = delta * (sFrom / sTo);
    return true;
}

QHash<QString, double> UnitRegistry::defaultCurrencyUnitsPerUsd() {
    return tableData().defaultRates;
}

bool UnitRegistry::applyRateOverride(QHash<QString, double>& unitsPerUsd,
                                     const QString& fromCode,
                                     const QString& toCode,
                                     double rate) {
    if (fromCode.isEmpty() || toCode.isEmpty() || fromCode == toCode || !(rate > 0.0) || !std::isfinite(rate)) {
        return false;
    }
    if (fromCode == QLatin1String("USD")) {
        unitsPerUsd[toCode] = rate;
        return true;
    }
    if (toCode == QLatin1String("USD")) {
        unitsPerUsd[fromCode] = 1.0 / rate;
        return true;
    }
    const double toPerUsd = unitsPerUsd.value(toCode, 0.0);
    const double fromPerUsd = unitsPerUsd.value(fromCode, 0.0);
    if (toPerUsd > 0.0) {
        unitsPerUsd[fromCode] = toPerUsd / rate;
        return true;
    }
    if (fromPerUsd > 0.0) {
        unitsPerUsd[toCode] = fromPerUsd * rate;
        return true;
    }
    unitsPerUsd[toCode] = rate;
    unitsPerUsd[fromCode] = 1.0;
    return true;
}

bool UnitRegistry::convertCurrency(double amount,
                                   const QString& fromCode,
                                   const QString& toCode,
                                   const QHash<QString, double>& unitsPerUsd,
                                   double* outAmount,
                                   QString* error) {
    if (fromCode == toCode) {
        if (outAmount) *outAmount = amount;
        return true;
    }
    const double fromRate = unitsPerUsd.value(fromCode, 0.0);
    const double toRate = unitsPerUsd.value(toCode, 0.0);
    if (!(fromRate > 0.0) || !(toRate > 0.0)) {
        if (error) *error = QStringLiteral("Unknown currency rate: %1 -> %2").arg(fromCode, toCode);
        return false;
    }
    if (outAmount) *outAmount = amount * (toRate / fromRate);
    return true;
}

} // namespace notecalc
