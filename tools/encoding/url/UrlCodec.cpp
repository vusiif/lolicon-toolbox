#include "UrlCodec.h"

#include <QUrl>
#include <QUrlQuery>
#include <QStringDecoder>
#include <QRegularExpression>
#include <algorithm>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace urlcodec {

namespace {

int hexCharToInt(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

} // namespace

QString UrlCodec::encode(const QString& input, bool componentOnly) {
    if (componentOnly) {
        return QString::fromUtf8(QUrl::toPercentEncoding(input));
    }
    return QString::fromUtf8(QUrl(input).toEncoded());
}

QString UrlCodec::decode(const QString& input) {
    return QUrl::fromPercentEncoding(input.toUtf8());
}

QString UrlCodec::recursiveDecode(const QString& input,
                                  int maxDepth,
                                  int* actualDepth,
                                  std::vector<QString>* steps) {
    QString current = input;
    int depth = 0;

    if (steps) {
        steps->push_back(current);
    }

    while (depth < maxDepth) {
        // Check if there is any %XX pattern
        static const QRegularExpression pctRegex(QStringLiteral("%[0-9a-fA-F]{2}"));
        if (!pctRegex.match(current).hasMatch()) {
            break;
        }

        const QString next = QUrl::fromPercentEncoding(current.toUtf8());
        if (next == current) {
            break;
        }

        current = next;
        ++depth;
        if (steps) {
            steps->push_back(current);
        }
    }

    if (actualDepth) {
        *actualDepth = depth;
    }
    return current;
}

QByteArray UrlCodec::extractPercentBytes(const QString& input, bool plusAsSpace) {
    const QByteArray utf8 = input.toUtf8();
    QByteArray bytes;
    bytes.reserve(utf8.size());

    qsizetype i = 0;
    while (i < utf8.size()) {
        if (utf8[i] == '%' && i + 2 < utf8.size()) {
            int h1 = hexCharToInt(utf8[i + 1]);
            int h2 = hexCharToInt(utf8[i + 2]);
            if (h1 >= 0 && h2 >= 0) {
                bytes.append(static_cast<char>((h1 << 4) | h2));
                i += 3;
                continue;
            }
        }
        bytes.append((plusAsSpace && utf8[i] == '+') ? ' ' : utf8[i]);
        ++i;
    }

    return bytes;
}

QString UrlCodec::decodeWithCharset(const QString& input, const QString& charsetName, bool plusAsSpace) {
    const QByteArray rawBytes = extractPercentBytes(input, plusAsSpace);
    if (rawBytes.isEmpty()) return QString();

    if (charsetName.compare("UTF-8", Qt::CaseInsensitive) == 0) {
        QStringDecoder decoder(QStringDecoder::Utf8, QStringConverter::Flag::Stateless);
        const QString decoded = decoder(rawBytes);
        return decoder.hasError() ? QString() : decoded;
    }

#ifdef _WIN32
    int cp = 0;
    if (charsetName.compare("GB18030", Qt::CaseInsensitive) == 0) {
        cp = 54936;
    } else if (charsetName.compare("GBK", Qt::CaseInsensitive) == 0 ||
               charsetName.compare("GB2312", Qt::CaseInsensitive) == 0) {
        cp = 936; // GBK / GB2312
    } else if (charsetName.compare("Big5", Qt::CaseInsensitive) == 0) {
        cp = 950;
    } else if (charsetName.startsWith("Shift", Qt::CaseInsensitive) || charsetName.compare("SJIS", Qt::CaseInsensitive) == 0) {
        cp = 932;
    } else if (charsetName.startsWith("EUC-KR", Qt::CaseInsensitive)) {
        cp = 949;
    }

    if (cp != 0) {
        const int len = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, rawBytes.constData(), rawBytes.size(), nullptr, 0);
        if (len > 0) {
            QString result(len, Qt::Uninitialized);
            if (MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, rawBytes.constData(), rawBytes.size(),
                                    reinterpret_cast<wchar_t*>(result.data()), len) == len) {
                return result;
            }
        }
    }
#endif

    QStringDecoder decoder(charsetName, QStringConverter::Flag::Stateless);
    if (!decoder.isValid()) return {};
    const QString decoded = decoder(rawBytes);
    return decoder.hasError() ? QString() : decoded;
}

UrlAnalysisResult UrlCodec::analyze(const QString& input) {
    UrlAnalysisResult res;
    res.originalInput = input;

    if (input.trimmed().isEmpty()) {
        return res;
    }

    // Step 1: Multi-level unescape
    int depth = 0;
    std::vector<QString> steps;
    res.decodedResult = recursiveDecode(input, 10, &depth, &steps);
    res.unescapeDepth = depth;
    res.unescapeSteps = steps;

    // Step 2: Encoded result
    res.encodedResult = encode(input, true);

    // Step 3: Charset candidates
    res.utf8Decoded = decodeWithCharset(input, "UTF-8");
    res.gbkDecoded = decodeWithCharset(input, "GB18030");
    res.big5Decoded = decodeWithCharset(input, "Big5");
    res.shiftJisDecoded = decodeWithCharset(input, "Shift-JIS");

    // Step 4: URL structure breakdown
    const QString trimmed = input.trimmed();
    static const QRegularExpression schemeRegex(QStringLiteral("^[a-zA-Z][a-zA-Z0-9+.-]*://"));
    static const QRegularExpression bareHostRegex(QStringLiteral("^(?:localhost|[a-zA-Z0-9-]+(?:\\.[a-zA-Z0-9-]+)+)(?::\\d+)?(?:[/?#].*)?$"));
    QUrl url;
    if (schemeRegex.match(trimmed).hasMatch()) {
        url = QUrl(trimmed);
    } else if (bareHostRegex.match(trimmed).hasMatch()) {
        url = QUrl::fromUserInput(trimmed);
    } else {
        url = QUrl(trimmed);
    }

    res.scheme = url.scheme();
    res.host = url.host();
    res.port = url.port();
    res.path = url.path();
    res.fragment = url.fragment();

    QUrlQuery query(url);
    const auto items = query.queryItems(QUrl::FullyDecoded);
    res.queryParams.reserve(items.size());
    for (const auto& item : items) {
        res.queryParams.push_back({item.first, item.second});
    }

    res.success = true;
    return res;
}

} // namespace urlcodec
