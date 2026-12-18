#pragma once
#include "TextStyleEngine.h"
#include <QStringView>

namespace textstyle {

inline qsizetype utf8ByteLength(const QStringView chunk) {
    qsizetype bytes = 0;
    for (qsizetype i = 0; i < chunk.size(); ++i) {
        const char16_t u = chunk[i].unicode();
        if (u < 0x80) {
            bytes += 1;
        } else if (u < 0x800) {
            bytes += 2;
        } else if (QChar::isHighSurrogate(u) && i + 1 < chunk.size() && chunk[i + 1].isLowSurrogate()) {
            bytes += 4;
            ++i;
        } else {
            bytes += 3;
        }
    }
    return bytes;
}

inline bool isBlankGrapheme(const QStringView grapheme) {
    for (qsizetype i = 0; i < grapheme.size(); ) {
        char32_t c = grapheme[i].unicode();
        if (QChar::isHighSurrogate(c) && i + 1 < grapheme.size() && grapheme[i + 1].isLowSurrogate()) {
            c = QChar::surrogateToUcs4(grapheme[i], grapheme[i + 1]);
            i += 2;
        } else {
            ++i;
        }
        if (!white(c)) return false;
    }
    return true;
}

} // namespace textstyle
