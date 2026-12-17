#pragma once

#include "UrlTypes.h"
#include <QString>
#include <QByteArray>
#include <vector>

namespace urlcodec {

class UrlCodec {
public:
    // Standard URL percent encoding
    static QString encode(const QString& input, bool componentOnly = true);

    // Standard single-pass URL percent decoding (UTF-8)
    static QString decode(const QString& input);

    // Recursively unescape double or nested percent encoding (e.g. %2520 -> %20 -> space)
    static QString recursiveDecode(const QString& input,
                                  int maxDepth = 10,
                                  int* actualDepth = nullptr,
                                  std::vector<QString>* steps = nullptr);

    // Extract percent-encoded bytes (\x.. from %..) and decode with specified charset (UTF-8, GBK, Big5, Shift-JIS)
    static QString decodeWithCharset(const QString& input, const QString& charsetName, bool plusAsSpace = false);

    // Extract raw bytes by replacing each %XX with byte XX, and converting raw characters to their byte values
    static QByteArray extractPercentBytes(const QString& input, bool plusAsSpace = true);

    // Comprehensive URL analysis: breakdown, unescape, parameter table, charset recovery
    static UrlAnalysisResult analyze(const QString& input);
};

} // namespace urlcodec
