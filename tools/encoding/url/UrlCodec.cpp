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

int hexCharToInt(QChar c) {
    if (c >= '0' && c <= '9') return c.unicode() - '0';
    if (c >= 'a' && c <= 'f') return c.unicode() - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c.unicode() - 'A' + 10;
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

QByteArray UrlCodec::extractPercentBytes(const QString& input) {
    QByteArray bytes;
    bytes.reserve(input.size());

    int i = 0;
    while (i < input.size()) {
        if (input[i] == '%' && i + 2 < input.size()) {
            int h1 = hexCharToInt(input[i + 1]);
            int h2 = hexCharToInt(input[i + 2]);
            if (h1 >= 0 && h2 >= 0) {
                bytes.append(static_cast<char>((h1 << 4) | h2));
                i += 3;
                continue;
            }
        }
        if (input[i] == '+') {
            bytes.append(' ');
            ++i;
            continue;
        }

        // Standard latin1 or utf8 fallback byte
        const QChar c = input[i];
        if (c.unicode() < 128) {
            bytes.append(static_cast<char>(c.unicode()));
        } else {
            bytes.append(QString(c).toUtf8());
        }
        ++i;
    }

    return bytes;
}

QString UrlCodec::decodeWithCharset(const QString& input, const QString& charsetName) {
    const QByteArray rawBytes = extractPercentBytes(input);
    if (rawBytes.isEmpty()) return QString();

    if (charsetName.compare("UTF-8", Qt::CaseInsensitive) == 0) {
        return QString::fromUtf8(rawBytes);
    }

#ifdef _WIN32
    int cp = 0;
    if (charsetName.startsWith("GB", Qt::CaseInsensitive)) {
        cp = 936; // GBK / GB2312
    } else if (charsetName.compare("Big5", Qt::CaseInsensitive) == 0) {
        cp = 950;
    } else if (charsetName.startsWith("Shift", Qt::CaseInsensitive) || charsetName.compare("SJIS", Qt::CaseInsensitive) == 0) {
        cp = 932;
    } else if (charsetName.startsWith("EUC-KR", Qt::CaseInsensitive)) {
        cp = 949;
    }

    if (cp != 0) {
        int len = MultiByteToWideChar(cp, 0, rawBytes.constData(), rawBytes.size(), nullptr, 0);
        if (len > 0) {
            QString result(len, Qt::Uninitialized);
            MultiByteToWideChar(cp, 0, rawBytes.constData(), rawBytes.size(), reinterpret_cast<wchar_t*>(result.data()), len);
            return result;
        }
    }
#endif

    const auto encoding = QStringConverter::encodingForName(charsetName.toUtf8());
    if (encoding.has_value()) {
        QStringDecoder decoder(encoding.value());
        return decoder(rawBytes);
    }

    return QString::fromUtf8(rawBytes);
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
    QUrl url = QUrl::fromUserInput(input);
    if (!url.isValid() || url.scheme().isEmpty()) {
        url = QUrl(input);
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
