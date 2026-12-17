#include "TextStyleRestore.h"
#include <QElapsedTimer>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <cstdint>
#include <vector>
namespace textstyle {
namespace {
qsizetype utf8ByteLength(const QStringView chunk) {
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
bool isBlankGrapheme(const QStringView grapheme) {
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
}
Restoration Restore::run(const QString& input, std::shared_ptr<const Definition> style, bool removeWrappers, const Control& control) {
    try {
        QElapsedTimer timer; timer.start();
        auto check = [&] {
            if (control.cancelled && control.cancelled->load()) throw Error::Cancelled;
            if ((control.elapsed ? control.elapsed() : timer.elapsed()) >= control.budgetMs) throw Error::Timeout;
        };
        check(); if (!style) throw Error::StyleUnavailable;
        if (input.size() > Engine::MaxInputUnits) throw Error::InputTooLarge;
        if (!input.isValidUtf16()) throw Error::InvalidUnicodeInput;
        const auto normalized = Engine::normalize(input);
        if (normalized.toUtf8().size() > Engine::MaxInputBytes) throw Error::InputTooLarge;
        struct Mapping { QString text; QStringList sources; };
        QHash<QString, QStringList> reverse;
        for (const auto& rule : style->rules) for (const auto& choice : rule.choices) {
            check(); if (auto& sources = reverse[choice.text]; !sources.contains(rule.source)) sources.append(rule.source);
        }
        QHash<char32_t, QList<Mapping>> index;
        for (auto it = reverse.cbegin(); it != reverse.cend(); ++it) { check(); index[it.key().toUcs4().first()].append({.text = it.key(), .sources = it.value()}); }
        for (auto it = index.begin(); it != index.end(); ++it)
            std::sort(it->begin(), it->end(), [](const auto& a, const auto& b) { return a.text.size() != b.text.size() ? a.text.size() > b.text.size() : a.text < b.text; });
        // Four bounded policies: conservative, then three positional alternatives.
        // These are possibilities, not probability-ranked or context-verified results.
        QStringList outputs{QString(), QString(), QString(), QString()}; QList<qsizetype> sizes{0,0,0,0};
        for (auto& out : outputs) out.reserve(normalized.size());
        Restoration result;
        auto append = [&](const int slot, const QStringView text) {
            const auto bytes = utf8ByteLength(text);
            if (sizes[slot] + bytes > Engine::MaxOutputBytes || outputs[slot].size() + text.size() > Engine::MaxOutputUnits) throw Error::OutputTooLarge;
            outputs[slot].append(text); sizes[slot] += bytes;
        };
        QList<qsizetype> boundaries; std::vector<uint8_t> isEnd;
        qsizetype start = 0;
        do {
            check(); const auto newline = normalized.indexOf('\n', start), end = newline < 0 ? normalized.size() : newline;
            const auto line = normalized.mid(start, end - start); QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, line);
            boundaries.clear(); boundaries.append(0); isEnd.assign(static_cast<size_t>(line.size() + 1), 0); isEnd[0] = 1;
            qsizetype boundary;
            while ((boundary = finder.toNextBoundary()) >= 0) { check(); boundaries.append(boundary); isEnd[static_cast<size_t>(boundary)] = 1; }
            auto blank = [&](const int at) { return isBlankGrapheme(QStringView(line).mid(boundaries[at], boundaries[at + 1] - boundaries[at])); };
            int first = 0, last = boundaries.size()-1;
            while (first < last && blank(first)) ++first; while (last > first && blank(last-1)) --last;
            auto bodyStart = boundaries[first], bodyEnd = boundaries[last];
            if (removeWrappers && first < last) for (const auto& wrapper : style->decorators) {
                check();
                if (const auto body = QStringView(line).mid(bodyStart,bodyEnd-bodyStart); body.size() >= wrapper.prefix.size()+wrapper.suffix.size() && body.startsWith(wrapper.prefix) && body.endsWith(wrapper.suffix) &&
                    isEnd[static_cast<size_t>(bodyStart+wrapper.prefix.size())] && isEnd[static_cast<size_t>(bodyEnd-wrapper.suffix.size())]) {
                    bodyStart += wrapper.prefix.size(); bodyEnd -= wrapper.suffix.size(); ++result.wrappers; break;
                }
            }
            for (int slot=0;slot<4;++slot) append(slot,QStringView(line).left(boundaries[first]));
            int token = first; while (boundaries[token] < bodyStart) ++token;
            while (boundaries[token] < bodyEnd) {
                check(); const auto pos = boundaries[token]; const auto scalar = QChar::isHighSurrogate(line[pos].unicode()) ? QChar::surrogateToUcs4(line[pos],line[pos+1]) : static_cast<char32_t>(line[pos].unicode());
                const Mapping* match = nullptr;
                if (const auto found = index.constFind(scalar); found != index.cend()) for (const auto& row : *found) {
                    check(); if (pos+row.text.size()<=bodyEnd && isEnd[static_cast<size_t>(pos+row.text.size())] && QStringView(line).mid(pos,row.text.size())==row.text) { match=&row; break; }
                }
                if (!match) { for (int slot=0;slot<4;++slot) append(slot,QStringView(line).mid(pos,boundaries[token+1]-pos)); ++token; continue; }
                ++result.matched; const bool ambiguous = match->sources.size()>1;
                if (ambiguous) {
                    ++result.ambiguous;
                    if (result.ambiguities.size()<32) { QJsonArray choices; for (const auto& source : match->sources) choices.append(source); result.ambiguities.append(QJsonObject{{"offset_utf16",start+pos},{"text",match->text},{"sources",choices}}); }
                }
                append(0,ambiguous ? match->text : match->sources.first());
                for (int slot=1;slot<4;++slot) append(slot,match->sources[qMin(slot-1,static_cast<int>(match->sources.size()-1))]);
                const auto stop = pos+match->text.size(); while (boundaries[token] < stop) ++token;
            }
            for (int slot=0;slot<4;++slot) { append(slot,QStringView(line).mid(boundaries[last])); if(newline>=0) append(slot,QStringView(u"\n")); }
            start=end+1;
        } while (start<=normalized.size());
        check(); outputs.append(normalized); outputs.removeDuplicates(); result.candidates=outputs; return result;
    } catch (Error error) { Restoration result; result.error=error; return result; }
    catch (...) { Restoration result; result.error=Error::InternalError; return result; }
}
}
