// Offline replay only: never calls a model or reads reference answers.
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>
#include "ai/ReasoningGuard.h"
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTextStream out(stdout); out.setEncoding(QStringConverter::Utf8);
    for (const auto& path : app.arguments().mid(1)) {
        // Text snapshots written on Windows have CRLF; match logical stream
        // text rather than counting the platform's extra carriage returns.
        QFile file(path); if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) return 2;
        auto text = QString::fromUtf8(file.readAll());
        if (path.endsWith(".json")) {
            const auto choices = QJsonDocument::fromJson(text.toUtf8()).object().value("choices").toArray();
            if (choices.isEmpty()) return 2;
            text = choices.first().toObject().value("message").toObject().value("reasoning_content").toString();
        }
        ai::ReasoningGuard guard; qsizetype triggered = -1;
        for (qsizetype i = 0; i < text.size(); i += 128)
            if (guard.append(text.mid(i, 128))) { triggered = std::min(i + 128, text.size()); break; }
        out << QJsonDocument(QJsonObject{{"source", path}, {"characters_utf16", text.size()},
            {"triggered_at_utf16", triggered < 0 ? QJsonValue() : QJsonValue(triggered)}}).toJson(QJsonDocument::Compact) << '\n';
    }
    return 0;
}
