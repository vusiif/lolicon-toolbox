#include "AiService.h"
#include <QCoreApplication>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
namespace ai {
namespace {
constexpr qsizetype MaxResponseBytes = 1024 * 1024;
constexpr qsizetype MaxTextRequestBytes = 128 * 1024;
constexpr qsizetype MaxMultimodalRequestBytes = 256 * 1024;
constexpr qsizetype MaxImageDataUriChars = 192 * 1024;
constexpr int EarlyNonJsonAbortChars = 200;
constexpr int MiMoRepairThinkingMs = 60000;
bool validImageDataUri(const QString& uri) {
    if (uri.isEmpty() || uri.size() > MaxImageDataUriChars) return false;
    return uri.startsWith(QLatin1String("data:image/jpeg;base64,")) ||
           uri.startsWith(QLatin1String("data:image/png;base64,"));
}
QString stripLeadingThinkBlocks(QString text) {
    while (true) {
        text = text.trimmed();
        if (!text.startsWith(QLatin1String("<think>"), Qt::CaseInsensitive)) break;
        const qsizetype close = text.indexOf(QLatin1String("</think>"), 7, Qt::CaseInsensitive);
        if (close < 0) return {}; // still inside an unclosed <think> tag
        text = text.mid(close + 8);
    }
    return text.trimmed();
}
bool shouldAbortNonJsonStream(const QString& streamText) {
    const QString trimmed = streamText.trimmed();
    if (trimmed.isEmpty()) return false;
    if (trimmed.startsWith(QLatin1String("<think>"), Qt::CaseInsensitive) &&
        !trimmed.contains(QLatin1String("</think>"), Qt::CaseInsensitive)) {
        return false;
    }
    const QString visible = stripLeadingThinkBlocks(trimmed);
    return visible.size() >= EarlyNonJsonAbortChars && !visible.contains(QLatin1Char('{'));
}
std::optional<QJsonObject> parseJsonObjectText(const QString& raw) {
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(raw.toUtf8(), &error);
    if (error.error == QJsonParseError::NoError && document.isObject()) return document.object();
    return std::nullopt;
}
std::optional<QJsonObject> extractBalancedJsonObject(const QString& text) {
    qsizetype searchFrom = 0;
    while (searchFrom < text.size()) {
        const qsizetype start = text.indexOf(QLatin1Char('{'), searchFrom);
        if (start < 0) return std::nullopt;
        int depth = 0;
        bool inString = false;
        bool escaped = false;
        qsizetype end = -1;
        for (qsizetype i = start; i < text.size(); ++i) {
            const QChar ch = text[i];
            if (inString) {
                if (escaped) { escaped = false; }
                else if (ch == QLatin1Char('\\')) { escaped = true; }
                else if (ch == QLatin1Char('"')) { inString = false; }
                continue;
            }
            if (ch == QLatin1Char('"')) { inString = true; }
            else if (ch == QLatin1Char('{')) { ++depth; }
            else if (ch == QLatin1Char('}')) {
                --depth;
                if (depth == 0) { end = i; break; }
            }
        }
        if (end < 0) return std::nullopt; // truncated JSON object must still be rejected
        if (const auto parsed = parseJsonObjectText(text.mid(start, end - start + 1))) return parsed;
        searchFrom = start + 1;
    }
    return std::nullopt;
}
std::optional<QJsonObject> extractJsonObject(const QString& content) {
    const QString cleaned = stripLeadingThinkBlocks(content);
    if (cleaned.isEmpty()) return std::nullopt;
    if (const auto direct = parseJsonObjectText(cleaned)) return direct;
    // Try extracting from any Markdown fenced code block (handles preamble/postscript & case-insensitive ```JSON).
    qsizetype fencePos = 0;
    while ((fencePos = cleaned.indexOf(QLatin1String("```"), fencePos)) >= 0) {
        const qsizetype lineEnd = cleaned.indexOf(QLatin1Char('\n'), fencePos + 3);
        if (lineEnd < 0) break;
        const qsizetype closeFence = cleaned.indexOf(QLatin1String("```"), lineEnd + 1);
        if (closeFence < 0) break;
        if (const auto fenced = parseJsonObjectText(cleaned.mid(lineEnd + 1, closeFence - lineEnd - 1).trimmed())) {
            return fenced;
        }
        fencePos = closeFence + 3;
    }
    return extractBalancedJsonObject(cleaned);
}
bool mimo(const Configuration& c) {
    const auto host = QUrl(c.baseUrl.trimmed(), QUrl::StrictMode).host().toLower();
    const auto model = c.model.trimmed().toLower();
    return host == "xiaomimimo.com" || host.endsWith(".xiaomimimo.com") ||
           model == "mimo-v2.6-flash" || model == "mimo-v2.6-pro" || model == "mimo-v2.6-pro-ultraspeed";
}
bool glmFlash(const Configuration& c) {
    return QUrl(c.baseUrl.trimmed(), QUrl::StrictMode).host().compare("open.bigmodel.cn", Qt::CaseInsensitive) == 0 &&
           c.model.trimmed().compare("glm-5.3-flash", Qt::CaseInsensitive) == 0;
}
bool deepseek(const Configuration& c) {
    return QUrl(c.baseUrl.trimmed(), QUrl::StrictMode).host().compare("api.deepseek.com", Qt::CaseInsensitive) == 0;
}
std::optional<Reply> parseReplyObject(const QJsonObject& outer, const bool allowOutputLimited) {
    if (outer.contains("error")) return {};
    const auto choices = outer.value("choices").toArray();
    if (choices.isEmpty()) return {};
    const auto choice = choices.first().toObject();
    const bool limited = choice.value("finish_reason").toString() == "length";
    if ((limited && !allowOutputLimited) || choice.value("finish_reason").toString() == "content_filter") return {};
    const auto content = choice.value("message").toObject().value("content");
    if (!content.isString()) return {};
    const auto extracted = extractJsonObject(content.toString());
    if (!extracted) return {};
    return Reply{.json = *extracted, .outputLimited = limited};
}
}
QString validateBaseUrl(const QString& baseUrl) {
    const QUrl url(baseUrl.trimmed(), QUrl::StrictMode);
    const auto host = url.host();
    if (const bool local = host == "localhost" || QHostAddress(host).isLoopback();
        !url.isValid() || host.isEmpty() || !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment() ||
        (url.scheme() != "https" && !(url.scheme() == "http" && local))) {
        return AiService::tr("Use an HTTPS API address. HTTP is allowed only for localhost. Credentials, query strings and fragments are not allowed in the address.");
    }
    return {};
}
QString validateApiKey(const QString& apiKey, const bool allowEmpty) {
    if ((!allowEmpty && apiKey.trimmed().isEmpty()) || apiKey.size() > 8192 ||
        std::ranges::any_of(apiKey, [](const QChar ch) { return ch.category() == QChar::Other_Control; })) {
        return allowEmpty
            ? AiService::tr("The API key contains invalid control characters or exceeds the maximum length.")
            : QCoreApplication::translate("speech::MiMoTtsService", "Enter a valid API key in Settings.");
    }
    return {};
}
QString validateModel(const QString& model, const bool allowWhitespace, const QString& invalidMessage) {
    if (model.trimmed().isEmpty() || model.size() > 256 ||
        std::ranges::any_of(model, [allowWhitespace](const QChar ch) {
            return ch.category() == QChar::Other_Control || (!allowWhitespace && ch.isSpace());
        })) {
        return invalidMessage;
    }
    return {};
}
QUrl chatCompletionsEndpoint(const QString& baseUrl) {
    QUrl result(baseUrl.trimmed(), QUrl::StrictMode);
    if (!result.isValid()) return {};
    auto path = result.path();
    while (path.endsWith('/')) path.chop(1);
    if (!path.endsWith("/chat/completions")) path += "/chat/completions";
    result.setPath(path);
    return result;
}
std::optional<Suggestion> parseSuggestion(const QJsonObject& o, const int candidateCount) {
    Suggestion result;
    result.status = o.value("status").toString();
    result.confidence = o.value("confidence").toString();
    result.reason = o.value("reason").toString();
    const auto text = o.value("recovered_text"), selected = o.value("selected_candidate");
    if ((result.status != "recovered" && result.status != "uncertain") ||
        !QStringList{"high", "medium", "low", "unknown"}.contains(result.confidence) || result.reason.trimmed().isEmpty() ||
        (!text.isString() && !text.isNull()) || (!selected.isDouble() && !selected.isNull())) return {};
    result.text = text.toString();
    if (result.status == "recovered" && result.text.isEmpty()) return {};
    if (selected.isDouble()) {
        const auto number = selected.toDouble();
        if (number != std::floor(number) || number < 1 || number > candidateCount) return {};
        result.selectedCandidate = static_cast<int>(number) - 1;
    }
    if (!o.value("guessed_spans").isArray()) return {};
    for (const auto& value : o.value("guessed_spans").toArray()) {
        if (!value.isObject()) return {};
        const auto span = value.toObject();
        if (!span.value("text").isString() || !span.value("reason").isString()) return {};
        result.guesses << span.value("text").toString() + ": " + span.value("reason").toString();
    }
    return result;
}

AiService::AiService(QObject* parent, const int timeoutMs) : QObject(parent), m_timeoutMs(timeoutMs) {
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, [this] {
        if (!m_reply) return;
        m_thinkingDeadlineHit = m_mimoRetry && m_reasoningCharacters > 0 && m_streamText.trimmed().isEmpty();
        m_abortReason = tr("AI request timed out.");
        m_reply->abort();
    });
}
AiService::~AiService() {
    if (m_reply) { static_cast<void>(m_reply->disconnect(this)); m_reply->abort(); }
}
QString AiService::languageName(const QString& locale) {
    if (locale == "zh_CN") return QStringLiteral("Simplified Chinese");
    if (locale == "zh_TW") return QStringLiteral("Traditional Chinese");
    return QStringLiteral("English");
}
QString AiService::validate(const Configuration& c) {
    if (const auto err = validateBaseUrl(c.baseUrl); !err.isEmpty()) return err;
    if (const auto err = validateModel(c.model, true, tr("Enter a valid model name in Settings.")); !err.isEmpty()) return err;
    if (const auto err = validateApiKey(c.apiKey, true); !err.isEmpty()) return err;
    return {};
}
QUrl AiService::endpoint(const QString& base) { return chatCompletionsEndpoint(base); }
QUrl AiService::modelsEndpoint(const QString& base) {
    QUrl result(base.trimmed(), QUrl::StrictMode);
    if (!result.isValid()) return {};
    auto path = result.path();
    while (path.endsWith('/')) path.chop(1);
    if (path.endsWith("/chat/completions")) path.chop(QString("/chat/completions").size());
    if (!path.endsWith("/models")) path += "/models";
    result.setPath(path); return result;
}
void AiService::listModels(const Configuration& config) {
    if (isBusy()) {
        // Do not emit failed() while another reply is in flight: doing so would violate
        // the single-terminal-signal-per-request contract and fire failed() while isBusy().
        qWarning("AiService::listModels ignored while a request is already running.");
        return;
    }
    m_outputLimited = false;
    m_reasoningRepeated = false; m_reasoningGuard.reset(); m_streamText.clear();
    m_previousReasoning.clear(); m_mimoRetry.reset(); m_usedThinkingFallback = false;
    auto c = config; c.model = "model-list"; // No model ID is needed for discovery.
    if (const auto error = validate(c); !error.isEmpty()) { emit failed(error); return; }
    send(c, {}, true);
}
void AiService::read() {
    if (!m_reply || !m_reply->isOpen() || !m_abortReason.isEmpty() || m_streamDone) return;
    // A stream wraps every token in its own JSON event, and reasoning models stream
    // their reasoning too: the raw bytes say little about the reply's size. Once
    // streaming, readEvents() limits the content and the reasoning instead.
    if (m_streaming) { readEvents(m_reply->readAll()); return; }
    m_body += m_reply->read(MaxResponseBytes + 1 - m_body.size());
    if (const auto status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        !m_listingModels && status >= 200 && status < 300 &&
        (m_reply->header(QNetworkRequest::ContentTypeHeader).toString().startsWith(QLatin1String("text/event-stream"), Qt::CaseInsensitive) || m_body.startsWith("data:"))) {
        m_streaming = true;
        const auto* streamReply = m_reply.data();
        const auto start = m_body; m_body.clear();
        readEvents(start);
        if (m_reply == streamReply && m_abortReason.isEmpty() && !m_streamDone) readEvents(m_reply->readAll());
        return;
    }
    if (m_body.size() > MaxResponseBytes) {
        m_abortReason = tr("AI response exceeded the 1 MiB limit."); m_reply->abort(); return;
    }
}
void AiService::readEvents(const QByteArray& bytes) {
    m_eventBuffer += bytes;
    const auto abortLarge = [this] { m_abortReason = tr("AI response exceeded the 1 MiB limit."); m_reply->abort(); };
    while (true) {
        if (!m_reply || m_cancelled || !m_abortReason.isEmpty()) return;
        // Content as for a plain reply; reasoning is not shown, so allow it more.
        if (m_streamText.size() * 2 > MaxResponseBytes || m_reasoningCharacters > 2 * MaxResponseBytes) { abortLarge(); return; }
        auto end = m_eventBuffer.indexOf("\n\n");
        const auto crlf = m_eventBuffer.indexOf("\r\n\r\n");
        int separator = 2;
        if (crlf >= 0 && (end < 0 || crlf < end)) { end = crlf; separator = 4; }
        if (end < 0) {
            if (m_eventBuffer.size() > MaxResponseBytes) abortLarge();  // one event that never ends
            return;
        }
        const auto event = m_eventBuffer.left(end); m_eventBuffer.remove(0, end + separator);
        QByteArray data;
        for (auto line : event.split('\n')) {
            if (line.endsWith('\r')) line.chop(1);
            if (!line.startsWith("data:")) continue;
            line.remove(0, 5); if (line.startsWith(' ')) line.remove(0, 1);
            if (!data.isEmpty()) data += '\n'; data += line;
        }
        if (data.isEmpty()) continue;
        if (data.trimmed() == "[DONE]") { m_streamDone = true; m_reply->abort(); return; }
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(data, &error);
        if (error.error != QJsonParseError::NoError || !document.isObject() || document.object().contains("error")) {
            m_abortReason = tr("The AI stream contained an invalid response."); m_reply->abort(); return;
        }
        const auto used = document.object().value("usage").toObject().value("completion_tokens");
        if (used.isDouble() && used.toDouble() >= 0 && used.toDouble() <= std::numeric_limits<int>::max()) m_completionTokens = used.toInt(-1);
        const auto choices = document.object().value("choices").toArray();
        if (choices.isEmpty()) continue;
        const auto choice = choices.first().toObject(), delta = choice.value("delta").toObject();
        const auto reasoning = delta.value("reasoning_content").toString();
        const auto content = delta.value("content").toString();
        const bool waitingForMiMoAnswer = m_mimoRetry && m_streamText.trimmed().isEmpty();
        m_reasoningCharacters += reasoning.size();
        m_streamText += content;
        if (m_streamText.size() * 2 > MaxResponseBytes || m_reasoningCharacters > 2 * MaxResponseBytes) { abortLarge(); return; }
        if (!content.isEmpty() && shouldAbortNonJsonStream(m_streamText)) {
            m_abortReason = tr("AI started replying in plain text instead of JSON; stopped early to save tokens.");
            m_reply->abort();
            return;
        }
        // Progress refreshes an inactivity timeout, not an absolute thinking
        // budget. Heartbeats alone do not keep a silent request alive.
        if (waitingForMiMoAnswer) {
            if (!m_streamText.trimmed().isEmpty()) m_timeout.start(m_timeoutMs);
        } else if (!reasoning.isEmpty() || !content.isEmpty()) m_timeout.start();
        const bool repeated = m_reasoningGuard.append(reasoning);
        if (repeated && m_streamText.trimmed().isEmpty()) {
            m_reasoningRepeated = true;
            m_abortReason = tr("AI reasoning repeatedly echoed long passages without answering. The request and pending queue were stopped. Received text and local results were kept.");
            m_reply->abort(); return;
        }
        if (choice.value("finish_reason").isString()) m_finishReason = choice.value("finish_reason").toString();
        if (!m_streamText.isEmpty()) emit progress(false, m_streamText.size());
        else if (!reasoning.isEmpty()) emit progress(true, m_reasoningCharacters);
    }
}
QStringList AiService::reasoningEfforts(const Configuration& c) {
    if (glmFlash(c)) return QStringList{"low", "high", "max"};
    if (deepseek(c)) return QStringList{"off", "low", "high", "max"};
    if (mimo(c)) return QStringList{"off", "on"};
    return {};
}
QString AiService::effectiveReasoningOption(const Configuration& c) {
    if (glmFlash(c)) return reasoningEfforts(c).contains(c.reasoningEffort) ? c.reasoningEffort : QStringLiteral("low");
    if (deepseek(c)) {
        if (!c.thinking) return QStringLiteral("off");
        return QStringList{"low", "high", "max"}.contains(c.reasoningEffort) ? c.reasoningEffort : QStringLiteral("high");
    }
    if (mimo(c)) return c.thinking ? QStringLiteral("on") : QStringLiteral("off");
    return {};
}
Configuration AiService::withReasoningOption(Configuration c, const QString& option) {
    if (glmFlash(c)) {
        c.thinking = false;
        c.reasoningEffort = reasoningEfforts(c).contains(option) ? option : QStringLiteral("low");
    } else if (deepseek(c)) {
        if (QStringList{"low", "high", "max"}.contains(option)) {
            c.thinking = true;
            c.reasoningEffort = option;
        } else {
            c.thinking = false;
            c.reasoningEffort = QStringLiteral("off");
        }
    } else if (mimo(c)) {
        c.thinking = (option == QLatin1String("on"));
        c.reasoningEffort = c.thinking ? QStringLiteral("on") : QStringLiteral("off");
    }
    return c;
}
QString AiService::reasoningOptionLabel(const QString& option) {
    if (option == QLatin1String("off")) return tr("Off");
    if (option == QLatin1String("on")) return tr("On (bounded)");
    if (option == QLatin1String("low")) return tr("Low");
    if (option == QLatin1String("high")) return tr("High");
    if (option == QLatin1String("max")) return tr("Maximum");
    return option;
}
QByteArray AiService::requestBody(const Configuration& c, const QJsonArray& messages, const bool boundedThinking) {
    QJsonObject body{{"model", c.model.trimmed()}, {"messages", messages}, {"stream", true}};
    if (mimo(c)) {
        body.insert("thinking", QJsonObject{{"type", c.thinking ? "enabled" : "disabled"}});
        if (c.thinking && boundedThinking) body.insert("max_completion_tokens", MiMoRepairMaxOutput);
        if (!c.thinking) body.insert("response_format", QJsonObject{{"type", "json_object"}});
    } else if (deepseek(c)) {
        if (!c.thinking) {
            body.insert("thinking", QJsonObject{{"type", "disabled"}});
            body.insert("response_format", QJsonObject{{"type", "json_object"}});
        } else if (QStringList{"low", "high", "max"}.contains(c.reasoningEffort)) {
            body.insert("reasoning_effort", c.reasoningEffort);
        }
    }
    // Only a verified endpoint/model gets provider-specific controls. GLM 5.3
    // Flash cannot disable thinking; use its documented low effort for the
    // normal path instead of silently inheriting the max default.
    // Unknown compatible endpoints retain their own parameter contract.
    if (glmFlash(c)) {
        body.insert("thinking", QJsonObject{{"type", "enabled"}});
        if (!c.thinking) body.insert("reasoning_effort", reasoningEfforts(c).contains(c.reasoningEffort) ? c.reasoningEffort : "low");
        // Let the model finish naturally, up to its documented service ceiling.
        // A usage estimate must never be reused as a generation cutoff.
        body.insert("max_tokens", GlmMaxOutput);
        body.insert("response_format", QJsonObject{{"type", "json_object"}});
    }
    return QJsonDocument(body).toJson(QJsonDocument::Compact);
}
void AiService::request(const Configuration& c, const Request& req) {
    if (isBusy()) {
        // Do not emit failed() while another reply is in flight: doing so would violate
        // the single-terminal-signal-per-request contract and fire failed() while isBusy().
        qWarning("AiService::request ignored while a request is already running.");
        return;
    }
    m_outputLimited = false;
    m_reasoningRepeated = false; m_reasoningGuard.reset(); m_streamText.clear();
    m_previousReasoning.clear(); m_mimoRetry.reset(); m_usedThinkingFallback = false;
    if (const auto error = validate(c); !error.isEmpty()) { emit failed(error); return; }
    const bool hasImage = !req.imageDataUri.isEmpty();
    if (hasImage && !validImageDataUri(req.imageDataUri)) {
        emit failed(tr("Invalid or oversized image attachment for AI request."));
        return;
    }
    const auto prompt = hasImage ? messages(req.systemPrompt, req.payload, req.imageDataUri)
                                 : messages(req.systemPrompt, req.payload);
    const auto body = requestBody(c, prompt, req.boundedThinking);
    const qsizetype maxBytes = hasImage ? MaxMultimodalRequestBytes : MaxTextRequestBytes;
    if (body.size() > maxBytes) { emit failed(tr("AI request is too large. Analyze a smaller section.")); return; }
    m_hasImage = hasImage;
    m_allowOutputLimited = req.allowOutputLimited;
    m_acceptsReply = req.acceptsReply;
    if (req.boundedThinking && c.thinking && mimo(c)) {
        auto fallback = c; fallback.thinking = false;
        m_mimoRetry.emplace(Retry{fallback, requestBody(fallback, prompt, true)});
    }
    auto transport = c;
    // This model reasons even in low mode; use the reasoning timeout rather
    // than the ordinary 90-second timeout without changing its wire options.
    if (glmFlash(c)) transport.thinking = true;
    send(transport, body, false);
}
QJsonArray AiService::messages(const QString& systemPrompt, const QJsonObject& payload) {
    return {
        QJsonObject{{"role", "system"}, {"content", systemPrompt}},
        QJsonObject{{"role", "user"}, {"content", QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))}}
    };
}
QJsonArray AiService::messages(const QString& systemPrompt, const QJsonObject& payload, const QString& imageDataUri) {
    if (imageDataUri.isEmpty()) return messages(systemPrompt, payload);
    const QJsonArray parts{
        QJsonObject{{"type", "text"}, {"text", QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Compact))}},
        QJsonObject{{"type", "image_url"}, {"image_url", QJsonObject{{"url", imageDataUri}}}}
    };
    return {
        QJsonObject{{"role", "system"}, {"content", systemPrompt}},
        QJsonObject{{"role", "user"}, {"content", parts}}
    };
}
void AiService::send(const Configuration& c, const QByteArray& body, const bool models) {
    m_listingModels = models;
    QNetworkRequest request(models ? modelsEndpoint(c.baseUrl) : endpoint(c.baseUrl));
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    if (!models) request.setRawHeader("Accept", "text/event-stream, application/json");
    if (!c.apiKey.isEmpty()) request.setRawHeader("Authorization", "Bearer " + c.apiKey.toUtf8());
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    const int transportTimeoutMs = c.thinking && !models ? std::max(m_timeoutMs, 10 * 60 * 1000) : m_timeoutMs;
    request.setTransferTimeout(transportTimeoutMs);
    m_body.clear(); m_abortReason.clear(); m_cancelled = false;
    m_eventBuffer.clear(); m_streamText.clear(); m_finishReason.clear();
    m_streaming = false; m_streamDone = false; m_reasoningCharacters = 0;
    m_completionTokens = -1;
    m_thinkingDeadlineHit = false;
    m_reply = models ? m_network.get(request) : m_network.post(request, body);
    m_reply->setReadBufferSize(64 * 1024);
    connect(m_reply, &QNetworkReply::readyRead, this, &AiService::read);
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data()] {
        if (m_reply != reply) return;
        read();
        if (m_reply != reply) return;
        m_timeout.stop();
        const auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto networkError = reply->error();
        m_reply.clear(); reply->deleteLater();
        auto fallback = std::exchange(m_mimoRetry, std::nullopt);
        const auto retryWithoutThinking = [this, &fallback] {
            if (!fallback) return false;
            m_previousReasoning = m_reasoningGuard.tail();
            m_reasoningGuard.reset(); m_reasoningRepeated = m_outputLimited = false;
            m_usedThinkingFallback = true;
            send(fallback->configuration, fallback->body, false);
            return true;
        };
        if (m_cancelled) { emit cancelled(); return; }
        if (!m_abortReason.isEmpty()) {
            if ((m_thinkingDeadlineHit || m_reasoningRepeated) && retryWithoutThinking()) return;
            emit failed(m_abortReason); return;
        }
        if (networkError == QNetworkReply::TimeoutError) { emit failed(tr("AI request timed out.")); return; }
        // Never display server error bodies: they may echo credentials or text.
        if (status == 401 || status == 403) { emit failed(tr("API authorization failed. Check the API key and model permissions.")); return; }
        if (status == 429) { emit failed(tr("API rate limit or quota exceeded.")); return; }
        if (status == 400) {
            emit failed(m_hasImage
                ? tr("The AI service rejected the image request (HTTP 400). Your selected model may not support vision input; enter the theme manually or choose a multimodal model.")
                : tr("The API rejected the request (HTTP 400). Check the exact model ID, API key and interface compatibility. A product name is not a model ID."));
            return;
        }
        if (m_listingModels && (status == 404 || status == 405 || status == 501)) {
            emit failed(tr("This service does not support model listing (HTTP %1). Enter the model ID manually.").arg(status)); return;
        }
        if (status < 200 || status >= 300) { emit failed(status ? tr("AI service returned HTTP %1.").arg(status) : tr("Could not connect to the AI service. Check the address and network.")); return; }
        if (networkError != QNetworkReply::NoError && !(m_streamDone && networkError == QNetworkReply::OperationCanceledError)) { emit failed(tr("AI connection failed or the response was incomplete.")); return; }
        if (m_listingModels) {
            const auto listed = parseModels(m_body); m_body.clear();
            if (!listed || listed->isEmpty()) { emit failed(tr("The service returned no valid model IDs. Enter the model ID manually.")); return; }
            emit modelsListed(*listed); return;
        }
        if (m_streaming && !m_streamDone && m_finishReason.isEmpty()) { emit failed(tr("AI connection failed or the response was incomplete.")); return; }
        QJsonObject responseObj;
        bool responseValid = true;
        if (m_streaming) {
            responseObj = QJsonObject{{"choices", QJsonArray{QJsonObject{
                {"message", QJsonObject{{"content", m_streamText}}}, {"finish_reason", m_finishReason}}}}};
        } else {
            QJsonParseError parseError;
            const auto doc = QJsonDocument::fromJson(m_body, &parseError);
            responseValid = parseError.error == QJsonParseError::NoError && doc.isObject();
            if (responseValid) {
                responseObj = doc.object();
                const auto used = responseObj.value("usage").toObject().value("completion_tokens");
                if (used.isDouble() && used.toDouble() >= 0 && used.toDouble() <= std::numeric_limits<int>::max()) m_completionTokens = used.toInt(-1);
                const auto choices = responseObj.value("choices").toArray();
                if (!choices.isEmpty()) {
                    const auto message = choices.first().toObject().value("message").toObject();
                    m_streamText = message.value("content").toString();
                    m_reasoningGuard.append(message.value("reasoning_content").toString());
                }
            }
        }
        m_body.clear();
        if (m_completionTokens >= 0) emit usageReported(m_completionTokens);
        const auto choices = responseValid ? responseObj.value("choices").toArray() : QJsonArray{};
        if (!choices.isEmpty() && choices.first().toObject().value("finish_reason").toString() == "length") {
            m_outputLimited = true;
            // A cap can arrive after a complete structured reply. Keep work that passes
            // caller validation; never patch truncated JSON or interpret reasoning as an answer.
            if (m_allowOutputLimited) {
                if (const auto partial = parseReplyObject(responseObj, true);
                    partial && (!m_acceptsReply || m_acceptsReply(partial->json, true))) {
                    emit completed(*partial); return;
                }
            }
            if (retryWithoutThinking()) return;
            emit failed(tr("The model reached its output limit before finishing the answer. The local result has been kept."));
            return;
        }
        const auto parsed = responseValid ? parseReplyObject(responseObj, false) : std::nullopt;
        if (!parsed || (m_acceptsReply && !m_acceptsReply(parsed->json, false))) {
            emit failed(tr("The AI response was empty or did not match the required JSON format. Try another model."));
            return;
        }
        emit completed(*parsed);
    });
    m_timeout.start(m_mimoRetry ? std::min(m_timeoutMs, MiMoRepairThinkingMs) : transportTimeoutMs);
}
void AiService::cancel() {
    if (m_reply) { m_cancelled = true; m_reply->abort(); }
}
QString AiService::receivedText() const {
    const auto current = m_reasoningGuard.tail();
    const auto& tail = current.isEmpty() ? m_previousReasoning : current;
    if (tail.isEmpty() && m_streamText.isEmpty()) return {};
    return tr("Received reasoning (recent portion; not a final answer):") + '\n' + tail + "\n\n" +
           tr("Received answer (may be incomplete):") + '\n' + m_streamText;
}
std::optional<QStringList> AiService::parseModels(const QByteArray& body) {
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !document.isObject() || document.object().contains("error") || !document.object().value("data").isArray()) return {};
    QStringList models;
    for (const auto& entry : document.object().value("data").toArray()) {
        const auto value = entry.toObject().value("id");
        if (!value.isString()) continue;
        const auto id = value.toString();
        if (id.trimmed().isEmpty() || id.size() > 256 || std::ranges::any_of(id, [](const QChar c) { return c.category() == QChar::Other_Control; })) continue;
        models.append(id);
    }
    models.removeDuplicates(); models.sort(); return models;
}
std::optional<Reply> AiService::parse(const QByteArray& body, const bool allowOutputLimited) {
    QJsonParseError error;
    const auto outer = QJsonDocument::fromJson(body, &error);
    if (error.error != QJsonParseError::NoError || !outer.isObject()) return {};
    return parseReplyObject(outer.object(), allowOutputLimited);
}
}
