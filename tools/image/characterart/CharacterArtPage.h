#pragma once
#include "tool/ToolPage.h"
#include "CharacterArt.h"
#include "CharacterArtAi.h"
#include "DensityLexicon.h"
#include "OfflineWordArt.h"
#include "ReadableLayout.h"
#include <QFutureWatcher>
#include <functional>
#include <memory>
#include <optional>
class AppSettings;
class QLabel;
class QFormLayout;
class QBoxLayout;
class ElaPushButton;
class ElaSpinBox;
class ElaDoubleSpinBox;
class ElaComboBox;
class ElaLineEdit;
class ElaPlainTextEdit;
class QCheckBox;
class ArtCanvas;
namespace ui { class FunProgressBar; }
class CharacterArtPage : public ToolPage {
    Q_OBJECT
public:
    explicit CharacterArtPage(QWidget* parent = nullptr, AppSettings* settings = nullptr);
    ~CharacterArtPage() override;
    void onDeactivated() override;
    void openImage(const QString& path);
    const characterart::Result& result() const { return m_result; }
    bool saveText(const QString& path);
    bool savePng(const QString& path);
    void setClipboardWriter(std::function<bool(const QString&)> writer) { m_copyWriter = std::move(writer); }
protected:
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
private:
    struct Work {
        characterart::LoadedImage loaded;
        characterart::Result result;
        std::optional<characterart::SilhouetteResult> silhouette;
        std::optional<characterart::OfflineWordResult> poetic;
        std::optional<characterart::ReadableGrid> aiGrid;
        bool loading = false;
    };
    bool isSilhouetteMode() const;
    bool isPoeticMode() const;
    bool isAiMode() const;
    bool isReadableMode() const;
    bool isBusy() const;
    void invalidate();
    void generate();
    void refresh();
    void retranslate();
    void updateModeState();
    void updateCustom();

    AppSettings* m_settings = nullptr;
    characterart::CharacterArtAi* m_ai = nullptr;
    characterart::FontAsset m_font;
    characterart::FontAsset m_resultFont;
    std::shared_ptr<const characterart::DensityLexicon> m_lexicon;
    QFormLayout* m_form = nullptr;
    QBoxLayout* m_optionsLayout = nullptr;
    QString m_lastDefaultCustom;
    QString m_lastDefaultSilhouette;
    ElaComboBox* m_mode = nullptr;
    QLabel* m_modeLabel = nullptr;
    ElaLineEdit* m_custom = nullptr;
    QCheckBox* m_includeSpace = nullptr;
    QLabel* m_customLabel = nullptr;
    QString m_customError;
    QStringList m_customUnsupported;

    QCheckBox* m_autoThreshold = nullptr;
    ElaDoubleSpinBox* m_blankThreshold = nullptr;
    QLabel* m_thresholdLabel = nullptr;
    QCheckBox* m_denoise = nullptr;
    QCheckBox* m_repeatText = nullptr;
    QLabel* m_silhouetteLabel = nullptr;
    ElaPlainTextEdit* m_silhouetteText = nullptr;
    QString m_silhouetteError;
    QStringList m_silhouetteUnsupported;
    std::optional<characterart::SilhouetteResult> m_silhouetteStats;

    QLabel* m_fluencyLabel = nullptr;
    ElaDoubleSpinBox* m_fluency = nullptr;
    QCheckBox* m_allowPunct = nullptr;
    std::optional<characterart::OfflineWordResult> m_poeticStats;

    QLabel* m_aiThemeLabel = nullptr;
    QWidget* m_aiThemeRow = nullptr;
    ElaLineEdit* m_aiTheme = nullptr;
    ElaPushButton* m_aiVision = nullptr;
    QLabel* m_aiStyleLabel = nullptr;
    ElaComboBox* m_aiStyle = nullptr;
    QLabel* m_aiHint = nullptr;
    ElaPushButton* m_aiPolish = nullptr;
    characterart::AiArtOptions m_pendingAiOptions;
    QString m_aiProgress;
    std::optional<characterart::AiArtResult> m_aiStats;

    int m_classicColumns = 80;
    int m_readableColumns = characterart::DefaultReadableColumns;

    QImage m_source, m_rendered;
    characterart::Result m_result;
    QFutureWatcher<Work> m_worker;
    std::shared_ptr<std::atomic_bool> m_cancel;
    quint64 m_revision = 0, m_submitted = 0;
    QString m_path, m_message;
    std::function<bool(const QString&)> m_copyWriter;
    QLabel *m_title, *m_hint, *m_info, *m_sourcePreview, *m_status;
    QLabel *m_columnsLabel, *m_paletteLabel, *m_brightnessLabel, *m_contrastLabel, *m_zoomLabel;
    ElaPushButton *m_open, *m_generate, *m_stop, *m_clear, *m_copy, *m_txt, *m_png;
    ElaSpinBox *m_columns, *m_zoom;
    ElaDoubleSpinBox *m_brightness, *m_contrast;
    ElaComboBox* m_palette;
    QCheckBox* m_invert;
    ArtCanvas* m_canvas;
    ui::FunProgressBar* m_progress = nullptr;
};
