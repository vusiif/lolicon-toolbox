#include "LossyRepairSession.h"
#include "LossyGbkInternal.h"

#include <algorithm>
#include <ranges>

namespace mojibake {
using namespace detail;
namespace {
constexpr char16_t Pinned = 0xffff;  // in a fill: keep the current bytes
QString quoted(const QString& s) { return u'"' + s + u'"'; }
}
LossyRepairSession::LossyRepairSession(LossyRecovery local) : m_recovery(std::move(local)), m_fills(m_recovery.text.size(), QChar(0)) {
    const auto& r = m_recovery;
    if (r.text.isEmpty() || r.evidence.size() != r.text.size() || r.bytes.isEmpty() || !consistent()) return;
    // A line break ends every pending UTF-8 sequence, so paragraphs are independent.
    Paragraph p;
    qsizetype at = 0;
    for (qsizetype i = 0; i <= r.text.size(); ++i) {
        const bool end = i == r.text.size();
        if (end || r.text[i] == u'\n' || r.text[i] == u'\r') {
            p.end = i; p.byteEnd = at;
            if (!QStringView(r.text).mid(p.begin, p.end - p.begin).trimmed().isEmpty()) m_paragraphs.push_back(p);
            if (!end) ++at;
            p = {.begin = i + 1, .byteBegin = at};
        } else at += r.text[i].unicode() < 0x80 ? 1 : 2;
    }
    m_valid = at == r.bytes.size();
}
bool LossyRepairSession::consistent() const { return LossyGbkRecovery::lossyUtf8(m_recovery.bytes, m_recovery.replacement) == m_recovery.source; }
bool LossyRepairSession::certain(const qsizetype i) const { return static_cast<CharEvidence>(m_recovery.evidence.at(i)) == CharEvidence::Exact; }
LossyRepairSession::Fill LossyRepairSession::current(const Paragraph& p) const {
    Fill fill(p.end - p.begin);
    for (qsizetype i = p.begin; i < p.end; ++i) fill[i - p.begin] = m_fills[i].unicode();
    return fill;
}
QString LossyRepairSession::display(const int paragraph) const {
    if (paragraph < 1 || paragraph > paragraphs()) return {};
    const auto& p = m_paragraphs[paragraph - 1];
    QString out;
    for (qsizetype i = p.begin; i < p.end; ++i) {
        if (certain(i)) out += m_recovery.text[i];
        else if (m_fills[i].unicode()) out += m_fills[i];
        else out += QChar(static_cast<CharEvidence>(m_recovery.evidence.at(i)) == CharEvidence::Partial ? PartialMark : LostMark);
    }
    return out;
}
QList<qsizetype> LossyRepairSession::blanks() const {
    QList<qsizetype> out;
    for (qsizetype i = 0; i < m_fills.size(); ++i) if (!certain(i) && !m_fills[i].unicode()) out << i;
    return out;
}
int LossyRepairSession::remainingPartial() const {
    int n = 0;
    for (qsizetype i = 0; i < m_fills.size(); ++i) n += !m_fills[i].unicode() && static_cast<CharEvidence>(m_recovery.evidence.at(i)) == CharEvidence::Partial;
    return n;
}
int LossyRepairSession::remainingLost() const {
    int n = 0;
    for (qsizetype i = 0; i < m_fills.size(); ++i) n += !m_fills[i].unicode() && static_cast<CharEvidence>(m_recovery.evidence.at(i)) == CharEvidence::Unknown;
    return n;
}
QString LossyRepairSession::left(const Paragraph& p) const {
    int partial = 0, lost = 0;
    for (qsizetype i = p.begin; i < p.end; ++i) {
        if (certain(i) || m_fills[i].unicode()) continue;
        if (static_cast<CharEvidence>(m_recovery.evidence.at(i)) == CharEvidence::Partial) ++partial; else ++lost;
    }
    return QStringLiteral("left: %1 %2, %3 %4").arg(QChar(PartialMark)).arg(partial).arg(QChar(LostMark)).arg(lost);
}
QString LossyRepairSession::read(int first, int last) const {
    first = std::max(1, first); last = std::min(last, paragraphs());
    if (first > last) return QStringLiteral("Error: paragraphs run from 1 to %1.").arg(paragraphs());
    QStringList out;
    for (int n = first; n <= last; ++n) {
        const auto& p = m_paragraphs[n - 1];
        out << QStringLiteral("[%1] text: %2\n    raw: %3\n    %4").arg(QString::number(n), display(n),
            LossyGbkRecovery::lossyUtf8(QByteArrayView(m_recovery.bytes).mid(p.byteBegin, p.byteEnd - p.byteBegin), m_recovery.replacement), left(p));
    }
    return out.join(u'\n');
}
QByteArray LossyRepairSession::solve(const Paragraph& p, const Fill& fill) const {
    const auto& t = tables();
    const auto& r = m_recovery;
    const bool perByte = r.replacement == Utf8Replacement::PerByte;
    const QByteArrayView bytes = QByteArrayView(r.bytes).mid(p.byteBegin, p.byteEnd - p.byteBegin);
    std::vector<Token> tokens;
    std::vector<qsizetype> offsets;
    if (!tokenize(LossyGbkRecovery::lossyUtf8(bytes, r.replacement), tokens, offsets)) return {};
    const int end = static_cast<int>(tokens.size());
    // Breadth-first over decoder positions, one representative path for each.
    struct Step { Cursor cursor; int parent = 0; std::array<quint8, 2> bytes{}; quint8 length = 0; };
    std::vector<std::vector<Step>> layers{{Step{}}};
    qsizetype at = 0;
    for (qsizetype i = p.begin; i < p.end; ++i) {
        std::vector<Step> next;
        const auto& live = layers.back();
        const auto fixed = fill[i - p.begin];
        const int width = r.text[i].unicode() < 0x80 ? 1 : 2;
        for (size_t h = 0; h < live.size(); ++h) {
            const auto step = [&](const std::array<quint8, 2>& b, const int length) {
                Cursor c = live[h].cursor;
                for (int k = 0; k < length; ++k) if (!feed(c, b[k], tokens.data(), end, perByte)) return;
                if (!viable(c, tokens.data(), end, perByte)) return;
                if (std::ranges::any_of(next, [&](const Step& s) { return s.cursor.token == c.token && s.cursor.pending.length == c.pending.length && s.cursor.pending.key() == c.pending.key(); })) return;
                next.push_back({c, static_cast<int>(h), b, static_cast<quint8>(length)});
            };
            // The current bytes first: a blank keeps its local guess where it can.
            const std::array<quint8, 2> own{static_cast<quint8>(bytes[at]), width == 2 ? static_cast<quint8>(bytes[at + 1]) : quint8{0}};
            if (certain(i) || fixed == Pinned) { step(own, width); continue; }
            if (fixed) {
                if (const auto b = t.bytesOf[fixed]) step({static_cast<quint8>(b >> 8), static_cast<quint8>(b)}, 2);
                continue;
            }
            step(own, 2);
            if (static_cast<CharEvidence>(r.evidence.at(i)) == CharEvidence::Partial) {
                for (const auto& c : t.byLead[own[0]]) step(c.bytes, 2);
                for (const auto& c : t.byTrail[own[1]]) step(c.bytes, 2);
            }
            for (const auto& c : t.unknownContext) if (c.wild) step(c.bytes, 2);  // one per byte class is enough
        }
        if (next.empty()) return {};
        layers.push_back(std::move(next));
        at += width;
    }
    for (size_t h = 0; h < layers.back().size(); ++h) {
        Cursor c = layers.back()[h].cursor;
        if (c.pending.length) {  // the line break turns pending bytes into replacement characters
            const int replaced = perByte ? c.pending.length : 1;
            bool ok = true;
            for (int k = 0; k < replaced && ok; ++k) ok = c.token + k < end && tokens[c.token + k].length == 0;
            if (!ok) continue;
            c.token += replaced;
        }
        if (c.token != end) continue;
        QByteArray out(bytes.size(), '\0');
        qsizetype to = out.size();
        for (size_t layer = layers.size() - 1, k = h; layer > 0; --layer) {
            const auto& s = layers[layer][k];
            to -= s.length;
            for (int b = 0; b < s.length; ++b) out[to + b] = static_cast<char>(s.bytes[b]);
            k = static_cast<size_t>(s.parent);
        }
        return out;
    }
    return {};
}
QByteArray LossyRepairSession::solveWindow(const Paragraph& p, const qsizetype from, const qsizetype to, const Fill& fill, qsizetype& byteBegin) const {
    // Marks just beside [from, to) may still change; further out the current bytes
    // stay. UTF-8 resynchronises within three bytes, so what reproduces the damage
    // of the window reproduces that of the paragraph.
    constexpr qsizetype Free = 2, Margin = 6;
    const qsizetype size = p.end - p.begin, begin = std::max<qsizetype>(0, from - Free - Margin), end = std::min(size, to + Free + Margin);
    const auto width = [&](const qsizetype k) { return m_recovery.text[p.begin + k].unicode() < 0x80 ? 1 : 2; };
    byteBegin = p.byteBegin;
    for (qsizetype k = 0; k < begin; ++k) byteBegin += width(k);
    Paragraph w{.begin = p.begin + begin, .end = p.begin + end, .byteBegin = byteBegin, .byteEnd = byteBegin};
    Fill inside(fill.begin() + begin, fill.begin() + end);
    for (qsizetype k = begin; k < end; ++k) {
        w.byteEnd += width(k);
        if (k < from - Free || k >= to + Free) inside[k - begin] = Pinned;
    }
    return solve(w, inside);
}
void LossyRepairSession::store(const Paragraph& p, const Fill& fill) {
    const auto& t = tables();
    const auto& bytes = m_recovery.bytes;
    qsizetype at = p.byteBegin;
    for (qsizetype i = p.begin; i < p.end; ++i) {
        if (certain(i)) { at += m_recovery.text[i].unicode() < 0x80 ? 1 : 2; continue; }
        m_fills[i] = QChar(fill[i - p.begin]);
        const char16_t shown = t.gbkChar(static_cast<quint8>(bytes[at]), static_cast<quint8>(bytes[at + 1]));
        const bool lost = static_cast<CharEvidence>(m_recovery.evidence.at(i)) == CharEvidence::Unknown;
        m_recovery.text[i] = fill[i - p.begin] ? QChar(fill[i - p.begin]) : QChar(lost || !shown ? LostMark : shown);
        at += 2;
    }
}
QString LossyRepairSession::locate(const int paragraph, const QString& quote, qsizetype& at) const {
    if (paragraph < 1 || paragraph > paragraphs()) return QStringLiteral("Error: paragraphs run from 1 to %1.").arg(paragraphs());
    if (quote.isEmpty()) return QStringLiteral("Error: quote a piece of the paragraph.");
    const QString now = display(paragraph);
    at = now.indexOf(quote);
    if (at < 0) return QStringLiteral("Error: paragraph %1 does not contain %2. Its current text is:\n%3").arg(QString::number(paragraph), quoted(quote), now);
    if (now.indexOf(quote, at + 1) >= 0) return QStringLiteral("Error: %1 occurs more than once in paragraph %2; quote more characters around it.").arg(quoted(quote)).arg(paragraph);
    return {};
}
LossyRepairSession::Edit LossyRepairSession::edit(const int paragraph, const QString& oldText, const QString& newText) {
    Edit result;
    qsizetype at = -1;
    if (result.message = locate(paragraph, oldText, at); !result.message.isEmpty()) return result;
    if (oldText.size() != newText.size()) {
        result.message = QStringLiteral("Error: nothing written. old has %1 characters but new has %2; each mark is exactly one character.").arg(oldText.size()).arg(newText.size());
        return result;
    }
    const auto& p = m_paragraphs[paragraph - 1];
    for (qsizetype k = 0; k < oldText.size(); ++k)
        if (certain(p.begin + at + k) && oldText[k] != newText[k]) {
            result.message = QStringLiteral("Error: nothing written. %1 at %2 is certain and cannot become %3; only marks and your own earlier fills can change.")
                .arg(quoted(oldText[k]), quoted(oldText.mid(std::max<qsizetype>(0, k - 3), 7)), quoted(newText[k]));
            return result;
        }
    const auto isMark = [](const QChar c) { return c == QChar(PartialMark) || c == QChar(LostMark); };
    const Fill before = current(p);
    Fill fill = before;
    std::vector<qsizetype> changed;
    for (qsizetype k = 0; k < oldText.size(); ++k) if (oldText[k] != newText[k]) { changed.push_back(k); fill[at + k] = 0; }
    result.ok = true;
    if (changed.empty()) { result.message = QStringLiteral("Nothing to change: new equals old."); return result; }
    // The whole change, else each run of marks, else each character: what fits is
    // written at once, so the bytes reproduce the damage throughout.
    const auto place = [&](const qsizetype from, const qsizetype to, const Fill& wanted) {
        qsizetype byteBegin = 0;
        const auto bytes = solveWindow(p, from, to, wanted, byteBegin);
        if (bytes.isEmpty()) return false;
        m_recovery.bytes.replace(byteBegin, bytes.size(), bytes);
        return true;
    };
    Fill all = fill;
    std::vector<qsizetype> wanted, rejected;
    for (const auto k : changed) if (!isMark(newText[k])) { all[at + k] = newText[k].unicode(); wanted.push_back(k); }
    if (place(at + changed.front(), at + changed.back() + 1, all)) fill = all;
    else for (size_t n = 0; n < wanted.size();) {
        size_t stop = n + 1;
        while (stop < wanted.size() && wanted[stop] == wanted[stop - 1] + 1) ++stop;
        Fill run = fill;
        for (size_t k = n; k < stop; ++k) run[at + wanted[k]] = newText[wanted[k]].unicode();
        if (place(at + wanted[n], at + wanted[stop - 1] + 1, run)) { fill = run; n = stop; continue; }
        for (; n < stop; ++n) {
            const auto k = wanted[n], to = at + k;
            fill[to] = newText[k].unicode();
            if (place(to, to + 1, fill)) continue;
            rejected.push_back(k);
            fill[to] = before[to];
            if (fill[to] && !place(to, to + 1, fill)) fill[to] = 0;
        }
    }
    result.accepted = static_cast<int>(wanted.size() - rejected.size());
    result.rejected = static_cast<int>(rejected.size());
    store(p, fill);
    QStringList lines{QStringLiteral("Wrote %1 characters, rejected %2.").arg(result.accepted).arg(rejected.size())};
    for (const auto k : rejected) {
        const auto index = p.begin + at + k;
        const auto around = newText.mid(std::max<qsizetype>(0, k - 3), 7);
        const auto options = LossyGbkRecovery::alternatives(m_recovery, index, 8);
        lines << (options.isEmpty() ? QStringLiteral("- %1 in %2 contradicts the damage.").arg(quoted(newText[k]), quoted(around))
                                    : QStringLiteral("- %1 in %2 contradicts the surviving byte. Possible: %3").arg(quoted(newText[k]), quoted(around), options.split(QString(), Qt::SkipEmptyParts).join(u' ')));
    }
    lines << QStringLiteral("[%1] text: %2").arg(QString::number(paragraph), display(paragraph)) << left(p);
    result.message = lines.join(u'\n');
    return result;
}
int LossyRepairSession::adopt(const QString& text) {
    if (text.size() != m_recovery.text.size()) return static_cast<int>(text.size());
    int rejected = 0;
    for (int n = 1; n <= paragraphs(); ++n) {
        const auto& p = m_paragraphs[n - 1];
        rejected += edit(n, display(n), text.mid(p.begin, p.end - p.begin)).rejected;
    }
    return rejected;
}
LossyRecovery combineAttempts(const std::vector<LossyRecovery>& attempts) {
    const auto exact = [](const LossyRecovery& r, const qsizetype i) { return static_cast<CharEvidence>(r.evidence.at(i)) == CharEvidence::Exact; };
    const auto aligned = [&](const LossyRecovery& a, const LossyRecovery& b) {
        if (a.text.size() != b.text.size() || a.evidence.size() != a.text.size() || b.evidence.size() != b.text.size() || a.source != b.source) return false;
        for (qsizetype i = 0; i < a.text.size(); ++i)
            if (exact(a, i) != exact(b, i) || (exact(a, i) && a.text[i] != b.text[i])) return false;
        return true;
    };
    // Where the damage hid how many characters were lost, recoveries differ in
    // length. The largest group that lines up sets the length; the others are
    // aligned to it like a model's free text.
    std::vector<const LossyRecovery*> voters;
    for (const auto& a : attempts) {
        std::vector<const LossyRecovery*> group;
        for (const auto& b : attempts) if (aligned(a, b)) group.push_back(&b);
        if (group.size() > voters.size()) voters = std::move(group);
    }
    const auto& first = voters.empty() ? attempts.front() : *voters.front();
    if (attempts.size() < 2) return first;
    QStringList texts;
    for (const auto* v : voters) texts << v->text;
    for (const auto& r : attempts) {
        if (std::ranges::find(voters, &r) != voters.end() || r.source != first.source) continue;
        if (auto text = LossyGbkRecovery::alignGuide(first, 0, first.text.size(), r.text); text.size() == first.text.size()) texts << std::move(text);
    }
    if (texts.size() < 2) return first;
    const QChar mark(LossyGbkRecovery::UnknownMark);
    // Start without the first voter's own fills: they count as one vote like any other.
    LossyRecovery base = first;
    for (qsizetype i = 0; i < base.text.size(); ++i)
        if (const auto e = static_cast<CharEvidence>(base.evidence.at(i)); e == CharEvidence::Guided || e == CharEvidence::Agreed) {
            base.evidence[i] = static_cast<char>(CharEvidence::Unknown);
            base.text[i] = mark;
        }
    LossyRepairSession session(base);
    if (!session.valid()) return first;
    QString voted = base.text;
    std::vector<qsizetype> support(voted.size());
    for (qsizetype i = 0; i < voted.size(); ++i) {
        if (exact(base, i)) continue;
        // A surviving byte supports a character; without one only another reply can.
        const qsizetype needed = static_cast<CharEvidence>(base.evidence.at(i)) == CharEvidence::Partial ? 1 : VotesForLost;
        qsizetype best = 0;
        QChar chosen = mark;
        for (const auto& text : texts) {
            const QChar c = text[i];
            if (c == mark || c == QChar(LossyGbkRecovery::GuideGap) || c.unicode() < 0x80) continue;
            const auto votes = std::ranges::count_if(texts, [&](const QString& other) { return other[i] == c; });
            if (votes >= needed && votes > best) { best = votes; chosen = c; }
        }
        voted[i] = chosen;
        support[i] = best;
    }
    const int rejected = session.adopt(voted);
    if (!session.consistent()) return first;
    auto result = session.recovery();
    for (qsizetype i = 0; i < result.text.size(); ++i)
        if (static_cast<CharEvidence>(result.evidence.at(i)) == CharEvidence::Unknown && result.text[i] != mark)
            result.evidence[i] = static_cast<char>(support[i] >= VotesForAgreed ? CharEvidence::Agreed : CharEvidence::Guided);
    result.count();
    result.guideRejected = rejected;
    return result;
}
QString LossyRepairSession::search(const int paragraph, const QString& quote) const {
    qsizetype at = -1;
    if (const auto error = locate(paragraph, quote, at); !error.isEmpty()) return error;
    constexpr qsizetype MaxQuote = 24, MaxWord = 8;
    constexpr size_t PerPlace = 8, Tries = 24;
    constexpr double ListedWord = -11.4;  // the model lets a word end anywhere with log 1e-5; more means the dictionary lists it
    if (quote.size() > MaxQuote) return QStringLiteral("Error: quote at most %1 characters.").arg(MaxQuote);
    const auto& t = tables();
    const auto& p = m_paragraphs[paragraph - 1];
    const Fill now = current(p);
    const auto blank = [&](const qsizetype k) { return !certain(p.begin + at + k) && !now[at + k]; };
    const auto partial = [&](const qsizetype k) { return static_cast<CharEvidence>(m_recovery.evidence.at(p.begin + at + k)) == CharEvidence::Partial; };
    qsizetype blanks = 0;
    for (qsizetype k = 0; k < quote.size(); ++k) blanks += blank(k);
    if (!blanks) return QStringLiteral("Error: %1 has no mark to fill.").arg(quoted(quote));
    // Characters a ◇ allows, given the rest of the paragraph.
    std::vector<QString> allowed(quote.size());
    QStringList characters;
    for (qsizetype k = 0; k < quote.size(); ++k) {
        if (!blank(k) || !partial(k)) continue;
        allowed[k] = LossyGbkRecovery::alternatives(m_recovery, p.begin + at + k, 400);
        characters << QStringLiteral("%1 in %2: %3").arg(QChar(PartialMark)).arg(quoted(quote.mid(std::max<qsizetype>(0, k - 2), 5)),
            allowed[k].left(12).split(QString(), Qt::SkipEmptyParts).join(u' '));
    }
    const auto fits = [&](const qsizetype from, const QString& word) {
        Fill fill = now;
        qsizetype first = -1, last = -1, byteBegin = 0;  // the characters edit() would change
        for (qsizetype k = from; k < from + word.size(); ++k) {
            if (!blank(k)) continue;
            fill[at + k] = word[k - from].unicode();
            if (first < 0) first = k;
            last = k;
        }
        return !solveWindow(p, at + first, at + last + 1, fill, byteBegin).isEmpty();
    };
    struct Word { double score; QString text; };
    struct Place { qsizetype begin, length; QStringList words; };
    std::vector<Place> places;
    for (qsizetype from = 0; from < quote.size(); ++from) {
        std::array<std::vector<Word>, MaxWord + 1> found;
        // Walk the dictionary along the quote. A word must cover a mark and be held by something known.
        const auto walk = [&](auto&& self, const quint32 node, const qsizetype k, const QString& word, const bool fills, const bool held) -> void {
            if (word.size() >= 2 && fills && held && t.logEnd[node] > ListedWord) found[word.size()].push_back({t.logMass[node] + t.logEnd[node], word});
            if (k >= quote.size() || word.size() >= MaxWord) return;
            // Without anything known yet, something known must come within two characters.
            if (!held) {
                bool ahead = false;
                for (qsizetype n = k; n < quote.size() && n < from + 3 && !ahead; ++n) ahead = !blank(n) || partial(n);
                if (!ahead) return;
            }
            const auto follow = [&](const char16_t c, const bool isBlank, const bool holds) {
                if (const auto child = t.child(node, c)) self(self, child, k + 1, word + QChar(c), fills || isBlank, held || holds);
            };
            if (!blank(k)) { follow(quote[k].unicode(), false, true); return; }
            if (partial(k)) { for (const QChar c : allowed[k]) follow(c.unicode(), true, true); return; }
            const auto first = t.firstChild[node];
            for (quint32 c = first; c < first + t.childCount[node]; ++c)
                if (t.bytesOf[t.nodeChar[c]]) self(self, c, k + 1, word + QChar(t.nodeChar[c]), true, held);
        };
        if (t.model) walk(walk, Root, from, {}, false, false);
        for (qsizetype length = 2; length <= MaxWord; ++length) {
            auto& words = found[length];
            std::ranges::partial_sort(words, words.begin() + static_cast<qsizetype>(std::min(Tries, words.size())),
                [](const Word& a, const Word& b) { return a.score != b.score ? a.score > b.score : a.text < b.text; });
            Place place{from, length, {}};
            for (size_t n = 0; n < words.size() && n < Tries && place.words.size() < static_cast<qsizetype>(PerPlace); ++n) {
                if (fits(from, words[n].text)) place.words << words[n].text;
            }
            if (!place.words.isEmpty()) places.push_back(std::move(place));
        }
    }
    // Long matches say most; keep the answer short.
    std::ranges::stable_sort(places, [](const Place& a, const Place& b) { return a.length > b.length; });
    if (places.size() > 8) places.resize(8);
    QStringList lines;
    for (const auto& place : places) lines << QStringLiteral("words for %1: %2").arg(
        quoted(quote.left(place.begin) + u'[' + quote.mid(place.begin, place.length) + u']' + quote.mid(place.begin + place.length)), place.words.join(u' '));
    if (places.empty()) lines << QStringLiteral("No dictionary word fits; the text may use a name or a rarer word.");
    return (lines + characters).join(u'\n');
}
}