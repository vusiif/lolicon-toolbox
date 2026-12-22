#include "NoteCalcRates.h"
#include "NoteCalcUnits.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>
#include <cmath>

namespace notecalc {

namespace {

bool isIsoCurrencyCode(const QString& key) {
    if (key.size() != 3) return false;
    for (int i = 0; i < 3; ++i) {
        const QChar c = key.at(i);
        if (c < QLatin1Char('A') || c > QLatin1Char('Z')) return false;
    }
    return true;
}

bool extractRatesObject(const QJsonObject& ratesObj, QHash<QString, double>* outRates) {
    if (ratesObj.isEmpty()) return false;
    QHash<QString, double> merged = UnitRegistry::defaultCurrencyUnitsPerUsd();
    int validCount = 0;
    for (auto it = ratesObj.constBegin(); it != ratesObj.constEnd(); ++it) {
        const QString code = it.key().trimmed().toUpper();
        if (!isIsoCurrencyCode(code)) continue;
        const double v = it.value().toDouble(0.0);
        if (std::isfinite(v) && v > 0.0) {
            merged.insert(code, v);
            ++validCount;
        }
    }
    if (validCount < 5) return false;
    merged.insert(QStringLiteral("USD"), 1.0);
    *outRates = std::move(merged);
    return true;
}

} // namespace

QUrl NoteCalcRates::defaultPrimaryUrl() {
    return QUrl(QStringLiteral("https://open.er-api.com/v6/latest/USD"));
}

QUrl NoteCalcRates::defaultFallbackUrl() {
    return QUrl(QStringLiteral("https://api.frankfurter.app/latest?from=USD"));
}

bool NoteCalcRates::isAllowedEndpointUrl(const QUrl& url) {
    if (!url.isValid()) return false;
    const QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("https")) return !url.host().isEmpty();
    if (scheme == QLatin1String("http")) {
        const QString host = url.host().toLower();
        if (host == QLatin1String("localhost")) return true;
        QHostAddress addr;
        return addr.setAddress(host) && addr.isLoopback();
    }
    return false;
}

bool NoteCalcRates::parseOpenErApiJson(const QByteArray& payload, ExchangeRateCache* out, QString* error) {
    if (payload.isEmpty() || payload.size() > MaxPayloadBytes) {
        if (error) *error = QStringLiteral("Invalid or oversized exchange rate payload");
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Invalid JSON response");
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("result")).toString() != QLatin1String("success")) {
        if (error) *error = QStringLiteral("Exchange rate API did not report success");
        return false;
    }
    if (root.value(QStringLiteral("base_code")).toString().toUpper() != QLatin1String("USD")) {
        if (error) *error = QStringLiteral("Unexpected base currency");
        return false;
    }
    QHash<QString, double> rates;
    if (!extractRatesObject(root.value(QStringLiteral("rates")).toObject(), &rates)) {
        if (error) *error = QStringLiteral("No valid rates in API payload");
        return false;
    }
    if (out) {
        out->unitsPerUsd = std::move(rates);
        out->source = QStringLiteral("open.er-api.com");
        out->updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        out->isLive = true;
    }
    return true;
}

bool NoteCalcRates::parseFrankfurterJson(const QByteArray& payload, ExchangeRateCache* out, QString* error) {
    if (payload.isEmpty() || payload.size() > MaxPayloadBytes) {
        if (error) *error = QStringLiteral("Invalid or oversized exchange rate payload");
        return false;
    }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error) *error = QStringLiteral("Invalid JSON response");
        return false;
    }
    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("base")).toString().toUpper() != QLatin1String("USD")) {
        if (error) *error = QStringLiteral("Unexpected base currency");
        return false;
    }
    QHash<QString, double> rates;
    if (!extractRatesObject(root.value(QStringLiteral("rates")).toObject(), &rates)) {
        if (error) *error = QStringLiteral("No valid rates in API payload");
        return false;
    }
    if (out) {
        out->unitsPerUsd = std::move(rates);
        out->source = QStringLiteral("frankfurter.app");
        out->updatedAtIso = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);
        out->isLive = true;
    }
    return true;
}

bool NoteCalcRates::parseRatesResponse(const QByteArray& payload,
                                       const QString& sourceHint,
                                       ExchangeRateCache* out,
                                       QString* error) {
    QString err1;
    if (parseOpenErApiJson(payload, out, &err1)) {
        if (out && !sourceHint.isEmpty()) out->source = sourceHint;
        return true;
    }
    QString err2;
    if (parseFrankfurterJson(payload, out, &err2)) {
        if (out && !sourceHint.isEmpty()) out->source = sourceHint;
        return true;
    }
    if (error) *error = err1.isEmpty() ? err2 : err1;
    return false;
}

ExchangeRateCache NoteCalcRates::loadCacheFromFile(const QString& filePath) {
    ExchangeRateCache cache;
    cache.unitsPerUsd = UnitRegistry::defaultCurrencyUnitsPerUsd();
    cache.source = QStringLiteral("offline");
    cache.isLive = false;

    QFile file(filePath);
    if (!file.exists() || !file.open(QIODevice::ReadOnly)) {
        return cache;
    }
    const QByteArray raw = file.read(MaxPayloadBytes + 1);
    if (raw.size() > MaxPayloadBytes) {
        return cache;
    }
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return cache;
    }
    const QJsonObject root = doc.object();
    QHash<QString, double> rates;
    if (!extractRatesObject(root.value(QStringLiteral("rates")).toObject(), &rates)) {
        return cache;
    }
    cache.unitsPerUsd = std::move(rates);
    cache.source = root.value(QStringLiteral("source")).toString(QStringLiteral("cached"));
    cache.updatedAtIso = root.value(QStringLiteral("updatedAtIso")).toString();
    cache.isLive = true;
    return cache;
}

bool NoteCalcRates::saveCacheToFile(const QString& filePath, const ExchangeRateCache& cache, QString* error) {
    const QFileInfo fi(filePath);
    if (!fi.dir().exists() && !QDir().mkpath(fi.absolutePath())) {
        if (error) *error = QStringLiteral("Failed to create cache directory");
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("source"), cache.source);
    root.insert(QStringLiteral("updatedAtIso"), cache.updatedAtIso);

    QJsonObject ratesObj;
    for (auto it = cache.unitsPerUsd.constBegin(); it != cache.unitsPerUsd.constEnd(); ++it) {
        if (isIsoCurrencyCode(it.key()) && std::isfinite(it.value()) && it.value() > 0.0) {
            ratesObj.insert(it.key(), it.value());
        }
    }
    root.insert(QStringLiteral("rates"), ratesObj);

    QSaveFile save(filePath);
    if (!save.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = save.errorString();
        return false;
    }
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (save.write(bytes) != bytes.size() || !save.commit()) {
        save.cancelWriting();
        if (error) *error = save.errorString();
        return false;
    }
    return true;
}

// --- ExchangeRateFetcher ---

ExchangeRateFetcher::ExchangeRateFetcher(QObject* parent)
    : QObject(parent), m_nam(new QNetworkAccessManager(this)) {}

void ExchangeRateFetcher::fetchLatest(const QUrl& primaryUrl, const QUrl& fallbackUrl, int timeoutMs) {
    if (m_fetching) return;
    if (!NoteCalcRates::isAllowedEndpointUrl(primaryUrl)) {
        emit finished(false, {}, QStringLiteral("Blocked non-HTTPS exchange rate endpoint"));
        return;
    }
    m_fetching = true;
    startRequest(primaryUrl, fallbackUrl, timeoutMs);
}

void ExchangeRateFetcher::startRequest(const QUrl& url, const QUrl& fallbackUrl, int timeoutMs) {
    QNetworkRequest req(url);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    req.setRawHeader("Accept", "application/json");
    req.setRawHeader("User-Agent", "Toolbox-NoteCalc/1.0");

    QNetworkReply* reply = m_nam->get(req);
    auto* timer = new QTimer(reply);
    timer->setSingleShot(true);
    timer->setInterval(std::clamp(timeoutMs, 1000, 30000));

    auto timedOut = std::make_shared<bool>(false);
    connect(timer, &QTimer::timeout, reply, [reply, timedOut] {
        *timedOut = true;
        reply->abort();
    });
    timer->start();

    auto buffer = std::make_shared<QByteArray>();
    auto oversized = std::make_shared<bool>(false);
    connect(reply, &QNetworkReply::readyRead, reply, [reply, buffer, oversized] {
        if (*oversized) return;
        *buffer += reply->read(NoteCalcRates::MaxPayloadBytes - buffer->size() + 1);
        if (buffer->size() > NoteCalcRates::MaxPayloadBytes) {
            *oversized = true;
            reply->abort();
        }
    });

    connect(reply, &QNetworkReply::finished, this, [this, reply, timer, timedOut, buffer, oversized, url, fallbackUrl, timeoutMs] {
        timer->stop();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto netErr = reply->error();
        const QString netErrStr = reply->errorString();
        reply->deleteLater();

        QString errMsg;
        if (*timedOut) {
            errMsg = QStringLiteral("Exchange rate request timed out");
        } else if (*oversized) {
            errMsg = QStringLiteral("Exchange rate response exceeded 512 KiB limit");
        } else if (httpStatus >= 300 && httpStatus < 400) {
            errMsg = QStringLiteral("Redirects are disabled for exchange rate requests");
        } else if (netErr != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
            errMsg = httpStatus > 0
                ? QStringLiteral("HTTP %1: %2").arg(httpStatus).arg(netErrStr)
                : netErrStr;
        } else {
            ExchangeRateCache parsed;
            if (NoteCalcRates::parseRatesResponse(*buffer, url.host(), &parsed, &errMsg)) {
                m_fetching = false;
                emit finished(true, parsed, {});
                return;
            }
        }

        if (fallbackUrl.isValid() && NoteCalcRates::isAllowedEndpointUrl(fallbackUrl)) {
            startRequest(fallbackUrl, {}, timeoutMs);
            return;
        }

        m_fetching = false;
        emit finished(false, {}, errMsg);
    });
}

} // namespace notecalc
