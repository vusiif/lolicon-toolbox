#include "DelimiterEngine.h"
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
        defs.append(InternalDelimiterDef{'(', ')', "圆括号 ()", false});
        defs.append(InternalDelimiterDef{'[', ']', "中括号 []", false});
        defs.append(InternalDelimiterDef{'{', '}', "大括号 {}", false});
    }

    if (options.checkAngleBrackets) {
        defs.append(InternalDelimiterDef{'<', '>', "尖括号 <>", false});
    }

    if (options.checkQuotes) {
        defs.append(InternalDelimiterDef{'"', '"', "双引号 \"\"", true});
        defs.append(InternalDelimiterDef{'\'', '\'', "单引号 ''", true});
        defs.append(InternalDelimiterDef{'`', '`', "反引号 ``", true});
    }

    if (options.checkChinese) {
        defs.append(InternalDelimiterDef{QChar(0xFF08), QChar(0xFF09), "中文圆括号 （）", false});
        defs.append(InternalDelimiterDef{QChar(0x3010), QChar(0x3011), "方头括号 【】", false});
        defs.append(InternalDelimiterDef{QChar(0x300A), QChar(0x300B), "书名号 《》", false});
        defs.append(InternalDelimiterDef{QChar(0x300C), QChar(0x300D), "直角引号 「」", false});
        defs.append(InternalDelimiterDef{QChar(0x300E), QChar(0x300F), "双直角引号 『』", false});
        defs.append(InternalDelimiterDef{QChar(0x3014), QChar(0x3015), "六角括号 〔〕", false});
        defs.append(InternalDelimiterDef{QChar(0x201C), QChar(0x201D), "中文双引号 “”", false});
        defs.append(InternalDelimiterDef{QChar(0x2018), QChar(0x2019), "中文单引号 ‘’", false});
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
    int currentLine = 1;
    int currentCol = 1;
    int len = static_cast<int>(text.length());
    int i = 0;

    while (i < len) {
        QChar c = text[i];

        // 1. Escape sequences
        if (options.ignoreEscaped && c == '\\' && i + 1 < len) {
            i += 2;
            currentCol += 2;
            continue;
        }

        // 2. Newline tracking
        if (c == '\n') {
            currentLine++;
            currentCol = 1;
            i++;
            continue;
        }

        // 3. English apostrophe contraction detection (don't, it's, we'll)
        if (c == '\'' && i > 0 && i + 1 < len && text[i - 1].isLetter() && text[i + 1].isLetter()) {
            i++;
            currentCol++;
            continue;
        }

        // 4. Inside symmetric quote
        if (!stack.isEmpty() && stack.top().isSymmetricQuote) {
            if (c == stack.top().opener) {
                // Closes the quote
                StackEntry top = stack.pop();
                QString key = QString(top.opener) + QString(top.expectedCloser);
                if (statIndices.contains(key)) {
                    result.stats[statIndices[key]].closeCount++;
                }
            }
            i++;
            currentCol++;
            continue;
        }

        // 5. Symmetric quotes (opening)
        if (openerMap.contains(c) && openerMap[c].isSymmetricQuote) {
            const auto& def = openerMap[c];
            StackEntry entry;
            entry.opener = c;
            entry.expectedCloser = c;
            entry.name = def.name;
            entry.line = currentLine;
            entry.column = currentCol;
            entry.position = i;
            entry.isSymmetricQuote = true;
            stack.push(entry);

            QString key = QString(def.opener) + QString(def.closer);
            if (statIndices.contains(key)) {
                result.stats[statIndices[key]].openCount++;
            }

            i++;
            currentCol++;
            continue;
        }

        // 6. Normal Openers
        if (openerMap.contains(c)) {
            const auto& def = openerMap[c];
            StackEntry entry;
            entry.opener = c;
            entry.expectedCloser = def.closer;
            entry.name = def.name;
            entry.line = currentLine;
            entry.column = currentCol;
            entry.position = i;
            entry.isSymmetricQuote = false;
            stack.push(entry);

            QString key = QString(def.opener) + QString(def.closer);
            if (statIndices.contains(key)) {
                result.stats[statIndices[key]].openCount++;
            }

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
                issue.description = QString("在第 %1 行第 %2 列发现多余孤立闭合符「%3」，缺少前置开启符").arg(currentLine).arg(currentCol).arg(c);
                result.issues.append(issue);
            } else if (stack.top().expectedCloser == c) {
                // Perfect match
                stack.pop();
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
                        DelimiterIssue issue;
                        issue.type = DelimiterIssueType::Unclosed;
                        issue.line = unclosed.line;
                        issue.column = unclosed.column;
                        issue.position = unclosed.position;
                        issue.foundChar = QString(unclosed.opener);
                        issue.expectedChar = QString(unclosed.expectedCloser);
                        issue.description = QString("第 %1 行第 %2 列开启的「%3」未在遇到「%4」前正常闭合，缺少「%5」")
                            .arg(unclosed.line).arg(unclosed.column).arg(unclosed.opener).arg(c).arg(unclosed.expectedCloser);
                        result.issues.append(issue);
                    }
                    // Pop the matching ancestor
                    stack.pop();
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
                    issue.description = QString("在第 %1 行第 %2 列发现错配闭合符「%3」：此处预期为「%4」（对应第 %5 行开启的「%6」）")
                        .arg(currentLine).arg(currentCol).arg(c).arg(top.expectedCloser).arg(top.line).arg(top.opener);
                    result.issues.append(issue);
                }
            }

            i++;
            currentCol++;
            continue;
        }

        i++;
        currentCol++;
    }

    // 8. Remaining unclosed openers on stack at EOF
    while (!stack.isEmpty()) {
        StackEntry unclosed = stack.pop();
        DelimiterIssue issue;
        issue.type = DelimiterIssueType::Unclosed;
        issue.line = unclosed.line;
        issue.column = unclosed.column;
        issue.position = unclosed.position;
        issue.foundChar = QString(unclosed.opener);
        issue.expectedChar = QString(unclosed.expectedCloser);
        issue.description = QString("第 %1 行第 %2 列开启的「%3」直至文本末尾均未闭合，缺少对应的「%4」")
            .arg(unclosed.line).arg(unclosed.column).arg(unclosed.opener).arg(unclosed.expectedCloser);
        result.issues.append(issue);
    }

    // Compute balance differences
    for (auto& stat : result.stats) {
        stat.balance = stat.openCount - stat.closeCount;
    }

    result.isBalanced = result.issues.isEmpty();
    result.autoClosedText = autoClose(text, options);

    return result;
}

QString DelimiterEngine::autoClose(const QString& text, const DelimiterCheckOptions& options)
{
    QList<InternalDelimiterDef> defs = getActiveDefs(options);
    QMap<QChar, InternalDelimiterDef> openerMap;
    QMap<QChar, InternalDelimiterDef> closerMap;

    for (const auto& def : defs) {
        openerMap[def.opener] = def;
        if (!def.isSymmetricQuote) {
            closerMap[def.closer] = def;
        }
    }

    QStack<QChar> stack;
    int len = static_cast<int>(text.length());
    int i = 0;

    while (i < len) {
        QChar c = text[i];

        if (options.ignoreEscaped && c == '\\' && i + 1 < len) {
            i += 2;
            continue;
        }

        if (c == '\'' && i > 0 && i + 1 < len && text[i - 1].isLetter() && text[i + 1].isLetter()) {
            i++;
            continue;
        }

        if (!stack.isEmpty() && openerMap.contains(stack.top()) && openerMap[stack.top()].isSymmetricQuote) {
            if (c == stack.top()) {
                stack.pop();
            }
            i++;
            continue;
        }

        if (openerMap.contains(c) && openerMap[c].isSymmetricQuote) {
            stack.push(c);
            i++;
            continue;
        }

        if (openerMap.contains(c)) {
            stack.push(c);
            i++;
            continue;
        }

        if (closerMap.contains(c)) {
            if (!stack.isEmpty() && openerMap.contains(stack.top()) && openerMap[stack.top()].closer == c) {
                stack.pop();
            }
            i++;
            continue;
        }

        i++;
    }

    QString result = text;
    while (!stack.isEmpty()) {
        QChar op = stack.pop();
        if (openerMap.contains(op)) {
            result.append(openerMap[op].closer);
        }
    }

    return result;
}

} // namespace delimiter_tool