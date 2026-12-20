#pragma once
#include <QByteArray>
#include <QList>
#include <QString>
#include <QtGlobal>
#include <vector>

namespace toolbox::text {

// Returns the raw bytes of the embedded resources/charlm/zh_wordlm.bin (LTWT v1).
QByteArray loadZhWordLmBytes();

struct ZhWordEntry {
    QString text;
    quint32 frequency = 0;
};

struct ZhWordTrie {
    std::vector<quint16> nodeChar;
    std::vector<quint32> frequency;
    std::vector<quint32> firstChild;
    std::vector<quint16> childCount;
    bool valid() const { return nodeChar.size() >= 2; }
};

bool loadZhWordTrie(ZhWordTrie& out);

// Extracts all dictionary words with length in [minLen, maxLen] and frequency >= minFrequency.
QList<ZhWordEntry> extractZhWords(const ZhWordTrie& trie, int minLen = 1, int maxLen = 4, quint32 minFrequency = 1);

} // namespace toolbox::text
