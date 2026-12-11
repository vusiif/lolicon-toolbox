#pragma once

#include "LossyGbkRecovery.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace mojibake::detail {

// A token of the damaged text: U+FFFD (length 0) or the UTF-8 bytes of one code point.
struct Token { quint8 length = 0; std::array<quint8, 4> bytes{}; };
struct Pending {
    quint8 length = 0;
    std::array<quint8, 4> bytes{};  // At most three stay pending; the fourth completes a sequence.
    [[nodiscard]] quint32 key() const {
        return length ? static_cast<quint32>(bytes[0]) | static_cast<quint32>(bytes[1]) << 8 | static_cast<quint32>(bytes[2]) << 16 : 0;
    }
};
// Decoder position while generating bytes: next expected token and pending bytes.
struct Cursor { int token = 0; Pending pending; };
struct Choice { std::array<quint8, 2> bytes{}; quint8 length = 0; char16_t ch = 0; bool wild = false; };
struct Tables {
    std::array<std::array<char16_t, 192>, 128> gbk{};  // [lead - 0x80][trail - 0x40]
    std::vector<quint16> bytesOf = std::vector<quint16>(65536, 0);  // char -> lead << 8 | trail
    std::array<std::vector<Choice>, 256> byLead, byTrail;
    std::vector<Choice> unknownContext;  // frequent characters plus one placeholder per byte-class pair
    // Word model: a prefix tree of jieba words. A search state is a tree node,
    // the part of a word read so far; the root is a word boundary.
    std::vector<char16_t> nodeChar;
    std::vector<quint32> firstChild;   // children of n: [firstChild[n], firstChild[n] + childCount[n]), sorted by character
    std::vector<quint16> childCount;
    std::vector<quint32> byMass;       // the same ranges, holding child nodes from the most to the least frequent
    std::vector<float> logMass;        // log of the frequency of all words below a node
    std::vector<float> logEnd;         // log probability that the word ends at a node
    std::vector<quint8> depth;
    std::vector<quint32> rootChild = std::vector<quint32>(65536, 0);
    double oovStart = 0;               // a character that starts no dictionary word
    bool model = false;
    [[nodiscard]] char16_t gbkChar(const quint8 lead, const quint8 trail) const {
        return lead >= 0x81 && lead <= 0xfe && trail >= 0x40 && trail != 0x7f && trail <= 0xfe ? gbk[lead - 0x80][trail - 0x40] : 0;
    }
    [[nodiscard]] quint32 child(const quint32 node, const char16_t c) const {
        if (!node) return rootChild[c];
        const auto first = nodeChar.begin() + firstChild[node], last = first + childCount[node];
        const auto it = std::lower_bound(first, last, c);
        return it != last && *it == c ? static_cast<quint32>(it - nodeChar.begin()) : 0;
    }
};

constexpr quint32 Root = 0;  // word boundary

int trailCount(quint8 lead);
bool continues(const quint8* pending, int length, quint8 b);
bool feed(Cursor& c, quint8 b, const Token* tokens, int end, bool perByte);
bool viable(const Cursor& c, const Token* tokens, int end, bool perByte);
bool tokenize(const QString& text, std::vector<Token>& tokens, std::vector<qsizetype>& offsets);
const Tables& tables();
double punctuation(char16_t c);
bool isHan(char16_t c);
double endWord(const Tables& t, quint32 state);
inline Choice pair(const quint16 bytes, const char16_t ch) {
    Choice c;
    c.bytes = {static_cast<quint8>(bytes >> 8), static_cast<quint8>(bytes)};
    c.length = 2;
    c.ch = ch;
    return c;
}
// Word unigram model over the prefix tree: calls next(log probability, next
// state) for each way c can follow state, continuing the current word or
// ending it and starting a new one.
template <typename Next>
void transitions(const Tables& t, const quint32 state, const char16_t c, Next&& next) {
    const double end = endWord(t, state);
    if (const double p = punctuation(c); p > 0) { next(end + std::log(p), Root); return; }
    if (!isHan(c)) { next(end + std::log(1e-7), Root); return; }
    if (!t.model) { next(std::log(1e-4), Root); return; }
    if (state != Root)
        if (const auto m = t.child(state, c)) next(static_cast<double>(t.logMass[m]) - t.logMass[state], m);
    if (const auto r = t.rootChild[c]) next(end + t.logMass[r] - t.logMass[Root], r);
    else next(end + t.oovStart, Root);
}

} // namespace mojibake::detail
