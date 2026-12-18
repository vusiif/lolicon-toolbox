#include "DelimiterEngine.h"
#include <QCoreApplication>
#include <QStack>
#include <QMap>

namespace delimiter_tool {

struct InternalDelimiterDef {
    QChar opener;
    QChar closer;
    QString name;
    bool isSymmetricQuote = false;
};

static QList<InternalDelimiterDef> getActiveDefs(const DelimiterCheckOptions& options)
{
    QList<InternalDelimiterDef> defs;

    if (options.checkCodeBrackets) {
        defs.append(InternalDelimiterDef{'(', ')', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Parentheses ()"), false});
        defs.append(InternalDelimiterDef{'[', ']', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Square brackets []"), false});
        defs.append(InternalDelimiterDef{'{', '}', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Curly braces {}"), false});
    }

    if (options.checkAngleBrackets) {
        defs.append(InternalDelimiterDef{'<', '>', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Angle brackets <>"), false});
    }

    if (options.checkQuotes) {
        defs.append(InternalDelimiterDef{'"', '"', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Double quotes \"\""), true});
        defs.append(InternalDelimiterDef{'\'', '\'', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Single quotes ''"), true});
        defs.append(InternalDelimiterDef{'`', '`', QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Backticks ``"), true});
    }

    if (options.checkChinese) {
        defs.append(InternalDelimiterDef{QChar(0xFF08), QChar(0xFF09), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Full-width parentheses （）"), false});
        defs.append(InternalDelimiterDef{QChar(0x3010), QChar(0x3011), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Lenticular brackets 【】"), false});
        defs.append(InternalDelimiterDef{QChar(0x300A), QChar(0x300B), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Book title marks 《》"), false});
        defs.append(InternalDelimiterDef{QChar(0x300C), QChar(0x300D), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Corner brackets 「」"), false});
        defs.append(InternalDelimiterDef{QChar(0x300E), QChar(0x300F), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "White corner brackets 『』"), false});
        defs.append(InternalDelimiterDef{QChar(0x3014), QChar(0x3015), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Tortoise shell brackets 〔〕"), false});
        defs.append(InternalDelimiterDef{QChar(0x201C), QChar(0x201D), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Chinese double quotes “”"), false});
        defs.append(InternalDelimiterDef{QChar(0x2018), QChar(0x2019), QCoreApplication::translate("delimiter_tool::DelimiterEngine", "Chinese single quotes ‘’"), false});
    }

    return defs;
}

QList<DelimiterPairStat> DelimiterEngine::getRegisteredPairs(const DelimiterCheckOptions& options)
{
    QList<DelimiterPairStat> stats;
    QList<InternalDelimiterDef> defs = getActiveDefs(options);
    for (const auto& def : defs) {
        DelimiterPairStat stat;
        stat.name = def.name;
        stat.opener = QString(def.opener);
        stat.closer = QString(def.closer);
        stat.openCount = 0;
        stat.closeCount = 0;
        stat.balance = 0;
        stats.append(stat);
    }
    return stats;
}

struct StackEntry {
    QChar opener;
    QChar expectedCloser;
    QString name;
    int line = 1;
    int column = 1;
    int position = 0;
    bool isSymmetricQuote = false;
};

DelimiterCheckResult DelimiterEngine::analyze(const QString& text, const DelimiterCheckOptions& options)
{
    DelimiterCheckResult result;
    QList<InternalDelimiterDef> defs = getActiveDefs(options);

    QMap<QChar, InternalDelimiterDef> openerMap;
    QMap<QChar, InternalDelimiterDef> closerMap;
    QMap<QString, int> statIndices;

    result.stats = getRegisteredPairs(options);
    for (int i = 0; i < result.stats.size(); ++i) {
        statIndices[result.stats[i].opener + result.stats[i].closer] = i;
    }

    for (const auto& def : defs) {
        openerMap[def.opener] = def;
        if (!def.isSymmetricQuote) {
            closerMap[def.closer] = def;
        }
    }

    QStack<StackEntry> stack;
    result.autoClosedText.reserve(text.size() + 16);
    int currentLine = 1;
    int currentCol = 1;
    int len = static_cast<int>(text.length());
    int i = 0;

    while (i < len) {
        QChar c = text[i];

        // 1. Escape sequences
        if (options.ignoreEscaped && c == '\\' && i + 1 < len) {
            result.autoClosedText.append(c);
            result.autoClosedText.append(text[i + 1]);
            i += 2;
            currentCol += 2;
            continue;
        }

        // 2. Newline tracking
        if (c == '\n') {
            result.autoClosedText.append(c);
            currentLine++;
            currentCol = 1;
            i++;
            continue;
        }

        // 3. Inside symmetric quote (checked before contraction heuristic so 'a'b closes properly)
        if (!stack.isEmpty() && stack.top().isSymmetricQuote) {
            if (c == stack.top().opener) {
                // Closes the quote
                StackEntry top = stack.pop();
                QString key = QString(top.opener) + QString(top.expectedCloser);
                if (statIndices.contains(key)) {
                    result.stats[statIndices[key]].closeCount++;
                }
            }
            result.autoClosedText.append(c);
            i++;
            currentCol++;
            continue;
        }

        // 4. English apostrophe contraction detection (don't, it's, we'll)
        if (c == '\'' && i > 0 && i + 1 < len && text[i - 1].isLetter() && text[i + 1].isLetter()) {
            result.autoClosedText.append(c);
            i++;
            currentCol++;
            continue;
        }

        // 5. Symmetric quotes & normal openers
        if (openerMap.contains(c)) {
            const auto& def = openerMap[c];
            StackEntry entry;
            entry.opener = c;
            entry.expectedCloser = def.isSymmetricQuote ? c : def.closer;
            entry.name = def.name;
            entry.line = currentLine;
            entry.column = currentCol;
            entry.position = i;
            entry.isSymmetricQuote = def.isSymmetricQuote;
            stack.push(entry);

            QString key = QString(def.opener) + QString(def.closer);
            if (statIndices.contains(key)) {
                result.stats[statIndices[key]].openCount++;
            }

            result.autoClosedText.append(c);
            i++;
            currentCol++;
            continue;
        }

        // 7. Normal Closers
        if (closerMap.contains(c)) {
            const auto& def = closerMap[c];
            QString key = QString(def.opener) + QString(def.closer);
            if (statIndices.contains(key)) {
                result.stats[statIndices[key]].closeCount++;
            }

            if (stack.isEmpty()) {
                // Extra orphan closer
                DelimiterIssue issue;
                issue.type = DelimiterIssueType::ExtraCloser;
                issue.line = currentLine;
                issue.column = currentCol;
                issue.position = i;
                issue.foundChar = QString(c);
                issue.expectedChar = QString();
                issue.description = QCoreApplication::translate(
                    "delimiter_tool::DelimiterEngine",
                    "Line %1, column %2: extra orphan closer '%3' with no matching opener.")
                    .arg(currentLine).arg(currentCol).arg(c);
                result.issues.append(issue);
                result.autoClosedText.append(c);
            } else if (stack.top().expectedCloser == c) {
                // Perfect match
                stack.pop();
                result.autoClosedText.append(c);
            } else {
                // Check if closer matches an ancestor in stack
                int foundAncestorIdx = -1;
                for (int s = stack.size() - 1; s >= 0; --s) {
                    if (stack[s].expectedCloser == c) {
                        foundAncestorIdx = s;
                        break;
                    }
                }

                if (foundAncestorIdx != -1) {
                    // All items above ancestor were unclosed!
                    while (stack.size() > foundAncestorIdx + 1) {
                        StackEntry unclosed = stack.pop();
                        result.autoClosedText.append(unclosed.expectedCloser);
                        DelimiterIssue issue;
                        issue.type = DelimiterIssueType::Unclosed;
                        issue.line = unclosed.line;
                        issue.column = unclosed.column;
                        issue.position = unclosed.position;
                        issue.foundChar = QString(unclosed.opener);
                        issue.expectedChar = QString(unclosed.expectedCloser);
                        issue.description = QCoreApplication::translate(
                            "delimiter_tool::DelimiterEngine",
                            "Line %1, column %2: opener '%3' was not closed before '%4'; expected '%5'.")
                            .arg(unclosed.line).arg(unclosed.column).arg(unclosed.opener).arg(c).arg(unclosed.expectedCloser);
                        result.issues.append(issue);
                    }
                    // Pop the matching ancestor
                    stack.pop();
                    result.autoClosedText.append(c);
                } else {
                    // Mismatched closer
                    StackEntry top = stack.pop();
                    DelimiterIssue issue;
                    issue.type = DelimiterIssueType::Mismatched;
                    issue.line = currentLine;
                    issue.column = currentCol;
                    issue.position = i;
                    issue.foundChar = QString(c);
                    issue.expectedChar = QString(top.expectedCloser);
                    issue.description = QCoreApplication::translate(
                        "delimiter_tool::DelimiterEngine",
                        "Line %1, column %2: mismatched closer '%3', expected '%4' (for '%6' opened at line %5).")
                        .arg(currentLine).arg(currentCol).arg(c).arg(top.expectedCloser).arg(top.line).arg(top.opener);
                    result.issues.append(issue);
                    result.autoClosedText.append(c);
                }
            }

            i++;
            currentCol++;
            continue;
        }

        result.autoClosedText.append(c);
        i++;
        currentCol++;
    }

    // 8. Remaining unclosed openers on stack at EOF
    while (!stack.isEmpty()) {
        StackEntry unclosed = stack.pop();
        result.autoClosedText.append(unclosed.expectedCloser);
        DelimiterIssue issue;
        issue.type = DelimiterIssueType::Unclosed;
        issue.line = unclosed.line;
        issue.column = unclosed.column;
        issue.position = unclosed.position;
        issue.foundChar = QString(unclosed.opener);
        issue.expectedChar = QString(unclosed.expectedCloser);
        issue.description = QCoreApplication::translate(
            "delimiter_tool::DelimiterEngine",
            "Line %1, column %2: opener '%3' was never closed before end of text; expected '%4'.")
            .arg(unclosed.line).arg(unclosed.column).arg(unclosed.opener).arg(unclosed.expectedCloser);
        result.issues.append(issue);
    }

    // Compute balance differences
    for (auto& stat : result.stats) {
        stat.balance = stat.openCount - stat.closeCount;
    }

    result.isBalanced = result.issues.isEmpty();
    return result;
}

QString DelimiterEngine::autoClose(const QString& text, const DelimiterCheckOptions& options)
{
    return analyze(text, options).autoClosedText;
}

} // namespace delimiter_tool