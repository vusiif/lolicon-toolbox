#pragma once
#include "RegexTypes.h"
#include <QString>
#include <QList>

namespace regex_tool {

class RegexEngine {
public:
    // Core regex testing and replacement execution
    static RegexResult test(const QString& pattern,
                            const QString& text,
                            const QString& replacement = QString(),
                            bool caseInsensitive = false,
                            bool multiline = false,
                            bool dotMatchesAll = false);

    // Visual block builder: converts modular blocks into a standard regex pattern
    static QString buildFromBlocks(const QList<RegexBlock>& blocks,
                                   bool startOfLine = false,
                                   bool endOfLine = false);

    // Scenario wizard: content between two delimiters
    static QString buildBetweenDelimiter(const QString& left,
                                         const QString& right,
                                         bool includeDelimiters = false,
                                         bool greedy = false);

    // Scenario wizard: prefix + numeric digits + optional suffix
    static QString buildPrefixNumberSuffix(const QString& prefix,
                                           int minDigits,
                                           int maxDigits,
                                           const QString& suffix = QString());

    // Plain-human regex explainer: breaks down a regex into human-readable steps
    static QList<RegexExplanationItem> explain(const QString& pattern);

    // High-frequency practical regex template presets
    static QList<RegexTemplate> getBuiltinTemplates();
};

} // namespace regex_tool
