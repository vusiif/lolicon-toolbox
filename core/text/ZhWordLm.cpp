#include "ZhWordLm.h"
#include <QFile>
#include <QtEndian>

static void initializeCharLmResource() { Q_INIT_RESOURCE(charlm); }

namespace toolbox::text {

QByteArray loadZhWordLmBytes() {
    initializeCharLmResource();
    QFile file(QStringLiteral(":/charlm/zh_wordlm.bin"));
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}

bool loadZhWordTrie(ZhWordTrie& out) {
    out = {};
    const QByteArray data = loadZhWordLmBytes();
    const auto* p = reinterpret_cast<const uchar*>(data.constData());
    if (data.size() < 12 || !data.startsWith("LTWT") || qFromLittleEndian<quint32>(p + 4) != 1) return false;
    const quint32 n = qFromLittleEndian<quint32>(p + 8);
    if (n < 2 || n >= (1u << 20) || data.size() != 12 + static_cast<qsizetype>(n) * 8) return false;

    out.nodeChar.resize(n);
    out.frequency.resize(n);
    out.firstChild.resize(n);
    out.childCount.resize(n);

    quint64 next = 1;
    for (quint32 k = 0; k < n; ++k) {
        const auto* r = p + 12 + static_cast<qsizetype>(k) * 8;
        out.nodeChar[k] = qFromLittleEndian<quint16>(r);
        out.frequency[k] = qFromLittleEndian<quint32>(r + 2);
        out.childCount[k] = qFromLittleEndian<quint16>(r + 6);
        out.firstChild[k] = static_cast<quint32>(next);
        next += out.childCount[k];
        if (next > n) { out = {}; return false; }
    }
    if (next != n) { out = {}; return false; }
    for (quint32 k = 0; k < n; ++k) {
        for (quint32 c = 1; c < out.childCount[k]; ++c) {
            if (out.nodeChar[out.firstChild[k] + c - 1] >= out.nodeChar[out.firstChild[k] + c]) {
                out = {};
                return false;
            }
        }
    }
    return true;
}

namespace {
void dfsExtract(const ZhWordTrie& trie, const quint32 node, const int depth,
                const int minLen, const int maxLen, const quint32 minFrequency,
                QString& buf, QList<ZhWordEntry>& out) {
    if (depth > 0) {
        buf.append(QChar(trie.nodeChar[node]));
        if (depth >= minLen && depth <= maxLen && trie.frequency[node] >= minFrequency) {
            out.append({.text = buf, .frequency = trie.frequency[node]});
        }
    }
    if (depth < maxLen) {
        const quint32 first = trie.firstChild[node];
        const quint16 count = trie.childCount[node];
        for (quint16 i = 0; i < count; ++i) {
            dfsExtract(trie, first + i, depth + 1, minLen, maxLen, minFrequency, buf, out);
        }
    }
    if (depth > 0) buf.chop(1);
}
}

QList<ZhWordEntry> extractZhWords(const ZhWordTrie& trie, const int minLen, const int maxLen, const quint32 minFrequency) {
    QList<ZhWordEntry> out;
    if (!trie.valid() || minLen < 1 || maxLen < minLen) return out;
    QString buf;
    buf.reserve(maxLen);
    dfsExtract(trie, 0, 0, minLen, maxLen, minFrequency, buf, out);
    return out;
}

} // namespace toolbox::text
