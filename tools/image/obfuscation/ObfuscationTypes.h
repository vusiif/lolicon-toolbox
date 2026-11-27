#pragma once

#include <QString>
#include <QImage>
#include <vector>

namespace obfuscation {

enum class ScrambleAlgorithm {
    Tomato = 0,               // Cherry Tomato (Gilbert space-filling curve)
    Block = 1,                // Block Scramble (32x32 grid permutation)
    RowPixel = 2,             // Row Pixel Scramble (Horizontal stripe permutation)
    PerPixel = 3,             // Per-Pixel Scramble (Fine-grained 2D pixel permutation)
    PicEncryptRow = 4,        // PicEncrypt Logistic Chaos Row Scramble
    PicEncryptRowColumn = 5,  // PicEncrypt Logistic Chaos Row+Column Scramble
    LcgShuffle = 6            // LCG Zero-Copy In-Place Shuffle (Fisher-Yates)
};

struct ImageMetrics {
    double entropy = 0.0;           // Shannon Information Entropy (0.0 ~ 8.0 bits)
    double correlation = 0.0;       // Adjacent pixel Pearson correlation (-1.0 ~ 1.0)
    float scrambleScore = 0.0f;     // Scramble quality rating (0.0% ~ 100.0%)
    std::vector<float> rHistogram;  // 32 bins normalized [0.0f, 1.0f]
    std::vector<float> gHistogram;  // 32 bins normalized [0.0f, 1.0f]
    std::vector<float> bHistogram;  // 32 bins normalized [0.0f, 1.0f]
};

struct ScrambleOptions {
    ScrambleAlgorithm algorithm = ScrambleAlgorithm::Tomato;
    double doubleKey = 1.0;          // For Tomato (1.0 default) and PicEncrypt (0.666 default)
    QString stringKey = "0.666";     // For Block, Row, PerPixel, Lcg
    int blockCount = 32;             // For Block scramble (default 32)
};

struct ObfuscationResult {
    bool success = false;
    QString errorMessage;
    QImage resultImage;
    int offset = 0;
    qint64 elapsedMs = 0;
    ScrambleAlgorithm algorithm = ScrambleAlgorithm::Tomato;
    ImageMetrics metrics;
};

// Legacy options for backward compatibility
struct ObfuscationOptions {
    double key = 1.0;
};

} // namespace obfuscation
