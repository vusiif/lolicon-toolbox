#pragma once
#include <QByteArray>
#include <QFile>
#include <QRegularExpressionMatch>
#include <QString>

namespace toolbox {

enum class SaveBytesStatus {
    Saved,
    AlreadyExists,
    OpenFailed,
    WriteFailed
};

// Exclusively creates a new file (QIODevice::NewOnly), writes all bytes, flushes,
// and removes any partial output on write failure so existing files are never overwritten.
inline SaveBytesStatus saveBytesNewOnly(const QString& destination, const QByteArray& data, QString* errorOut = nullptr) {
    QFile file(destination);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        if (errorOut) *errorOut = file.errorString();
        return QFile::exists(destination) ? SaveBytesStatus::AlreadyExists : SaveBytesStatus::OpenFailed;
    }
    qsizetype written = 0;
    while (written < data.size()) {
        const qint64 count = file.write(data.constData() + written, data.size() - written);
        if (count <= 0) {
            if (errorOut) *errorOut = file.errorString();
            file.close();
            file.remove();
            return SaveBytesStatus::WriteFailed;
        }
        written += count;
    }
    if (!file.flush() || file.error() != QFileDevice::NoError) {
        if (errorOut) *errorOut = file.errorString();
        file.close();
        file.remove();
        return SaveBytesStatus::WriteFailed;
    }
    file.close();
    if (file.error() != QFileDevice::NoError) {
        if (errorOut) *errorOut = file.errorString();
        file.remove();
        return SaveBytesStatus::WriteFailed;
    }
    return SaveBytesStatus::Saved;
}

// Expand $0..$99 and \0..\99 capture references in a single pass.
// "$$" produces a literal "$" and "\\" produces a literal "\".
inline QString expandRegexReplacement(const QRegularExpressionMatch& match, int captureCount, const QString& replacement) {
    QString out;
    out.reserve(replacement.size());
    const auto isAsciiDigit = [](const QChar ch) { return ch >= u'0' && ch <= u'9'; };
    const qsizetype size = replacement.size();
    for (qsizetype i = 0; i < size; ++i) {
        const QChar ch = replacement.at(i);
        if ((ch == u'$' || ch == u'\\') && i + 1 < size) {
            const QChar next = replacement.at(i + 1);
            if (next == ch) {
                out += ch;
                ++i;
                continue;
            }
            if (isAsciiDigit(next)) {
                int group = next.unicode() - u'0';
                qsizetype advance = 1;
                if (next != u'0' && i + 2 < size && isAsciiDigit(replacement.at(i + 2))) {
                    const int twoDigit = group * 10 + (replacement.at(i + 2).unicode() - u'0');
                    if (twoDigit <= captureCount) {
                        group = twoDigit;
                        advance = 2;
                    }
                }
                if (group <= captureCount) {
                    out += match.captured(group);
                }
                i += advance;
                continue;
            }
        }
        out += ch;
    }
    return out;
}

} // namespace toolbox
