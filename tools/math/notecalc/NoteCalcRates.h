#pragma once

#include "NoteCalcTypes.h"
#include <QObject>
#include <QUrl>

class QNetworkAccessManager;

namespace notecalc {

class NoteCalcRates {
public:
    static constexpr qint64 MaxPayloadBytes = 512 * 1024;
    static constexpr int DefaultTimeoutMs = 12000;

    static QUrl defaultPrimaryUrl();
    static QUrl defaultFallbackUrl();

    static bool isAllowedEndpointUrl(const QUrl& url);

    static bool parseOpenErApiJson(const QByteArray& payload, ExchangeRateCache* out, QString* error = nullptr);
    static bool parseFrankfurterJson(const QByteArray& payload, ExchangeRateCache* out, QString* error = nullptr);
    static bool parseRatesResponse(const QByteArray& payload,
                                   const QString& sourceHint,
                                   ExchangeRateCache* out,
                                   QString* error = nullptr);

    static ExchangeRateCache loadCacheFromFile(const QString& filePath);
    static bool saveCacheToFile(const QString& filePath, const ExchangeRateCache& cache, QString* error = nullptr);
};

class ExchangeRateFetcher : public QObject {
    Q_OBJECT

public:
    explicit ExchangeRateFetcher(QObject* parent = nullptr);

    bool isFetching() const { return m_fetching; }
    void fetchLatest(const QUrl& primaryUrl = NoteCalcRates::defaultPrimaryUrl(),
                     const QUrl& fallbackUrl = NoteCalcRates::defaultFallbackUrl(),
                     int timeoutMs = NoteCalcRates::DefaultTimeoutMs);

signals:
    void finished(bool ok, const ExchangeRateCache& cache, const QString& error);

private:
    void startRequest(const QUrl& url, const QUrl& fallbackUrl, int timeoutMs);

    QNetworkAccessManager* m_nam = nullptr;
    bool m_fetching = false;
};

} // namespace notecalc
