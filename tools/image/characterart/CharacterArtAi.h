#pragma once
#include "CharacterArt.h"
#include "DensityLexicon.h"
#include "ReadableLayout.h"
#include "ai/AiService.h"
#include <QElapsedTimer>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>
#include <memory>
#include <optional>

class AppSettings;

namespace characterart {

struct AiArtOptions {
    QString theme;
    QString style = QStringLiteral("prose"); // prose | poem | classical | casual
};

struct AiThemeSuggestion {
    QString theme;
    QString style = QStringLiteral("prose");
    QString summary;
    bool valid() const { return !theme.trimmed().isEmpty(); }
};

struct AiChunkPlan {
    int firstSpan = 0;
    int spanCount = 0;
    int cellCount = 0;
};

struct AiSpanState {
    int spanIndex = 0;
    QStringList tokens;
    double mae = 0.0;
    bool fromFallback = false;
    bool lengthAdjusted = false;
    bool polished = false;
};

struct AiArtResult {
    Result art;
    int foregroundCells = 0;
    int totalSpans = 0;
    int aiSpans = 0;
    int adjustedSpans = 0;
    int fallbackSpans = 0;
    int polishedSpans = 0;
    int polishCandidateCount = 0;
    double meanAbsError = 0.0;
    double correlation = 0.0;
    double usedThreshold = 0.0;
    bool polishDone = false;
    bool success() const { return art.success(); }
};

class CharacterArtAi : public QObject {
    Q_OBJECT
public:
    static constexpr int MaxThemeUnits = 200;
    static constexpr int MaxAiForegroundCells = 2400;
    static constexpr int ChunkTargetCells = 160;
    static constexpr int MaxChunkRows = 8;
    static constexpr int MaxChunkSpans = 16;
    static constexpr int MaxRequestsPerRun = 24;
    static constexpr int MaxPolishSpans = 16;
    static constexpr double PolishMaeThreshold = 0.20;
    static constexpr int MaxVisionDimension = 512;
    static constexpr int MaxVisionJpegBytes = 128 * 1024;

    explicit CharacterArtAi(AppSettings* settings, QObject* parent = nullptr);
    ~CharacterArtAi() override;

    bool configured() const;
    QString targetSummary() const;
    bool isBusy() const { return m_busy; }
    bool canPolish() const;
    int polishCandidateCount() const;

    // Pure protocol & audit helpers (exposed for deterministic unit tests).
    static QList<AiChunkPlan> planChunks(const ReadableGrid& grid);
    static QString densityProfileString(const Span& span);
    static QStringList spanWordHints(const Span& span, const DensityLexicon& lexicon, int limit = 6);
    static ai::Request buildDraftRequest(const ReadableGrid& grid, const AiChunkPlan& chunk,
                                         int chunkIndex, int chunkTotal,
                                         const AiArtOptions& options,
                                         const DensityLexicon& lexicon,
                                         const QString& previousContext);
    static ai::Request buildPolishRequest(const ReadableGrid& grid,
                                          const QList<int>& spanIndices,
                                          const QVector<AiSpanState>& states,
                                          const AiArtOptions& options,
                                          const DensityLexicon& lexicon);
    static std::optional<QHash<int, QString>> parseSpanMap(const QJsonObject& json, const QList<int>& expectedIds = {});
    static QString encodeVisionThumbnail(const QImage& image, QString* error = nullptr);
    static ai::Request buildVisionThemeRequest(const QString& imageDataUri);
    static std::optional<AiThemeSuggestion> parseThemeSuggestion(const QJsonObject& json);

    void recognizeTheme(const QImage& image);
    void startDraft(const ReadableGrid& grid, const FontAsset& font,
                    const std::shared_ptr<const DensityLexicon>& lexicon,
                    const AiArtOptions& options);
    void startPolish();
    void cancel();
    void reset();

signals:
    void progressChanged(const QString& statusText);
    void themeRecognized(const characterart::AiThemeSuggestion& suggestion);
    void completed(const characterart::AiArtResult& result);
    void failed(const QString& error);
    void cancelled();

private:
    void dispatchNextChunk();
    void handleReply(const ai::Reply& reply);
    void handleFailure(const QString& message);
    void handleCancelled();
    void applyDraftChunkReply(const AiChunkPlan& chunk, const QHash<int, QString>& map);
    void applyPolishReply(const QHash<int, QString>& map);
    QStringList fallbackTokensForSlice(const Span& span, int startOffset, int length) const;
    double measureCharNormDensity(QChar ch);
    double measureSpanMae(const Span& span, const QStringList& tokens);
    QList<int> findPolishCandidates() const;
    AiArtResult buildFinalResult() const;
    QString currentProgressText() const;

    AppSettings* m_settings = nullptr;
    ai::AiService* m_service = nullptr;
    QTimer m_progressTimer;
    QElapsedTimer m_elapsed;

    bool m_busy = false;
    bool m_recognizingTheme = false;
    bool m_polishing = false;
    bool m_polishDone = false;
    bool m_thinking = false;
    int m_streamChars = 0;

    ReadableGrid m_grid;
    FontAsset m_font;
    std::shared_ptr<const DensityLexicon> m_lexicon;
    AiArtOptions m_options;
    QList<AiChunkPlan> m_chunks;
    int m_chunkCursor = 0;
    int m_completedChunks = 0;
    int m_failedChunks = 0;
    QVector<AiSpanState> m_states;
    QList<int> m_activePolishSpans;
    QString m_previousContext;
    QHash<QChar, double> m_extraCharDensity;
};

} // namespace characterart
Q_DECLARE_METATYPE(characterart::AiArtResult)
Q_DECLARE_METATYPE(characterart::AiThemeSuggestion)
