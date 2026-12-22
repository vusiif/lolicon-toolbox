#include "Application.h"
#include "MainWindow.h"
#include "services/AppSettings.h"
#include "theme/ThemeManager.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"
#include "Base64Page.h"
#include "MojibakePage.h"
#include "TextStylePage.h"
#include "VoiceDesignerPage.h"
#include "CharacterArtPage.h"
#include "PdfImageExtractorPage.h"
#include "ImageCarrierPage.h"
#include "PhantomTankPage.h"
#include "PrismTankPage.h"
#include "ObfuscationPage.h"
#include "CutoutPage.h"
#include "ExifPage.h"
#include "KMapPage.h"
#include "DicePage.h"
#include "ProgressGalleryPage.h"
#include "PrimePage.h"
#include "UrlPage.h"
#include "HashPage.h"
#include "TimePage.h"
#include "CircuitPage.h"
#include "PolynomialPage.h"
#include "MatrixPage.h"
#include "NoteCalcPage.h"
#include "CasePage.h"
#include "TreePage.h"
#include "RegexPage.h"
#include "DelimiterPage.h"
#ifdef Q_OS_WIN
#include "VaultPage.h"
#endif
#include "RenamePage.h"
#include "ThemeStudioPage.h"
#include "UiTheme.h"
#include <ElaApplication.h>
#include <ElaTheme.h>
Application::Application(int& argc, char** argv, const QString& settingsPath, const bool headless) : QApplication(argc, argv)
{
    setApplicationName("Toolbox");
    setApplicationVersion(TOOLBOX_VERSION);
    eApp->init();
    m_settings = std::make_unique<AppSettings>(settingsPath);
    m_themeManager = std::make_unique<theme::ThemeManager>(m_settings->themesDirectory());
    m_themeManager->setActiveTheme(m_settings->activeThemeId(), m_settings->activeAccentId());
    eTheme->setThemeMode(m_settings->themeMode());
    ui::initializeTheme(this, m_themeManager.get());
    ui::setProgressBarStyle(m_settings->progressBarStyle());
    connect(m_settings.get(), &AppSettings::progressBarStyleChanged, this, [this] {
        ui::setProgressBarStyle(m_settings->progressBarStyle());
    });
    m_tools = std::make_unique<ToolRegistry>();
    const auto registerTool = [this](const char* id, const char* name, ElaIconType::IconName icon,
                                     const char* description, auto factory) {
        m_tools->registerTool({.id = QString::fromLatin1(id), .name = QString::fromLatin1(name),
                               .icon = icon, .description = QString::fromLatin1(description),
                               .factory = std::move(factory)});
    };
    const auto make = [](auto factory) { return factory; };
    registerTool("encoding.base64", QT_TRANSLATE_NOOP("Tools", "Base64"), ElaIconType::Code,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Encode and decode Base64 text locally."),
        make([](QWidget* p) { return new Base64Page(p); }));
    registerTool("encoding.mojibake", QT_TRANSLATE_NOOP("Tools", "Mojibake Repair"), ElaIconType::Language,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Recover garbled text, files, filenames, and damaged GBK."),
        make([this](QWidget* p) { return new MojibakePage(p, m_settings.get()); }));
    registerTool("text.style_converter", QT_TRANSLATE_NOOP("Tools", "Text Style Converter"), ElaIconType::Language,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Transform or restore stylized and Martian Chinese text."),
        make([this](QWidget* p) { return new TextStylePage(p, m_settings.get()); }));
    registerTool("text.case_converter", QT_TRANSLATE_NOOP("Tools", "Case Converter"), ElaIconType::FontCase,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Convert identifiers between camelCase, snake_case, and title styles."),
        make([](QWidget* p) { return new case_converter::CasePage(p); }));
    registerTool("speech.voice_designer", QT_TRANSLATE_NOOP("Tools", "Voice Designer"), ElaIconType::Microphone,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Design custom speech timbres and audition synthesized previews."),
        make([this](QWidget* p) { return new VoiceDesignerPage(p, m_settings.get()); }));
    registerTool("image.character_art", QT_TRANSLATE_NOOP("Tools", "Character Art Generator"), ElaIconType::Image,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Turn images into ASCII or Unicode character art for export."),
        make([this](QWidget* p) { return new CharacterArtPage(p, m_settings.get()); }));
    registerTool("image.pdf_extractor", QT_TRANSLATE_NOOP("Tools", "PDF Image Extractor"), ElaIconType::FilePdf,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Inspect and extract embedded images from PDF files."),
        make([](QWidget* p) { return new pdfextract::PdfImageExtractorPage(p); }));
    registerTool("image.carrier", QT_TRANSLATE_NOOP("Tools", "Image Carrier"), ElaIconType::FileZipper,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Hide or inspect ZIP archives appended inside cover images."),
        make([](QWidget* p) { return new carrier::ImageCarrierPage(p); }));
    registerTool("image.phantom_tank", QT_TRANSLATE_NOOP("Tools", "Phantom Tank"), ElaIconType::Ghost,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Blend two images so light and dark backgrounds reveal different views."),
        make([](QWidget* p) { return new phantom::PhantomTankPage(p); }));
    registerTool("image.prism_tank", QT_TRANSLATE_NOOP("Tools", "Prism Tank"), ElaIconType::Glasses,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Hide secret images in high-frequency bands or decode existing ones."),
        make([](QWidget* p) { return new prism::PrismTankPage(p); }));
    registerTool("image.obfuscation", QT_TRANSLATE_NOOP("Tools", "Image Obfuscation"), ElaIconType::Shuffle,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Scramble and restore images with deterministic pixel permutations."),
        make([](QWidget* p) { return new obfuscation::ObfuscationPage(p); }));
    registerTool("image.cutout", QT_TRANSLATE_NOOP("Tools", "Image Cutout"), ElaIconType::WandMagicSparkles,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Remove solid or chroma backgrounds with live tolerance preview."),
        make([](QWidget* p) { return new cutout::CutoutPage(p); }));
    registerTool("image.exif", QT_TRANSLATE_NOOP("Tools", "EXIF Privacy Inspector"), ElaIconType::CameraRetro,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Inspect camera metadata and strip privacy tags cleanly."),
        make([](QWidget* p) { return new exif_tool::ExifPage(p); }));
    registerTool("dev.kmap", QT_TRANSLATE_NOOP("Tools", "Karnaugh Map Solver"), ElaIconType::DiagramCells,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Minimize Boolean logic expressions with K-map truth tables."),
        make([](QWidget* p) { return new kmap::KMapPage(p); }));
    registerTool("dev.tree", QT_TRANSLATE_NOOP("Tools", "File Tree Generator"), ElaIconType::FolderTree,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Generate clean ASCII or Markdown directory trees."),
        make([](QWidget* p) { return new tree_generator::TreePage(p); }));
    registerTool("dev.regex", QT_TRANSLATE_NOOP("Tools", "Regex Assistant"), ElaIconType::PuzzlePiece,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Test regular expressions, inspect captures, and explain patterns."),
        make([](QWidget* p) { return new regex_tool::RegexPage(p); }));
    registerTool("text.delimiter_checker", QT_TRANSLATE_NOOP("Tools", "Delimiter & Bracket Checker"), ElaIconType::BracketsCurly,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Check mismatched brackets, quotes, and delimiters across text."),
        make([](QWidget* p) { return new delimiter_tool::DelimiterPage(p); }));
    registerTool("casual.dice", QT_TRANSLATE_NOOP("Tools", "Dice Roller"), ElaIconType::DiceD6,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Roll polyhedral dice formulas and view roll history."),
        make([](QWidget* p) { return new dice::DicePage(p); }));
    registerTool("casual.progress_gallery", QT_TRANSLATE_NOOP("Tools", "Fun Progress Gallery"), ElaIconType::Sparkles,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Play with 32 chaotic animated progress bars and pick your global loading style."),
        make([this](QWidget* p) { return new progress_gallery::ProgressGalleryPage(p, m_settings.get()); }));
    registerTool("math.prime", QT_TRANSLATE_NOOP("Tools", "Prime Factorization"), ElaIconType::SquareRootVariable,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Test primality and factor large integers cleanly."),
        make([](QWidget* p) { return new prime::PrimePage(p); }));
    registerTool("encoding.url", QT_TRANSLATE_NOOP("Tools", "URL Repair & Codec"), ElaIconType::Link,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Decode, fix, and inspect URL query strings and JSON params."),
        make([](QWidget* p) { return new urlcodec::UrlPage(p); }));
    registerTool("security.hash", QT_TRANSLATE_NOOP("Tools", "Hash & Checksum"), ElaIconType::ShieldCheck,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Compute and verify MD5, SHA, and file checksum digests."),
        make([](QWidget* p) { return new security::HashPage(p); }));
#ifdef Q_OS_WIN
    registerTool("security.vault", QT_TRANSLATE_NOOP("Tools", "Secure Vault"), ElaIconType::ShieldHalved,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Encrypt and decrypt sensitive files and notes locally."),
        make([](QWidget* p) { return new vault::VaultPage(p); }));
#endif
    registerTool("utility.time", QT_TRANSLATE_NOOP("Tools", "Time & Date Calculator"), ElaIconType::CalendarClock,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Calculate timestamps, time zones, intervals, and workdays."),
        make([](QWidget* p) { return new timecalc::TimePage(p); }));
    registerTool("utility.batch_rename", QT_TRANSLATE_NOOP("Tools", "Batch Rename & Replace"), ElaIconType::ArrowDownAZ,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Preview rules, detect collisions, and batch-rename files safely."),
        make([](QWidget* p) { return new batch_rename::RenamePage(p); }));
    registerTool("utility.theme_studio", QT_TRANSLATE_NOOP("Tools", "Theme Studio"), ElaIconType::Palette,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Design, audit WCAG contrast, live-preview, and export shareable .tbtheme UI packages."),
        make([this](QWidget* p) { return new theme_studio::ThemeStudioPage(p, m_themeManager.get(), m_settings.get()); }));
    registerTool("physics.circuit", QT_TRANSLATE_NOOP("Tools", "Circuit & Impedance"), ElaIconType::Microchip,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Compute Ohm, RC/RL/RLC impedance, resonance, and dividers."),
        make([](QWidget* p) { return new circuit::CircuitPage(p); }));
    registerTool("math.polynomial", QT_TRANSLATE_NOOP("Tools", "Polynomial Equation Solver"), ElaIconType::Function,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Solve quadratic, cubic, and quartic equations with real and complex roots."),
        make([](QWidget* p) { return new poly::PolynomialPage(p); }));
    registerTool("math.matrix", QT_TRANSLATE_NOOP("Tools", "Matrix Analysis & Solver"), ElaIconType::TableCells,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Compute determinants, inverses, RREF, rank, and eigenvalues."),
        make([](QWidget* p) { return new matrix::MatrixPage(p); }));
    registerTool("math.note_calc", QT_TRANSLATE_NOOP("Tools", "Note Calculator"), ElaIconType::Calculator,
        QT_TRANSLATE_NOOP("ToolDescriptions", "Notebook-style live calculator with variables, units, dates, and offline currencies."),
        make([this](QWidget* p) { return new notecalc::NoteCalcPage(p, m_settings.get()); }));

    NavigationManager navigation;
    const NavigationGroup groups[] = {
        {"encoding", QT_TRANSLATE_NOOP("Navigation", "Text and Encoding"), 10, true, ElaIconType::Language},
        {"speech", QT_TRANSLATE_NOOP("Navigation", "Audio and Speech"), 20, true, ElaIconType::Microphone},
        {"image", QT_TRANSLATE_NOOP("Navigation", "Image Tools"), 30, true, ElaIconType::Image},
        {"security", QT_TRANSLATE_NOOP("Navigation", "Security & Checksum"), 35, true, ElaIconType::ShieldCheck},
        {"dev", QT_TRANSLATE_NOOP("Navigation", "Developer & Logic"), 40, true, ElaIconType::Code},
        {"math", QT_TRANSLATE_NOOP("Navigation", "Mathematics & Computing"), 45, true, ElaIconType::Function},
        {"casual", QT_TRANSLATE_NOOP("Navigation", "Casual & Utility"), 50, true, ElaIconType::DiceD6},
        {"utility", QT_TRANSLATE_NOOP("Navigation", "Utility & Tools"), 55, true, ElaIconType::Wrench},
        {"physics", QT_TRANSLATE_NOOP("Navigation", "Physics & Electronics"), 60, true, ElaIconType::Microchip},
    };
    for (const auto& g : groups) navigation.addGroup(g);
    const NavigationItem items[] = {
        {"encoding.base64", "encoding", 10, true},
        {"encoding.mojibake", "encoding", 20, true},
        {"text.style_converter", "encoding", 30, true},
        {"text.case_converter", "encoding", 32, true},
        {"text.delimiter_checker", "encoding", 35, true},
        {"encoding.url", "encoding", 40, true},
        {"speech.voice_designer", "speech", 10, true},
        {"image.character_art", "image", 10, true},
        {"image.pdf_extractor", "image", 20, true},
        {"image.carrier", "image", 30, true},
        {"image.phantom_tank", "image", 40, true},
        {"image.prism_tank", "image", 50, true},
        {"image.obfuscation", "image", 60, true},
        {"image.cutout", "image", 70, true},
        {"image.exif", "image", 80, true},
        {"security.hash", "security", 10, true},
#ifdef Q_OS_WIN
        {"security.vault", "security", 20, true},
#endif
        {"dev.kmap", "dev", 10, true},
        {"dev.tree", "dev", 20, true},
        {"dev.regex", "dev", 30, true},
        {"math.prime", "math", 10, true},
        {"math.polynomial", "math", 20, true},
        {"math.matrix", "math", 30, true},
        {"math.note_calc", "math", 40, true},
        {"casual.dice", "casual", 10, true},
        {"casual.progress_gallery", "casual", 20, true},
        {"utility.time", "utility", 10, true},
        {"utility.batch_rename", "utility", 20, true},
        {"utility.theme_studio", "utility", 30, true},
        {"physics.circuit", "physics", 10, true},
    };
    for (const auto& item : items) navigation.addItem(item);
    m_window = std::make_unique<MainWindow>(*m_settings, *m_tools, navigation, nullptr, m_themeManager.get());
    if (headless) m_window->setAttribute(Qt::WA_DontShowOnScreen);
    m_window->show();
}
Application::~Application() = default;
