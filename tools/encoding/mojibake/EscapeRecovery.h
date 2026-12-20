#pragma once
#include "MojibakeCandidate.h"
#include <QString>
#include <optional>
namespace mojibake {
struct EscapeDecodeResult {
    QString text;
    bool reversible = false;
};
class EscapeRecovery {
public:
    // Counts anomalies attributable to escaped non-ASCII HTML entities (including
    // double-encoded entities) and JSON \uXXXX sequences, while avoiding false
    // positives on ordinary HTML markup and normal JSON code.
    static int anomalies(const QString& text);
    // Performs one bounded unescape step (never recursively loops past one layer)
    // and checks exact inverse recoverability against the source representation.
    static std::optional<EscapeDecodeResult> decode(const QString& text, EscapeKind kind);
};
}
