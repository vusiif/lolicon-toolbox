#include "TestUi.h"

#include <QTest>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>
#include <ElaTheme.h>
#include <QApplication>
#include <QBoxLayout>
#include <QCalendarWidget>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QGridLayout>
#include <QLabel>
#include <QLocale>
#include <QMimeData>
#include <QPainter>
#include <QPdfWriter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyleOptionViewItem>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTreeView>

#include "LazyToolPage.h"
#include "MainWindow.h"
#include "UiTheme.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"
#include "RegexPage.h"
#include "RenamePage.h"
#include "MatrixPage.h"
#include "NoteCalcPage.h"
#include "TimePage.h"
#include "CutoutPage.h"
#include "PhantomTankPage.h"
#include "PrismTankPage.h"
#include "TreePage.h"
#include "UrlPage.h"
#include "HashPage.h"
#include "PdfImageExtractorPage.h"
#include "ExifPage.h"
#include "ImageCarrierPage.h"
#include "PrimePage.h"
#include "PolynomialPage.h"
#include "CircuitPage.h"
#include "KMapPage.h"
#include "DicePage.h"
#include "ProgressGalleryPage.h"
#include "ObfuscationPage.h"
#include "CasePage.h"
#include "DelimiterPage.h"
#include "Base64Page.h"
#include "MojibakePage.h"
#include "TextStylePage.h"
#include "VoiceDesignerPage.h"
#include "CharacterArtPage.h"
#include "ThemeStudioPage.h"
#ifdef Q_OS_WIN
#include "VaultPage.h"
#endif

namespace {
template <typename Page>
ToolPage* createToolPage(QWidget* parent)
{
    return new Page(parent);
}

constexpr struct {
    const char* id;
    ToolPage* (*factory)(QWidget*);
    int tabs;
    bool imageWorkspace = false;
} compactPages[] = {
    {"regex", createToolPage<regex_tool::RegexPage>, 4},
    {"rename", createToolPage<batch_rename::RenamePage>, 4},
    {"matrix", createToolPage<matrix::MatrixPage>, 3},
    {"note_calc", createToolPage<notecalc::NoteCalcPage>, 0},
    {"time", createToolPage<timecalc::TimePage>, 3},
    {"cutout", createToolPage<cutout::CutoutPage>, 0, true},
    {"phantom", createToolPage<phantom::PhantomTankPage>, 0, true},
    {"prism", createToolPage<prism::PrismTankPage>, 0, true},
    {"tree", createToolPage<tree_generator::TreePage>, 0},
    {"url", createToolPage<urlcodec::UrlPage>, 0},
    {"hash", createToolPage<security::HashPage>, 2},
    {"pdf", createToolPage<pdfextract::PdfImageExtractorPage>, 0},
    {"exif", createToolPage<exif_tool::ExifPage>, 2},
    {"carrier", createToolPage<carrier::ImageCarrierPage>, 2},
    {"prime", createToolPage<prime::PrimePage>, 0},
    {"polynomial", createToolPage<poly::PolynomialPage>, 0},
    {"circuit", createToolPage<circuit::CircuitPage>, 3},
    {"kmap", createToolPage<kmap::KMapPage>, 2},
    {"dice", createToolPage<dice::DicePage>, 0},
    {"progress_gallery", createToolPage<progress_gallery::ProgressGalleryPage>, 0},
    {"obfuscation", createToolPage<obfuscation::ObfuscationPage>, 0, true},
    {"case", createToolPage<case_converter::CasePage>, 0},
    {"delimiter", createToolPage<delimiter_tool::DelimiterPage>, 2},
    {"base64", createToolPage<Base64Page>, 0},
    {"mojibake", createToolPage<MojibakePage>, 0},
    {"text.style_converter", createToolPage<TextStylePage>, 0},
    {"voice_designer", createToolPage<VoiceDesignerPage>, 0},
    {"character_art", createToolPage<CharacterArtPage>, 0},
    {"theme_studio", createToolPage<theme_studio::ThemeStudioPage>, 0},
#ifdef Q_OS_WIN
    {"vault", createToolPage<vault::VaultPage>, 2},
#endif
};
}  // namespace

void TestUi::compactToolPages_data()
{
    QTest::addColumn<int>("pageIndex");
    QTest::addColumn<QString>("locale");
    for (int index = 0; index < static_cast<int>(std::size(compactPages)); ++index) {
        for (const auto* locale : {"en", "zh_CN", "zh_TW"})
            QTest::addRow("%s-%s", compactPages[index].id, locale) << index << QString::fromLatin1(locale);
    }
}

void TestUi::compactToolPages()
{
    QFETCH(int, pageIndex);
    QFETCH(QString, locale);
    const auto& spec = compactPages[pageIndex];
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("compact-layout.ini"));
    QVERIFY(settings.setLocale(locale));
    settings.setLastPage(spec.id);
    ToolRegistry tools;
    QVERIFY(tools.registerTool({.id = spec.id, .name = spec.id, .factory = spec.factory}));
    NavigationManager config;
    QVERIFY(config.addGroup({.id = "tools", .name = "Tools"}));
    QVERIFY(config.addItem({.toolId = spec.id, .groupId = "tools"}));

    MainWindow window(settings, tools, config);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(640, 480);
    window.show();
    auto* wrapper = window.findChild<LazyToolPage*>(spec.id);
    QVERIFY(wrapper && wrapper->page());
    auto* page = wrapper->page();
    auto* scroll = page->findChild<ElaScrollArea*>(QString(), Qt::FindDirectChildrenOnly);
    if (!scroll && QByteArrayView(spec.id) == "mojibake") {
        auto* sources = page->findChild<QStackedWidget*>("mojibakeSources");
        scroll = sources ? sources->findChild<ElaScrollArea*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    }
    QVERIFY(scroll);
    QCOMPARE(scroll->verticalScrollBarPolicy(), Qt::ScrollBarAsNeeded);
    QCOMPARE(window.size(), QSize(640, 480));
    const QByteArrayView id(spec.id);
    if (id == "prism" || id == "phantom" || id == "obfuscation") {
        const char* canvasName = id == "prism" ? "prismCanvas"
            : id == "phantom" ? "phantomCanvas" : "obfuscationResultCanvas";
        const char* source = id == "prism" ? "Generated Prism Tank preview will appear here"
            : id == "phantom" ? "Generated Phantom Tank preview will appear here"
            : "Obfuscated or restored image will be previewed here";
        auto* canvas = page->findChild<QWidget*>(canvasName);
        QVERIFY(canvas);
        QVERIFY(!canvas->accessibleDescription().isEmpty());
        if (locale == "en") QCOMPARE(canvas->accessibleDescription(), QString::fromLatin1(source));
        else QVERIFY(canvas->accessibleDescription() != QString::fromLatin1(source));
    }
    if (id == "kmap") {
        auto* variables = page->findChild<ElaComboBox*>("kmapVariables");
        auto* board = page->findChild<QWidget*>("kmapBoard");
        QVERIFY(variables && board);
        const int smallBoard = board->minimumHeight();
        variables->setCurrentIndex(4);
        QTRY_VERIFY(board->minimumHeight() > smallBoard * 2);
    } else if (id == "dice" && locale == "en") {
        auto* formula = page->findChild<ElaLineEdit*>("diceFormula");
        auto* roll = page->findChild<ElaPushButton*>("diceRoll");
        auto* canvas = page->findChild<QWidget*>("diceCanvas");
        auto* history = page->findChild<QTableWidget*>("diceHistory");
        QVERIFY(formula && roll && canvas && history);
        const int previousRolls = history->rowCount();
        QTRY_VERIFY_WITH_TIMEOUT(roll->isEnabled(), 2500);
        formula->setText("100d6");
        roll->click();
        QCOMPARE(history->rowCount(), previousRolls + 1);
        QTRY_VERIFY(canvas->minimumHeight() > 750);
    } else if (id == "delimiter") {
        auto* input = page->findChild<ElaPlainTextEdit*>("delimiterEditor");
        auto* issues = page->findChild<QTableWidget*>("delimiterIssues");
        QVERIFY(input && issues);
        input->setPlainText("call(" + QString(300, 'a') + "]");
        QVERIFY(issues->rowCount() > 0);
    } else if (id == "obfuscation" && locale == "en") {
        const auto fixture = dir.filePath("source.png");
        QImage image(32, 32, QImage::Format_RGB32);
        image.fill(Qt::cyan);
        QVERIFY(image.save(fixture));
        QMimeData mime;
        mime.setUrls({QUrl::fromLocalFile(fixture)});
        QDragEnterEvent drag(QPoint(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(page, &drag);
        QVERIFY(drag.isAccepted());
        QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(page, &drop);
        auto* run = page->findChild<ElaPushButton*>("obfuscationRun");
        auto* save = page->findChild<ElaPushButton*>("obfuscationSave");
        QVERIFY(run && save && run->isEnabled());
        run->click();
        QVERIFY(save->isEnabled());
    } else if (id == "carrier" && locale == "en") {
        auto* tabs = page->findChild<QTabWidget*>("carrierModes");
        auto* inspect = page->findChild<ElaLineEdit*>("carrierInspect");
        auto* preview = page->findChild<QLabel*>("carrierInspectPreview");
        auto* summary = page->findChild<QLabel*>("carrierAnalysisSummary");
        auto* extract = page->findChild<ElaPushButton*>("carrierExtractPayload");
        QVERIFY(tabs && inspect && preview && summary && extract);
        tabs->setCurrentIndex(1);
        window.resize(1180, 720);
        QTRY_VERIFY(tabs->height() < scroll->viewport()->height() / 2);
        QVERIFY(!summary->isVisibleTo(page));
        QVERIFY(preview->isHidden());
        QVERIFY(!extract->isEnabled());

        window.resize(640, 480);
        const auto fixture = dir.filePath("carrier.png");
        QImage image(32, 32, QImage::Format_RGB32);
        image.fill(Qt::cyan);
        QVERIFY(image.save(fixture));
        QFile file(fixture);
        QVERIFY(file.open(QIODevice::Append));
        QCOMPARE(file.write("preview attachment"), qint64(18));
        file.close();
        inspect->setText(fixture);
        QVERIFY(QMetaObject::invokeMethod(inspect, "editingFinished"));
        QVERIFY(extract->isEnabled());
        QVERIFY(summary->isVisibleTo(page));
        QVERIFY(extract->isVisibleTo(page));
        QVERIFY(!preview->pixmap().isNull());
        inspect->setText(dir.filePath("missing.png"));
        QVERIFY(!extract->isEnabled());
        QVERIFY(!summary->isVisibleTo(page));
        QVERIFY(preview->isHidden());
    } else if (id == "exif" && locale == "en") {
        auto* table = page->findChild<QTableWidget*>("exifBatchTable");
        QVERIFY(table);
        QImage image(32, 32, QImage::Format_RGB32);
        image.fill(Qt::green);
        const auto first = dir.filePath("first.png");
        const auto second = dir.filePath("second.png");
        QVERIFY(image.save(first));
        QVERIFY(image.save(second));
        QMimeData dropped;
        dropped.setUrls({QUrl::fromLocalFile(first), QUrl::fromLocalFile(second)});
        QDragEnterEvent drag(QPoint(10, 10), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(page, &drag);
        QVERIFY(drag.isAccepted());
        QDropEvent drop(QPointF(10, 10), Qt::CopyAction, &dropped, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(page, &drop);
        QTRY_COMPARE(table->rowCount(), 2);
    }
    if (spec.tabs == 0) {
        if (id == "url") {
            auto* input = page->findChild<ElaPlainTextEdit*>("urlInput");
            auto* decode = page->findChild<ElaPushButton*>("urlDeepDecode");
            auto* candidate = page->findChild<QLabel*>("urlUtf8Candidate");
            auto* samples = page->findChild<ElaComboBox*>("urlSamples");
            QVERIFY(input && decode && candidate && samples);
            QCOMPARE(samples->count(), 4);
            QVERIFY(!samples->currentText().isEmpty());
            QVERIFY(QMetaObject::invokeMethod(samples, "activated", Q_ARG(int, 2)));
            QCOMPARE(samples->currentIndex(), 0);
            QCOMPARE(input->toPlainText(), QString("%C4%E3%BA%C3%CA%C0%BD%E7"));
            const QString sample(350, 'a');
            input->setPlainText(sample);
            decode->click();
            QCOMPARE(candidate->text(), sample);
            QCOMPARE(candidate->textFormat(), Qt::PlainText);
        } else if (id == "case") {
            auto* input = page->findChild<ElaPlainTextEdit*>("caseInputText");
            auto* uppercase = page->findChild<ElaPlainTextEdit*>("casePreview0");
            auto* grid = page->findChild<QGridLayout*>("casePreviewGrid");
            QVERIFY(input && uppercase && grid);
            QCOMPARE(grid->count(), 11);
            input->setPlainText("Hello World\nSecond Line");
            QCOMPARE(uppercase->toPlainText(), QString("HELLO WORLD\nSECOND LINE"));
            QVERIFY(grid->itemAtPosition(1, 0));
            QVERIFY(!grid->itemAtPosition(0, 1));
            QTRY_COMPARE_WITH_TIMEOUT(scroll->horizontalScrollBar()->maximum(), 0, 800);
            window.resize(1180, 720);
            QTRY_VERIFY(grid->itemAtPosition(0, 2));
            QCOMPARE(uppercase->toPlainText(), QString("HELLO WORLD\nSECOND LINE"));
        } else if (id == "tree") {
            auto* generate = page->findChild<ElaPushButton*>("treeGenerate");
            QVERIFY(generate && generate->isVisibleTo(page));
            QVERIFY(!scroll->isAncestorOf(generate));
        } else if (id == "prime") {
            auto* input = page->findChild<ElaLineEdit*>("primeInput");
            auto* analyze = page->findChild<ElaPushButton*>("primeAnalyze");
            auto* divisors = page->findChild<QPlainTextEdit*>("primeDivisors");
            QVERIFY(input && analyze && divisors);
            input->setText("13835058055282163712");
            analyze->click();
            QVERIFY(divisors->toPlainText().contains("13835058055282163712"));
        } else if (id == "polynomial") {
            auto* degree = page->findChild<ElaComboBox*>("polynomialDegree");
            QVERIFY(degree && degree->findData(4) >= 0);
            degree->setCurrentIndex(degree->findData(4));
            auto* first = page->findChild<QWidget*>("polynomialTerm0");
            auto* last = page->findChild<QWidget*>("polynomialTerm4");
            QVERIFY(first && last);
            QTRY_VERIFY(last->isVisibleTo(page));
            QTRY_VERIFY(last->mapTo(page, QPoint()).y() > first->mapTo(page, QPoint()).y());
        } else if (id == "pdf" && locale == "en") {
            const auto fixture = dir.filePath("gallery.pdf");
            {
                QPdfWriter pdf(fixture);
                pdf.setResolution(72);
                QPainter painter(&pdf);
                for (int column = 0; column < 3; ++column) {
                    QImage image(128, 128, QImage::Format_RGB32);
                    image.fill(QColor::fromHsv(column * 75, 255, 255));
                    painter.drawImage(QPoint(16 + 130 * column, 16), image);
                }
            }
            auto* path = page->findChild<ElaLineEdit*>("pdfPathEdit");
            auto* scan = page->findChild<ElaPushButton*>("pdfScanBtn");
            auto* gallery = page->findChild<QGridLayout*>("pdfGalleryLayout");
            QVERIFY(path && scan && gallery);
            path->setText(fixture);
            scan->click();
            QTRY_COMPARE_WITH_TIMEOUT(gallery->count(), 3, 5000);
            QTRY_COMPARE_WITH_TIMEOUT(scroll->horizontalScrollBar()->maximum(), 0, 800);
            auto* firstCard = gallery->itemAtPosition(0, 0)->widget();
            auto* selected = firstCard->findChild<QCheckBox*>();
            QVERIFY(selected);
            selected->setChecked(false);
            window.resize(1180, 720);
            QTRY_VERIFY(gallery->itemAtPosition(0, 2));
            QCOMPARE(gallery->itemAtPosition(0, 0)->widget(), firstCard);
            QVERIFY(!selected->isChecked());
        }
        QTRY_COMPARE_WITH_TIMEOUT(scroll->horizontalScrollBar()->maximum(), 0, 800);
        if (!spec.imageWorkspace) return;
        auto* workspace = page->findChild<QBoxLayout*>(QString::fromLatin1(spec.id) + "Workspace");
        QVERIFY(workspace);
        QCOMPARE(workspace->direction(), QBoxLayout::TopToBottom);
        window.resize(1180, 720);
        QTRY_COMPARE(workspace->direction(), QBoxLayout::LeftToRight);
        QTRY_COMPARE_WITH_TIMEOUT(scroll->horizontalScrollBar()->maximum(), 0, 800);
        return;
    }

    auto* tabs = page->findChild<QTabWidget*>();
    QVERIFY(tabs);
    QCOMPARE(tabs->count(), spec.tabs);
    QVERIFY(!tabs->tabsClosable());
    QVERIFY(!tabs->isMovable());
    QVERIFY(tabs->usesScrollButtons());
    for (int tab = 0; tab < tabs->count(); ++tab) {
        tabs->setCurrentIndex(tab);
        QTRY_VERIFY_WITH_TIMEOUT(tabs->currentWidget()->isVisibleTo(page), 800);
        QTRY_COMPARE_WITH_TIMEOUT(scroll->horizontalScrollBar()->maximum(), 0, 800);
        if (id == "vault") {
            const auto object = tab == 0 ? "vaultEncrypt" : "vaultDecrypt";
            auto* action = page->findChild<ElaPushButton*>(object);
            QVERIFY(action && action->isVisibleTo(page));
            QVERIFY(!scroll->isAncestorOf(action));
            QVERIFY(action->width() >= action->fontMetrics().horizontalAdvance(action->text()));
        }
    }
}

void TestUi::timeCalendarDisplay_data()
{
    QTest::addColumn<QString>("locale");
    QTest::addColumn<bool>("dark");
    for (const auto* locale : {"en", "zh_CN", "zh_TW"}) {
        QTest::addRow("%s-light", locale) << QString::fromLatin1(locale) << false;
        QTest::addRow("%s-dark", locale) << QString::fromLatin1(locale) << true;
    }
}

void TestUi::timeCalendarDisplay()
{
    QFETCH(QString, locale);
    QFETCH(bool, dark);
    const auto previousTheme = eTheme->getThemeMode();
    const auto restoreTheme = qScopeGuard([previousTheme] { eTheme->setThemeMode(previousTheme); });
    eTheme->setThemeMode(dark ? ElaThemeType::Dark : ElaThemeType::Light);

    QTemporaryDir dir;
    AppSettings settings(dir.filePath("time-calendar.ini"));
    QVERIFY(settings.setLocale(locale));
    timecalc::TimePage page;
    page.setAttribute(Qt::WA_DontShowOnScreen);
    page.resize(640, 480);
    page.show();
    auto* tabs = page.findChild<QTabWidget*>("timeTabs");
    auto* scroll = page.findChild<ElaScrollArea*>();
    auto* start = page.findChild<QDateTimeEdit*>("timeStartDateTime");
    auto* end = page.findChild<QDateTimeEdit*>("timeEndDateTime");
    auto* summary = page.findChild<QLabel*>("timeDurationSummary");
    auto* workdays = page.findChild<QLabel*>("timeBusinessDays");
    QVERIFY(tabs && scroll && start && end && summary && workdays);
    start->setDateTime(QDateTime(QDate(2026, 11, 26), QTime(12, 0)));
    end->setDateTime(start->dateTime().addDays(7));
    const QString expected = locale == "en" ? QStringLiteral("1 week")
        : locale == "zh_CN" ? QStringLiteral("1 周") : QStringLiteral("1 週");
    QCOMPARE(summary->text(), expected);
    QVERIFY(workdays->text().startsWith(locale == "en" ? QStringLiteral("5 days") : QStringLiteral("5 天")));
    const auto quickAdd = page.findChildren<ElaPushButton*>("timeQuickAdd");
    QCOMPARE(quickAdd.size(), 5);
    QCOMPARE(quickAdd.first()->text(), locale == "en" ? QStringLiteral("+1 Day") : QStringLiteral("+1 天"));

    const struct { int tab; const char* name; } editors[] = {
        {0, "timeStartDateTime"}, {0, "timeEndDateTime"},
        {1, "timeSourceDateTime"}, {2, "timeOffsetDate"}
    };
    for (const auto& [tab, name] : editors) {
        tabs->setCurrentIndex(tab);
        auto* edit = page.findChild<QDateTimeEdit*>(name);
        QVERIFY2(edit && edit->calendarPopup(), name);
        scroll->ensureWidgetVisible(edit);
        auto* calendar = edit->calendarWidget();
        QVERIFY(calendar);

        const auto input = edit->grab().toImage();
        const auto background = input.pixelColor(input.width() * 3 / 4, input.height() / 2);
        QVERIFY2(dark ? background.lightness() < 120 : background.lightness() > 160, name);

        QTest::mouseClick(edit, Qt::LeftButton, Qt::NoModifier, QPoint(edit->width() - 9, edit->height() / 2));
        QTRY_VERIFY_WITH_TIMEOUT(calendar->isVisible(), 800);
        auto* grid = calendar->findChild<QTableView*>();
        QVERIFY(grid);
        QVERIFY(grid->model()->rowCount() >= 7);
        const bool showsWeekNumbers = calendar->verticalHeaderFormat() == QCalendarWidget::ISOWeekNumbers;
        QCOMPARE(grid->model()->columnCount(), showsWeekNumbers ? 8 : 7);
        for (int row = 0; row < grid->model()->rowCount(); ++row) {
            for (int column = 0; column < grid->model()->columnCount(); ++column) {
                const auto index = grid->model()->index(row, column);
                QStyleOptionViewItem option;
                option.initFrom(grid);
                option.index = index;
                option.rect = grid->visualRect(index);
                option.features = QStyleOptionViewItem::HasDisplay;
                option.text = index.data().toString();
                QVERIFY(grid->viewport()->rect().contains(option.rect));
                const auto textRect = grid->style()->subElementRect(QStyle::SE_ItemViewItemText, &option, grid);
                QVERIFY2(textRect.width() >= option.fontMetrics.horizontalAdvance(option.text), qPrintable(option.text));
            }
        }

        const auto dayCell = grid->visualRect(grid->model()->index(3, 3));
        QTest::mouseClick(grid->viewport(), Qt::LeftButton, Qt::NoModifier, dayCell.center());
        QCOMPARE(edit->date(), calendar->selectedDate());
        QTRY_VERIFY_WITH_TIMEOUT(!calendar->isVisible(), 800);
    }
}
