#pragma once
#include <QString>

namespace case_converter {

enum class CaseMode {
    Uppercase,      // 全部大写: HELLO WORLD
    Lowercase,      // 全部小写: hello world
    ToggleCase,     // 对应反转: hELLO wORLD
    TitleCase,      // 词首大写: Hello World
    SentenceCase,   // 句首大写: Hello world. This is a sentence.
    CamelCase,      // 小驼峰:   helloWorld
    PascalCase,     // 大驼峰:   HelloWorld
    SnakeCase,      // 下划线:   hello_world
    KebabCase,      // 中划线:   hello-world
    ConstantCase,   // 常量大写: HELLO_WORLD
    DotCase         // 点号命名: hello.world
};

struct CaseStats {
    int charCount = 0;
    int charWithoutSpaces = 0;
    int wordCount = 0;
    int uppercaseCount = 0;
    int lowercaseCount = 0;
    int digitCount = 0;
    int lineCount = 0;
};

} // namespace case_converter
