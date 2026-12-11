#pragma once
#include "tool/ToolPage.h"
#include "TextStyleEngine.h"
#include "TextStyleRestore.h"
#include "ai/AiProvider.h"
#include <QFutureWatcher>
#include <QElapsedTimer>
#include <QTimer>
#include <array>
#include <optional>
class QJsonObject;
namespace ai { class AiService; }
class QCheckBox;
class AppSettings;
class ElaPlainTextEdit;
class ElaLineEdit;
class ElaComboBox;
class ElaPushButton;
class ElaIconButton;
class QLabel;
class QBoxLayout;
class QGridLayout;
class TextStylePage : public ToolPage {
    Q_OBJECT
public:
    explicit TextStylePage(QWidget* parent = nullptr, AppSettings* settings = nullptr);
    ~TextStylePage() override;
    // Narrow execution seam for deterministic lifecycle tests; production uses Engine.
    using Runner = std::function<textstyle::Result(const QString&, std::shared_ptr<const textstyle::Definition>, const QString&, uint64_t, const textstyle::Control&)>;
    void setRunner(Runner runner) { m_runner = std::move(runner); }
    void setClipboardWriter(std::function<bool(const QString&)> writer) { m_clipboardWriter = std::move(writer); }
protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
private:
    struct VariantBatch {
        uint64_t revision;
        QList<textstyle::Result> results;
    };
    struct AiSuggestion {
        QString text, reason, confidence, status;
        QStringList guesses;
        int selectedCandidate = -1;
    };
    QString inputText() const;
    const textstyle::Loaded& currentStyle() const;
    textstyle::Control buildControl(const std::shared_ptr<std::atomic_bool>& token) const;
    void syncGroupCheckboxes();
    void scheduleLiveConvert();
    void scheduleVariants(const QString& input, uint64_t baseSeed);
    void invalidate();
    void run();
    void randomizeSeed();
    void refresh();
    void retranslate();
    void savePreferences();
    bool restoring() const;
    bool busy() const;
    static std::optional<AiSuggestion> parseAiReply(const QJsonObject& object, int candidateCount);
    void runAi();
    void showOutput();
    void refreshAi();
    AppSettings* m_settings;
    textstyle::Loaded m_loaded;
    QList<textstyle::Loaded> m_builtins;
    textstyle::Result m_result;
    textstyle::Error m_error = textstyle::Error::None;
    QFutureWatcher<textstyle::Result> m_worker;
    QFutureWatcher<VariantBatch> m_variantWorker;
    QFutureWatcher<textstyle::Restoration> m_restoreWorker;
    textstyle::Restoration m_restored;
    int m_selectedRestore = 0;
    QList<textstyle::Result> m_variants;
    ai::AiService* m_aiService;
    AiSuggestion m_aiReply;
    uint64_t m_aiRevision = UINT64_MAX;
    bool m_showAi = false;
    QString m_aiMessage;
    QElapsedTimer m_aiElapsed;
    QTimer m_aiTimer;
    QTimer m_liveTimer;
    int m_aiCharacters = 0;
    bool m_aiThinking = false;
    std::shared_ptr<std::atomic_bool> m_cancelToken;
    uint64_t m_revision = 0, m_submittedRevision = 0;
    bool m_success = false, m_copied = false;
    bool m_clipboardFailed = false;
    std::function<bool(const QString&)> m_clipboardWriter;
    Runner m_runner;
    ElaPlainTextEdit *m_input, *m_output;
    ElaComboBox *m_styles, *m_presets;
    ElaLineEdit *m_seed, *m_protectedWords;
    ElaPushButton *m_convert, *m_randomConvert, *m_cancel, *m_clear, *m_copy, *m_copySeed;
    ElaIconButton* m_randomSeed;
    ElaPushButton *m_encodeMode, *m_restoreMode, *m_aiRun, *m_aiCancel, *m_localView, *m_aiView;
    std::array<ElaPushButton*,5> m_restoreChoices;
    std::array<ElaPushButton*,4> m_variantButtons;
    QWidget *m_seedArea, *m_restoreArea, *m_customArea, *m_variantArea;
    QCheckBox *m_removeWrappers, *m_liveConvert, *m_useCustomRules;
    QCheckBox *m_groupCore, *m_groupExtended, *m_groupExpressive, *m_groupDictionary, *m_decorationsCheck;
    QLabel *m_aiHint, *m_aiStatus, *m_protectedLabel, *m_variantLabel;
    QLabel *m_title, *m_description, *m_styleLabel, *m_presetLabel, *m_inputLabel, *m_outputLabel, *m_status, *m_seedLabel;
    QBoxLayout* m_columns = nullptr;
    QGridLayout* m_restoreChoiceLayout = nullptr;
    QGridLayout* m_variantLayout = nullptr;
};
