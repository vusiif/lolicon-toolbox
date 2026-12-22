#pragma once

#include "NoteCalcTypes.h"
#include <QList>
#include <QString>

namespace notecalc {

class NoteCalcStore {
public:
    static QList<PadDocument> defaultTemplates(const QString& locale = QStringLiteral("en"));
    static NotebookState defaultState(const QString& locale = QStringLiteral("en"));

    static NotebookState loadFromFile(const QString& filePath,
                                      const QString& locale = QStringLiteral("en"),
                                      bool* recoveredFromError = nullptr);
    static bool saveToFile(const QString& filePath, const NotebookState& state, QString* error = nullptr);

    static QString exportAsMarkdownComments(const QString& content, const DocumentResult& result);
    static QString exportAsMarkdownTable(const QString& content, const DocumentResult& result);
    static QString exportAsPlainText(const QString& content, const DocumentResult& result);
};

} // namespace notecalc
