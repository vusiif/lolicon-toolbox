#include "theme/ThemePackage.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QRegularExpression>
#include <QSet>
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <zlib.h>

#include "util/CoreUtils.h"

namespace theme {
namespace {

constexpr std::uint32_t kSigLocalFileHeader = 0x04034b50u;
constexpr std::uint32_t kSigCentralDirHeader = 0x02014b50u;
constexpr std::uint32_t kSigEndOfCentralDir = 0x06054b50u;
constexpr std::uint16_t kFlagEncrypted = 0x0001u;
constexpr std::uint16_t kFlagUtf8 = 0x0800u;
constexpr std::uint16_t kMethodStore = 0u;
constexpr std::uint16_t kMethodDeflate = 8u;
constexpr std::uint32_t kUnixFileTypeMask = 0xF000u;
constexpr std::uint32_t kUnixSymlinkType = 0xA000u;
constexpr std::uint32_t kNtfsReparsePointAttr = 0x0400u;
constexpr int kMaxPackagePathLength = 240;
constexpr std::uint32_t kMaxImageDimension = 4096u;
constexpr std::uint64_t kMaxImagePixels = 4096ULL * 4096ULL;

std::uint16_t readBe16(const unsigned char* p) {
    return static_cast<std::uint16_t>((static_cast<std::uint16_t>(p[0]) << 8) | p[1]);
}

std::uint32_t readBe32(const unsigned char* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24) |
           (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) |
           static_cast<std::uint32_t>(p[3]);
}

bool isValidUtf8(const QByteArray& bytes) {
    const auto* s = reinterpret_cast<const unsigned char*>(bytes.constData());
    const qsizetype n = bytes.size();
    qsizetype i = 0;
    while (i < n) {
        const unsigned char c0 = s[i];
        if (c0 < 0x80u) {
            ++i;
            continue;
        }
        if ((c0 & 0xE0u) == 0xC0u) {
            if (i + 1 >= n || (s[i + 1] & 0xC0u) != 0x80u) return false;
            const std::uint32_t cp = ((c0 & 0x1Fu) << 6) | (s[i + 1] & 0x3Fu);
            if (cp < 0x80u) return false; // overlong
            i += 2;
            continue;
        }
        if ((c0 & 0xF0u) == 0xE0u) {
            if (i + 2 >= n || (s[i + 1] & 0xC0u) != 0x80u || (s[i + 2] & 0xC0u) != 0x80u) return false;
            const std::uint32_t cp = ((c0 & 0x0Fu) << 12) | ((s[i + 1] & 0x3Fu) << 6) | (s[i + 2] & 0x3Fu);
            if (cp < 0x800u || (cp >= 0xD800u && cp <= 0xDFFFu)) return false; // overlong or surrogate
            i += 3;
            continue;
        }
        if ((c0 & 0xF8u) == 0xF0u) {
            if (i + 3 >= n || (s[i + 1] & 0xC0u) != 0x80u ||
                (s[i + 2] & 0xC0u) != 0x80u || (s[i + 3] & 0xC0u) != 0x80u) {
                return false;
            }
            const std::uint32_t cp = ((c0 & 0x07u) << 18) | ((s[i + 1] & 0x3Fu) << 12) |
                                     ((s[i + 2] & 0x3Fu) << 6) | (s[i + 3] & 0x3Fu);
            if (cp < 0x10000u || cp > 0x10FFFFu) return false; // overlong or out of range
            i += 4;
            continue;
        }
        return false;
    }
    return true;
}

bool isWindowsReservedDeviceName(const QString& segment) {
    const int dotIdx = segment.indexOf(u'.');
    const QString stem = (dotIdx >= 0 ? segment.left(dotIdx) : segment).toUpper();
    if (stem == QLatin1String("CON") || stem == QLatin1String("PRN") ||
        stem == QLatin1String("AUX") || stem == QLatin1String("NUL")) {
        return true;
    }
    if (stem.size() == 4 &&
        (stem.startsWith(QLatin1String("COM")) || stem.startsWith(QLatin1String("LPT")))) {
        const QChar d = stem.at(3);
        return d >= u'1' && d <= u'9';
    }
    return false;
}

bool isValidImageDimensions(std::uint32_t width, std::uint32_t height, const QString& path, QString* error) {
    if (width == 0 || height == 0 || width > kMaxImageDimension || height > kMaxImageDimension ||
        static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height) > kMaxImagePixels) {
        if (error) {
            *error = QStringLiteral("Image '%1' has invalid or excessive dimensions (%2x%3).")
                         .arg(path)
                         .arg(width)
                         .arg(height);
        }
        return false;
    }
    return true;
}

std::uint16_t readU16(const unsigned char* p);
std::uint32_t readU32(const unsigned char* p);

bool validateImageHeader(const QString& path, const QByteArray& bytes, QString* error) {
    const QString lower = path.toLower();
    const auto* raw = reinterpret_cast<const unsigned char*>(bytes.constData());
    if (lower.endsWith(QLatin1String(".png"))) {
        static constexpr unsigned char kPngSig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};
        if (bytes.size() < 24 || std::memcmp(raw, kPngSig, 8) != 0) {
            if (error) *error = QStringLiteral("Invalid or truncated PNG header in '%1'.").arg(path);
            return false;
        }
        if (readBe32(raw + 8) != 13u || std::memcmp(raw + 12, "IHDR", 4) != 0) {
            if (error) *error = QStringLiteral("PNG '%1' is missing a valid IHDR chunk.").arg(path);
            return false;
        }
        const std::uint32_t width = readBe32(raw + 16);
        const std::uint32_t height = readBe32(raw + 20);
        return isValidImageDimensions(width, height, path, error);
    }
    if (lower.endsWith(QLatin1String(".webp"))) {
        if (bytes.size() < 25 || std::memcmp(raw, "RIFF", 4) != 0 || std::memcmp(raw + 8, "WEBP", 4) != 0) {
            if (error) *error = QStringLiteral("Invalid or truncated WebP header in '%1'.").arg(path);
            return false;
        }
        if (std::memcmp(raw + 12, "VP8X", 4) == 0) {
            if (bytes.size() < 30) {
                if (error) *error = QStringLiteral("Truncated WebP VP8X header in '%1'.").arg(path);
                return false;
            }
            const std::uint32_t width = 1u + (static_cast<std::uint32_t>(raw[24]) |
                                              (static_cast<std::uint32_t>(raw[25]) << 8) |
                                              (static_cast<std::uint32_t>(raw[26]) << 16));
            const std::uint32_t height = 1u + (static_cast<std::uint32_t>(raw[27]) |
                                               (static_cast<std::uint32_t>(raw[28]) << 8) |
                                               (static_cast<std::uint32_t>(raw[29]) << 16));
            return isValidImageDimensions(width, height, path, error);
        }
        if (std::memcmp(raw + 12, "VP8L", 4) == 0) {
            if (bytes.size() < 25 || raw[20] != 0x2Fu) {
                if (error) *error = QStringLiteral("Invalid WebP VP8L header in '%1'.").arg(path);
                return false;
            }
            const std::uint32_t bits = readU32(raw + 21);
            const std::uint32_t width = (bits & 0x3FFFu) + 1u;
            const std::uint32_t height = ((bits >> 14) & 0x3FFFu) + 1u;
            return isValidImageDimensions(width, height, path, error);
        }
        if (std::memcmp(raw + 12, "VP8 ", 4) == 0) {
            if (bytes.size() < 30 || raw[23] != 0x9Du || raw[24] != 0x01u || raw[25] != 0x2Au) {
                if (error) *error = QStringLiteral("Invalid WebP VP8 header in '%1'.").arg(path);
                return false;
            }
            const std::uint32_t width = static_cast<std::uint32_t>(readU16(raw + 26) & 0x3FFFu);
            const std::uint32_t height = static_cast<std::uint32_t>(readU16(raw + 28) & 0x3FFFu);
            return isValidImageDimensions(width, height, path, error);
        }
        if (error) *error = QStringLiteral("Unsupported WebP chunk format in '%1'.").arg(path);
        return false;
    }
    return true;
}

QByteArray deflateRawBounded(const QByteArray& input) {
    z_stream strm{};
    if (deflateInit2(&strm, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    strm.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
    strm.avail_in = static_cast<uInt>(input.size());
    QByteArray out(static_cast<qsizetype>(deflateBound(&strm, static_cast<uLong>(input.size()))), '\0');
    strm.next_out = reinterpret_cast<Bytef*>(out.data());
    strm.avail_out = static_cast<uInt>(out.size());
    const int status = deflate(&strm, Z_FINISH);
    out.resize(static_cast<qsizetype>(strm.total_out));
    deflateEnd(&strm);
    return (status == Z_STREAM_END) ? out : QByteArray{};
}

std::uint16_t readU16(const unsigned char* p) {
    return static_cast<std::uint16_t>(p[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(p[1]) << 8);
}

std::uint32_t readU32(const unsigned char* p) {
    return static_cast<std::uint32_t>(p[0]) |
           (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) |
           (static_cast<std::uint32_t>(p[3]) << 24);
}

void appendU16(QByteArray& out, std::uint16_t v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
}

void appendU32(QByteArray& out, std::uint32_t v) {
    out.append(static_cast<char>(v & 0xFFu));
    out.append(static_cast<char>((v >> 8) & 0xFFu));
    out.append(static_cast<char>((v >> 16) & 0xFFu));
    out.append(static_cast<char>((v >> 24) & 0xFFu));
}

std::uint32_t computeCrc32(const QByteArray& data) {
    uLong crc = crc32(0L, Z_NULL, 0);
    qsizetype offset = 0;
    while (offset < data.size()) {
        const qsizetype remaining = data.size() - offset;
        const uInt chunk = static_cast<uInt>(std::min<qsizetype>(remaining, 1 << 20));
        crc = crc32(crc, reinterpret_cast<const Bytef*>(data.constData() + offset), chunk);
        offset += chunk;
    }
    return static_cast<std::uint32_t>(crc);
}

bool hasWhitelistedExtension(const QString& path) {
    const QString lower = path.toLower();
    return lower.endsWith(QLatin1String(".json")) ||
           lower.endsWith(QLatin1String(".qss")) ||
           lower.endsWith(QLatin1String(".png")) ||
           lower.endsWith(QLatin1String(".webp"));
}

bool inflateBounded(const QByteArray& archive, qsizetype dataOffset, std::uint32_t compressedSize,
                    std::uint32_t expectedUncompressedSize, qint64 maxBytes,
                    QByteArray& out, QString* error) {
    if (expectedUncompressedSize > maxBytes) {
        if (error) {
            *error = QStringLiteral("Entry exceeds maximum uncompressed size limit.");
        }
        return false;
    }

    z_stream strm{};
    strm.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(archive.constData() + dataOffset));
    strm.avail_in = static_cast<uInt>(compressedSize);

    if (inflateInit2(&strm, -MAX_WBITS) != Z_OK) {
        if (error) {
            *error = QStringLiteral("Failed to initialize zlib inflater.");
        }
        return false;
    }

    struct StreamGuard {
        z_stream* s;
        ~StreamGuard() { inflateEnd(s); }
    } guard{&strm};

    out.clear();
    out.reserve(static_cast<qsizetype>(std::min<qint64>(expectedUncompressedSize, 65536)));

    std::array<char, 16384> buf{};
    int status = Z_OK;
    while (status == Z_OK) {
        strm.next_out = reinterpret_cast<Bytef*>(buf.data());
        strm.avail_out = static_cast<uInt>(buf.size());
        status = inflate(&strm, Z_NO_FLUSH);
        const qsizetype produced = static_cast<qsizetype>(buf.size() - strm.avail_out);
        if (produced > 0) {
            if (static_cast<qint64>(out.size()) + produced > maxBytes ||
                static_cast<qint64>(out.size()) + produced > expectedUncompressedSize) {
                if (error) {
                    *error = QStringLiteral("Compressed stream expands past declared size limit.");
                }
                return false;
            }
            out.append(buf.data(), produced);
        }
        if (status != Z_OK && status != Z_STREAM_END) {
            if (error) {
                *error = QStringLiteral("Corrupt deflate stream (zlib error %1).").arg(status);
            }
            return false;
        }
    }

    if (status != Z_STREAM_END || static_cast<std::uint32_t>(out.size()) != expectedUncompressedSize) {
        if (error) {
            *error = QStringLiteral("Inflated size does not match declared entry size.");
        }
        return false;
    }
    return true;
}

QString stripCssComments(const QString& qss, bool* unclosed = nullptr) {
    QString out;
    out.reserve(qss.size());
    const qsizetype n = qss.size();
    qsizetype i = 0;
    while (i < n) {
        if (i + 1 < n && qss.at(i) == u'/' && qss.at(i + 1) == u'*') {
            i += 2;
            bool closed = false;
            while (i + 1 < n) {
                if (qss.at(i) == u'*' && qss.at(i + 1) == u'/') {
                    i += 2;
                    closed = true;
                    break;
                }
                ++i;
            }
            if (!closed) {
                if (unclosed) {
                    *unclosed = true;
                }
                break;
            }
            continue;
        }
        out.append(qss.at(i));
        ++i;
    }
    return out;
}

bool isUnsafeUrlTarget(const QString& rawInner) {
    QString inner = rawInner.trimmed();
    if ((inner.startsWith(u'"') && inner.endsWith(u'"') && inner.size() >= 2) ||
        (inner.startsWith(u'\'') && inner.endsWith(u'\'') && inner.size() >= 2)) {
        inner = inner.mid(1, inner.size() - 2).trimmed();
    }
    if (inner.isEmpty()) {
        return false;
    }
    // Only embedded Qt resource URLs (":/...") are permitted in untrusted QSS.
    if (!inner.startsWith(QLatin1String(":/"))) {
        return true;
    }
    if (inner.contains(u'\\') || inner.contains(QLatin1String("//"))) {
        return true;
    }
    for (const QChar ch : inner) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F) {
            return true;
        }
    }
    const QString check = inner.mid(2);
    if (check.split(u'/').contains(QLatin1String(".."))) {
        return true;
    }
    return false;
}

bool containsUnsafeQssPattern(const QString& text, QString* reason) {
    if (text.contains(u'\\')) {
        if (reason) *reason = QStringLiteral("Backslash escapes and UNC paths are forbidden in QSS.");
        return true;
    }

    static const QRegularExpression kAtImport(
        QStringLiteral("@\\s*import\\b"), QRegularExpression::CaseInsensitiveOption);
    if (kAtImport.match(text).hasMatch()) {
        if (reason) *reason = QStringLiteral("QSS '@import' rules are forbidden.");
        return true;
    }

    static const QRegularExpression kPasswordMask(
        QStringLiteral("\\blineedit-password-character\\b"), QRegularExpression::CaseInsensitiveOption);
    if (kPasswordMask.match(text).hasMatch()) {
        if (reason) *reason = QStringLiteral("QSS 'lineedit-password-character' override is forbidden.");
        return true;
    }

    static const QRegularExpression kExternalScheme(
        QStringLiteral("(?:https?|ftp|file)\\s*://|\\bdata\\s*:"),
        QRegularExpression::CaseInsensitiveOption);
    if (kExternalScheme.match(text).hasMatch()) {
        if (reason) *reason = QStringLiteral("External or data URI schemes are forbidden in QSS.");
        return true;
    }

    static const QRegularExpression kUrlCall(
        QStringLiteral("\\burl\\s*\\(([^)]*)\\)"),
        QRegularExpression::CaseInsensitiveOption);
    auto it = kUrlCall.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        if (isUnsafeUrlTarget(m.captured(1))) {
            if (reason) *reason = QStringLiteral("Unsafe url(...) target in QSS.");
            return true;
        }
    }

    return false;
}

bool validateManifestBytes(const QByteArray& manifestBytes, ThemeManifest& outManifest, QString* error) {
    if (manifestBytes.size() > ThemePackage::MaxManifestBytes) {
        if (error) *error = QStringLiteral("'theme.json' exceeds maximum allowed size.");
        return false;
    }
    if (!isValidUtf8(manifestBytes)) {
        if (error) *error = QStringLiteral("'theme.json' contains invalid UTF-8.");
        return false;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(manifestBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Invalid 'theme.json': %1").arg(parseError.errorString());
        return false;
    }
    QString manifestError;
    const auto parsed = ThemeManifest::fromJson(doc.object(), &manifestError);
    if (!parsed.has_value()) {
        if (error) *error = manifestError;
        return false;
    }
    outManifest = *parsed;
    return true;
}

bool finalizePackageResult(ThemePackage::PackageResult& result, bool manifestAlreadyParsed = false) {
    if (!result.files.contains(QStringLiteral("theme.json"))) {
        result.error = QStringLiteral("Package is missing required 'theme.json'.");
        return false;
    }

    if (!manifestAlreadyParsed) {
        const QByteArray manifestBytes = result.files.value(QStringLiteral("theme.json"));
        if (!validateManifestBytes(manifestBytes, result.manifest, &result.error)) {
            return false;
        }
    }

    if (result.files.contains(QStringLiteral("override.qss"))) {
        const QByteArray qssBytes = result.files.value(QStringLiteral("override.qss"));
        if (qssBytes.size() > ThemePackage::MaxQssBytes) {
            result.error = QStringLiteral("'override.qss' exceeds maximum allowed size.");
            return false;
        }
        if (!isValidUtf8(qssBytes)) {
            result.error = QStringLiteral("'override.qss' contains invalid UTF-8.");
            return false;
        }
        const QString qss = QString::fromUtf8(qssBytes);
        QString qssError;
        if (!ThemePackage::validateSafeQss(qss, &qssError)) {
            result.error = qssError;
            return false;
        }
        result.manifest.overrideQss = qss;
    } else if (!result.manifest.overrideQss.isEmpty()) {
        QString qssError;
        if (!ThemePackage::validateSafeQss(result.manifest.overrideQss, &qssError)) {
            result.error = qssError;
            return false;
        }
    }

    for (auto it = result.files.cbegin(); it != result.files.cend(); ++it) {
        if (!validateImageHeader(it.key(), it.value(), &result.error)) {
            return false;
        }
    }

    result.ok = true;
    return true;
}

} // namespace

bool ThemePackage::isSafePackagePath(const QString& entryPath, QString* error) {
    if (entryPath.isEmpty()) {
        if (error) *error = QStringLiteral("Package entry path is empty.");
        return false;
    }
    if (entryPath.size() > kMaxPackagePathLength) {
        if (error) *error = QStringLiteral("Package entry path exceeds maximum allowed length.");
        return false;
    }
    if (entryPath.contains(u'\0')) {
        if (error) *error = QStringLiteral("Package entry path contains NUL byte.");
        return false;
    }
    for (const QChar ch : entryPath) {
        if (ch.unicode() < 0x20 || ch.unicode() == 0x7F) {
            if (error) *error = QStringLiteral("Package entry path contains control character.");
            return false;
        }
    }
    if (entryPath.contains(u'\\') || entryPath.contains(u':') || entryPath.startsWith(u'/') ||
        entryPath.endsWith(u'/')) {
        if (error) *error = QStringLiteral("Unsafe package entry path '%1'.").arg(entryPath);
        return false;
    }

    const QStringList parts = entryPath.split(u'/');
    for (const QString& part : parts) {
        if (part.isEmpty() || part == QLatin1String(".") || part == QLatin1String("..")) {
            if (error) *error = QStringLiteral("Path traversal rejected for '%1'.").arg(entryPath);
            return false;
        }
        if (part.endsWith(u'.') || part.endsWith(u' ')) {
            if (error) *error = QStringLiteral("Trailing dot or space rejected for '%1'.").arg(entryPath);
            return false;
        }
        if (isWindowsReservedDeviceName(part)) {
            if (error) *error = QStringLiteral("Reserved device name rejected in '%1'.").arg(entryPath);
            return false;
        }
    }

    if (!hasWhitelistedExtension(entryPath)) {
        if (error) *error = QStringLiteral("Disallowed file extension in '%1'.").arg(entryPath);
        return false;
    }
    return true;
}

bool ThemePackage::validateSafeQss(const QString& qss, QString* error) {
    if (qss.size() > MaxQssBytes || qss.toUtf8().size() > MaxQssBytes) {
        if (error) *error = QStringLiteral("QSS exceeds maximum allowed size.");
        return false;
    }
    if (qss.contains(u'\0')) {
        if (error) *error = QStringLiteral("QSS contains NUL byte.");
        return false;
    }

    bool unclosed = false;
    const QString stripped = stripCssComments(qss, &unclosed);
    if (unclosed) {
        if (error) *error = QStringLiteral("QSS contains unclosed comment.");
        return false;
    }

    if (containsUnsafeQssPattern(stripped, error)) {
        return false;
    }
    return true;
}

QString ThemePackage::resolveQssTokens(const QString& qss,
                                       const ThemePalette& palette,
                                       const ThemeMetrics& metrics) {
    QString out = qss;
    const auto tokens = palette.tokenMap();
    for (auto it = tokens.cbegin(); it != tokens.cend(); ++it) {
        out.replace(QStringLiteral("{{%1}}").arg(it.key()), it.value());
    }
    out.replace(QStringLiteral("{{radius_sm}}"), QString::number(metrics.radiusSm));
    out.replace(QStringLiteral("{{radius_md}}"), QString::number(metrics.radiusMd));
    out.replace(QStringLiteral("{{radius_lg}}"), QString::number(metrics.radiusLg));
    out.replace(QStringLiteral("{{border_width}}"), QString::number(metrics.borderWidth));

    // Defense-in-depth: strip any unsafe url(...) target before applying.
    static const QRegularExpression kUrlCall(
        QStringLiteral("\\burl\\s*\\(([^)]*)\\)"),
        QRegularExpression::CaseInsensitiveOption);
    QString sanitized;
    sanitized.reserve(out.size());
    qsizetype lastPos = 0;
    auto it = kUrlCall.globalMatch(out);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        sanitized.append(out.mid(lastPos, m.capturedStart() - lastPos));
        if (isUnsafeUrlTarget(m.captured(1))) {
            sanitized.append(QLatin1String("none"));
        } else {
            sanitized.append(m.captured(0));
        }
        lastPos = m.capturedEnd();
    }
    sanitized.append(out.mid(lastPos));
    return sanitized;
}

ThemePackage::PackageResult ThemePackage::inspectPackage(const QString& archivePath) {
    PackageResult result;
    const QFileInfo info(archivePath);
    if (!info.exists() || !info.isFile() || info.isSymLink()) {
        result.error = QStringLiteral("Theme package file does not exist or is not a regular file.");
        return result;
    }
    if (info.size() <= 0 || info.size() > MaxArchiveBytes) {
        result.error = QStringLiteral("Theme package archive exceeds size limit.");
        return result;
    }

    QFile file(archivePath);
    if (!file.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Failed to open theme package: %1").arg(file.errorString());
        return result;
    }
    const QByteArray archive = file.read(MaxArchiveBytes + 1);
    file.close();
    if (archive.size() < 22 || archive.size() > MaxArchiveBytes) {
        result.error = QStringLiteral("Invalid or oversized theme package archive.");
        return result;
    }

    const auto* raw = reinterpret_cast<const unsigned char*>(archive.constData());
    const qsizetype archiveSize = archive.size();

    // Locate End of Central Directory (EOCD) record.
    qsizetype eocdOffset = -1;
    const qsizetype maxCommentSearch = std::min<qsizetype>(archiveSize - 22, 65535);
    for (qsizetype back = 0; back <= maxCommentSearch; ++back) {
        const qsizetype pos = archiveSize - 22 - back;
        if (readU32(raw + pos) == kSigEndOfCentralDir) {
            const std::uint16_t commentLen = readU16(raw + pos + 20);
            if (pos + 22 + commentLen == archiveSize) {
                eocdOffset = pos;
                break;
            }
        }
    }
    if (eocdOffset < 0) {
        result.error = QStringLiteral("Missing or corrupt ZIP end-of-central-directory record.");
        return result;
    }

    const std::uint16_t diskNo = readU16(raw + eocdOffset + 4);
    const std::uint16_t cdDiskNo = readU16(raw + eocdOffset + 6);
    const std::uint16_t entriesOnDisk = readU16(raw + eocdOffset + 8);
    const std::uint16_t totalEntries = readU16(raw + eocdOffset + 10);
    const std::uint32_t cdSize = readU32(raw + eocdOffset + 12);
    const std::uint32_t cdOffset = readU32(raw + eocdOffset + 16);

    if (diskNo != 0 || cdDiskNo != 0 || entriesOnDisk != totalEntries) {
        result.error = QStringLiteral("Multi-disk ZIP archives are not supported.");
        return result;
    }
    if (totalEntries == 0 || totalEntries > MaxEntries) {
        result.error = QStringLiteral("Theme package entry count (%1) is out of bounds.").arg(totalEntries);
        return result;
    }
    if (static_cast<qint64>(cdOffset) + static_cast<qint64>(cdSize) > eocdOffset) {
        result.error = QStringLiteral("ZIP central directory extends past archive bounds.");
        return result;
    }

    qsizetype cdPos = static_cast<qsizetype>(cdOffset);
    const qsizetype cdEnd = cdPos + static_cast<qsizetype>(cdSize);
    qint64 declaredTotal = 0;
    qint64 actualTotal = 0;
    QSet<QString> seenLower;
    QList<QPair<qsizetype, qsizetype>> usedRanges;

    for (std::uint16_t i = 0; i < totalEntries; ++i) {
        if (cdPos + 46 > cdEnd || readU32(raw + cdPos) != kSigCentralDirHeader) {
            result.error = QStringLiteral("Corrupt ZIP central directory header.");
            return result;
        }
        const std::uint16_t versionMadeBy = readU16(raw + cdPos + 4);
        const std::uint16_t flags = readU16(raw + cdPos + 8);
        const std::uint16_t method = readU16(raw + cdPos + 10);
        const std::uint32_t crcExpected = readU32(raw + cdPos + 16);
        const std::uint32_t compressedSize = readU32(raw + cdPos + 20);
        const std::uint32_t uncompressedSize = readU32(raw + cdPos + 24);
        const std::uint16_t nameLen = readU16(raw + cdPos + 28);
        const std::uint16_t extraLen = readU16(raw + cdPos + 30);
        const std::uint16_t commentLen = readU16(raw + cdPos + 32);
        const std::uint32_t externalAttrs = readU32(raw + cdPos + 38);
        const std::uint32_t localHeaderOffset = readU32(raw + cdPos + 42);

        const qsizetype headerEnd = cdPos + 46 + nameLen + extraLen + commentLen;
        if (headerEnd > cdEnd) {
            result.error = QStringLiteral("ZIP central directory entry is truncated.");
            return result;
        }

        if ((flags & kFlagEncrypted) != 0) {
            result.error = QStringLiteral("Encrypted ZIP entries are not supported.");
            return result;
        }
        if (method != kMethodStore && method != kMethodDeflate) {
            result.error = QStringLiteral("Unsupported ZIP compression method (%1).").arg(method);
            return result;
        }
        const std::uint16_t hostOs = static_cast<std::uint16_t>(versionMadeBy >> 8);
        const bool isPosixOs = (hostOs == 3u || hostOs == 7u || hostOs == 19u);
        const bool hasUnixSymlink = (((externalAttrs >> 16) & kUnixFileTypeMask) == kUnixSymlinkType);
        const bool hasNtfsReparse = ((externalAttrs & kNtfsReparsePointAttr) != 0);
        if ((isPosixOs && hasUnixSymlink) || hasUnixSymlink || hasNtfsReparse) {
            result.error = QStringLiteral("Symbolic link or reparse point entries are forbidden in theme packages.");
            return result;
        }

        const QByteArray nameBytes = archive.mid(cdPos + 46, nameLen);
        if (nameBytes.contains('\0')) {
            result.error = QStringLiteral("ZIP entry name contains NUL byte.");
            return result;
        }
        if (!isValidUtf8(nameBytes)) {
            result.error = QStringLiteral("ZIP entry name contains invalid UTF-8.");
            return result;
        }
        const QString entryName = QString::fromUtf8(nameBytes);
        cdPos = headerEnd;

        QString pathError;
        if (!isSafePackagePath(entryName, &pathError)) {
            result.error = pathError;
            return result;
        }

        const QString lowerName = entryName.toLower();
        if (seenLower.contains(lowerName)) {
            result.error = QStringLiteral("Duplicate entry '%1' in theme package.").arg(entryName);
            return result;
        }
        seenLower.insert(lowerName);

        qint64 entryLimit = MaxUncompressedTotal - actualTotal;
        if (entryName == QLatin1String("theme.json")) {
            entryLimit = std::min<qint64>(entryLimit, MaxManifestBytes);
        } else if (lowerName.endsWith(QLatin1String(".qss"))) {
            entryLimit = std::min<qint64>(entryLimit, MaxQssBytes);
        }

        declaredTotal += static_cast<qint64>(uncompressedSize);
        if (declaredTotal > MaxUncompressedTotal || static_cast<qint64>(uncompressedSize) > entryLimit) {
            result.error = QStringLiteral("Theme package exceeds maximum uncompressed size limit.");
            return result;
        }

        if (static_cast<qint64>(localHeaderOffset) + 30 > static_cast<qint64>(cdOffset)) {
            result.error = QStringLiteral("Invalid local file header offset.");
            return result;
        }
        const qsizetype lhPos = static_cast<qsizetype>(localHeaderOffset);
        if (readU32(raw + lhPos) != kSigLocalFileHeader) {
            result.error = QStringLiteral("Corrupt ZIP local file header.");
            return result;
        }
        const std::uint16_t lhFlags = readU16(raw + lhPos + 6);
        const std::uint16_t lhMethod = readU16(raw + lhPos + 8);
        const std::uint32_t lhCrc = readU32(raw + lhPos + 14);
        const std::uint32_t lhCompressedSize = readU32(raw + lhPos + 18);
        const std::uint32_t lhUncompressedSize = readU32(raw + lhPos + 22);
        if ((lhFlags & kFlagEncrypted) != 0) {
            result.error = QStringLiteral("Encrypted ZIP local header is not supported.");
            return result;
        }
        const std::uint16_t lhNameLen = readU16(raw + lhPos + 26);
        const std::uint16_t lhExtraLen = readU16(raw + lhPos + 28);
        const qsizetype dataOffset = lhPos + 30 + lhNameLen + lhExtraLen;
        if (dataOffset > static_cast<qsizetype>(cdOffset) ||
            static_cast<qint64>(compressedSize) > static_cast<qint64>(cdOffset) - dataOffset) {
            result.error = QStringLiteral("ZIP entry payload extends past bounds.");
            return result;
        }
        const QByteArray lhNameBytes = archive.mid(lhPos + 30, lhNameLen);
        if (lhMethod != method || lhNameBytes != nameBytes || lhCrc != crcExpected ||
            lhCompressedSize != compressedSize || lhUncompressedSize != uncompressedSize) {
            result.error = QStringLiteral("ZIP local file header does not match central directory for '%1'.")
                               .arg(entryName);
            return result;
        }

        const qsizetype rangeStart = lhPos;
        const qsizetype rangeEnd = dataOffset + static_cast<qsizetype>(compressedSize);
        for (const auto& existing : usedRanges) {
            if (rangeStart < existing.second && existing.first < rangeEnd) {
                result.error = QStringLiteral("Overlapping ZIP entry ranges detected for '%1'.").arg(entryName);
                return result;
            }
        }
        usedRanges.append({rangeStart, rangeEnd});

        QByteArray content;
        if (method == kMethodStore) {
            if (compressedSize != uncompressedSize) {
                result.error = QStringLiteral("Stored ZIP entry has mismatched sizes.");
                return result;
            }
            content = archive.mid(dataOffset, static_cast<qsizetype>(compressedSize));
        } else {
            QString inflateError;
            if (!inflateBounded(archive, dataOffset, compressedSize, uncompressedSize,
                                entryLimit, content, &inflateError)) {
                result.error = inflateError;
                return result;
            }
        }

        const std::uint32_t crcActual = computeCrc32(content);
        if (crcActual != crcExpected) {
            result.error = QStringLiteral("CRC-32 mismatch for '%1'.").arg(entryName);
            return result;
        }

        actualTotal += content.size();
        if (actualTotal > MaxUncompressedTotal) {
            result.error = QStringLiteral("Theme package total uncompressed size exceeded.");
            return result;
        }

        result.files.insert(entryName, content);
    }

    finalizePackageResult(result);
    return result;
}

ThemePackage::PackageResult ThemePackage::inspectDirectory(const QString& dirPath) {
    PackageResult result;
    const QFileInfo dirInfo(dirPath);
    if (!dirInfo.exists() || !dirInfo.isDir() || dirInfo.isSymLink()) {
        result.error = QStringLiteral("Theme directory does not exist or is invalid.");
        return result;
    }

    const QString rootCanon = dirInfo.canonicalFilePath();
    const QString rootPrefix = rootCanon.endsWith(u'/') ? rootCanon : (rootCanon + u'/');
    const QDir rootDir(rootCanon);
    const QString manifestPath = rootDir.filePath(QStringLiteral("theme.json"));
    const QFileInfo manifestInfo(manifestPath);
    if (!manifestInfo.exists() || !manifestInfo.isFile() || manifestInfo.isSymLink()) {
        result.error = QStringLiteral("Theme directory is missing 'theme.json'.");
        return result;
    }
    const QString manifestCanon = manifestInfo.canonicalFilePath();
    if (manifestCanon.isEmpty() || !manifestCanon.startsWith(rootPrefix, Qt::CaseInsensitive)) {
        result.error = QStringLiteral("'theme.json' escapes theme directory.");
        return result;
    }
    if (manifestInfo.size() > MaxManifestBytes) {
        result.error = QStringLiteral("'theme.json' exceeds maximum allowed size.");
        return result;
    }

    // Parse and validate theme.json BEFORE reading any other assets.
    QFile mf(manifestPath);
    if (!mf.open(QIODevice::ReadOnly)) {
        result.error = QStringLiteral("Failed to read 'theme.json': %1").arg(mf.errorString());
        return result;
    }
    const QByteArray manifestBytes = mf.read(MaxManifestBytes + 1);
    mf.close();
    if (!validateManifestBytes(manifestBytes, result.manifest, &result.error)) {
        return result;
    }

    qint64 totalBytes = manifestBytes.size();
    int entryCount = 1;
    QSet<QString> seenLower{QStringLiteral("theme.json")};
    result.files.insert(QStringLiteral("theme.json"), manifestBytes);

    QDirIterator it(rootCanon, QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString filePath = it.next();
        const QFileInfo fInfo(filePath);
        if (fInfo.isSymLink()) {
            result.error = QStringLiteral("Symbolic links are forbidden in theme directories.");
            return result;
        }
        const QString fileCanon = fInfo.canonicalFilePath();
        if (fileCanon.isEmpty() || !fileCanon.startsWith(rootPrefix, Qt::CaseInsensitive)) {
            result.error = QStringLiteral("Theme asset escapes theme directory.");
            return result;
        }
        const QString relPath = rootDir.relativeFilePath(fileCanon);
        if (!hasWhitelistedExtension(relPath)) {
            continue;
        }
        if (relPath == QLatin1String("theme.json")) {
            continue;
        }
        QString pathError;
        if (!isSafePackagePath(relPath, &pathError)) {
            result.error = pathError;
            return result;
        }
        const QString lowerRel = relPath.toLower();
        if (seenLower.contains(lowerRel)) {
            result.error = QStringLiteral("Duplicate entry '%1' in theme directory.").arg(relPath);
            return result;
        }
        seenLower.insert(lowerRel);
        if (++entryCount > MaxEntries) {
            result.error = QStringLiteral("Theme directory exceeds maximum entry count.");
            return result;
        }
        qint64 limit = MaxUncompressedTotal - totalBytes;
        if (lowerRel.endsWith(QLatin1String(".qss"))) {
            limit = std::min<qint64>(limit, MaxQssBytes);
        }
        if (fInfo.size() > limit) {
            result.error = QStringLiteral("File '%1' exceeds size limit.").arg(relPath);
            return result;
        }

        QFile f(fileCanon);
        if (!f.open(QIODevice::ReadOnly)) {
            result.error = QStringLiteral("Failed to read '%1': %2").arg(relPath, f.errorString());
            return result;
        }
        const QByteArray bytes = f.read(limit + 1);
        f.close();
        if (bytes.size() > limit) {
            result.error = QStringLiteral("File '%1' exceeds size limit.").arg(relPath);
            return result;
        }
        totalBytes += bytes.size();
        result.files.insert(relPath, bytes);
    }

    if (finalizePackageResult(result, true)) {
        result.manifest.sourceDir = rootCanon;
    }
    return result;
}

bool ThemePackage::exportPackage(const ThemeManifest& manifest,
                                 const QString& destinationPath,
                                 QString* error,
                                 const QMap<QString, QByteArray>& extraAssets) {
    if (!ThemeManifest::isValidId(manifest.id)) {
        if (error) *error = QStringLiteral("Invalid theme id '%1'.").arg(manifest.id);
        return false;
    }

    QMap<QString, QByteArray> entries;
    const QByteArray manifestBytes = QJsonDocument(manifest.toJson()).toJson(QJsonDocument::Indented);
    if (manifestBytes.size() > MaxManifestBytes) {
        if (error) *error = QStringLiteral("Manifest JSON exceeds maximum allowed size.");
        return false;
    }
    entries.insert(QStringLiteral("theme.json"), manifestBytes);

    QSet<QString> seenLower;
    seenLower.insert(QStringLiteral("theme.json"));

    if (!manifest.overrideQss.isEmpty()) {
        if (!validateSafeQss(manifest.overrideQss, error)) {
            return false;
        }
        const QByteArray qssBytes = manifest.overrideQss.toUtf8();
        if (qssBytes.size() > MaxQssBytes) {
            if (error) *error = QStringLiteral("Override QSS exceeds maximum allowed size.");
            return false;
        }
        entries.insert(QStringLiteral("override.qss"), qssBytes);
        seenLower.insert(QStringLiteral("override.qss"));
    }

    for (auto it = extraAssets.cbegin(); it != extraAssets.cend(); ++it) {
        const QString& relPath = it.key();
        if (relPath == QLatin1String("theme.json") || relPath == QLatin1String("override.qss")) {
            continue;
        }
        if (!isSafePackagePath(relPath, error)) {
            return false;
        }
        const QString lowerRel = relPath.toLower();
        if (seenLower.contains(lowerRel)) {
            if (error) *error = QStringLiteral("Duplicate entry '%1' in theme package.").arg(relPath);
            return false;
        }
        seenLower.insert(lowerRel);
        if (lowerRel.endsWith(QLatin1String(".qss"))) {
            if (!isValidUtf8(it.value())) {
                if (error) *error = QStringLiteral("QSS asset '%1' contains invalid UTF-8.").arg(relPath);
                return false;
            }
            if (!validateSafeQss(QString::fromUtf8(it.value()), error)) {
                return false;
            }
        }
        if (!validateImageHeader(relPath, it.value(), error)) {
            return false;
        }
        entries.insert(relPath, it.value());
    }

    if (entries.size() > MaxEntries) {
        if (error) *error = QStringLiteral("Too many entries in theme package.");
        return false;
    }

    qint64 totalUncompressed = 0;
    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
        totalUncompressed += it.value().size();
        if (totalUncompressed > MaxUncompressedTotal) {
            if (error) *error = QStringLiteral("Theme package payload exceeds maximum allowed size.");
            return false;
        }
    }

    QByteArray zipData;
    QByteArray centralDir;
    struct EntryMeta {
        QByteArray nameUtf8;
        std::uint16_t method = kMethodStore;
        std::uint32_t crc = 0;
        std::uint32_t compressedSize = 0;
        std::uint32_t uncompressedSize = 0;
        std::uint32_t offset = 0;
    };
    QList<EntryMeta> metas;
    metas.reserve(entries.size());

    for (auto it = entries.cbegin(); it != entries.cend(); ++it) {
        const QByteArray nameUtf8 = it.key().toUtf8();
        const QByteArray& content = it.value();
        if (nameUtf8.size() > 0xFFFF) {
            if (error) *error = QStringLiteral("Entry path is too long for ZIP header.");
            return false;
        }
        const QByteArray deflated = content.isEmpty() ? QByteArray{} : deflateRawBounded(content);
        const bool useDeflate = !deflated.isEmpty() && deflated.size() < content.size();
        const QByteArray& payload = useDeflate ? deflated : content;

        EntryMeta meta;
        meta.nameUtf8 = nameUtf8;
        meta.method = useDeflate ? kMethodDeflate : kMethodStore;
        meta.crc = computeCrc32(content);
        meta.compressedSize = static_cast<std::uint32_t>(payload.size());
        meta.uncompressedSize = static_cast<std::uint32_t>(content.size());
        meta.offset = static_cast<std::uint32_t>(zipData.size());

        // Local file header (30 bytes + filename + payload).
        appendU32(zipData, kSigLocalFileHeader);
        appendU16(zipData, 20u);                 // version needed to extract
        appendU16(zipData, kFlagUtf8);           // UTF-8 filename flag
        appendU16(zipData, meta.method);         // Deflate (8) or Store (0)
        appendU16(zipData, 0u);                  // mod time
        appendU16(zipData, 0u);                  // mod date
        appendU32(zipData, meta.crc);
        appendU32(zipData, meta.compressedSize);
        appendU32(zipData, meta.uncompressedSize);
        appendU16(zipData, static_cast<std::uint16_t>(nameUtf8.size()));
        appendU16(zipData, 0u);                  // extra length
        zipData.append(nameUtf8);
        zipData.append(payload);

        metas.append(meta);
    }

    const std::uint32_t cdOffset = static_cast<std::uint32_t>(zipData.size());
    for (const auto& meta : metas) {
        // Central directory file header (46 bytes + filename).
        appendU32(centralDir, kSigCentralDirHeader);
        appendU16(centralDir, 20u);              // version made by
        appendU16(centralDir, 20u);              // version needed
        appendU16(centralDir, kFlagUtf8);        // UTF-8 filename flag
        appendU16(centralDir, meta.method);      // Deflate (8) or Store (0)
        appendU16(centralDir, 0u);               // mod time
        appendU16(centralDir, 0u);               // mod date
        appendU32(centralDir, meta.crc);
        appendU32(centralDir, meta.compressedSize);
        appendU32(centralDir, meta.uncompressedSize);
        appendU16(centralDir, static_cast<std::uint16_t>(meta.nameUtf8.size()));
        appendU16(centralDir, 0u);               // extra length
        appendU16(centralDir, 0u);               // comment length
        appendU16(centralDir, 0u);               // disk number start
        appendU16(centralDir, 0u);               // internal attrs
        appendU32(centralDir, 0u);               // external attrs
        appendU32(centralDir, meta.offset);
        centralDir.append(meta.nameUtf8);
    }

    zipData.append(centralDir);

    // End of central directory record (22 bytes).
    appendU32(zipData, kSigEndOfCentralDir);
    appendU16(zipData, 0u); // disk number
    appendU16(zipData, 0u); // cd start disk
    appendU16(zipData, static_cast<std::uint16_t>(metas.size()));
    appendU16(zipData, static_cast<std::uint16_t>(metas.size()));
    appendU32(zipData, static_cast<std::uint32_t>(centralDir.size()));
    appendU32(zipData, cdOffset);
    appendU16(zipData, 0u); // comment length

    if (zipData.size() > MaxArchiveBytes) {
        if (error) *error = QStringLiteral("Resulting archive exceeds maximum allowed size.");
        return false;
    }

    QString saveError;
    const auto status = toolbox::saveBytesNewOnly(destinationPath, zipData, &saveError);
    if (status == toolbox::SaveBytesStatus::Saved) {
        return true;
    }
    if (error) {
        if (status == toolbox::SaveBytesStatus::AlreadyExists) {
            *error = QStringLiteral("Destination file already exists: %1").arg(destinationPath);
        } else {
            *error = saveError.isEmpty()
                         ? QStringLiteral("Failed to write theme package: %1").arg(destinationPath)
                         : saveError;
        }
    }
    return false;
}

} // namespace theme
