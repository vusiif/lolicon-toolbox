#pragma once
#include <QString>
#include <QStringList>
#include <QList>

namespace regex_tool {

struct RegexMatch {
    int index = 0;
    int start = 0;
    int length = 0;
    QString value;
    QStringList groups;
};

struct RegexResult {
    bool isValid = true;
    QString errorString;
    int errorOffset = -1;
    QList<RegexMatch> matches;
    QString replacedText;
    int matchCount = 0;
};

enum class BlockType {
    Digits,         // \d 数字 (0-9)
    Letters,        // [a-zA-Z] 英文字母
    Chinese,        // [\u4e00-\u9fa5] 中文字符
    AnyChar,        // . 任意字符
    Whitespace,     // \s 空白字符
    WordChar,       // \w 字母/数字/下划线
    CustomText      // 用户自定义文本
};

enum class QuantifierType {
    Once,           // 出现 1 次
    OneOrMore,      // 至少 1 次 (+)
    ZeroOrMore,     // 0 次或多次 (*)
    Optional,       // 可选 (0 或 1 次 ?)
    ExactCount,     // 正好 N 次 {n}
    RangeCount      // N 到 M 次 {n,m}
};

struct RegexBlock {
    BlockType type = BlockType::Digits;
    QString customText;
    QuantifierType quantifier = QuantifierType::Once;
    int minCount = 1;
    int maxCount = 1;
    bool isGroup = false;
};

struct RegexExplanationItem {
    QString token;
    QString explanation;
};

struct RegexTemplate {
    QString name;
    QString category;
    QString pattern;
    QString description;
    QString example;
};

} // namespace regex_tool
