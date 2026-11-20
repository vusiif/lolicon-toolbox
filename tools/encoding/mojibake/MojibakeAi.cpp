#include "MojibakeAi.h"
#include "services/AppSettings.h"
#include "ai/AiService.h"
#include "ai/providers/OpenAICompatibleProvider.h"
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QtConcurrentRun>
#include <algorithm>
#include <limits>
using namespace mojibake;
namespace {
std::pair<int, int> workload(const LossyRecovery& local, const qsizetype begin, const qsizetype end) {
    const auto units = LossyGbkRecovery::repairUnits(local, begin, end, MojibakeAi::UnitCharacters);
    int characters = 0;
    for (const auto& unit : units) characters += unit.maxLength;
    return {static_cast<int>(units.size()), characters};
}
bool needsRefinement(const LossyRecovery& local, const qsizetype begin, const qsizetype end) {
    const auto marks = local.evidence.mid(begin, end - begin);
    return marks.contains(static_cast<char>(CharEvidence::Partial)) || marks.contains(static_cast<char>(CharEvidence::Unknown));
}
}
MojibakeAi::MojibakeAi(AppSettings* settings, QObject* parent) : QObject(parent), m_settings(settings) {
    for (int i = 0; i < Parallel; ++i) {
        auto* service = new ai::AiService(this);
        m_services.push_back(service); m_running.push_back(-1);
        m_requestConfigurations.emplace_back();
        connect(service, &ai::AiService::usageReported, this, [this, i](const int tokens) {
            if (m_settings && m_refining) m_settings->recordAiOutputUsage(m_requestConfigurations[i], tokens);
        });
        connect(service, &ai::AiService::completed, this, [this, i](const ai::Reply& reply) { finishChunk(i, reply); });
        connect(service, &ai::AiService::failed, this, [this, i](const QString& error) { failChunk(i, error); });
        connect(service, &ai::AiService::cancelled, this, [this, i] {
            m_running[i] = -1;
            if (m_busy && m_refining) QMetaObject::invokeMethod(this, &MojibakeAi::dispatch, Qt::QueuedConnection);
        });
        connect(service, &ai::AiService::progress, this, [this](const bool thinking, const int characters) {
            if (m_refining) return;
            m_thinking = thinking; m_characters = characters; updateStatus(); emit changed();
        });
    }
    m_ticker.setInterval(1000);
    connect(&m_ticker, &QTimer::timeout, this, [this] { updateStatus(); emit changed(); });
}
MojibakeAi::~MojibakeAi() {
    for (auto* service : m_services) { static_cast<void>(service->disconnect(this)); service->cancel(); }
}
bool MojibakeAi::configured() const { return m_settings && ai::AiService::validate(m_settings->aiConfiguration()).isEmpty(); }
QString MojibakeAi::receivedText() const {
    QStringList received;
    if (!m_received.isEmpty()) received << m_received;
    if (m_busy) for (int i = 0; i < Parallel; ++i) {
        if (m_running[i] < 0) continue;
        const auto text = m_services[i]->receivedText();
        if (!text.isEmpty() && !received.contains(text)) received << text;
    }
    return received.join("\n\n---\n\n");
}
QString MojibakeAi::target() const {
    if (!m_settings) return {};
    const auto c = m_settings->aiConfiguration();
    return c.baseUrl + " · " + c.model;
}
int MojibakeAi::chunkCount(const LossyRecovery& local) {
    int count = 0;
    for (const auto& span : refinementChunks(local)) count += needsRefinement(local, span.textBegin, span.textEnd);
    return count;
}
QString MojibakeAi::consumptionEstimate(const LossyRecovery& local) const {
    if (!m_settings) return {};
    qint64 bytes = 0, requests = 0;
    const auto glossary = LossyGbkRecovery::glossary(local, GlossaryCharacters);
    for (const auto& c : refinementChunks(local)) {
        const auto [units, characters] = workload(local, c.textBegin, c.textEnd);
        if (!units || units > MaxUnitsPerRequest || characters > MaxUncertainCharacters) continue;
        const auto context = unitsRequest(local, c.textBegin, c.textEnd,
            LossyGbkRecovery::repairUnits(local, c.textBegin, c.textEnd, UnitCharacters), 1, 1, glossary);
        const auto messages = ai::OpenAICompatibleProvider::messages(context, m_settings->locale());
        bytes += QJsonDocument(messages).toJson(QJsonDocument::Compact).size(); ++requests;
    }
    // A broad UTF-8 byte heuristic, not a model tokenizer or a billing promise.
    QString result = tr("Estimated input: roughly %1–%2 tokens before caching (approximate; tokenizer-dependent).")
        .arg((bytes + 5) / 6).arg((bytes + 1) / 2);
    const auto samples = m_settings->aiOutputUsage(m_settings->aiConfiguration());
    if (samples.isEmpty()) return result + ' ' + tr("Output including reasoning: unknown until usage is reported by this model and effort setting.");
    const auto [low, high] = std::minmax_element(samples.begin(), samples.end());
    result += ' ' + tr("Estimated output including reasoning: %1–%2 tokens, extrapolated from %3 local calls at this model and effort. Actual use can exceed this range; retries are extra. Estimates never stop generation.")
        .arg(requests * *low).arg(requests * *high).arg(samples.size());
    return result;
}
std::vector<LossySpan> MojibakeAi::refinementChunks(const LossyRecovery& local) {
    std::vector<LossySpan> result;
    LossySpan current{};
    bool open = false;
    int units = 0, characters = 0;
    for (const auto& span : LossyGbkRecovery::independentSpans(local, UnitCharacters)) {
        const auto [spanUnits, spanCharacters] = workload(local, span.textBegin, span.textEnd);
        if (open && (span.textEnd - current.textBegin > ChunkCharacters ||
                     units + spanUnits > MaxUnitsPerRequest || characters + spanCharacters > MaxUncertainCharacters)) {
            result.push_back(current); open = false;
        }
        if (!open) { current = span; units = characters = 0; open = true; }
        else { current.textEnd = span.textEnd; current.damagedEnd = span.damagedEnd; }
        units += spanUnits; characters += spanCharacters;
    }
    if (open) result.push_back(current);
    return result;
}
QString MojibakeAi::heavyDamageWarning(const LossyRecovery& local) {
    if (local.text.isEmpty()) return {};
    const double lost = static_cast<double>(local.unknown) / static_cast<double>(local.text.size());
    if (lost < HeavyLoss) return {};
    return tr("Heavy damage: %1% of the characters lost every byte. In tests with damage like this, AI guessed only about "
              "1 in 25 lost characters right and did not make the text more accurate; its fills make the text look complete, "
              "not correct.").arg(qRound(100 * lost));
}
void MojibakeAi::reset() {
    ++m_generation;
    for (int i = 0; i < Parallel; ++i) { m_running[i] = -1; m_services[i]->cancel(); }
    m_ticker.stop();
    m_chunks.clear(); m_local.reset(); m_reply = {};
    m_text.clear(); m_evidence.clear(); m_status.clear(); m_lastError.clear(); ++m_revision;
    m_received.clear();
    m_queueStopped = false;
    m_done = m_failed = m_needed = 0; m_busy = m_refining = m_cancelled = false;
    m_splits = 0;
    emit changed();
}
void MojibakeAi::cancel() {
    if (!m_busy) return;
    m_received = receivedText();
    m_cancelled = true;
    for (int i = 0; i < Parallel; ++i) {
        if (m_running[i] >= 0 && m_refining) m_chunks[m_running[i]].state = Chunk::Pending;
        m_running[i] = -1; m_services[i]->cancel();
    }
    m_busy = false; m_ticker.stop();
    m_status = m_refining ? tr("AI refinement stopped: %1 of %2 chunks verified. Run it again to continue with the rest.").arg(m_done).arg(m_needed)
                          : tr("AI request cancelled. Local results are unchanged.");
    emit changed();
}
void MojibakeAi::suggest(const QString& original, const QList<Candidate>& candidates, bool possibleLoss) {
    if (!configured() || m_busy) return;
    reset();
    QJsonArray list;
    for (int i = 0; i < candidates.size(); ++i) {
        const auto& candidate = candidates[i];
        QJsonArray path;
        for (const auto& step : candidate.path) path.append(QJsonObject{
            {"encode_as", EncodingConverter::name(step.encodeAs)}, {"decode_as", EncodingConverter::name(step.decodeAs)},
            {"segmented", step.segmented}, {"partial", step.partial}});
        list.append(QJsonObject{{"index", i + 1}, {"text", candidate.text}, {"quality_score", candidate.score},
                                {"inverse_verified", candidate.reversible}, {"path", path}});
    }
    const QJsonObject context{{"original_text", original}, {"candidates", list}, {"possible_loss", possibleLoss}};
    m_busy = true; m_characters = 0; m_thinking = false;
    m_elapsed.start(); m_ticker.start();
    m_running[0] = 0;
    updateStatus();
    const auto generation = m_generation;
    m_services[0]->analyze(m_settings->aiConfiguration(), context, m_settings->locale());
    if (generation == m_generation && m_busy) emit changed();  // A synchronous failure has already reported.
}
void MojibakeAi::refine(const std::shared_ptr<const LossyRecovery>& local) {
    if (!configured() || m_busy || !local || !local->success) return;
    if (m_refining && m_local == local) {
        // Continue: keep verified chunks, retry the rest.
        for (auto& chunk : m_chunks) if (chunk.state == Chunk::Failed) { chunk.state = Chunk::Pending; --m_failed; }
    } else {
        reset();
        m_refining = true; m_local = local;
        m_glossary = LossyGbkRecovery::glossary(*local, GlossaryCharacters);
        for (const auto& span : refinementChunks(*local))
            m_chunks.push_back({.damagedBegin = span.damagedBegin, .damagedEnd = span.damagedEnd,
                                .textBegin = span.textBegin, .textEnd = span.textEnd});
        for (auto& c : m_chunks) {
            const auto marks = local->evidence.mid(c.textBegin, c.textEnd - c.textBegin);
            c.needed = marks.contains(static_cast<char>(CharEvidence::Partial)) || marks.contains(static_cast<char>(CharEvidence::Unknown));
            c.units = LossyGbkRecovery::repairUnits(*local, c.textBegin, c.textEnd, UnitCharacters);
            m_needed += c.needed;
        }
        rebuild();
    }
    m_cancelled = false; m_lastError.clear();
    m_queueStopped = false;
    m_splits = 0;
    if (!m_needed) { m_status = tr("Nothing to refine: every character is backed by surviving bytes."); emit changed(); return; }
    m_busy = true; m_elapsed.start(); m_ticker.start();
    dispatch();
    updateStatus(); emit changed();
}
QJsonObject MojibakeAi::refineRequest(const LossyRecovery& local, const qsizetype textBegin, const qsizetype textEnd,
                                      const int chunk, const int chunks, const QStringList& glossary) {
    // Neighbouring text comes from the local result, so requests do not depend on
    // which other chunks the AI has already answered.
    const auto before = LossyGbkRecovery::markup(local, std::max<qsizetype>(0, textBegin - ContextCharacters), textBegin);
    const auto after = LossyGbkRecovery::markup(local, textEnd, std::min(local.text.size(), textEnd + ContextCharacters));
    return {{"task", "lossy_gbk_refine"}, {"draft", LossyGbkRecovery::markup(local, textBegin, textEnd, Options)},
            {"before", before}, {"after", after}, {"glossary", QJsonArray::fromStringList(glossary)},
            {"chunk", chunk}, {"chunks", chunks}, {"lost_count_exact", local.replacement == Utf8Replacement::PerByte}};
}
QJsonObject MojibakeAi::unitsRequest(const LossyRecovery& local, const qsizetype textBegin, const qsizetype textEnd,
                                     const QList<RepairUnit>& units, const int chunk, const int chunks, const QStringList& glossary) {
    auto request = refineRequest(local, textBegin, textEnd, chunk, chunks, glossary);
    QJsonArray lengths;
    for (qsizetype k = 0; k < units.size(); ++k) {
        const auto& unit = units[k];
        QJsonObject entry{{"id", QString::number(k + 1)}};
        if (unit.minLength == unit.maxLength) entry.insert("length", unit.minLength);
        else { entry.insert("min", unit.minLength); entry.insert("max", unit.maxLength); }
        lengths.append(entry);
    }
    request.insert("task", "lossy_gbk_units");
    request.insert("draft", LossyGbkRecovery::unitMarkup(local, textBegin, textEnd, units, Options));
    request.insert("units", lengths);
    return request;
}
void MojibakeAi::dispatch() {
    if (!m_busy || !m_refining) return;
    if (m_queueStopped) { finish(); return; }
    for (int i = 0; i < Parallel; ++i) {
        if (m_running[i] >= 0 || m_services[i]->isBusy()) continue;
        int next = -1;
        for (int k = 0; k < static_cast<int>(m_chunks.size()); ++k)
            if (m_chunks[k].needed && m_chunks[k].state == Chunk::Pending) { next = k; break; }
        if (next < 0) break;
        auto& chunk = m_chunks[next];
        const auto [units, characters] = workload(*m_local, chunk.textBegin, chunk.textEnd);
        if (units > MaxUnitsPerRequest || characters > MaxUncertainCharacters) {
            // Some source spans cannot be cut independently without changing
            // surviving UTF-8 sequences. Do not submit an unbounded task.
            chunk.state = Chunk::Failed; ++m_failed;
            m_lastError = tr("A damaged region exceeds the safe request size. Its local result has been kept without sending it to the API.");
            --i; continue;
        }
        chunk.state = Chunk::Running; m_running[i] = next;
        auto context = m_units ? unitsRequest(*m_local, chunk.textBegin, chunk.textEnd, chunk.units, next + 1, static_cast<int>(m_chunks.size()), m_glossary)
                               : refineRequest(*m_local, chunk.textBegin, chunk.textEnd, next + 1, static_cast<int>(m_chunks.size()), m_glossary);
        if (!m_context) { context.remove("before"); context.remove("after"); context.remove("glossary"); }
        m_requestConfigurations[i] = m_settings->aiConfiguration();
        m_services[i]->analyze(m_requestConfigurations[i], context, m_settings->locale());
        if (!m_busy) return;  // A synchronous failure stopped the run.
    }
    finish();
}
void MojibakeAi::finishChunk(const int service, const ai::Reply& reply) {
    rememberReceived(service);
    const int index = m_running[service];
    m_running[service] = -1;
    if (index < 0 || !m_busy) return;
    if (!m_refining) {
        m_reply = reply; m_text = reply.text; m_busy = false; m_ticker.stop(); ++m_revision;
        m_status = reply.text.isEmpty() ? tr("AI could not propose a reliable recovery. See its explanation.")
                                        : tr("AI suggestion received. Verify the text and any inferred characters.");
        emit changed(); return;
    }
    // Fills are spliced into the certain text by id; a reply that rewrote the
    // chunk instead (a model ignoring the protocol) is used as a whole-chunk guide.
    // guided() reads markup the model copied back; only a reply without any character is useless.
    auto& answeredChunk = m_chunks[index];
    answeredChunk.outputLimited = reply.outputLimited;
    QString guide = reply.text;
    if (!reply.fills.isEmpty()) {
        QHash<int, QString> fills;
        for (auto it = reply.fills.begin(); it != reply.fills.end(); ++it) {
            bool number = false;
            if (const int id = it.key().toInt(&number); number && id >= 1 && id <= answeredChunk.units.size()) fills.insert(id, it.value().toString());
        }
        answeredChunk.answered = static_cast<int>(fills.size()); answeredChunk.wrongLength = 0;
        guide = LossyGbkRecovery::unitGuide(*m_local, answeredChunk.textBegin, answeredChunk.textEnd, answeredChunk.units, fills, &answeredChunk.wrongLength);
        if (fills.size() == answeredChunk.wrongLength) guide.clear();  // nothing usable
    }
    if (QString(guide).remove(QChar(0x3014)).remove(QChar(0x3015)).remove(QChar(LossyGbkRecovery::UnknownMark)).trimmed().isEmpty()) {
        m_chunks[index].state = Chunk::Failed; ++m_failed;
        m_lastError = tr("The AI returned no text for a chunk.");
        QMetaObject::invokeMethod(this, &MojibakeAi::dispatch, Qt::QueuedConnection);
        updateStatus(); emit changed(); return;
    }
    // Re-solve the chunk with the AI text as a guide; surviving bytes always win.
    const auto& chunk = m_chunks[index];
    const QString damaged = m_local->source.mid(chunk.damagedBegin, chunk.damagedEnd - chunk.damagedBegin);
    const auto replacement = m_local->replacement;
    const auto generation = m_generation;
    ++m_verifying;
    auto* watcher = new QFutureWatcher<LossyRecovery>(this);
    connect(watcher, &QFutureWatcher<LossyRecovery>::finished, this, [this, watcher, index, generation] {
        watcher->deleteLater(); --m_verifying;
        if (generation != m_generation || index >= static_cast<int>(m_chunks.size())) return;
        auto& verified = m_chunks[index];
        if (const auto result = watcher->result(); result.success && verified.state == Chunk::Running && acceptsChunk(index, result)) {
            verified.result = result; verified.state = Chunk::Done; ++m_done;
        } else if (verified.state == Chunk::Running) {
            verified.state = Chunk::Failed; ++m_failed;
            m_lastError = tr("An AI suggestion did not preserve the original byte pattern and was not used.");
        }
        rebuild(); finish(); updateStatus(); emit changed();
    });
    watcher->setFuture(QtConcurrent::run([damaged, guide, replacement] { return LossyGbkRecovery::guided(damaged, guide, replacement); }));
    QMetaObject::invokeMethod(this, &MojibakeAi::dispatch, Qt::QueuedConnection);
}
void MojibakeAi::failChunk(const int service, const QString& error) {
    rememberReceived(service);
    const int index = m_running[service];
    m_running[service] = -1;
    if (!m_busy) return;
    if (!m_queueStopped || m_lastError.isEmpty()) m_lastError = error;
    if (!m_refining) { m_busy = false; m_ticker.stop(); m_status = error; emit changed(); return; }
    if (m_services[service]->wasReasoningRepeated()) {
        if (index >= 0) { m_chunks[index].state = Chunk::Failed; ++m_failed; }
        // Do not waste healthy responses already paid for. Drain existing work
        // while preventing every queued dispatch; Cancel still aborts all.
        m_queueStopped = true; m_status = m_lastError;
        finish(); updateStatus();
        emit changed(); return; // never split or retry a degenerate response automatically
    }
    if (!m_queueStopped && index >= 0 && m_services[service]->wasOutputLimited() && splitChunk(index)) {
        QMetaObject::invokeMethod(this, &MojibakeAi::dispatch, Qt::QueuedConnection);
        updateStatus(); emit changed(); return;
    }
    if (index >= 0) { m_chunks[index].state = Chunk::Failed; ++m_failed; }
    // A wrong key, address or model fails every chunk: stop instead of repeating it.
    if (m_done == 0 && m_failed >= Parallel) {
        for (int i = 0; i < Parallel; ++i) {
            if (m_running[i] >= 0) m_chunks[m_running[i]].state = Chunk::Pending;
            m_running[i] = -1; m_services[i]->cancel();
        }
        m_busy = false; m_ticker.stop();
        m_status = tr("AI refinement stopped after repeated failures: %1").arg(error);
        emit changed(); return;
    }
    QMetaObject::invokeMethod(this, &MojibakeAi::dispatch, Qt::QueuedConnection);
    updateStatus(); emit changed();
}
void MojibakeAi::rememberReceived(const int service) {
    const auto text = m_services[service]->receivedText();
    if (!m_queueStopped) m_received = text;
    else if (!text.isEmpty() && !m_received.contains(text)) m_received += "\n\n---\n\n" + text;
}
bool MojibakeAi::acceptsChunk(const int index, const LossyRecovery& result) const {
    if (!m_local) return false;
    std::vector<int> order;
    for (int k = 0; k < static_cast<int>(m_chunks.size()); ++k) order.push_back(k);
    std::ranges::sort(order, {}, [this](const int k) { return m_chunks[k].textBegin; });
    QByteArray bytes;
    qsizetype atText = 0, atByte = 0;
    for (const int k : order) {
        const auto& chunk = m_chunks[k];
        if (chunk.textBegin != atText) return false;
        const auto fromByte = atByte;
        while (atText < chunk.textEnd) atByte += m_local->text[atText++].unicode() < 0x80 ? 1 : 2;
        if (k == index) bytes += result.bytes;
        else if (chunk.state == Chunk::Done && chunk.result) bytes += chunk.result->bytes;
        else bytes += m_local->bytes.mid(fromByte, atByte - fromByte);
    }
    // Independently valid edge fills can combine into a new UTF-8 sequence.
    // Validate the whole byte pattern against already accepted neighbours too.
    return atText == m_local->text.size() && LossyGbkRecovery::lossyUtf8(bytes, m_local->replacement) == m_local->source;
}
bool MojibakeAi::splitChunk(const int index) {
    if (!m_local || m_splits >= MaxAutomaticSplits || m_chunks[index].splitDepth >= MaxSplitDepth) return false;
    const auto parent = m_chunks[index];
    const auto total = workload(*m_local, parent.textBegin, parent.textEnd).second;
    int best = std::numeric_limits<int>::max();
    std::optional<LossySpan> boundary;
    for (const auto& span : LossyGbkRecovery::independentSpans(*m_local, 1)) {
        if (span.textBegin <= parent.textBegin || span.textBegin >= parent.textEnd) continue;
        if (!needsRefinement(*m_local, parent.textBegin, span.textBegin) || !needsRefinement(*m_local, span.textBegin, parent.textEnd)) continue;
        const int difference = std::abs(2 * workload(*m_local, parent.textBegin, span.textBegin).second - total);
        if (difference < best) { best = difference; boundary = span; }
    }
    if (!boundary) return false;
    Chunk left = parent, right = parent;
    left.textEnd = boundary->textBegin; left.damagedEnd = boundary->damagedBegin;
    right.textBegin = boundary->textBegin; right.damagedBegin = boundary->damagedBegin;
    for (auto* child : {&left, &right}) {
        child->state = Chunk::Pending; child->result.reset(); child->answered = child->wrongLength = 0;
        child->outputLimited = false;
        child->splitDepth = parent.splitDepth + 1;
        child->units = LossyGbkRecovery::repairUnits(*m_local, child->textBegin, child->textEnd, UnitCharacters);
    }
    // Existing network/verification callbacks retain stable vector indices.
    m_chunks[index] = left; m_chunks.push_back(right);
    ++m_needed; ++m_splits;
    return true;
}
void MojibakeAi::rebuild() {
    m_text.clear(); m_evidence.clear(); ++m_revision;
    if (!m_local) return;
    std::vector<const Chunk*> ordered;
    for (const auto& chunk : m_chunks) ordered.push_back(&chunk);
    std::ranges::sort(ordered, {}, [](const Chunk* chunk) { return chunk->textBegin; });
    for (const auto* item : ordered) {
        const auto& chunk = *item;
        if (chunk.state == Chunk::Done && chunk.result) { m_text += chunk.result->text; m_evidence += chunk.result->evidence; }
        else {
            m_text += m_local->text.mid(chunk.textBegin, chunk.textEnd - chunk.textBegin);
            m_evidence += m_local->evidence.mid(chunk.textBegin, chunk.textEnd - chunk.textBegin);
        }
    }
}
void MojibakeAi::finish() {
    if (!m_busy || !m_refining || m_verifying) return;
    for (int i = 0; i < Parallel; ++i) if (m_running[i] >= 0) return;
    if (!m_queueStopped) for (const auto& chunk : m_chunks) if (chunk.needed && chunk.state == Chunk::Pending) return;
    m_busy = false; m_ticker.stop();
    if (m_queueStopped) { m_status = m_lastError; emit changed(); return; }
    if (!m_failed) m_lastError.clear();
    m_status = m_failed ? tr("AI refinement finished: %1 of %2 chunks verified, %3 could not be completed within the request limits. Their local results were kept.").arg(m_done).arg(m_needed).arg(m_failed)
                        : tr("AI refinement finished: all %1 chunks were checked against the surviving bytes.").arg(m_needed);
    // Reached from queued dispatches too, where no caller reports the change.
    QMetaObject::invokeMethod(this, &MojibakeAi::changed, Qt::QueuedConnection);
}
void MojibakeAi::updateStatus() {
    if (!m_busy) return;
    const auto seconds = m_elapsed.elapsed() / 1000;
    if (m_refining) {
        int running = 0;
        for (int i = 0; i < Parallel; ++i) running += m_running[i] >= 0;
        if (m_queueStopped) {
            m_status = m_lastError + '\n' + tr("Finishing %1 active tasks; queued requests are paused. Cancel AI stops all remaining work.").arg(running + m_verifying);
            return;
        }
        m_status = tr("AI refinement: %1 of %2 chunks done, %3 in progress, %4 s elapsed.").arg(m_done + m_failed).arg(m_needed).arg(running + m_verifying).arg(seconds);
        return;
    }
    if (!m_characters) m_status = tr("Waiting for the service to start responding… %1 s elapsed.").arg(seconds);
    else if (m_thinking) m_status = tr("The model is thinking… %1 s elapsed, %2 reasoning characters received.").arg(seconds).arg(m_characters);
    else m_status = tr("Receiving AI reply… %1 s elapsed, %2 output characters received. The result will be validated when complete.").arg(seconds).arg(m_characters);
}
QStringList MojibakeAi::explanation() const {
    QStringList lines;
    if (m_refining) {
        int filled = 0, rejected = 0, unknownBefore = 0, unknownAfter = 0, repicked = 0, spans = 0, answered = 0, wrongLength = 0;
        for (const auto& chunk : m_chunks) {
            if (chunk.state != Chunk::Done || !chunk.result || !m_local) continue;
            const auto& r = *chunk.result;
            spans += static_cast<int>(chunk.units.size()); answered += chunk.answered; wrongLength += chunk.wrongLength;
            filled += r.guided; rejected += r.guideRejected; unknownAfter += r.unknown;
            const auto length = chunk.textEnd - chunk.textBegin;
            unknownBefore += static_cast<int>(m_local->evidence.mid(chunk.textBegin, length).count(static_cast<char>(CharEvidence::Unknown)));
            // Positions line up only where the AI kept the local character count.
            if (r.text.size() == length)
                for (qsizetype k = 0; k < length; ++k)
                    repicked += static_cast<CharEvidence>(m_local->evidence.at(chunk.textBegin + k)) == CharEvidence::Partial && r.text[k] != m_local->text[chunk.textBegin + k];
        }
        lines << tr("AI refinement: %1 of %2 chunks verified against the surviving bytes; %3 failed.").arg(m_done).arg(m_needed).arg(m_failed);
        const auto limited = std::ranges::count_if(m_chunks, [](const auto& c) { return c.state == Chunk::Done && c.outputLimited; });
        if (limited) lines << tr("%1 replies reached the output cap but contained complete JSON. Verified fills were kept; unanswered spans retain their local results.").arg(limited);
        if (m_splits) lines << tr("Some replies were truncated. Smaller sections were used, with at most %1 additional requests this run.").arg(2 * m_splits);
        lines << tr("AI filled %1 lost characters. %2 AI characters contradicted surviving bytes and were not used.").arg(filled).arg(rejected);
        if (m_done) {
            if (answered) lines << tr("AI answered %1 of %2 damaged spans; %3 answers had the wrong length and were not used.").arg(answered).arg(spans).arg(wrongLength);
            lines << tr("Unknown characters in the verified chunks: %1 before AI, %2 after.").arg(unknownBefore).arg(unknownAfter);
            lines << tr("AI chose a different fitting character than the local word model for %1 partly damaged characters.").arg(repicked);
        }
        lines << tr("Characters filled by AI are contextual guesses, not recovered bytes. Chunks without a verified AI reply keep the local result.");
        if (!m_lastError.isEmpty()) lines << tr("Last error: %1").arg(m_lastError);
        return lines;
    }
    if (m_reply.reason.isEmpty() && m_text.isEmpty()) return lines;
    lines << m_reply.reason;
    if (m_reply.selectedCandidate >= 0) lines << tr("AI preferred local candidate %1.").arg(m_reply.selectedCandidate + 1);
    if (!m_reply.guesses.isEmpty()) lines << tr("Contextual guesses reported by the model:") << m_reply.guesses;
    lines << tr("All AI output is a suggestion. Inferred characters are not verified byte recovery.");
    return lines;
}
