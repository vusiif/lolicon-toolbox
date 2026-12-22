#pragma once
#include "LossyGbkRecovery.h"
#include "ai/AiService.h"
#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <memory>
#include <optional>
#include <vector>
class AppSettings;
namespace ai { class AiService; }
// AI assistance shared by the text and file recovery pages.
// suggest(): one semantic suggestion for ordinary mojibake (at most 16 KiB).
// refine(): a lossy GBK reconstruction is sent in chunks; every AI chunk is
// re-solved against the surviving bytes (LossyGbkRecovery::guided), so AI text
// never overrides a byte that survived. Nothing is sent before the user asks.
class MojibakeAi : public QObject {
    Q_OBJECT
public:
    enum class RefinementMode { MarkedUnits, MarkedChunk, WholeSection };
    static constexpr int ChunkCharacters = 900;
    static constexpr int SectionCharacters = 2600;
    static constexpr int MaxUnitsPerRequest = 8;
    static constexpr int MaxUncertainCharacters = 24;
    static constexpr int MaxSplitDepth = 2;
    static constexpr int MaxAutomaticSplits = 4; // at most eight additional requests per run
    static constexpr int MaxRequestsPerRun = 200;
    static constexpr int Parallel = 3;
    // Alternatives listed for each partial character: the top five hold the
    // original about four times in five, against one in two for the top one.
    static constexpr int Options = 5;
    // Read-only text on each side of a chunk, so a sentence cut by the chunk
    // boundary is still understood, and the length of the document glossary.
    static constexpr int ContextCharacters = 150;
    static constexpr int ReadableContextCharacters = 1000;
    static constexpr int GlossaryCharacters = 400;
    // The request for one chunk: its draft, the neighbouring text and the glossary.
    static QJsonObject refineRequest(const mojibake::LossyRecovery& local, qsizetype textBegin, qsizetype textEnd,
                                     int chunk, int chunks, const QStringList& glossary);
    // Longest damaged span answered at once: long enough for a word, short enough
    // that a wrong guess cannot shift the rest of the chunk.
    static constexpr int UnitCharacters = 8;
    // The per-span request: the draft with every damaged span as ⟦id:...⟧ and the
    // number of characters each one takes. The model answers each id on its own.
    static QJsonObject unitsRequest(const mojibake::LossyRecovery& local, qsizetype textBegin, qsizetype textEnd,
                                    const QList<mojibake::RepairUnit>& units, int chunk, int chunks, const QStringList& glossary);
    // Whole-section request (Route A): sends the raw damaged text of a natural
    // paragraph group (~SectionCharacters) with exact paragraph count and pure
    // byte-proven glossary, then realigns the reply via alignGuide() + guided().
    static QJsonObject sectionRequest(const mojibake::LossyRecovery& local, qsizetype damagedBegin, qsizetype damagedEnd,
                                      qsizetype textBegin, qsizetype textEnd, int chunk, int chunks, const QStringList& glossary);
    // Experimental form of sectionRequest(): the section with every certain
    // character decoded, □ for a lost and ◇ for a partly surviving one. It
    // carries no local guess, which would mislead the model.
    static QJsonObject skeletonRequest(const mojibake::LossyRecovery& local, qsizetype textBegin, qsizetype textEnd,
                                       int chunk, int chunks, const QStringList& glossary);
    // Residual polish request (Pass 2): sends the byte-verified draft with ONLY
    // residual □ and byte-overruled Partial positions annotated as 〔a|b|c〕.
    static QJsonObject polishRequest(const mojibake::LossyRecovery& verified, const QString& previousGuide,
                                     int chunk, int chunks, const QStringList& glossary);
    using Suggestion = ai::Suggestion;
    static QString promptForContext(const QJsonObject& context, const QString& localeOrLanguage);
    static QJsonArray requestMessages(const QJsonObject& context, const QString& localeOrLanguage);
    static ai::Request buildSuggestRequest(const QJsonObject& context, const QString& localeOrLanguage, int candidateCount);
    static ai::Request buildRefineRequest(const QJsonObject& context, const QString& localeOrLanguage);
    static ai::Request buildUnitsRequest(const QJsonObject& context, const QString& localeOrLanguage);
    static ai::Request buildSectionRequest(const QJsonObject& context, const QString& localeOrLanguage);
    static ai::Request buildPolishRequest(const QJsonObject& context, const QString& localeOrLanguage);
    static ai::Request buildReviewRequest(const QJsonObject& context, const QString& localeOrLanguage);
    static std::optional<Suggestion> parseSuggestion(const QJsonObject& json, int candidateCount);
    static std::optional<QString> parseSectionText(const QJsonObject& json);
    static std::optional<QJsonObject> parseFills(const QJsonObject& json);
    static std::optional<QJsonObject> parseReplacements(const QJsonObject& json);
    explicit MojibakeAi(AppSettings* settings, QObject* parent = nullptr);
    ~MojibakeAi() override;
    bool configured() const;
    QString target() const;  // "address · model"
    ai::Configuration effectiveConfiguration() const;
    void setReasoningOption(const QString& option);
    QString reasoningOption() const;
    bool busy() const { return m_busy; }
    static int chunkCount(const mojibake::LossyRecovery& local);
    static int chunkCount(const mojibake::LossyRecovery& local, RefinementMode mode);
    int cachedChunkCount(const std::shared_ptr<const mojibake::LossyRecovery>& local) const;
    QString consumptionEstimate(const mojibake::LossyRecovery& local) const;
    QString consumptionEstimate(const std::shared_ptr<const mojibake::LossyRecovery>& local) const;
    // Both the estimate and dispatch use this plan. Bound inference work, not
    // just readable text length, and only cut at independent source spans.
    static std::vector<mojibake::LossySpan> refinementChunks(const mojibake::LossyRecovery& local);
    static std::vector<mojibake::LossySpan> sectionChunks(const mojibake::LossyRecovery& local);
    // Share of characters with no surviving byte from which the result depends
    // mostly on the model, so the AI hint warns and says what to expect of it.
    static constexpr double HeavyLoss = 0.2;
    // A warning for the AI hint when local is that damaged, otherwise empty.
    static QString heavyDamageWarning(const mojibake::LossyRecovery& local);
    // What to expect of the configured model on heavily damaged text. Figures come
    // from this project's corpus runs (docs/Mojibake-Lossy-Improvement-Plan.md);
    // a model or endpoint that was not measured gets the general statement.
    static QString modelExpectation(const ai::Configuration& config, RefinementMode mode);
    // Provider-adaptive reasoning latency/cost hint for the current configuration.
    static QString reasoningHint(const ai::Configuration& config);
    void suggest(const QString& original, const QList<mojibake::Candidate>& candidates, bool possibleLoss);
    void refine(const std::shared_ptr<const mojibake::LossyRecovery>& local);
    bool canReview() const;
    void review(QString before, QString after);
    bool canPolish() const;
    int polishCount() const;
    void polish();
    // On by default. Off sends each chunk without neighbouring text or glossary,
    // to measure what the context is worth (tests/RunAiRefinement.cpp).
    void setContextEnabled(bool enabled) { m_context = enabled; }
    // Off by default: whole sections go out as skeletonRequest() instead of the
    // raw damaged text, to measure which one the model restores better.
    void setSkeletonEnabled(bool enabled) { m_skeleton = enabled; }
    // On by default: the model fills each damaged span by id. Off asks it to
    // rewrite whole chunks, the earlier protocol, kept for comparison and as the
    // fallback for a reply without fills.
    void setUnitsEnabled(bool enabled) { setRefinementMode(enabled ? RefinementMode::MarkedUnits : RefinementMode::MarkedChunk); }
    void setRefinementMode(RefinementMode mode);
    RefinementMode refinementMode() const { return m_mode; }
    // Whole sections only: ask for each section this many times and keep, per
    // character, what most verified replies chose. Costs that many requests.
    static constexpr int VoteAttempts = 3;
    static constexpr int MaxAttempts = 5;
    void setAttempts(int attempts);
    int attempts() const { return m_mode == RefinementMode::WholeSection ? m_attempts : 1; }
    void cancel();
    void reset();  // cancel and forget any result
    bool hasResult() const { return !m_text.isEmpty(); }
    bool refined() const { return m_refining; }
    QString text() const { return m_text; }
    QString receivedText() const;
    quint64 revision() const { return m_revision; }  // changes whenever text() or evidence() does
    QByteArray evidence() const { return m_evidence; }
    QString status() const { return m_status; }
    QStringList explanation() const;
    int progress() const {
        if (m_reviewing) return m_reviewNext - (m_running.front() >= 0);
        if (m_polishing) return m_polishNext - (m_running.front() >= 0 || m_verifying > 0);
        if (attempts() == 1) return m_done + m_failed;
        int replies = 0;
        for (const auto& c : m_chunks)
            if (c.needed) replies += c.state == Chunk::Done || c.state == Chunk::Failed ? attempts() : c.sent - c.active;
        return replies;
    }
    int progressMaximum() const {
        if (m_reviewing) return static_cast<int>(m_reviewQueue.size());
        if (m_polishing) return static_cast<int>(m_polishQueue.size());
        return m_needed * attempts();
    }
signals:
    void changed();
private:
    struct Chunk {
        qsizetype damagedBegin = 0, damagedEnd = 0, textBegin = 0, textEnd = 0;
        bool needed = false;
        enum State { Pending, Running, Done, Failed } state = Pending;
        std::optional<mojibake::LossyRecovery> result;
        QString lastGuide;
        QList<mojibake::RepairUnit> units;
        int answered = 0, wrongLength = 0;  // spans the model filled; fills of the wrong length
        int splitDepth = 0;
        bool outputLimited = false;
        // One entry per verified reply, then the requests sent and those not yet settled.
        std::vector<mojibake::LossyRecovery> replies;
        int sent = 0, active = 0;
        bool truncated = false;  // a reply hit the output limit: split if none succeeds
        int voted = 0;           // replies combined into result
    };
    void dispatch();
    void dispatchReview();
    void applyReview(int index, const QJsonObject& replacements);
    void finishReview(const QString& status);
    void dispatchPolish();
    void applyPolish(int index, const QString& replyText);
    void finishPolish(const QString& status);
    void finishChunk(int service, const ai::Reply& reply);
    void failChunk(int service, const QString& error);
    void rememberReceived(int service);
    // One request of a chunk ended, with a verified reply added to it or not.
    void settleChunk(int index);
    void settleIdleChunks();  // after the queue stopped: use the replies there are
    void acceptChunk(int index, const mojibake::LossyRecovery& result);
    static void suspendChunk(Chunk& chunk);  // back to the queue, keeping its verified replies
    bool splitChunk(int index);
    bool acceptsChunk(int index, const mojibake::LossyRecovery& result) const;
    void rebuild();
    void stopOnRepeatedFailures(const QString& error);
    void updateStatus();
    void finish();
    struct EstimateCache {
        std::weak_ptr<const mojibake::LossyRecovery> local;
        QString locale;
        RefinementMode mode = RefinementMode::MarkedUnits;
        qint64 bytes = 0;
        qint64 requests = 0;
        int chunks = 0;
        bool valid = false;
        bool usageValid = false;
        QString estimate;
    };
    AppSettings* m_settings;
    std::vector<ai::AiService*> m_services;
    std::vector<int> m_running;  // chunk index per service, or -1
    std::vector<ai::Configuration> m_requestConfigurations;
    std::vector<Chunk> m_chunks;
    std::vector<int> m_reviewQueue;
    QHash<int, QList<mojibake::RepairUnit>> m_reviewUnits;
    std::vector<int> m_polishQueue;
    std::shared_ptr<const mojibake::LossyRecovery> m_local;
    QStringList m_glossary;
    Suggestion m_reply;
    QString m_text, m_status, m_lastError;
    QString m_received;
    QString m_reasoningOption;
    QJsonObject m_readableContext;
    QString m_reviewStatus, m_polishStatus;
    QByteArray m_evidence;
    QElapsedTimer m_elapsed;
    QTimer m_ticker;
    mutable EstimateCache m_estimateCache;
    quint64 m_generation = 0, m_revision = 0;
    int m_done = 0, m_failed = 0, m_needed = 0, m_verifying = 0;
    int m_characters = 0;
    int m_attempts = 1;
    int m_splits = 0, m_consecutiveFailures = 0, m_requests = 0;
    int m_reviewNext = 0, m_reviewChanged = 0;
    int m_polishNext = 0, m_polishChanged = 0, m_polishKept = 0;
    bool m_reviewing = false, m_polishing = false;
    bool m_queueStopped = false;
    bool m_thinking = false, m_busy = false, m_refining = false, m_cancelled = false, m_context = true, m_skeleton = false;
    RefinementMode m_mode = RefinementMode::MarkedUnits;
};
