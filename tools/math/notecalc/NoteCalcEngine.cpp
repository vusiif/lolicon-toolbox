#include "NoteCalcEngine.h"
#include "NoteCalcParser.h"
#include "NoteCalcUnits.h"

#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <optional>

namespace notecalc {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kEulerE = 2.71828182845904523536;
constexpr double kTau = 6.28318530717958647692;

QString addThousands(const QString& intPart) {
    if (intPart.size() <= 3) return intPart;
    QString out;
    out.reserve(intPart.size() + intPart.size() / 3);
    int lead = intPart.size() % 3;
    if (lead == 0) lead = 3;
    out.append(intPart.left(lead));
    for (int i = lead; i < intPart.size(); i += 3) {
        out.append(QLatin1Char(','));
        out.append(intPart.mid(i, 3));
    }
    return out;
}

double cleanZero(double v) {
    if (std::abs(v) < 1e-13) return 0.0;
    return v;
}

double rawNumeric(const Value& v) {
    return v.kind == ValueKind::Percent ? v.number : v.number;
}

bool isFiniteValue(const Value& v) {
    if (v.isNumericLike()) {
        return std::isfinite(v.number);
    }
    return true;
}

struct EvalContext {
    const EvalOptions& options;
    const QDate today;
    const QHash<QString, Value>& variables;
    const QHash<QString, UserFunction>& functions;
    const QHash<QString, double>& unitsPerUsd;
    const QList<LineResult>& previousLines;
    const std::optional<Value>& lastValid;
    const QList<Value>& blockValues;
    const QList<Value>* tableColumnValues = nullptr;
    int callDepth = 0;
    bool usedBlockSummary = false;
    bool usedColSummary = false;
};

class ExprEvaluator {
public:
    ExprEvaluator(const QList<Token>& tokens, EvalContext& ctx)
        : m_tokens(tokens), m_ctx(ctx) {}

    Value parseAll() {
        if (peek().kind == TokenKind::End) {
            return Value::makeBlank();
        }
        Value res = parseConvert();
        if (res.isError()) return res;
        if (peek().kind != TokenKind::End) {
            return Value::makeError(QStringLiteral("Unexpected token: %1").arg(peek().text));
        }
        if (!isFiniteValue(res)) {
            return Value::makeError(QStringLiteral("Result is not finite"));
        }
        return res;
    }

private:
    const Token& peek(int offset = 0) const {
        const int idx = m_pos + offset;
        if (idx >= m_tokens.size()) return m_tokens.last();
        return m_tokens.at(idx);
    }

    const Token& advance() {
        const Token& tok = peek();
        if (m_pos + 1 < m_tokens.size()) ++m_pos;
        return tok;
    }

    bool isTargetUnitToken(const Token& tok) const {
        if (tok.kind == TokenKind::Identifier) {
            return UnitRegistry::lookupUnit(tok.text).has_value()
                || UnitRegistry::lookupCurrencyCode(tok.text, &m_ctx.unitsPerUsd).has_value();
        }
        if (tok.kind == TokenKind::Convert && tok.text.compare(QLatin1String("in"), Qt::CaseInsensitive) == 0) {
            return true; // "in" = inches as conversion target
        }
        return false;
    }

    Value applyConvert(const Value& lhs, const QString& targetTok) {
        if (lhs.isError()) return lhs;
        if (lhs.kind == ValueKind::Currency) {
            auto code = UnitRegistry::lookupCurrencyCode(targetTok, &m_ctx.unitsPerUsd);
            if (!code) {
                return Value::makeError(QStringLiteral("Unknown target currency: %1").arg(targetTok));
            }
            double out = 0.0;
            QString err;
            if (!UnitRegistry::convertCurrency(lhs.number, lhs.unitId, *code, m_ctx.unitsPerUsd, &out, &err)) {
                return Value::makeError(err);
            }
            return Value::makeCurrency(out, *code);
        }
        if (lhs.kind == ValueKind::Quantity) {
            auto unit = UnitRegistry::lookupUnit(targetTok);
            if (!unit) {
                return Value::makeError(QStringLiteral("Unknown target unit: %1").arg(targetTok));
            }
            double out = 0.0;
            QString err;
            if (!UnitRegistry::convertQuantity(lhs.number, lhs.unitId, unit->id, &out, &err)) {
                return Value::makeError(err);
            }
            return Value::makeQuantity(out, unit->dimension, unit->id);
        }
        if (lhs.kind == ValueKind::Number && targetTok == QLatin1String("%")) {
            return Value::makePercent(lhs.number);
        }
        return Value::makeError(QStringLiteral("Cannot convert value to %1").arg(targetTok));
    }

    Value parseConvert() {
        Value lhs = parseAsPercentOf();
        if (lhs.isError()) return lhs;

        while (peek().kind == TokenKind::Convert) {
            // Disambiguate `in` as inches when not followed by a valid conversion target
            if (peek().text.compare(QLatin1String("in"), Qt::CaseInsensitive) == 0
                && !isTargetUnitToken(peek(1)) && peek(1).kind != TokenKind::Percent) {
                break;
            }
            advance();
            if (peek().kind == TokenKind::Percent) {
                advance();
                lhs = applyConvert(lhs, QStringLiteral("%"));
                if (lhs.isError()) return lhs;
                continue;
            }
            if (!isTargetUnitToken(peek())) {
                return Value::makeError(QStringLiteral("Expected target unit after conversion operator"));
            }
            const QString target = advance().text;
            lhs = applyConvert(lhs, target);
            if (lhs.isError()) return lhs;
        }
        return lhs;
    }

    Value parseAsPercentOf() {
        Value lhs = parseAdditive();
        if (lhs.isError()) return lhs;

        if (peek().kind == TokenKind::AsPercentOf) {
            advance();
            Value rhs = parseAdditive();
            if (rhs.isError()) return rhs;

            if (lhs.kind == ValueKind::Number && rhs.kind == ValueKind::Number) {
                if (std::abs(rhs.number) < 1e-15) return Value::makeError(QStringLiteral("Division by zero"));
                return Value::makePercent(lhs.number / rhs.number);
            }
            if (lhs.kind == ValueKind::Quantity && rhs.kind == ValueKind::Quantity) {
                if (lhs.dimension == Dimension::Temperature || rhs.dimension == Dimension::Temperature) {
                    return Value::makeError(QStringLiteral("Cannot compute percentage ratio of temperatures"));
                }
                double rhsInLhs = 0.0;
                QString err;
                if (!UnitRegistry::convertQuantity(rhs.number, rhs.unitId, lhs.unitId, &rhsInLhs, &err)) {
                    return Value::makeError(err);
                }
                if (std::abs(rhsInLhs) < 1e-15) return Value::makeError(QStringLiteral("Division by zero"));
                return Value::makePercent(lhs.number / rhsInLhs);
            }
            if (lhs.kind == ValueKind::Currency && rhs.kind == ValueKind::Currency) {
                double rhsInLhs = 0.0;
                QString err;
                if (!UnitRegistry::convertCurrency(rhs.number, rhs.unitId, lhs.unitId, m_ctx.unitsPerUsd, &rhsInLhs, &err)) {
                    return Value::makeError(err);
                }
                if (std::abs(rhsInLhs) < 1e-15) return Value::makeError(QStringLiteral("Division by zero"));
                return Value::makePercent(lhs.number / rhsInLhs);
            }
            return Value::makeError(QStringLiteral("Incompatible types for 'as % of'"));
        }
        return lhs;
    }

    Value addSubValues(const Value& lhs, const Value& rhs, bool isAdd) {
        const double sign = isAdd ? 1.0 : -1.0;

        // Date arithmetic
        if (lhs.kind == ValueKind::Date) {
            if (rhs.kind == ValueKind::Date) {
                if (isAdd) return Value::makeError(QStringLiteral("Cannot add two dates"));
                const qint64 days = rhs.date.daysTo(lhs.date);
                return Value::makeQuantity(static_cast<double>(days), Dimension::Time, QStringLiteral("day"));
            }
            if (rhs.kind == ValueKind::Quantity && rhs.dimension == Dimension::Time) {
                double days = 0.0;
                QString err;
                if (!UnitRegistry::convertQuantity(rhs.number, rhs.unitId, QStringLiteral("day"), &days, &err)) {
                    return Value::makeError(err);
                }
                const qint64 deltaDays = static_cast<qint64>(std::llround(sign * days));
                return Value::makeDate(lhs.date.addDays(deltaDays));
            }
            if (rhs.kind == ValueKind::Duration) {
                const int delta = static_cast<int>(sign) * rhs.calendarCount;
                switch (rhs.calendarUnit) {
                case CalendarUnit::Months:
                    return Value::makeDate(lhs.date.addMonths(delta));
                case CalendarUnit::Years:
                    return Value::makeDate(lhs.date.addYears(delta));
                case CalendarUnit::Workdays:
                    return Value::makeDate(NoteCalcEngine::addWorkdays(lhs.date, delta));
                case CalendarUnit::None:
                    break;
                }
            }
            return Value::makeError(QStringLiteral("Unsupported date operation"));
        }

        // Percent + Percent
        if (lhs.kind == ValueKind::Percent && rhs.kind == ValueKind::Percent) {
            return Value::makePercent(lhs.number + sign * rhs.number);
        }

        // X +/- Y%
        if (rhs.kind == ValueKind::Percent && (lhs.kind == ValueKind::Number || lhs.kind == ValueKind::Quantity || lhs.kind == ValueKind::Currency)) {
            if (m_ctx.options.percentMode == PercentMode::Business) {
                const double factor = 1.0 + sign * rhs.number;
                Value out = lhs;
                out.number = lhs.number * factor;
                return out;
            }
            if (lhs.kind == ValueKind::Number) {
                return Value::makeNumber(lhs.number + sign * rhs.number);
            }
            return Value::makeError(QStringLiteral("Cannot add raw percent to unit in math mode"));
        }

        // Plain numbers
        if (lhs.kind == ValueKind::Number && rhs.kind == ValueKind::Number) {
            return Value::makeNumber(lhs.number + sign * rhs.number);
        }

        // Quantities
        if (lhs.kind == ValueKind::Quantity && rhs.kind == ValueKind::Quantity) {
            if (lhs.dimension != rhs.dimension) {
                return Value::makeError(QStringLiteral("Incompatible units: %1 (%2) and %3 (%4)")
                                            .arg(UnitRegistry::displayUnit(lhs.unitId, lhs.number),
                                                 UnitRegistry::dimensionName(lhs.dimension),
                                                 UnitRegistry::displayUnit(rhs.unitId, rhs.number),
                                                 UnitRegistry::dimensionName(rhs.dimension)));
            }
            if (lhs.dimension == Dimension::Temperature) {
                double delta = 0.0;
                if (!UnitRegistry::convertTemperatureDelta(rhs.number, rhs.unitId, lhs.unitId, &delta)) {
                    return Value::makeError(QStringLiteral("Invalid temperature arithmetic"));
                }
                return Value::makeQuantity(lhs.number + sign * delta, Dimension::Temperature, lhs.unitId);
            }
            double rhsInLhs = 0.0;
            QString err;
            if (!UnitRegistry::convertQuantity(rhs.number, rhs.unitId, lhs.unitId, &rhsInLhs, &err)) {
                return Value::makeError(err);
            }
            return Value::makeQuantity(lhs.number + sign * rhsInLhs, lhs.dimension, lhs.unitId);
        }

        // Currencies
        if (lhs.kind == ValueKind::Currency && rhs.kind == ValueKind::Currency) {
            double rhsInLhs = 0.0;
            QString err;
            if (!UnitRegistry::convertCurrency(rhs.number, rhs.unitId, lhs.unitId, m_ctx.unitsPerUsd, &rhsInLhs, &err)) {
                return Value::makeError(err);
            }
            return Value::makeCurrency(lhs.number + sign * rhsInLhs, lhs.unitId);
        }
        if (lhs.kind == ValueKind::Currency && rhs.kind == ValueKind::Number) {
            return Value::makeCurrency(lhs.number + sign * rhs.number, lhs.unitId);
        }
        if (lhs.kind == ValueKind::Number && rhs.kind == ValueKind::Currency) {
            return Value::makeCurrency(lhs.number + sign * rhs.number, rhs.unitId);
        }

        // Calendar durations of same unit
        if (lhs.kind == ValueKind::Duration && rhs.kind == ValueKind::Duration && lhs.calendarUnit == rhs.calendarUnit) {
            return Value::makeCalendarDuration(lhs.calendarCount + static_cast<int>(sign) * rhs.calendarCount, lhs.calendarUnit);
        }

        return Value::makeError(QStringLiteral("Incompatible types for %1").arg(isAdd ? QStringLiteral("+") : QStringLiteral("-")));
    }

    Value parseAdditive() {
        Value lhs = parseMultiplicative();
        if (lhs.isError()) return lhs;

        while (peek().kind == TokenKind::Plus || peek().kind == TokenKind::Minus) {
            const bool isAdd = (advance().kind == TokenKind::Plus);
            Value rhs = parseMultiplicative();
            if (rhs.isError()) return rhs;
            lhs = addSubValues(lhs, rhs, isAdd);
            if (lhs.isError()) return lhs;
        }
        return lhs;
    }

    Value mulDivValues(const Value& lhs, const Value& rhs, TokenKind op) {
        if (op == TokenKind::Mod) {
            if (lhs.kind != ValueKind::Number || rhs.kind != ValueKind::Number) {
                return Value::makeError(QStringLiteral("mod requires plain numbers"));
            }
            if (std::abs(rhs.number) < 1e-15) return Value::makeError(QStringLiteral("Modulo by zero"));
            return Value::makeNumber(std::fmod(lhs.number, rhs.number));
        }

        if (op == TokenKind::Star) {
            if (lhs.kind == ValueKind::Number && rhs.kind == ValueKind::Number) {
                return Value::makeNumber(lhs.number * rhs.number);
            }
            if (lhs.kind == ValueKind::Percent && rhs.isNumericLike()) {
                if (rhs.kind == ValueKind::Percent) return Value::makePercent(lhs.number * rhs.number);
                Value out = rhs;
                out.number = lhs.number * rhs.number;
                return out;
            }
            if (rhs.kind == ValueKind::Percent && lhs.isNumericLike()) {
                Value out = lhs;
                out.number = lhs.number * rhs.number;
                return out;
            }
            if (lhs.kind == ValueKind::Number && (rhs.kind == ValueKind::Quantity || rhs.kind == ValueKind::Currency)) {
                Value out = rhs;
                out.number = lhs.number * rhs.number;
                return out;
            }
            if (rhs.kind == ValueKind::Number && (lhs.kind == ValueKind::Quantity || lhs.kind == ValueKind::Currency)) {
                Value out = lhs;
                out.number = lhs.number * rhs.number;
                return out;
            }
            return Value::makeError(QStringLiteral("Incompatible types for multiplication"));
        }

        // Division
        if (rhs.isNumericLike() && std::abs(rhs.number) < 1e-15) {
            return Value::makeError(QStringLiteral("Division by zero"));
        }
        if (lhs.kind == ValueKind::Number && rhs.kind == ValueKind::Number) {
            return Value::makeNumber(lhs.number / rhs.number);
        }
        if (rhs.kind == ValueKind::Percent && (lhs.kind == ValueKind::Number || lhs.kind == ValueKind::Quantity || lhs.kind == ValueKind::Currency)) {
            Value out = lhs;
            out.number = lhs.number / rhs.number;
            return out;
        }
        if (rhs.kind == ValueKind::Number && (lhs.kind == ValueKind::Quantity || lhs.kind == ValueKind::Currency || lhs.kind == ValueKind::Percent)) {
            Value out = lhs;
            out.number = lhs.number / rhs.number;
            return out;
        }
        if (lhs.kind == ValueKind::Quantity && rhs.kind == ValueKind::Quantity && lhs.dimension == rhs.dimension && lhs.dimension != Dimension::Temperature) {
            double rhsInLhs = 0.0;
            QString err;
            if (!UnitRegistry::convertQuantity(rhs.number, rhs.unitId, lhs.unitId, &rhsInLhs, &err)) {
                return Value::makeError(err);
            }
            if (std::abs(rhsInLhs) < 1e-15) return Value::makeError(QStringLiteral("Division by zero"));
            return Value::makeNumber(lhs.number / rhsInLhs);
        }
        if (lhs.kind == ValueKind::Currency && rhs.kind == ValueKind::Currency) {
            double rhsInLhs = 0.0;
            QString err;
            if (!UnitRegistry::convertCurrency(rhs.number, rhs.unitId, lhs.unitId, m_ctx.unitsPerUsd, &rhsInLhs, &err)) {
                return Value::makeError(err);
            }
            if (std::abs(rhsInLhs) < 1e-15) return Value::makeError(QStringLiteral("Division by zero"));
            return Value::makeNumber(lhs.number / rhsInLhs);
        }
        return Value::makeError(QStringLiteral("Incompatible types for division"));
    }

    bool canImplicitMultiply(const Value& lhs) const {
        if (lhs.kind != ValueKind::Number) return false;
        const auto next = peek().kind;
        if (next == TokenKind::LParen) return true;
        if (next == TokenKind::Identifier) {
            const QString& t = peek().text;
            const QString lower = t.toLower();
            // Do not implicit-multiply units/currencies/calendar units (those are handled as postfix)
            if (UnitRegistry::lookupUnit(t) || UnitRegistry::lookupCurrencyCode(t) || UnitRegistry::lookupCalendarUnit(t)) {
                return false;
            }
            return lower == QLatin1String("pi") || lower == QLatin1String("tau") || t == QStringLiteral("π")
                || m_ctx.variables.contains(t);
        }
        return false;
    }

    Value parseMultiplicative() {
        Value lhs = parseOf();
        if (lhs.isError()) return lhs;

        while (true) {
            const TokenKind k = peek().kind;
            if (k == TokenKind::Star || k == TokenKind::Slash || k == TokenKind::Mod) {
                advance();
                Value rhs = parseOf();
                if (rhs.isError()) return rhs;
                lhs = mulDivValues(lhs, rhs, k);
                if (lhs.isError()) return lhs;
            } else if (canImplicitMultiply(lhs)) {
                Value rhs = parseOf();
                if (rhs.isError()) return rhs;
                lhs = mulDivValues(lhs, rhs, TokenKind::Star);
                if (lhs.isError()) return lhs;
            } else {
                break;
            }
        }
        return lhs;
    }

    Value parseOf() {
        Value lhs = parseUnary();
        if (lhs.isError()) return lhs;

        if (peek().kind == TokenKind::Of) {
            advance();
            Value rhs = parseUnary();
            if (rhs.isError()) return rhs;
            if (lhs.kind == ValueKind::Percent && rhs.isNumericLike()) {
                Value out = rhs;
                out.number = lhs.number * rhs.number;
                return out;
            }
            if (lhs.kind == ValueKind::Number && rhs.isNumericLike()) {
                Value out = rhs;
                out.number = lhs.number * rhs.number;
                return out;
            }
            return Value::makeError(QStringLiteral("Unsupported 'of' expression"));
        }
        return lhs;
    }

    Value parseUnary() {
        if (peek().kind == TokenKind::Plus) {
            advance();
            return parseUnary();
        }
        if (peek().kind == TokenKind::Minus) {
            advance();
            Value v = parseUnary();
            if (v.isError()) return v;
            if (v.isNumericLike()) {
                v.number = -v.number;
                return v;
            }
            if (v.kind == ValueKind::Duration) {
                v.calendarCount = -v.calendarCount;
                return v;
            }
            return Value::makeError(QStringLiteral("Cannot negate this value"));
        }
        return parsePower();
    }

    Value parsePower() {
        Value base = parsePostfix();
        if (base.isError()) return base;

        if (peek().kind == TokenKind::Caret) {
            advance();
            Value exp = parseUnary(); // right-associative, supports 2^-3
            if (exp.isError()) return exp;
            if (base.kind != ValueKind::Number || exp.kind != ValueKind::Number) {
                return Value::makeError(QStringLiteral("Power requires plain numbers"));
            }
            const double res = std::pow(base.number, exp.number);
            if (!std::isfinite(res)) return Value::makeError(QStringLiteral("Power overflow or domain error"));
            return Value::makeNumber(res);
        }
        return base;
    }

    Value parsePostfix() {
        Value v = parsePrimary();
        if (v.isError()) return v;

        while (true) {
            if (peek().kind == TokenKind::Percent && v.kind == ValueKind::Number) {
                advance();
                v = Value::makePercent(v.number / 100.0);
                continue;
            }
            if (v.kind == ValueKind::Number) {
                // Handle `10 in` where `in` is inches (not followed by a conversion target)
                if (peek().kind == TokenKind::Convert
                    && peek().text.compare(QLatin1String("in"), Qt::CaseInsensitive) == 0
                    && !isTargetUnitToken(peek(1)) && peek(1).kind != TokenKind::Percent) {
                    advance();
                    v = Value::makeQuantity(v.number, Dimension::Length, QStringLiteral("in"));
                    continue;
                }
                if (peek().kind == TokenKind::Identifier) {
                    const QString& tokText = peek().text;
                    // Check calendar unit (months, years, workdays)
                    if (auto cal = UnitRegistry::lookupCalendarUnit(tokText)) {
                        advance();
                        v = Value::makeCalendarDuration(static_cast<int>(std::llround(v.number)), *cal);
                        continue;
                    }
                    // Check currency suffix
                    if (auto cur = UnitRegistry::lookupCurrencyCode(tokText, &m_ctx.unitsPerUsd)) {
                        advance();
                        v = Value::makeCurrency(v.number, *cur);
                        continue;
                    }
                    // Check physical/data/time unit suffix
                    if (auto unit = UnitRegistry::lookupUnit(tokText)) {
                        advance();
                        v = Value::makeQuantity(v.number, unit->dimension, unit->id);
                        continue;
                    }
                }
            }
            break;
        }
        return v;
    }

    Value evalValuesAggregate(const QList<Value>& values, bool isAvg) {
        if (values.isEmpty()) {
            return Value::makeNumber(0.0);
        }
        Value acc = values.first();
        for (int i = 1; i < values.size(); ++i) {
            Value next = addSubValues(acc, values.at(i), true);
            if (next.isError()) {
                double sum = rawNumeric(values.first());
                for (int j = 1; j < values.size(); ++j) {
                    sum += rawNumeric(values.at(j));
                }
                if (isAvg) sum /= static_cast<double>(values.size());
                return Value::makeNumber(sum);
            }
            acc = next;
        }
        if (isAvg) {
            acc.number /= static_cast<double>(values.size());
        }
        return acc;
    }

    Value evalBlockAggregate(bool isAvg) {
        m_ctx.usedBlockSummary = true;
        return evalValuesAggregate(m_ctx.blockValues, isAvg);
    }

    Value evalColAggregate(bool isAvg) {
        m_ctx.usedColSummary = true;
        m_ctx.usedBlockSummary = true;
        if (m_ctx.tableColumnValues) {
            return evalValuesAggregate(*m_ctx.tableColumnValues, isAvg);
        }
        return evalValuesAggregate(m_ctx.blockValues, isAvg);
    }

    Value evalUserFunction(const UserFunction& ufn, const QList<Value>& args) {
        constexpr int kMaxCallDepth = 16;
        if (m_ctx.callDepth >= kMaxCallDepth) {
            return Value::makeError(QStringLiteral("Recursion depth exceeded in %1()").arg(ufn.name));
        }
        if (args.size() != ufn.params.size()) {
            return Value::makeError(QStringLiteral("%1() expects %2 argument(s), got %3")
                                        .arg(ufn.name)
                                        .arg(ufn.params.size())
                                        .arg(args.size()));
        }

        QHash<QString, Value> localVars = m_ctx.variables;
        for (int i = 0; i < ufn.params.size(); ++i) {
            localVars.insert(ufn.params.at(i), args.at(i));
        }
        QSet<QString> localVarNames;
        for (auto it = localVars.constBegin(); it != localVars.constEnd(); ++it) {
            localVarNames.insert(it.key());
        }
        QSet<QString> funcNames;
        for (auto it = m_ctx.functions.constBegin(); it != m_ctx.functions.constEnd(); ++it) {
            funcNames.insert(it.key());
        }

        const QList<Token> rawTokens = NoteCalcParser::tokenize(ufn.body, localVarNames, funcNames, &m_ctx.unitsPerUsd);
        QList<Token> exprTokens;
        exprTokens.reserve(rawTokens.size());
        for (const auto& t : rawTokens) {
            if (t.kind != TokenKind::Noise) exprTokens.push_back(t);
        }
        if (exprTokens.size() <= 1) {
            return Value::makeError(QStringLiteral("Empty body in %1()").arg(ufn.name));
        }

        EvalContext childCtx{
            m_ctx.options,
            m_ctx.today,
            localVars,
            m_ctx.functions,
            m_ctx.unitsPerUsd,
            m_ctx.previousLines,
            m_ctx.lastValid,
            m_ctx.blockValues,
            m_ctx.tableColumnValues,
            m_ctx.callDepth + 1,
            false,
            false
        };
        ExprEvaluator childEval(exprTokens, childCtx);
        return childEval.parseAll();
    }

    Value evalFunctionCall(const QString& name, const QList<Value>& args) {
        if (auto userIt = m_ctx.functions.find(name); userIt != m_ctx.functions.end()) {
            return evalUserFunction(*userIt, args);
        }
        const QString fn = name.toLower();

        if (fn == QLatin1String("workdays")) {
            if (args.size() < 2 || args.size() > 3) {
                return Value::makeError(QStringLiteral("workdays expects 2 or 3 arguments"));
            }
            if (args[0].kind != ValueKind::Date || args[1].kind != ValueKind::Date) {
                return Value::makeError(QStringLiteral("workdays expects date arguments"));
            }
            bool inclusive = false;
            if (args.size() == 3) {
                if (args[2].kind != ValueKind::Number) {
                    return Value::makeError(QStringLiteral("workdays 3rd argument must be 0 or 1"));
                }
                inclusive = std::abs(args[2].number) > 1e-9;
            }
            const qint64 days = NoteCalcEngine::calculateWorkdays(args[0].date, args[1].date, inclusive);
            return Value::makeNumber(static_cast<double>(days));
        }

        if (fn == QLatin1String("count")) {
            return Value::makeNumber(static_cast<double>(args.size()));
        }

        if (args.isEmpty()) {
            return Value::makeError(QStringLiteral("%1() expects at least 1 argument").arg(name));
        }

        // Unary math functions
        auto requireOneNumber = [&](double* out) -> std::optional<Value> {
            if (args.size() != 1) {
                return Value::makeError(QStringLiteral("%1() expects 1 argument").arg(name));
            }
            if (!args[0].isNumericLike()) {
                return Value::makeError(QStringLiteral("%1() expects a numeric argument").arg(name));
            }
            *out = args[0].number;
            return std::nullopt;
        };

        if (fn == QLatin1String("sqrt")) {
            double x = 0.0;
            if (auto err = requireOneNumber(&x)) return *err;
            if (x < 0.0) return Value::makeError(QStringLiteral("Domain error: sqrt of negative number"));
            return Value::makeNumber(std::sqrt(x));
        }
        if (fn == QLatin1String("abs")) {
            if (args.size() != 1 || !args[0].isNumericLike()) {
                return Value::makeError(QStringLiteral("abs() expects 1 numeric argument"));
            }
            Value out = args[0];
            out.number = std::abs(out.number);
            return out;
        }
        if (fn == QLatin1String("round")) {
            if (args.size() == 1 && args[0].isNumericLike()) {
                Value out = args[0];
                out.number = std::round(out.number);
                return out;
            }
            if (args.size() == 2 && args[0].isNumericLike() && args[1].kind == ValueKind::Number) {
                const double factor = std::pow(10.0, std::clamp(args[1].number, -12.0, 12.0));
                Value out = args[0];
                out.number = std::round(out.number * factor) / factor;
                return out;
            }
            return Value::makeError(QStringLiteral("round() expects 1 or 2 arguments"));
        }
        if (fn == QLatin1String("floor")) {
            if (args.size() != 1 || !args[0].isNumericLike()) {
                return Value::makeError(QStringLiteral("floor() expects 1 numeric argument"));
            }
            Value out = args[0];
            out.number = std::floor(out.number);
            return out;
        }
        if (fn == QLatin1String("ceil")) {
            if (args.size() != 1 || !args[0].isNumericLike()) {
                return Value::makeError(QStringLiteral("ceil() expects 1 numeric argument"));
            }
            Value out = args[0];
            out.number = std::ceil(out.number);
            return out;
        }
        if (fn == QLatin1String("pow")) {
            if (args.size() != 2 || args[0].kind != ValueKind::Number || args[1].kind != ValueKind::Number) {
                return Value::makeError(QStringLiteral("pow() expects 2 numbers"));
            }
            const double res = std::pow(args[0].number, args[1].number);
            return std::isfinite(res) ? Value::makeNumber(res) : Value::makeError(QStringLiteral("pow() overflow"));
        }
        if (fn == QLatin1String("ln")) {
            double x = 0.0;
            if (auto err = requireOneNumber(&x)) return *err;
            if (x <= 0.0) return Value::makeError(QStringLiteral("Domain error: ln"));
            return Value::makeNumber(std::log(x));
        }
        if (fn == QLatin1String("log") || fn == QLatin1String("log10")) {
            if (args.size() == 1 && args[0].kind == ValueKind::Number) {
                if (args[0].number <= 0.0) return Value::makeError(QStringLiteral("Domain error: log"));
                return Value::makeNumber(std::log10(args[0].number));
            }
            if (fn == QLatin1String("log") && args.size() == 2 && args[0].kind == ValueKind::Number && args[1].kind == ValueKind::Number) {
                if (args[0].number <= 0.0 || args[1].number <= 0.0 || std::abs(args[1].number - 1.0) < 1e-12) {
                    return Value::makeError(QStringLiteral("Domain error: log"));
                }
                return Value::makeNumber(std::log(args[0].number) / std::log(args[1].number));
            }
            return Value::makeError(QStringLiteral("Invalid arguments to log()"));
        }
        if (fn == QLatin1String("sin")) {
            double x = 0.0;
            if (auto err = requireOneNumber(&x)) return *err;
            return Value::makeNumber(std::sin(x));
        }
        if (fn == QLatin1String("cos")) {
            double x = 0.0;
            if (auto err = requireOneNumber(&x)) return *err;
            return Value::makeNumber(std::cos(x));
        }
        if (fn == QLatin1String("tan")) {
            double x = 0.0;
            if (auto err = requireOneNumber(&x)) return *err;
            return Value::makeNumber(std::tan(x));
        }

        // Variadic statistical functions
        if (fn == QLatin1String("sum") || fn == QLatin1String("avg") || fn == QLatin1String("mean")) {
            Value acc = args.first();
            for (int i = 1; i < args.size(); ++i) {
                acc = addSubValues(acc, args.at(i), true);
                if (acc.isError()) return acc;
            }
            if (fn == QLatin1String("avg") || fn == QLatin1String("mean")) {
                acc.number /= static_cast<double>(args.size());
            }
            return acc;
        }
        if (fn == QLatin1String("min") || fn == QLatin1String("max") || fn == QLatin1String("median")) {
            const Value& ref = args.first();
            if (!ref.isNumericLike()) {
                return Value::makeError(QStringLiteral("%1() expects numeric arguments").arg(name));
            }
            QList<double> nums;
            nums.reserve(args.size());
            nums.push_back(ref.number);
            for (int i = 1; i < args.size(); ++i) {
                const Value& a = args.at(i);
                if (ref.kind == ValueKind::Number && a.kind == ValueKind::Number) {
                    nums.push_back(a.number);
                } else if (ref.kind == ValueKind::Quantity && a.kind == ValueKind::Quantity) {
                    double conv = 0.0;
                    QString err;
                    if (!UnitRegistry::convertQuantity(a.number, a.unitId, ref.unitId, &conv, &err)) {
                        return Value::makeError(err);
                    }
                    nums.push_back(conv);
                } else if (ref.kind == ValueKind::Currency && a.kind == ValueKind::Currency) {
                    double conv = 0.0;
                    QString err;
                    if (!UnitRegistry::convertCurrency(a.number, a.unitId, ref.unitId, m_ctx.unitsPerUsd, &conv, &err)) {
                        return Value::makeError(err);
                    }
                    nums.push_back(conv);
                } else if (ref.kind == ValueKind::Percent && a.kind == ValueKind::Percent) {
                    nums.push_back(a.number);
                } else {
                    return Value::makeError(QStringLiteral("Incompatible units in %1()").arg(name));
                }
            }
            Value out = ref;
            if (fn == QLatin1String("min")) {
                out.number = *std::min_element(nums.cbegin(), nums.cend());
            } else if (fn == QLatin1String("max")) {
                out.number = *std::max_element(nums.cbegin(), nums.cend());
            } else {
                std::sort(nums.begin(), nums.end());
                const qsizetype mid = nums.size() / 2;
                out.number = (nums.size() % 2 == 1) ? nums[mid] : 0.5 * (nums[mid - 1] + nums[mid]);
            }
            return out;
        }

        return Value::makeError(QStringLiteral("Unknown function: %1").arg(name));
    }

    Value parsePrimary() {
        const Token& tok = peek();

        if (tok.kind == TokenKind::Number) {
            advance();
            return Value::makeNumber(tok.numberValue);
        }

        if (tok.kind == TokenKind::DateLiteral) {
            advance();
            return Value::makeDate(tok.dateValue);
        }

        if (tok.kind == TokenKind::Today) {
            advance();
            return Value::makeDate(m_ctx.today);
        }
        if (tok.kind == TokenKind::Tomorrow) {
            advance();
            return Value::makeDate(m_ctx.today.addDays(1));
        }
        if (tok.kind == TokenKind::Yesterday) {
            advance();
            return Value::makeDate(m_ctx.today.addDays(-1));
        }

        if (tok.kind == TokenKind::PrefixCurrency) {
            const QString code = advance().text;
            Value inner = parsePrimary();
            if (inner.isError()) return inner;
            if (inner.kind != ValueKind::Number) {
                return Value::makeError(QStringLiteral("Expected number after %1").arg(code));
            }
            return Value::makeCurrency(inner.number, code);
        }

        if (tok.kind == TokenKind::LParen) {
            advance();
            Value inner = parseConvert();
            if (inner.isError()) return inner;
            if (peek().kind != TokenKind::RParen) {
                return Value::makeError(QStringLiteral("Missing closing ')'"));
            }
            advance();
            return inner;
        }

        if (tok.kind == TokenKind::PrevRef) {
            advance();
            if (!m_ctx.lastValid.has_value()) {
                return Value::makeError(QStringLiteral("No previous result"));
            }
            return *m_ctx.lastValid;
        }

        if (tok.kind == TokenKind::LineRef) {
            const int line1Based = advance().intValue;
            const int idx = line1Based - 1;
            if (idx < 0 || idx >= m_ctx.previousLines.size() || !m_ctx.previousLines.at(idx).hasResult) {
                return Value::makeError(QStringLiteral("Line @%1 has no result").arg(line1Based));
            }
            return m_ctx.previousLines.at(idx).value;
        }

        if (tok.kind == TokenKind::BlockSum) {
            advance();
            return evalBlockAggregate(false);
        }

        if (tok.kind == TokenKind::BlockAvg) {
            advance();
            return evalBlockAggregate(true);
        }

        if (tok.kind == TokenKind::ColSum) {
            advance();
            return evalColAggregate(false);
        }

        if (tok.kind == TokenKind::ColAvg) {
            advance();
            return evalColAggregate(true);
        }

        if (tok.kind == TokenKind::Identifier) {
            const QString ident = advance().text;

            // Function call: ident(...)
            if (peek().kind == TokenKind::LParen) {
                advance(); // '('
                QList<Value> args;
                if (peek().kind != TokenKind::RParen) {
                    while (true) {
                        Value arg = parseConvert();
                        if (arg.isError()) return arg;
                        args.push_back(arg);
                        if (peek().kind == TokenKind::Comma) {
                            advance();
                            continue;
                        }
                        break;
                    }
                }
                if (peek().kind != TokenKind::RParen) {
                    return Value::makeError(QStringLiteral("Expected ')' after arguments of %1").arg(ident));
                }
                advance(); // ')'
                return evalFunctionCall(ident, args);
            }

            // Defined variables take priority
            auto varIt = m_ctx.variables.find(ident);
            if (varIt != m_ctx.variables.end()) {
                return *varIt;
            }

            // Constants
            const QString lower = ident.toLower();
            if (lower == QLatin1String("pi") || ident == QStringLiteral("π")) {
                return Value::makeNumber(kPi);
            }
            if (lower == QLatin1String("e")) {
                return Value::makeNumber(kEulerE);
            }
            if (lower == QLatin1String("tau")) {
                return Value::makeNumber(kTau);
            }

            return Value::makeError(QStringLiteral("Undefined symbol: %1").arg(ident));
        }

        return Value::makeError(QStringLiteral("Unexpected token: %1").arg(tok.text.isEmpty() ? QStringLiteral("end of line") : tok.text));
    }

    const QList<Token>& m_tokens;
    EvalContext& m_ctx;
    int m_pos = 0;
};

} // namespace

qint64 NoteCalcEngine::calculateWorkdays(const QDate& startDate, const QDate& endDate, bool includeEndDate) {
    if (!startDate.isValid() || !endDate.isValid()) return 0;
    bool inverted = false;
    QDate cur = startDate;
    QDate target = endDate;
    if (cur > target) {
        std::swap(cur, target);
        inverted = true;
    }
    const QDate endLimit = includeEndDate ? target : target.addDays(-1);
    qint64 businessDays = 0;
    if (cur <= endLimit) {
        const qint64 totalDays = cur.daysTo(endLimit) + 1;
        const qint64 fullWeeks = totalDays / 7;
        const int remDays = static_cast<int>(totalDays % 7);
        const int startDow = cur.dayOfWeek();
        businessDays = fullWeeks * 5;
        for (int i = 0; i < remDays; ++i) {
            const int dow = ((startDow - 1 + i) % 7) + 1;
            if (dow <= 5) ++businessDays;
        }
    }
    return inverted ? -businessDays : businessDays;
}

QDate NoteCalcEngine::addWorkdays(const QDate& baseDate, int offset) {
    if (!baseDate.isValid() || offset == 0) return baseDate;
    QDate target = baseDate;
    qint64 remaining = std::abs(static_cast<qint64>(offset));
    const int step = offset > 0 ? 1 : -1;
    while (remaining > 0 && target.dayOfWeek() >= 6) {
        target = target.addDays(step);
        if (target.dayOfWeek() <= 5) --remaining;
    }
    if (remaining > 0) {
        const qint64 fullWeeks = remaining / 5;
        target = target.addDays(fullWeeks * 7 * step);
        remaining %= 5;
        while (remaining > 0) {
            target = target.addDays(step);
            if (target.dayOfWeek() <= 5) --remaining;
        }
    }
    return target;
}

QString NoteCalcEngine::formatNumber(double value, int precision, bool thousandsSeparator) {
    if (!std::isfinite(value)) return QStringLiteral("NaN");
    value = cleanZero(value);
    const bool negative = value < 0.0;
    const double absVal = std::abs(value);

    QString formatted;
    if (precision >= 0) {
        formatted = QString::number(absVal, 'f', std::clamp(precision, 0, 10));
    } else {
        // Auto mode: 12 significant digits to eliminate IEEE 754 representation glitches like 0.1+0.2
        if (absVal == 0.0) {
            formatted = QStringLiteral("0");
        } else if (absVal >= 1e12 || absVal < 1e-6) {
            char buf[64]{};
            std::snprintf(buf, sizeof(buf), "%.12g", absVal);
            formatted = QString::fromLatin1(buf);
        } else {
            char buf[64]{};
            std::snprintf(buf, sizeof(buf), "%.12g", absVal);
            const QString gStr = QString::fromLatin1(buf);
            if (gStr.contains(QLatin1Char('e')) || gStr.contains(QLatin1Char('E'))) {
                // Expand cleanly for values in [1e-6, 1e12)
                const double rounded = gStr.toDouble();
                formatted = QString::number(rounded, 'f', 12);
                while (formatted.contains(QLatin1Char('.')) && formatted.endsWith(QLatin1Char('0'))) {
                    formatted.chop(1);
                }
                if (formatted.endsWith(QLatin1Char('.'))) formatted.chop(1);
            } else {
                formatted = gStr;
            }
        }
    }

    if (thousandsSeparator && !formatted.contains(QLatin1Char('e')) && !formatted.contains(QLatin1Char('E'))) {
        const int dot = formatted.indexOf(QLatin1Char('.'));
        if (dot >= 0) {
            formatted = addThousands(formatted.left(dot)) + formatted.mid(dot);
        } else {
            formatted = addThousands(formatted);
        }
    }

    if (negative && formatted != QLatin1String("0") && formatted != QLatin1String("0.00")) {
        formatted.prepend(QLatin1Char('-'));
    }
    return formatted;
}

QString NoteCalcEngine::formatValue(const Value& value, const EvalOptions& options) {
    switch (value.kind) {
    case ValueKind::Blank:
        return {};
    case ValueKind::Error:
        return value.error;
    case ValueKind::Number:
        return formatNumber(value.number, options.precision, options.thousandsSeparator);
    case ValueKind::Percent:
        return formatNumber(value.number * 100.0, options.precision, options.thousandsSeparator) + QLatin1Char('%');
    case ValueKind::Quantity: {
        const QString num = formatNumber(value.number, options.precision, options.thousandsSeparator);
        const QString unit = UnitRegistry::displayUnit(value.unitId, value.number);
        return num + QLatin1Char(' ') + unit;
    }
    case ValueKind::Currency: {
        const QString num = formatNumber(value.number, options.precision, options.thousandsSeparator);
        return num + QLatin1Char(' ') + value.unitId;
    }
    case ValueKind::Date:
        return value.date.toString(QStringLiteral("yyyy-MM-dd"));
    case ValueKind::Duration: {
        const int n = value.calendarCount;
        const bool singular = (std::abs(n) == 1);
        switch (value.calendarUnit) {
        case CalendarUnit::Months: return QStringLiteral("%1 %2").arg(n).arg(singular ? QStringLiteral("month") : QStringLiteral("months"));
        case CalendarUnit::Years: return QStringLiteral("%1 %2").arg(n).arg(singular ? QStringLiteral("year") : QStringLiteral("years"));
        case CalendarUnit::Workdays: return QStringLiteral("%1 %2").arg(n).arg(singular ? QStringLiteral("workday") : QStringLiteral("workdays"));
        case CalendarUnit::None: break;
        }
        return QString::number(n);
    }
    }
    return {};
}

QString NoteCalcEngine::formatTooltip(const Value& value, const EvalOptions& options) {
    switch (value.kind) {
    case ValueKind::Blank:
        return {};
    case ValueKind::Error:
        return value.error;
    case ValueKind::Number:
        return QStringLiteral("Exact: %1").arg(QString::number(cleanZero(value.number), 'g', 15));
    case ValueKind::Percent:
        return QStringLiteral("%1% (ratio %2)")
            .arg(QString::number(cleanZero(value.number * 100.0), 'g', 15),
                 QString::number(cleanZero(value.number), 'g', 15));
    case ValueKind::Quantity:
        return QStringLiteral("%1 %2 (%3)")
            .arg(QString::number(cleanZero(value.number), 'g', 15),
                 UnitRegistry::displayUnit(value.unitId, value.number),
                 UnitRegistry::dimensionName(value.dimension));
    case ValueKind::Currency:
        return QStringLiteral("%1 %2 (offline reference / page rate)")
            .arg(QString::number(cleanZero(value.number), 'g', 15), value.unitId);
    case ValueKind::Date: {
        static const char* days[] = {"", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"};
        const int dow = value.date.dayOfWeek();
        const QString dayName = (dow >= 1 && dow <= 7) ? QString::fromLatin1(days[dow]) : QString();
        const QDate today = options.referenceDate.isValid() ? options.referenceDate : QDate::currentDate();
        const qint64 diff = today.daysTo(value.date);
        return QStringLiteral("%1 (%2, %3%4 days from today)")
            .arg(value.date.toString(QStringLiteral("yyyy-MM-dd")),
                 dayName,
                 diff >= 0 ? QStringLiteral("+") : QString(),
                 QString::number(diff));
    }
    case ValueKind::Duration:
        return formatValue(value, options);
    }
    return {};
}

DocumentSummary NoteCalcEngine::computeSummary(const QList<LineResult>& lines,
                                               const EvalOptions& options,
                                               const QHash<QString, double>& currencyUnitsPerUsd,
                                               int startLine,
                                               int endLine) {
    DocumentSummary summary;
    if (lines.isEmpty()) return summary;

    const int lo = std::clamp(startLine, 0, static_cast<int>(lines.size()) - 1);
    const int hi = (endLine < 0 || endLine >= lines.size()) ? static_cast<int>(lines.size()) - 1 : endLine;
    if (lo > hi) return summary;

    const bool fullDoc = (lo == 0 && hi == lines.size() - 1);
    bool hasNonPercent = false;
    for (int i = lo; i <= hi; ++i) {
        const auto& lr = lines.at(i);
        if (!lr.hasResult || lr.isError || lr.isRateDefinition) continue;
        if (fullDoc && lr.isBlockSummary) continue;
        if (lr.value.isNumericLike() && lr.value.kind != ValueKind::Percent) {
            hasNonPercent = true;
            break;
        }
    }

    bool firstSet = false;

    for (int i = lo; i <= hi; ++i) {
        const auto& lr = lines.at(i);
        if (!lr.hasResult || lr.isError || lr.isRateDefinition) continue;
        if (fullDoc && lr.isBlockSummary) continue;
        if (!lr.value.isNumericLike()) continue;
        if (hasNonPercent && lr.value.kind == ValueKind::Percent) continue;

        if (!firstSet) {
            firstSet = true;
            summary.valueKind = lr.value.kind;
            summary.dimension = lr.value.dimension;
            summary.unitId = lr.value.unitId;
            summary.sum = lr.value.number;
            summary.numericCount = 1;
            continue;
        }

        if (summary.uniformUnit) {
            if (lr.value.kind == summary.valueKind && lr.value.unitId == summary.unitId) {
                summary.sum += lr.value.number;
            } else if (summary.valueKind == ValueKind::Currency && lr.value.kind == ValueKind::Number) {
                summary.sum += lr.value.number;
            } else if (summary.valueKind == ValueKind::Number && lr.value.kind == ValueKind::Currency) {
                summary.valueKind = ValueKind::Currency;
                summary.dimension = Dimension::Currency;
                summary.unitId = lr.value.unitId;
                summary.sum += lr.value.number;
            } else if (summary.valueKind == ValueKind::Quantity && lr.value.kind == ValueKind::Quantity
                       && summary.dimension == lr.value.dimension && summary.dimension != Dimension::Temperature) {
                double conv = 0.0;
                if (UnitRegistry::convertQuantity(lr.value.number, lr.value.unitId, summary.unitId, &conv)) {
                    summary.sum += conv;
                } else {
                    summary.uniformUnit = false;
                    summary.sum += lr.value.number;
                }
            } else if (summary.valueKind == ValueKind::Currency && lr.value.kind == ValueKind::Currency) {
                double conv = 0.0;
                if (UnitRegistry::convertCurrency(lr.value.number, lr.value.unitId, summary.unitId, currencyUnitsPerUsd, &conv)) {
                    summary.sum += conv;
                } else {
                    summary.uniformUnit = false;
                    summary.sum += lr.value.number;
                }
            } else {
                summary.uniformUnit = false;
                summary.sum += lr.value.number;
            }
        } else {
            summary.sum += lr.value.number;
        }
        ++summary.numericCount;
    }

    if (summary.numericCount > 0) {
        summary.average = summary.sum / static_cast<double>(summary.numericCount);
        auto makeAggVal = [&](double v) -> Value {
            if (!summary.uniformUnit) return Value::makeNumber(v);
            if (summary.valueKind == ValueKind::Currency) return Value::makeCurrency(v, summary.unitId);
            if (summary.valueKind == ValueKind::Quantity) return Value::makeQuantity(v, summary.dimension, summary.unitId);
            if (summary.valueKind == ValueKind::Percent) return Value::makePercent(v);
            return Value::makeNumber(v);
        };
        summary.formattedSum = formatValue(makeAggVal(summary.sum), options);
        summary.formattedAvg = formatValue(makeAggVal(summary.average), options);
    }
    return summary;
}

DocumentResult NoteCalcEngine::evaluateDocument(const QString& text, const EvalOptions& options) {
    DocumentResult doc;
    doc.currencyUnitsPerUsd = UnitRegistry::defaultCurrencyUnitsPerUsd();
    for (auto it = options.baseCurrencyUnitsPerUsd.constBegin(); it != options.baseCurrencyUnitsPerUsd.constEnd(); ++it) {
        if (std::isfinite(it.value()) && it.value() > 0.0) {
            doc.currencyUnitsPerUsd.insert(it.key(), it.value());
        }
    }

    const QDate today = options.referenceDate.isValid() ? options.referenceDate : QDate::currentDate();
    const QStringList rawLines = text.split(QLatin1Char('\n'));
    doc.lines.reserve(rawLines.size());

    QSet<QString> definedVarNames;
    QSet<QString> definedFuncNames;
    std::optional<Value> lastValid;
    QList<Value> currentBlock;
    QHash<int, QList<Value>> tableColumns;

    for (int i = 0; i < rawLines.size(); ++i) {
        LineResult lr;
        lr.lineIndex = i;

        QString raw = rawLines.at(i);
        if (raw.endsWith(QLatin1Char('\r'))) raw.chop(1);

        const ParsedLineHeader header = NoteCalcParser::classifyLine(raw, &doc.currencyUnitsPerUsd);
        if (header.kind != ParsedLineHeader::Kind::TableRow && header.kind != ParsedLineHeader::Kind::TableSeparator) {
            tableColumns.clear();
        }

        if (header.kind == ParsedLineHeader::Kind::Blank) {
            currentBlock.clear();
            doc.lines.push_back(std::move(lr));
            continue;
        }
        if (header.kind == ParsedLineHeader::Kind::CommentOrHeading) {
            lr.isCommentOrHeading = true;
            if (raw.trimmed().startsWith(QLatin1Char('#'))) {
                currentBlock.clear();
            }
            doc.lines.push_back(std::move(lr));
            continue;
        }
        if (header.kind == ParsedLineHeader::Kind::TableSeparator) {
            lr.isTableRow = true;
            doc.lines.push_back(std::move(lr));
            continue;
        }
        if (header.kind == ParsedLineHeader::Kind::FunctionDefinition) {
            lr.isFunctionDefinition = true;
            const UserFunction& fn = header.functionDef;
            doc.functions.insert(fn.name, fn);
            definedFuncNames.insert(fn.name);
            lr.formatted = QStringLiteral("fn %1(%2)").arg(fn.name, fn.params.join(QStringLiteral(", ")));
            lr.copyText = lr.formatted;
            lr.tooltip = QStringLiteral("fn %1(%2) = %3").arg(fn.name, fn.params.join(QStringLiteral(", ")), fn.body);
            lr.hasResult = true;
            doc.lines.push_back(std::move(lr));
            continue;
        }
        if (header.kind == ParsedLineHeader::Kind::RateDefinition) {
            lr.isRateDefinition = true;
            if (UnitRegistry::applyRateOverride(doc.currencyUnitsPerUsd,
                                                header.rateRule.fromCode,
                                                header.rateRule.toCode,
                                                header.rateRule.rate)) {
                lr.formatted = QStringLiteral("1 %1 = %2 %3")
                                   .arg(header.rateRule.fromCode,
                                        formatNumber(header.rateRule.rate, options.precision, options.thousandsSeparator),
                                        header.rateRule.toCode);
                lr.copyText = lr.formatted;
                lr.tooltip = QStringLiteral("Custom exchange rate applied to following lines");
                lr.hasResult = true;
            } else {
                lr.isError = true;
                lr.value = Value::makeError(QStringLiteral("Invalid exchange rate"));
                lr.formatted = lr.value.error;
                lr.tooltip = lr.value.error;
            }
            doc.lines.push_back(std::move(lr));
            continue;
        }
        if (header.kind == ParsedLineHeader::Kind::TableRow) {
            lr.isTableRow = true;
            QHash<QString, Value> rowVars = doc.variables;
            QSet<QString> rowVarNames = definedVarNames;
            QStringList formulaDisplays;
            std::optional<Value> lastFormulaVal;
            std::optional<Value> lastDataVal;
            QString formulaError;
            bool rowUsedSummary = false;

            for (int c = 0; c < header.tableCells.size(); ++c) {
                const QString cell = header.tableCells.at(c).trimmed();
                if (cell.isEmpty()) continue;

                const bool isFormula = cell.startsWith(QLatin1Char('='));
                const QString cellExpr = isFormula ? cell.mid(1).trimmed() : cell;
                if (cellExpr.isEmpty()) continue;

                const QList<Token> rawTokens = NoteCalcParser::tokenize(
                    cellExpr, rowVarNames, definedFuncNames, &doc.currencyUnitsPerUsd);
                QList<Token> exprTokens;
                exprTokens.reserve(rawTokens.size());
                for (const auto& t : rawTokens) {
                    if (t.kind != TokenKind::Noise) exprTokens.push_back(t);
                }
                if (exprTokens.size() <= 1) continue;

                // Non-formula table cells (without leading '=') are treated as data only when they
                // contain an explicit number, date, or currency symbol, preventing header words like
                // "Subtotal" / "Total" / "Average" from triggering block aggregates.
                if (!isFormula) {
                    bool hasLiteralValue = false;
                    for (const auto& t : exprTokens) {
                        if (t.kind == TokenKind::Number || t.kind == TokenKind::DateLiteral
                            || t.kind == TokenKind::PrefixCurrency) {
                            hasLiteralValue = true;
                            break;
                        }
                    }
                    if (!hasLiteralValue) continue;
                }

                const QList<Value>& colHistory = tableColumns[c];
                EvalContext cellCtx{
                    options,
                    today,
                    rowVars,
                    doc.functions,
                    doc.currencyUnitsPerUsd,
                    doc.lines,
                    lastValid,
                    isFormula ? colHistory : currentBlock,
                    &colHistory,
                    0,
                    false,
                    false
                };
                ExprEvaluator cellEval(exprTokens, cellCtx);
                const Value val = cellEval.parseAll();

                if (val.isError()) {
                    if (isFormula && formulaError.isEmpty()) {
                        formulaError = val.error;
                    }
                    continue;
                }
                if (!val.isValidValue()) continue;

                const QString colKey1 = QStringLiteral("col%1").arg(c + 1);
                const QString colKey2 = QStringLiteral("c%1").arg(c + 1);
                rowVars.insert(colKey1, val);
                rowVars.insert(colKey2, val);
                rowVarNames.insert(colKey1);
                rowVarNames.insert(colKey2);

                if (val.isNumericLike() && !cellCtx.usedBlockSummary && !cellCtx.usedColSummary) {
                    tableColumns[c].push_back(val);
                }
                if (isFormula) {
                    formulaDisplays.push_back(formatValue(val, options));
                    lastFormulaVal = val;
                    if (cellCtx.usedBlockSummary || cellCtx.usedColSummary) rowUsedSummary = true;
                } else {
                    lastDataVal = val;
                }
            }

            if (!formulaError.isEmpty()) {
                lr.isError = true;
                lr.value = Value::makeError(formulaError);
                lr.formatted = formulaError;
                lr.tooltip = formulaError;
            } else if (lastFormulaVal.has_value()) {
                lr.hasResult = true;
                lr.value = *lastFormulaVal;
                lr.formatted = formulaDisplays.join(QStringLiteral(" · "));
                lr.copyText = formatValue(*lastFormulaVal, options);
                lr.tooltip = formatTooltip(*lastFormulaVal, options);
                lr.isBlockSummary = rowUsedSummary;
                lastValid = *lastFormulaVal;
                if (lastFormulaVal->isNumericLike() && !rowUsedSummary) {
                    currentBlock.push_back(*lastFormulaVal);
                }
            } else if (lastDataVal.has_value()) {
                lr.hasResult = true;
                lr.value = *lastDataVal;
                lr.formatted = formatValue(*lastDataVal, options);
                lr.copyText = lr.formatted;
                lr.tooltip = formatTooltip(*lastDataVal, options);
                lastValid = *lastDataVal;
                if (lastDataVal->isNumericLike()) {
                    currentBlock.push_back(*lastDataVal);
                }
            }
            doc.lines.push_back(std::move(lr));
            continue;
        }

        lr.assignedVar = header.assignedVar;
        lr.labelPrefix = header.labelPrefix;

        const QList<Token> rawTokens = NoteCalcParser::tokenize(
            header.expressionText, definedVarNames, definedFuncNames, &doc.currencyUnitsPerUsd);
        QList<Token> exprTokens;
        exprTokens.reserve(rawTokens.size());
        for (const auto& t : rawTokens) {
            if (t.kind != TokenKind::Noise) {
                exprTokens.push_back(t);
            }
        }

        // Pure prose line (only Noise + End) -> treat cleanly as blank note line
        if (exprTokens.size() <= 1) {
            doc.lines.push_back(std::move(lr));
            continue;
        }

        EvalContext ctx{
            options,
            today,
            doc.variables,
            doc.functions,
            doc.currencyUnitsPerUsd,
            doc.lines,
            lastValid,
            currentBlock,
            nullptr,
            0,
            false,
            false
        };
        ExprEvaluator evaluator(exprTokens, ctx);
        Value val = evaluator.parseAll();

        lr.value = val;
        lr.isBlockSummary = ctx.usedBlockSummary;

        if (val.isError()) {
            lr.isError = true;
            lr.formatted = val.error;
            lr.tooltip = val.error;
        } else if (val.isValidValue()) {
            lr.hasResult = true;
            lr.formatted = formatValue(val, options);
            lr.copyText = lr.formatted;
            lr.tooltip = formatTooltip(val, options);
            lastValid = val;
            if (!lr.assignedVar.isEmpty()) {
                doc.variables.insert(lr.assignedVar, val);
                definedVarNames.insert(lr.assignedVar);
            }
            if (val.isNumericLike() && !lr.isBlockSummary) {
                currentBlock.push_back(val);
            }
        }

        doc.lines.push_back(std::move(lr));
    }

    doc.summary = computeSummary(doc.lines, options, doc.currencyUnitsPerUsd);
    return doc;
}

} // namespace notecalc
