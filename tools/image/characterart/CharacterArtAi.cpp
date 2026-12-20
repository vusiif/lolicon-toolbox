#include "CharacterArtAi.h"
#include "OfflineWordArt.h"
#include "services/AppSettings.h"
#include <QBuffer>
#include <QJsonArray>
#include <QPainter>
#include <QSet>
#include <QTextBoundaryFinder>
#include <algorithm>
#include <cmath>

namespace characterart {
namespace {
QString styleInstruction(const QString& style) {
    if (style == QLatin1String("poem")) {
        return QStringLiteral("现代散文诗/现代诗风格，意象鲜明、节奏轻盈自然，句式流畅优美。");
    }
    if (style == QLatin1String("classical")) {
        return QStringLiteral("典雅古风辞赋/诗词散句风格，文辞凝练、意境悠远，避免生僻冷字。");
    }
    if (style == QLatin1String("casual")) {
        return QStringLiteral("轻松自然的现代随笔口吻，通俗易读、生动有趣。");
    }
    return QStringLiteral("流畅优美的现代简体中文散文风格，情景交融、语义连贯。");
}

QString toneSummary(const Span& span) {
    if (span.targetInk.isEmpty()) return QStringLiteral("balanced");
    double sum = 0.0;
    for (const double v : span.targetInk) sum += v;
    const double avg = sum / span.targetInk.size();
    if (avg >= 0.72) return QStringLiteral("dark-dense");
    if (avg <= 0.28) return QStringLiteral("light-sparse");
    return QStringLiteral("mid-contrast");
}

// Permissive normalization for AI replies: converts ASCII/ambiguous punctuation to strict full-width,
// strips whitespace, and drops stray unsupported tokens rather than discarding an entire chunk.
QStringList cleanAiSpanTokens(const FontAsset& font, const QString& raw) {
    QStringList out;
    if (!font.valid() || raw.isEmpty()) return out;

    // Normalize punctuation and filter character-by-character using normalizeSimplifiedText per token.
    // Fast path: try normalizing the whole string first (succeeds 99% of the time when AI follows rules).
    const auto whole = normalizeSimplifiedText(font, raw);
    if (whole.valid()) return whole.tokens;

    QTextBoundaryFinder finder(QTextBoundaryFinder::Grapheme, raw);
    finder.toStart();
    int start = 0;
    for (int end = finder.toNextBoundary(); end >= 0; end = finder.toNextBoundary()) {
        const QString piece = raw.mid(start, end - start);
        start = end;
        const auto single = normalizeSimplifiedText(font, piece);
        if (single.valid()) out.append(single.tokens);
    }
    return out;
}

bool isTrimPunct(const QString& tok) {
    if (tok.size() != 1) return false;
    switch (tok[0].unicode()) {
    case 0x3001: case 0x3002: case 0xFF0C: case 0xFF1B:
    case 0xFF1A: case 0xFF01: case 0xFF1F: case 0x30FB:
        return true;
    default:
        return false;
    }
}

QString draftSystemPrompt() {
    return QStringLiteral(
        "你是中文字符画文学创作者。你的任务是围绕用户提供的主题与文风，为图像前景的若干连续字格片段（spans）"
        "撰写人类可读、语义连贯的纯简体中文文本，并尽量贴合每个片段的明暗走势（profile）。\n"
        "严格遵守以下规则：\n"
        "1. 只返回合法 JSON 对象，格式固定为 {\"spans\": [{\"id\": 0, \"text\": \"...\"}, ...]}，不要输出解释或多余文本。\n"
        "2. 每个 span 的 text 必须且只能包含简体中文汉字与中文全角标点（如 ，。、；：！？「」『』（）《》），严禁出现英文字母、阿拉伯数字、空格或换行。\n"
        "3. 每个 span 的字数必须严格等于请求中该 span 的 length（1 个汉字或 1 个全角标点计 1 字）。\n"
        "4. 各 span 之间以及与 previous_context 之间尽量语义衔接、自然成句。\n"
        "5. profile 中每个数字 1~5 对应同位置字格的目标墨度：1=极浅（优先极简字如 一二八人十 或 标点 ，。、），"
        "2=较浅，3=中等，4=较深，5=极深（优先笔画繁密字如 繁墨霜露藏影梦静寒醒）。hints 给出同明暗走势的参考词，可按语境自由选用或另选贴切词语。");
}

QString polishSystemPrompt() {
    return QStringLiteral(
        "你是中文字符画明暗精修编辑。以下若干文本片段（spans）语义通顺，但部分位置的字形像素黑度与目标明暗走势（profile）误差较大。\n"
        "请只改写列出的这些片段，使其在保持与前后文（before_context / after_context）语义通顺的前提下，显著贴合目标 profile 的轻重笔画分布。\n"
        "严格遵守：\n"
        "1. 只返回合法 JSON 对象：{\"spans\": [{\"id\": 0, \"text\": \"...\"}, ...]}。\n"
        "2. 每条 text 必须为纯简体中文汉字与中文全角标点，严禁空格、换行、字母、数字。\n"
        "3. 每条 text 的字数必须严格等于对应的 length，不得多一字或少一字。\n"
        "4. profile 中 1=极浅（少画字或标点）、5=极深（繁画字），可优先参考 candidate_words 中语义自然的高匹配词进行同义替换。");
}

QString visionThemeSystemPrompt() {
    return QStringLiteral(
        "你是图像赏析与中文文学选题助手。请观察用户提供的图片缩略图，为后续的简体中文字符画创作提炼一个凝练、有画面感的主题与核心意象词。\n"
        "严格遵守：\n"
        "1. 只返回合法 JSON 对象：{\"theme\": \"...\", \"style\": \"prose|poem|classical|casual\", \"summary\": \"...\"}。\n"
        "2. theme 为 15~60 字左右的简体中文主题与 3~6 个画面意象关键词（例如：秋夜窗台上的橘猫，微风、月影、孤灯、柔毛）。\n"
        "3. style 必须从 prose（现代散文）、poem（现代诗）、classical（古风辞赋）、casual（轻松随笔）中选一个最契合画面的值。\n"
        "4. summary 用一句话客观简述画面主体。");
}
} // namespace

CharacterArtAi::CharacterArtAi(AppSettings* settings, QObject* parent)
    : QObject(parent), m_settings(settings), m_service(new ai::AiService(this)) {
    m_progressTimer.setInterval(500);
    connect(&m_progressTimer, &QTimer::timeout, this, [this] {
        if (m_busy) emit progressChanged(currentProgressText());
    });
    connect(m_service, &ai::AiService::completed, this, &CharacterArtAi::handleReply);
    connect(m_service, &ai::AiService::failed, this, &CharacterArtAi::handleFailure);
    connect(m_service, &ai::AiService::cancelled, this, &CharacterArtAi::handleCancelled);
    connect(m_service, &ai::AiService::progress, this, [this](const bool thinking, const int characters) {
        m_thinking = thinking;
        m_streamChars = characters;
        if (m_busy) emit progressChanged(currentProgressText());
    });
}

CharacterArtAi::~CharacterArtAi() {
    m_progressTimer.stop();
    m_service->disconnect(this);
    m_service->cancel();
}

bool CharacterArtAi::configured() const {
    return m_settings && ai::AiService::validate(m_settings->aiConfiguration()).isEmpty();
}

QString CharacterArtAi::targetSummary() const {
    if (!m_settings) return {};
    const auto cfg = m_settings->aiConfiguration();
    if (!ai::AiService::validate(cfg).isEmpty()) return {};
    return QStringLiteral("%1 · %2").arg(cfg.baseUrl.trimmed(), cfg.model.trimmed());
}

bool CharacterArtAi::canPolish() const {
    return !m_busy && !m_polishDone && configured() && m_grid.valid() &&
           m_lexicon && m_lexicon->valid() && !m_states.isEmpty() && !findPolishCandidates().isEmpty();
}

int CharacterArtAi::polishCandidateCount() const {
    if (m_polishDone || m_states.isEmpty()) return 0;
    return static_cast<int>(findPolishCandidates().size());
}

QList<AiChunkPlan> CharacterArtAi::planChunks(const ReadableGrid& grid) {
    QList<AiChunkPlan> chunks;
    if (!grid.valid() || grid.spans.isEmpty()) return chunks;

    int i = 0;
    const int n = static_cast<int>(grid.spans.size());
    while (i < n) {
        AiChunkPlan plan;
        plan.firstSpan = i;
        const int firstRow = grid.spans[i].row;
        while (i < n) {
            const Span& s = grid.spans[i];
            const int rowSpan = s.row - firstRow + 1;
            const bool wouldExceed = plan.spanCount > 0 &&
                                     (plan.cellCount + s.length > ChunkTargetCells ||
                                      rowSpan > MaxChunkRows ||
                                      plan.spanCount >= MaxChunkSpans);
            if (wouldExceed) break;
            plan.cellCount += s.length;
            ++plan.spanCount;
            ++i;
        }
        chunks.append(plan);
    }
    return chunks;
}

QString CharacterArtAi::densityProfileString(const Span& span) {
    QString out;
    out.reserve(span.length);
    for (const double ink : span.targetInk) {
        const int tier = DensityLexicon::tierForNormDensity(ink) + 1; // 1..5
        out.append(QChar('0' + tier));
    }
    return out;
}

QStringList CharacterArtAi::spanWordHints(const Span& span, const DensityLexicon& lexicon, const int limit) {
    QStringList hints;
    if (!lexicon.valid() || span.length < 2 || limit <= 0) return hints;
    QSet<QString> seen;

    // Sample up to 3 positions across the span (start, middle, end) for matching 2-4 char words.
    QList<int> sampleStarts{0};
    if (span.length >= 6) sampleStarts.append(span.length / 2 - 1);
    if (span.length >= 4) sampleStarts.append(std::max(0, span.length - 2));

    for (const int pos : sampleStarts) {
        for (const int wLen : {4, 2, 3}) {
            if (pos + wLen > span.length) continue;
            const auto cands = lexicon.candidatesForPattern(span.targetInk, pos, wLen, 4);
            for (const int idx : cands) {
                const QString& text = lexicon.words[idx].text;
                if (!seen.contains(text)) {
                    seen.insert(text);
                    hints.append(text);
                    if (hints.size() >= limit) return hints;
                }
            }
        }
    }
    return hints;
}

ai::Request CharacterArtAi::buildDraftRequest(const ReadableGrid& grid, const AiChunkPlan& chunk,
                                              const int chunkIndex, const int chunkTotal,
                                              const AiArtOptions& options,
                                              const DensityLexicon& lexicon,
                                              const QString& previousContext) {
    QJsonArray spansJson;
    for (int k = 0; k < chunk.spanCount; ++k) {
        const int idx = chunk.firstSpan + k;
        const Span& s = grid.spans[idx];
        QJsonArray hintsArr;
        for (const QString& h : spanWordHints(s, lexicon, 4)) hintsArr.append(h);
        spansJson.append(QJsonObject{
            {"id", idx},
            {"row", s.row},
            {"length", s.length},
            {"profile", densityProfileString(s)},
            {"tone", toneSummary(s)},
            {"hints", hintsArr}
        });
    }

    QJsonObject payload{
        {"task", "character_art_draft"},
        {"theme", options.theme.trimmed()},
        {"style", styleInstruction(options.style)},
        {"chunk", chunkIndex + 1},
        {"total_chunks", chunkTotal},
        {"previous_context", previousContext},
        {"spans", spansJson}
    };

    ai::Request req;
    req.systemPrompt = draftSystemPrompt();
    req.payload = payload;
    QList<int> expectedIds;
    expectedIds.reserve(chunk.spanCount);
    for (int k = 0; k < chunk.spanCount; ++k) expectedIds.append(chunk.firstSpan + k);
    req.acceptsReply = [expectedIds](const QJsonObject& json, bool) {
        return parseSpanMap(json, expectedIds).has_value();
    };
    return req;
}

ai::Request CharacterArtAi::buildPolishRequest(const ReadableGrid& grid,
                                               const QList<int>& spanIndices,
                                               const QVector<AiSpanState>& states,
                                               const AiArtOptions& options,
                                               const DensityLexicon& lexicon) {
    QJsonArray items;
    for (const int idx : spanIndices) {
        if (idx < 0 || idx >= grid.spans.size() || idx >= states.size()) continue;
        const Span& s = grid.spans[idx];
        QString beforeCtx;
        if (idx > 0) beforeCtx = states[idx - 1].tokens.join(QString()).right(16);
        QString afterCtx;
        if (idx + 1 < states.size()) afterCtx = states[idx + 1].tokens.join(QString()).left(16);
        QJsonArray candArr;
        for (const QString& h : spanWordHints(s, lexicon, 6)) candArr.append(h);
        items.append(QJsonObject{
            {"id", idx},
            {"length", s.length},
            {"current_text", states[idx].tokens.join(QString())},
            {"profile", densityProfileString(s)},
            {"current_mae", std::round(states[idx].mae * 1000.0) / 1000.0},
            {"before_context", beforeCtx},
            {"after_context", afterCtx},
            {"candidate_words", candArr}
        });
    }

    QJsonObject payload{
        {"task", "character_art_polish"},
        {"theme", options.theme.trimmed()},
        {"style", styleInstruction(options.style)},
        {"spans", items}
    };

    ai::Request req;
    req.systemPrompt = polishSystemPrompt();
    req.payload = payload;
    req.acceptsReply = [spanIndices](const QJsonObject& json, bool) {
        return parseSpanMap(json, spanIndices).has_value();
    };
    return req;
}

namespace {
std::optional<int> parseSpanIdValue(const QJsonValue& val) {
    if (val.isDouble()) {
        const double num = val.toDouble();
        if (num == std::floor(num) && num >= 0 && num <= 1000000) return static_cast<int>(num);
        return std::nullopt;
    }
    if (val.isString()) {
        bool ok = false;
        const int parsed = val.toString().trimmed().toInt(&ok);
        if (ok && parsed >= 0 && parsed <= 1000000) return parsed;
    }
    return std::nullopt;
}
} // namespace

std::optional<QHash<int, QString>> CharacterArtAi::parseSpanMap(const QJsonObject& json, const QList<int>& expectedIds) {
    QHash<int, QString> out;
    const auto spansVal = json.value(QStringLiteral("spans"));
    if (spansVal.isArray()) {
        const auto arr = spansVal.toArray();
        for (int i = 0; i < arr.size(); ++i) {
            const auto& entry = arr[i];
            if (entry.isObject()) {
                const auto obj = entry.toObject();
                const auto parsedId = parseSpanIdValue(obj.value(QStringLiteral("id")));
                QJsonValue textVal = obj.value(QStringLiteral("text"));
                if (!textVal.isString()) textVal = obj.value(QStringLiteral("content"));
                if (!parsedId || !textVal.isString()) continue;
                out.insert(*parsedId, textVal.toString());
            } else if (entry.isString()) {
                const int mappedId = i < expectedIds.size() ? expectedIds[i] : i;
                out.insert(mappedId, entry.toString());
            }
        }
    } else if (spansVal.isObject()) {
        const auto obj = spansVal.toObject();
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            bool ok = false;
            const int parsedId = it.key().trimmed().toInt(&ok);
            if (ok && parsedId >= 0 && parsedId <= 1000000 && it.value().isString()) {
                out.insert(parsedId, it.value().toString());
            }
        }
    } else {
        // Fallback: top-level numeric-key map {"0": "...", "1": "..."}.
        for (auto it = json.constBegin(); it != json.constEnd(); ++it) {
            bool ok = false;
            const int parsedId = it.key().trimmed().toInt(&ok);
            if (ok && parsedId >= 0 && parsedId <= 1000000 && it.value().isString()) {
                out.insert(parsedId, it.value().toString());
            }
        }
    }
    if (out.isEmpty()) return std::nullopt;
    return out;
}

QString CharacterArtAi::encodeVisionThumbnail(const QImage& image, QString* error) {
    if (image.isNull() || image.width() <= 0 || image.height() <= 0) {
        if (error) *error = tr("No valid image is loaded for theme recognition.");
        return {};
    }
    QImage opaque(image.size(), QImage::Format_RGB32);
    opaque.fill(Qt::white);
    {
        QPainter painter(&opaque);
        painter.drawImage(0, 0, image);
    }
    const QImage thumb = (opaque.width() > MaxVisionDimension || opaque.height() > MaxVisionDimension)
                             ? opaque.scaled(MaxVisionDimension, MaxVisionDimension, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                             : opaque;

    for (const int quality : {80, 65, 50, 35}) {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        if (!thumb.save(&buffer, "JPEG", quality)) {
            if (error) *error = tr("Could not encode thumbnail JPEG for AI vision.");
            return {};
        }
        if (bytes.size() <= MaxVisionJpegBytes) {
            return QStringLiteral("data:image/jpeg;base64,") + QString::fromLatin1(bytes.toBase64());
        }
    }
    if (error) *error = tr("Thumbnail exceeds the 128 KiB limit for AI vision.");
    return {};
}

ai::Request CharacterArtAi::buildVisionThemeRequest(const QString& imageDataUri) {
    ai::Request req;
    req.systemPrompt = visionThemeSystemPrompt();
    req.payload = QJsonObject{
        {"task", "character_art_vision_theme"},
        {"instruction", QStringLiteral("请识别图片主体、氛围与视觉意象，返回 JSON 格式的 theme、style 与 summary。")}
    };
    req.imageDataUri = imageDataUri;
    req.acceptsReply = [](const QJsonObject& json, bool) {
        return parseThemeSuggestion(json).has_value();
    };
    return req;
}

std::optional<AiThemeSuggestion> CharacterArtAi::parseThemeSuggestion(const QJsonObject& json) {
    const QString theme = json.value(QStringLiteral("theme")).toString().trimmed();
    if (theme.isEmpty()) return std::nullopt;
    AiThemeSuggestion out;
    out.theme = theme.left(MaxThemeUnits);
    const QString rawStyle = json.value(QStringLiteral("style")).toString().trimmed().toLower();
    if (rawStyle == QLatin1String("poem") || rawStyle == QLatin1String("classical") ||
        rawStyle == QLatin1String("casual") || rawStyle == QLatin1String("prose")) {
        out.style = rawStyle;
    } else {
        out.style = QStringLiteral("prose");
    }
    out.summary = json.value(QStringLiteral("summary")).toString().trimmed().left(200);
    return out;
}

void CharacterArtAi::recognizeTheme(const QImage& image) {
    if (m_busy) return;
    if (!configured()) {
        emit failed(tr("Configure the AI API address and model in Settings before using AI readable art."));
        return;
    }
    QString encodeError;
    const QString uri = encodeVisionThumbnail(image, &encodeError);
    if (uri.isEmpty()) {
        emit failed(encodeError.isEmpty() ? tr("Could not prepare image thumbnail.") : encodeError);
        return;
    }
    m_recognizingTheme = true;
    m_polishing = false;
    m_busy = true;
    m_thinking = false;
    m_streamChars = 0;
    m_elapsed.start();
    m_progressTimer.start();

    emit progressChanged(currentProgressText());
    m_service->request(m_settings->aiConfiguration(), buildVisionThemeRequest(uri));
}

void CharacterArtAi::startDraft(const ReadableGrid& grid, const FontAsset& font,
                                const std::shared_ptr<const DensityLexicon>& lexicon,
                                const AiArtOptions& options) {
    if (m_busy) return;
    if (!configured()) {
        emit failed(tr("Configure the AI API address and model in Settings before using AI readable art."));
        return;
    }
    const QString theme = options.theme.trimmed();
    if (theme.isEmpty() || theme.size() > MaxThemeUnits) {
        emit failed(tr("Enter a theme or keywords (up to 200 characters) for AI generation."));
        return;
    }
    if (!grid.valid() || grid.foregroundCells <= 0 || grid.spans.isEmpty()) {
        emit failed(tr("No foreground area detected. Adjust the blank threshold or invert the image."));
        return;
    }
    if (grid.foregroundCells > MaxAiForegroundCells) {
        emit failed(tr("Too many foreground cells (%1 > %2) for AI readable art. Reduce columns or raise the blank threshold.")
                        .arg(grid.foregroundCells)
                        .arg(MaxAiForegroundCells));
        return;
    }
    if (!font.valid() || !lexicon || !lexicon->valid()) {
        emit failed(tr("Font or density lexicon is not ready."));
        return;
    }

    const auto chunks = planChunks(grid);
    if (chunks.isEmpty() || chunks.size() > MaxRequestsPerRun) {
        emit failed(tr("Image requires too many AI requests (%1 > %2). Reduce columns and try again.")
                        .arg(chunks.size())
                        .arg(MaxRequestsPerRun));
        return;
    }

    m_grid = grid;
    m_font = font;
    m_lexicon = lexicon;
    m_options = options;
    m_options.theme = theme;
    m_chunks = chunks;
    m_chunkCursor = 0;
    m_completedChunks = 0;
    m_failedChunks = 0;
    m_states.clear();
    m_states.resize(grid.spans.size());
    for (int i = 0; i < grid.spans.size(); ++i) m_states[i].spanIndex = i;
    m_activePolishSpans.clear();
    m_previousContext.clear();
    m_polishing = false;
    m_polishDone = false;
    m_busy = true;
    m_thinking = false;
    m_streamChars = 0;
    m_elapsed.start();
    m_progressTimer.start();

    dispatchNextChunk();
}

void CharacterArtAi::startPolish() {
    if (!canPolish()) return;
    m_activePolishSpans = findPolishCandidates();
    if (m_activePolishSpans.isEmpty()) return;

    m_polishing = true;
    m_busy = true;
    m_thinking = false;
    m_streamChars = 0;
    m_elapsed.start();
    m_progressTimer.start();

    emit progressChanged(currentProgressText());
    const auto req = buildPolishRequest(m_grid, m_activePolishSpans, m_states, m_options, *m_lexicon);
    m_service->request(m_settings->aiConfiguration(), req);
}

void CharacterArtAi::cancel() {
    if (!m_busy) return;
    m_busy = false;
    m_recognizingTheme = false;
    m_polishing = false;
    m_progressTimer.stop();
    m_service->cancel();
}

void CharacterArtAi::reset() {
    m_progressTimer.stop();
    if (m_service->isBusy()) {
        m_service->disconnect(this);
        m_service->cancel();
        connect(m_service, &ai::AiService::completed, this, &CharacterArtAi::handleReply);
        connect(m_service, &ai::AiService::failed, this, &CharacterArtAi::handleFailure);
        connect(m_service, &ai::AiService::cancelled, this, &CharacterArtAi::handleCancelled);
        connect(m_service, &ai::AiService::progress, this, [this](const bool thinking, const int characters) {
            m_thinking = thinking;
            m_streamChars = characters;
            if (m_busy) emit progressChanged(currentProgressText());
        });
    }
    m_busy = false;
    m_recognizingTheme = false;
    m_polishing = false;
    m_polishDone = false;
    m_chunks.clear();
    m_chunkCursor = 0;
    m_completedChunks = 0;
    m_failedChunks = 0;
    m_states.clear();
    m_activePolishSpans.clear();
    m_previousContext.clear();
    m_grid = {};
}

void CharacterArtAi::dispatchNextChunk() {
    if (!m_busy || m_chunkCursor >= m_chunks.size()) return;
    m_thinking = false;
    m_streamChars = 0;
    emit progressChanged(currentProgressText());
    const auto req = buildDraftRequest(m_grid, m_chunks[m_chunkCursor], m_chunkCursor,
                                       static_cast<int>(m_chunks.size()),
                                       m_options, *m_lexicon, m_previousContext);
    m_service->request(m_settings->aiConfiguration(), req);
}

void CharacterArtAi::handleReply(const ai::Reply& reply) {
    if (!m_busy) return;
    if (m_recognizingTheme) {
        const auto suggestion = parseThemeSuggestion(reply.json);
        m_recognizingTheme = false;
        m_busy = false;
        m_progressTimer.stop();
        if (!suggestion) {
            emit failed(tr("The AI response did not include a valid theme suggestion. Enter a theme manually or try a multimodal model."));
            return;
        }
        emit themeRecognized(*suggestion);
        return;
    }

    QList<int> expectedIds;
    if (m_polishing) {
        expectedIds = m_activePolishSpans;
    } else if (m_chunkCursor < m_chunks.size()) {
        const auto& chunk = m_chunks[m_chunkCursor];
        expectedIds.reserve(chunk.spanCount);
        for (int k = 0; k < chunk.spanCount; ++k) expectedIds.append(chunk.firstSpan + k);
    }
    const auto parsed = parseSpanMap(reply.json, expectedIds);
    if (!parsed) {
        handleFailure(tr("The AI response did not match the required JSON spans format. Try another model."));
        return;
    }

    if (m_polishing) {
        applyPolishReply(*parsed);
        m_polishing = false;
        m_polishDone = true;
        m_busy = false;
        m_progressTimer.stop();
        emit completed(buildFinalResult());
        return;
    }

    applyDraftChunkReply(m_chunks[m_chunkCursor], *parsed);
    ++m_completedChunks;
    ++m_chunkCursor;
    if (m_chunkCursor < m_chunks.size()) {
        dispatchNextChunk();
        return;
    }

    m_busy = false;
    m_progressTimer.stop();
    emit completed(buildFinalResult());
}

void CharacterArtAi::handleFailure(const QString& message) {
    if (!m_busy) return;
    // Preserve already-paid Pass 1 chunks: if at least one earlier chunk succeeded,
    // degrade the failed chunk via offline DP fallback instead of discarding everything.
    if (!m_polishing && !m_recognizingTheme && m_completedChunks > 0 && m_chunkCursor < m_chunks.size()) {
        applyDraftChunkReply(m_chunks[m_chunkCursor], {});
        ++m_failedChunks;
        ++m_chunkCursor;
        if (m_failedChunks <= 2 && m_chunkCursor < m_chunks.size()) {
            dispatchNextChunk();
            return;
        }
        while (m_chunkCursor < m_chunks.size()) {
            applyDraftChunkReply(m_chunks[m_chunkCursor], {});
            ++m_chunkCursor;
        }
        m_busy = false;
        m_progressTimer.stop();
        emit completed(buildFinalResult());
        return;
    }
    m_busy = false;
    m_recognizingTheme = false;
    m_polishing = false;
    m_progressTimer.stop();
    emit failed(message);
}

void CharacterArtAi::handleCancelled() {
    m_busy = false;
    m_recognizingTheme = false;
    m_polishing = false;
    m_progressTimer.stop();
    emit cancelled();
}

QStringList CharacterArtAi::fallbackTokensForSlice(const Span& span, const int startOffset, const int length) const {
    QStringList out;
    if (length <= 0 || !m_lexicon || !m_lexicon->valid()) return out;

    // Build a 1-row mini ReadableGrid for this exact tail slice and solve via OfflineWordArt DP.
    ReadableGrid mini;
    mini.columns = length;
    mini.rows = 1;
    mini.foregroundCells = length;
    mini.usedThreshold = m_grid.usedThreshold;
    mini.mask.fill(true, length);
    mini.ink.fill(0.5, length);
    Span sub;
    sub.row = 0;
    sub.colStart = 0;
    sub.length = length;
    sub.targetInk = span.targetInk.mid(startOffset, length);
    mini.spans.append(sub);

    const OfflineWordOptions wo{.fluency = 0.45, .repeatPenalty = 0.5, .allowPunctuation = false};
    const auto solved = generateOfflineWordArt(mini, *m_lexicon, wo);
    if (solved.success() && solved.art.cells.size() == length) {
        return solved.art.cells;
    }

    // Ultimate deterministic safety net: pick nearest 1-char candidate per cell.
    for (int k = 0; k < length; ++k) {
        const auto cands = m_lexicon->candidatesForPattern(span.targetInk, startOffset + k, 1, 1);
        out.append(cands.isEmpty() ? QStringLiteral("一") : m_lexicon->words[cands.first()].text);
    }
    return out;
}

double CharacterArtAi::measureCharNormDensity(const QChar ch) {
    if (m_lexicon) {
        if (const auto it = m_lexicon->chars.constFind(ch); it != m_lexicon->chars.cend()) {
            return it->normDensity;
        }
    }
    if (const auto cached = m_extraCharDensity.constFind(ch); cached != m_extraCharDensity.cend()) {
        return *cached;
    }
    const QImage tile = renderTile(m_font, QString(ch), m_font.fullCell(), false);
    double norm = 0.5;
    if (!tile.isNull() && m_lexicon) {
        const double raw = tileDensity(tile);
        const double span = std::max(1e-6, m_lexicon->maxRawDensity - m_lexicon->minRawDensity);
        norm = std::clamp((raw - m_lexicon->minRawDensity) / span, 0.0, 1.0);
    }
    m_extraCharDensity.insert(ch, norm);
    return norm;
}

double CharacterArtAi::measureSpanMae(const Span& span, const QStringList& tokens) {
    if (span.length <= 0 || tokens.size() != span.length) return 1.0;
    double err = 0.0;
    for (int k = 0; k < span.length; ++k) {
        const double actual = tokens[k].isEmpty() ? 0.0 : measureCharNormDensity(tokens[k][0]);
        err += std::abs(actual - span.targetInk[k]);
    }
    return err / span.length;
}

void CharacterArtAi::applyDraftChunkReply(const AiChunkPlan& chunk, const QHash<int, QString>& map) {
    QString chunkTail;
    for (int k = 0; k < chunk.spanCount; ++k) {
        const int idx = chunk.firstSpan + k;
        const Span& span = m_grid.spans[idx];
        AiSpanState& state = m_states[idx];
        state.spanIndex = idx;
        state.fromFallback = false;
        state.lengthAdjusted = false;
        state.polished = false;

        QStringList cleaned;
        if (const auto it = map.constFind(idx); it != map.cend()) {
            cleaned = cleanAiSpanTokens(m_font, *it);
        }

        const int got = static_cast<int>(cleaned.size());
        const int need = span.length;
        if (got == need) {
            state.tokens = std::move(cleaned);
        } else if (got > 0 && (std::abs(got - need) <= 3 || got * 2 >= need)) {
            // Small drift: repair deterministically while keeping AI's prose intact.
            state.lengthAdjusted = true;
            if (got > need) {
                // Prefer dropping trailing punctuation before trimming characters.
                while (cleaned.size() > need && isTrimPunct(cleaned.last())) cleaned.removeLast();
                if (cleaned.size() > need) cleaned = cleaned.mid(0, need);
            } else {
                const auto tail = fallbackTokensForSlice(span, got, need - got);
                cleaned.append(tail);
            }
            state.tokens = std::move(cleaned);
        } else {
            // Missing or severely drifted span: fill this span cleanly via OfflineWordArt DP.
            state.fromFallback = true;
            state.tokens = fallbackTokensForSlice(span, 0, need);
        }

        state.mae = measureSpanMae(span, state.tokens);
        chunkTail += state.tokens.join(QString());
    }
    m_previousContext = chunkTail.right(24);
}

void CharacterArtAi::applyPolishReply(const QHash<int, QString>& map) {
    for (const int idx : m_activePolishSpans) {
        if (idx < 0 || idx >= m_grid.spans.size() || idx >= m_states.size()) continue;
        const auto it = map.constFind(idx);
        if (it == map.cend()) continue;

        const Span& span = m_grid.spans[idx];
        AiSpanState& state = m_states[idx];
        const QStringList candidate = cleanAiSpanTokens(m_font, *it);
        // Pass 2 requires strict exact length match and strictly lower Sarasa density error (monotonic guard).
        if (candidate.size() != span.length) continue;
        const double newMae = measureSpanMae(span, candidate);
        if (newMae < state.mae - 0.005) {
            state.tokens = candidate;
            state.mae = newMae;
            state.fromFallback = false;
            state.lengthAdjusted = false;
            state.polished = true;
        }
    }
}

QList<int> CharacterArtAi::findPolishCandidates() const {
    QList<QPair<int, double>> ranked;
    for (int i = 0; i < m_states.size() && i < m_grid.spans.size(); ++i) {
        if (m_grid.spans[i].length < 2) continue;
        if (m_states[i].mae >= PolishMaeThreshold) {
            ranked.append({i, m_states[i].mae});
        }
    }
    std::ranges::sort(ranked, [](const auto& a, const auto& b) {
        return a.second == b.second ? a.first < b.first : a.second > b.second;
    });
    QList<int> out;
    const int limit = std::min<int>(MaxPolishSpans, static_cast<int>(ranked.size()));
    out.reserve(limit);
    for (int i = 0; i < limit; ++i) out.append(ranked[i].first);
    std::ranges::sort(out);
    return out;
}

AiArtResult CharacterArtAi::buildFinalResult() const {
    AiArtResult res;
    res.foregroundCells = m_grid.foregroundCells;
    res.totalSpans = static_cast<int>(m_grid.spans.size());
    res.usedThreshold = m_grid.usedThreshold;
    res.polishDone = m_polishDone;

    const int totalCells = m_grid.rows * m_grid.columns;
    res.art.columns = m_grid.columns;
    res.art.rows = m_grid.rows;
    res.art.cells = QList<QString>(totalCells, QString(FullWidthSpace));

    double sumAbsErr = 0.0;
    double sumTarget = 0.0;
    double sumActual = 0.0;
    double sumTargetSq = 0.0;
    double sumActualSq = 0.0;
    double sumCross = 0.0;
    int metricCount = 0;

    for (int i = 0; i < m_grid.spans.size() && i < m_states.size(); ++i) {
        const Span& span = m_grid.spans[i];
        const AiSpanState& state = m_states[i];
        if (state.fromFallback) ++res.fallbackSpans;
        else ++res.aiSpans;
        if (state.lengthAdjusted) ++res.adjustedSpans;
        if (state.polished) ++res.polishedSpans;

        for (int k = 0; k < span.length && k < state.tokens.size(); ++k) {
            const QString& tok = state.tokens[k];
            res.art.cells[span.row * m_grid.columns + span.colStart + k] = tok;
            double actual = 0.5;
            if (!tok.isEmpty()) {
                if (m_lexicon && m_lexicon->chars.contains(tok[0])) actual = m_lexicon->chars.value(tok[0]).normDensity;
                else if (m_extraCharDensity.contains(tok[0])) actual = m_extraCharDensity.value(tok[0]);
            }
            const double target = span.targetInk[k];
            sumAbsErr += std::abs(actual - target);
            sumTarget += target;
            sumActual += actual;
            sumTargetSq += target * target;
            sumActualSq += actual * actual;
            sumCross += target * actual;
            ++metricCount;
        }
    }

    if (metricCount > 0) {
        res.meanAbsError = sumAbsErr / metricCount;
        const double meanT = sumTarget / metricCount;
        const double meanA = sumActual / metricCount;
        const double varT = std::max(0.0, sumTargetSq / metricCount - meanT * meanT);
        const double varA = std::max(0.0, sumActualSq / metricCount - meanA * meanA);
        const double denom = std::sqrt(varT * varA);
        res.correlation = denom > 1e-9 ? std::clamp((sumCross / metricCount - meanT * meanA) / denom, -1.0, 1.0) : 0.0;
    }

    res.polishCandidateCount = polishCandidateCount();
    res.art.text.reserve(totalCells + m_grid.rows);
    for (int y = 0; y < m_grid.rows; ++y) {
        if (y) res.art.text += '\n';
        for (int x = 0; x < m_grid.columns; ++x) {
            res.art.text += res.art.cells[y * m_grid.columns + x];
        }
    }
    return res;
}

QString CharacterArtAi::currentProgressText() const {
    const qint64 secs = m_elapsed.isValid() ? m_elapsed.elapsed() / 1000 : 0;
    const QString phase = m_thinking ? tr("thinking") : tr("reply");
    if (m_recognizingTheme) {
        return tr("AI analyzing image thumbnail (%1 s, %2 chars %3)…")
            .arg(secs)
            .arg(m_streamChars)
            .arg(phase);
    }
    if (m_polishing) {
        return tr("AI Pass 2 polishing %1 spans (%2 s, %3 chars %4)…")
            .arg(m_activePolishSpans.size())
            .arg(secs)
            .arg(m_streamChars)
            .arg(phase);
    }
    return tr("AI Pass 1 drafting chunk %1 / %2 (%3 s, %4 chars %5)…")
        .arg(m_chunkCursor + 1)
        .arg(m_chunks.size())
        .arg(secs)
        .arg(m_streamChars)
        .arg(phase);
}

} // namespace characterart
