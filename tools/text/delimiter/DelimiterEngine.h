#pragma once
#include "DelimiterTypes.h"
#include <QString>
#include <QList>

namespace delimiter_tool {

class DelimiterEngine {
public:
    // Analyzes text for unmatched, unclosed, or mismatched brackets and quotes
    static DelimiterCheckResult analyze(const QString& text,
                                       const DelimiterCheckOptions& options = DelimiterCheckOptions());

    // Generates an auto-closed version of the text by appending missing closers in reverse order
    static QString autoClose(const QString& text,
                             const DelimiterCheckOptions& options = DelimiterCheckOptions());

    // Returns the standard delimiter pairs configured according to options
    static QList<DelimiterPairStat> getRegisteredPairs(const DelimiterCheckOptions& options);
};

} // namespace delimiter_tool