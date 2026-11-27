#pragma once

#include <QString>
#include <QPair>
#include <vector>

namespace urlcodec {

struct QueryParam {
    QString key;
    QString value;
};

struct UrlAnalysisResult {
    bool success = false;
    QString originalInput;
    QString decodedResult;
    QString encodedResult;

    // Multi-level unescape info
    int unescapeDepth = 0;
    std::vector<QString> unescapeSteps;

    // Charset decode candidates
    QString utf8Decoded;
    QString gbkDecoded;
    QString big5Decoded;
    QString shiftJisDecoded;

    // URL structure breakdown
    QString scheme;
    QString host;
    int port = -1;
    QString path;
    std::vector<QueryParam> queryParams;
    QString fragment;
};

} // namespace urlcodec
