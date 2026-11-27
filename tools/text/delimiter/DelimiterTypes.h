#pragma once
#include <QString>
#include <QList>

namespace delimiter_tool {

enum class DelimiterIssueType {
    Unclosed,       // Opener not closed before EOF or next mismatch
    ExtraCloser,    // Closer appeared without corresponding opener
    Mismatched      // Closed with wrong type (e.g. expected ')' but found '}')
};

struct DelimiterIssue {
    DelimiterIssueType type = DelimiterIssueType::Unclosed;
    int line = 1;       // 1-based
    int column = 1;     // 1-based
    int position = 0;   // 0-based character offset
    QString foundChar;
    QString expectedChar;
    QString description;
};

struct DelimiterCheckOptions {
    bool checkCodeBrackets = true;    // (), [], {}
    bool checkAngleBrackets = false;  // <>
    bool checkQuotes = true;          // "", '', ``
    bool checkChinese = true;         // （）, 【】, 《》, 「」, 『』, 〔〕, “”, ‘’
    bool ignoreEscaped = true;        // Skip \", \', \\ etc.
};

struct DelimiterPairStat {
    QString name;
    QString opener;
    QString closer;
    int openCount = 0;
    int closeCount = 0;
    int balance = 0; // openCount - closeCount
};

struct DelimiterCheckResult {
    bool isBalanced = true;
    QList<DelimiterIssue> issues;
    QList<DelimiterPairStat> stats;
    QString autoClosedText;
};

} // namespace delimiter_tool