#include "Application.h"
#include "MainWindow.h"
#include "services/AppSettings.h"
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
#include "PrimePage.h"
#include "UrlPage.h"
#include "HashPage.h"
#include "TimePage.h"
#include "CircuitPage.h"
#include "PolynomialPage.h"
#include "MatrixPage.h"
#include "CasePage.h"
#include "TreePage.h"
#include "RegexPage.h"
#include "DelimiterPage.h"
#ifdef Q_OS_WIN
#include "VaultPage.h"
#endif
#include "RenamePage.h"
#include "UiTheme.h"
#include <ElaApplication.h>
#include <ElaTheme.h>
Application::Application(int& argc, char** argv, const QString& settingsPath, const bool headless) : QApplication(argc, argv)
{
    setApplicationName("Toolbox");
    setApplicationVersion(TOOLBOX_VERSION);
    eApp->init();
    m_settings = std::make_unique<AppSettings>(settingsPath);
    eTheme->setThemeMode(m_settings->themeMode());
    ui::initializeTheme(this);
    m_tools = std::make_unique<ToolRegistry>();
    ToolDescriptor base64;
    base64.id = "encoding.base64";
    base64.name = QT_TRANSLATE_NOOP("Tools", "Base64");
    base64.icon = ElaIconType::Code;
    base64.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Encode and decode Base64 text locally.");
    base64.factory = [](QWidget* parent) { return new Base64Page(parent); };
    m_tools->registerTool(base64);
    ToolDescriptor mojibake;
    mojibake.id = "encoding.mojibake";
    mojibake.name = QT_TRANSLATE_NOOP("Tools", "Mojibake Repair");
    mojibake.icon = ElaIconType::Language;
    mojibake.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Recover garbled text, files, filenames, and damaged GBK.");
    mojibake.factory = [this](QWidget* parent) { return new MojibakePage(parent, m_settings.get()); };
    m_tools->registerTool(mojibake);
    ToolDescriptor textStyle;
    textStyle.id = "text.style_converter"; textStyle.name = QT_TRANSLATE_NOOP("Tools", "Text Style Converter"); textStyle.icon = ElaIconType::Language;
    textStyle.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Transform or restore stylized and Martian Chinese text.");
    textStyle.factory = [this](QWidget* parent) { return new TextStylePage(parent, m_settings.get()); };
    m_tools->registerTool(textStyle);
    ToolDescriptor caseConverter;
    caseConverter.id = "text.case_converter";
    caseConverter.name = QT_TRANSLATE_NOOP("Tools", "Case Converter");
    caseConverter.icon = ElaIconType::FontCase;
    caseConverter.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Convert identifiers between camelCase, snake_case, and title styles.");
    caseConverter.factory = [](QWidget* parent) { return new case_converter::CasePage(parent); };
    m_tools->registerTool(caseConverter);
    ToolDescriptor voice;
    voice.id = "speech.voice_designer"; voice.name = QT_TRANSLATE_NOOP("Tools", "Voice Designer"); voice.icon = ElaIconType::Microphone;
    voice.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Design custom speech timbres and audition synthesized previews.");
    voice.factory = [this](QWidget* parent) { return new VoiceDesignerPage(parent, m_settings.get()); };
    m_tools->registerTool(voice);
    ToolDescriptor art;
    art.id = "image.character_art"; art.name = QT_TRANSLATE_NOOP("Tools", "Character Art Generator"); art.icon = ElaIconType::Image;
    art.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Turn images into ASCII or Unicode character art for export.");
    art.factory = [](QWidget* parent) { return new CharacterArtPage(parent); };
    m_tools->registerTool(art);
    ToolDescriptor pdf;
    pdf.id = "image.pdf_extractor"; pdf.name = QT_TRANSLATE_NOOP("Tools", "PDF Image Extractor"); pdf.icon = ElaIconType::FilePdf;
    pdf.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Inspect and extract embedded images from PDF files.");
    pdf.factory = [](QWidget* parent) { return new pdfextract::PdfImageExtractorPage(parent); };
    m_tools->registerTool(pdf);
    ToolDescriptor carrier;
    carrier.id = "image.carrier"; carrier.name = QT_TRANSLATE_NOOP("Tools", "Image Carrier"); carrier.icon = ElaIconType::FileZipper;
    carrier.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Hide or inspect ZIP archives appended inside cover images.");
    carrier.factory = [](QWidget* parent) { return new carrier::ImageCarrierPage(parent); };
    m_tools->registerTool(carrier);
    ToolDescriptor phantom;
    phantom.id = "image.phantom_tank"; phantom.name = QT_TRANSLATE_NOOP("Tools", "Phantom Tank"); phantom.icon = ElaIconType::Ghost;
    phantom.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Blend two images so light and dark backgrounds reveal different views.");
    phantom.factory = [](QWidget* parent) { return new phantom::PhantomTankPage(parent); };
    m_tools->registerTool(phantom);
    ToolDescriptor prism;
    prism.id = "image.prism_tank"; prism.name = QT_TRANSLATE_NOOP("Tools", "Prism Tank"); prism.icon = ElaIconType::Glasses;
    prism.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Hide secret images in high-frequency bands or decode existing ones.");
    prism.factory = [](QWidget* parent) { return new prism::PrismTankPage(parent); };
    m_tools->registerTool(prism);
    ToolDescriptor obfuscation;
    obfuscation.id = "image.obfuscation"; obfuscation.name = QT_TRANSLATE_NOOP("Tools", "Image Obfuscation"); obfuscation.icon = ElaIconType::Shuffle;
    obfuscation.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Scramble and restore images with deterministic pixel permutations.");
    obfuscation.factory = [](QWidget* parent) { return new obfuscation::ObfuscationPage(parent); };
    m_tools->registerTool(obfuscation);
    ToolDescriptor cutout;
    cutout.id = "image.cutout"; cutout.name = QT_TRANSLATE_NOOP("Tools", "Image Cutout"); cutout.icon = ElaIconType::WandMagicSparkles;
    cutout.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Remove solid or chroma backgrounds with live tolerance preview.");
    cutout.factory = [](QWidget* parent) { return new cutout::CutoutPage(parent); };
    m_tools->registerTool(cutout);
    ToolDescriptor exif;
    exif.id = "image.exif"; exif.name = QT_TRANSLATE_NOOP("Tools", "EXIF Privacy Inspector"); exif.icon = ElaIconType::CameraRetro;
    exif.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Inspect camera metadata and strip privacy tags cleanly.");
    exif.factory = [](QWidget* parent) { return new exif_tool::ExifPage(parent); };
    m_tools->registerTool(exif);
    ToolDescriptor kmap;
    kmap.id = "dev.kmap"; kmap.name = QT_TRANSLATE_NOOP("Tools", "Karnaugh Map Solver"); kmap.icon = ElaIconType::DiagramCells;
    kmap.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Minimize Boolean logic expressions with K-map truth tables.");
    kmap.factory = [](QWidget* parent) { return new kmap::KMapPage(parent); };
    m_tools->registerTool(kmap);
    ToolDescriptor treeTool;
    treeTool.id = "dev.tree"; treeTool.name = QT_TRANSLATE_NOOP("Tools", "File Tree Generator"); treeTool.icon = ElaIconType::FolderTree;
    treeTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Generate clean ASCII or Markdown directory trees.");
    treeTool.factory = [](QWidget* parent) { return new tree_generator::TreePage(parent); };
    m_tools->registerTool(treeTool);
    ToolDescriptor regexTool;
    regexTool.id = "dev.regex"; regexTool.name = QT_TRANSLATE_NOOP("Tools", "Regex Assistant"); regexTool.icon = ElaIconType::PuzzlePiece;
    regexTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Test regular expressions, inspect captures, and explain patterns.");
    regexTool.factory = [](QWidget* parent) { return new regex_tool::RegexPage(parent); };
    m_tools->registerTool(regexTool);
    ToolDescriptor delimiterTool;
    delimiterTool.id = "text.delimiter_checker";
    delimiterTool.name = QT_TRANSLATE_NOOP("Tools", "Delimiter & Bracket Checker");
    delimiterTool.icon = ElaIconType::BracketsCurly;
    delimiterTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Check mismatched brackets, quotes, and delimiters across text.");
    delimiterTool.factory = [](QWidget* parent) { return new delimiter_tool::DelimiterPage(parent); };
    m_tools->registerTool(delimiterTool);
    ToolDescriptor diceTool;
    diceTool.id = "casual.dice"; diceTool.name = QT_TRANSLATE_NOOP("Tools", "Dice Roller"); diceTool.icon = ElaIconType::DiceD6;
    diceTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Roll polyhedral dice formulas and view roll history.");
    diceTool.factory = [](QWidget* parent) { return new dice::DicePage(parent); };
    m_tools->registerTool(diceTool);
    ToolDescriptor primeTool;
    primeTool.id = "math.prime"; primeTool.name = QT_TRANSLATE_NOOP("Tools", "Prime Factorization"); primeTool.icon = ElaIconType::SquareRootVariable;
    primeTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Test primality and factor large integers cleanly.");
    primeTool.factory = [](QWidget* parent) { return new prime::PrimePage(parent); };
    m_tools->registerTool(primeTool);
    ToolDescriptor urlTool;
    urlTool.id = "encoding.url"; urlTool.name = QT_TRANSLATE_NOOP("Tools", "URL Repair & Codec"); urlTool.icon = ElaIconType::Link;
    urlTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Decode, fix, and inspect URL query strings and JSON params.");
    urlTool.factory = [](QWidget* parent) { return new urlcodec::UrlPage(parent); };
    m_tools->registerTool(urlTool);
    ToolDescriptor hashTool;
    hashTool.id = "security.hash"; hashTool.name = QT_TRANSLATE_NOOP("Tools", "Hash & Checksum"); hashTool.icon = ElaIconType::ShieldCheck;
    hashTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Compute and verify MD5, SHA, and file checksum digests.");
    hashTool.factory = [](QWidget* parent) { return new security::HashPage(parent); };
    m_tools->registerTool(hashTool);
#ifdef Q_OS_WIN
    ToolDescriptor vaultTool;
    vaultTool.id = "security.vault"; vaultTool.name = QT_TRANSLATE_NOOP("Tools", "Secure Vault"); vaultTool.icon = ElaIconType::ShieldHalved;
    vaultTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Encrypt and decrypt sensitive files and notes locally.");
    vaultTool.factory = [](QWidget* parent) { return new vault::VaultPage(parent); };
    m_tools->registerTool(vaultTool);
#endif
    ToolDescriptor timeTool;
    timeTool.id = "utility.time"; timeTool.name = QT_TRANSLATE_NOOP("Tools", "Time & Date Calculator"); timeTool.icon = ElaIconType::CalendarClock;
    timeTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Calculate timestamps, time zones, intervals, and workdays.");
    timeTool.factory = [](QWidget* parent) { return new timecalc::TimePage(parent); };
    m_tools->registerTool(timeTool);
    ToolDescriptor renameTool;
    renameTool.id = "utility.batch_rename"; renameTool.name = QT_TRANSLATE_NOOP("Tools", "Batch Rename & Replace"); renameTool.icon = ElaIconType::ArrowDownAZ;
    renameTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Preview rules, detect collisions, and batch-rename files safely.");
    renameTool.factory = [](QWidget* parent) { return new batch_rename::RenamePage(parent); };
    m_tools->registerTool(renameTool);
    ToolDescriptor circuitTool;
    circuitTool.id = "physics.circuit"; circuitTool.name = QT_TRANSLATE_NOOP("Tools", "Circuit & Impedance"); circuitTool.icon = ElaIconType::Microchip;
    circuitTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Compute Ohm, RC/RL/RLC impedance, resonance, and dividers.");
    circuitTool.factory = [](QWidget* parent) { return new circuit::CircuitPage(parent); };
    m_tools->registerTool(circuitTool);
    ToolDescriptor polyTool;
    polyTool.id = "math.polynomial"; polyTool.name = QT_TRANSLATE_NOOP("Tools", "Polynomial Equation Solver"); polyTool.icon = ElaIconType::Function;
    polyTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Solve quadratic, cubic, and quartic equations with real and complex roots.");
    polyTool.factory = [](QWidget* parent) { return new poly::PolynomialPage(parent); };
    m_tools->registerTool(polyTool);
    ToolDescriptor matrixTool;
    matrixTool.id = "math.matrix"; matrixTool.name = QT_TRANSLATE_NOOP("Tools", "Matrix Analysis & Solver"); matrixTool.icon = ElaIconType::TableCells;
    matrixTool.description = QT_TRANSLATE_NOOP("ToolDescriptions", "Compute determinants, inverses, RREF, rank, and eigenvalues.");
    matrixTool.factory = [](QWidget* parent) { return new matrix::MatrixPage(parent); };
    m_tools->registerTool(matrixTool);
    NavigationManager navigation;
    navigation.addGroup({.id = "encoding", .name = QT_TRANSLATE_NOOP("Navigation", "Text and Encoding"), .order = 10});
    navigation.addItem({.toolId = "encoding.base64", .groupId = "encoding", .order = 10, .visible = true});
    navigation.addItem({.toolId = "encoding.mojibake", .groupId = "encoding", .order = 20, .visible = true});
    navigation.addItem({.toolId = "text.style_converter", .groupId = "encoding", .order = 30, .visible = true});
    navigation.addItem({.toolId = "text.case_converter", .groupId = "encoding", .order = 32, .visible = true});
    navigation.addItem({.toolId = "text.delimiter_checker", .groupId = "encoding", .order = 35, .visible = true});
    navigation.addItem({.toolId = "encoding.url", .groupId = "encoding", .order = 40, .visible = true});
    navigation.addGroup({.id = "speech", .name = QT_TRANSLATE_NOOP("Navigation", "Audio and Speech"), .order = 20});
    navigation.addItem({.toolId = "speech.voice_designer", .groupId = "speech", .order = 10, .visible = true});
    navigation.addGroup({.id = "image", .name = QT_TRANSLATE_NOOP("Navigation", "Image Tools"), .order = 30});
    navigation.addItem({.toolId = "image.character_art", .groupId = "image", .order = 10, .visible = true});
    navigation.addItem({.toolId = "image.pdf_extractor", .groupId = "image", .order = 20, .visible = true});
    navigation.addItem({.toolId = "image.carrier", .groupId = "image", .order = 30, .visible = true});
    navigation.addItem({.toolId = "image.phantom_tank", .groupId = "image", .order = 40, .visible = true});
    navigation.addItem({.toolId = "image.prism_tank", .groupId = "image", .order = 50, .visible = true});
    navigation.addItem({.toolId = "image.obfuscation", .groupId = "image", .order = 60, .visible = true});
    navigation.addItem({.toolId = "image.cutout", .groupId = "image", .order = 70, .visible = true});
    navigation.addItem({.toolId = "image.exif", .groupId = "image", .order = 80, .visible = true});
    navigation.addGroup({.id = "security", .name = QT_TRANSLATE_NOOP("Navigation", "Security & Checksum"), .order = 35});
    navigation.addItem({.toolId = "security.hash", .groupId = "security", .order = 10, .visible = true});
#ifdef Q_OS_WIN
    navigation.addItem({.toolId = "security.vault", .groupId = "security", .order = 20, .visible = true});
#endif
    navigation.addGroup({.id = "dev", .name = QT_TRANSLATE_NOOP("Navigation", "Developer & Logic"), .order = 40});
    navigation.addItem({.toolId = "dev.kmap", .groupId = "dev", .order = 10, .visible = true});
    navigation.addItem({.toolId = "dev.tree", .groupId = "dev", .order = 20, .visible = true});
    navigation.addItem({.toolId = "dev.regex", .groupId = "dev", .order = 30, .visible = true});
    navigation.addGroup({.id = "math", .name = QT_TRANSLATE_NOOP("Navigation", "Mathematics & Computing"), .order = 45});
    navigation.addItem({.toolId = "math.prime", .groupId = "math", .order = 10, .visible = true});
    navigation.addItem({.toolId = "math.polynomial", .groupId = "math", .order = 20, .visible = true});
    navigation.addItem({.toolId = "math.matrix", .groupId = "math", .order = 30, .visible = true});
    navigation.addGroup({.id = "casual", .name = QT_TRANSLATE_NOOP("Navigation", "Casual & Utility"), .order = 50});
    navigation.addItem({.toolId = "casual.dice", .groupId = "casual", .order = 10, .visible = true});
    navigation.addGroup({.id = "utility", .name = QT_TRANSLATE_NOOP("Navigation", "Utility & Tools"), .order = 55});
    navigation.addItem({.toolId = "utility.time", .groupId = "utility", .order = 10, .visible = true});
    navigation.addItem({.toolId = "utility.batch_rename", .groupId = "utility", .order = 20, .visible = true});
    navigation.addGroup({.id = "physics", .name = QT_TRANSLATE_NOOP("Navigation", "Physics & Electronics"), .order = 60});
    navigation.addItem({.toolId = "physics.circuit", .groupId = "physics", .order = 10, .visible = true});
    m_window = std::make_unique<MainWindow>(*m_settings, *m_tools, navigation);
    if (headless) m_window->setAttribute(Qt::WA_DontShowOnScreen);
    m_window->show();
}
Application::~Application() = default;
