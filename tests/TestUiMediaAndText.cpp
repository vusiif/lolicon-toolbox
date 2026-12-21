#include "TestUi.h"

#include <QTest>
#include <ElaComboBox.h>
#include <ElaIconButton.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaSpinBox.h>
#include <ElaTheme.h>
#include <QCheckBox>
#include <QCoreApplication>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMimeData>
#include <QPainter>
#include <QPdfWriter>
#include <QScopeGuard>
#include <QScrollArea>
#include <QScrollBar>
#include <QSemaphore>
#include <QTemporaryDir>
#include <QTextDocument>

#include "TestHttpServer.h"
#include "LazyToolPage.h"
#include "MainWindow.h"
#include "SettingsPage.h"
#include "TextStylePage.h"
#include "VoiceDesignerPage.h"
#include "CharacterArtPage.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"

void TestUi::textStyleVariantAndLiveConvert()
{
    TextStylePage page;
    auto started = std::make_shared<QSemaphore>();
    auto release = std::make_shared<QSemaphore>();
    const auto releaseOnExit = qScopeGuard([release] { release->release(); });
    page.setRunner([started, release](const QString&, auto, const QString&, uint64_t seed, const textstyle::Control&) {
        if (seed == 11) {
            started->release();
            release->tryAcquire(1, 5000);
        }
        textstyle::Result result;
        result.output = QString::number(seed);
        result.stats.matched = static_cast<int>(seed);
        return result;
    });
    QString copied;
    page.setClipboardWriter([&copied](const QString& text) { copied = text; return true; });
    auto* input = page.findChild<ElaPlainTextEdit*>("textStyleInput");
    auto* output = page.findChild<ElaPlainTextEdit*>("textStyleOutput");
    auto* seed = page.findChild<ElaLineEdit*>("textStyleSeed");
    auto* live = page.findChild<QCheckBox*>("textStyleLiveConvert");
    input->setPlainText("sample");
    seed->setText("10");
    live->setChecked(true);
    live->setChecked(false);
    QTest::qWait(250);
    QVERIFY(output->toPlainText().isEmpty());

    page.findChild<ElaPushButton*>("textStyleConvert")->click();
    QTRY_COMPARE(output->toPlainText(), QString("10"));
    QTRY_VERIFY(started->available() == 1);
    auto* variant = page.findChild<ElaPushButton*>("textStyleVariant0");
    QVERIFY(!variant->isEnabled());
    QVERIFY(page.findChild<ElaPushButton*>("textStyleCopy")->isEnabled());
    release->release();
    QTRY_VERIFY(variant->isEnabled());
    variant->click();
    QCOMPARE(output->toPlainText(), QString("11"));
    QCOMPARE(seed->text(), QString("11"));
    QVERIFY(page.findChild<QLabel*>("textStyleStatus")->text().contains("Matched 11"));
    page.findChild<ElaPushButton*>("textStyleCopySeed")->click();
    QCOMPARE(copied, QString("11"));
}

void TestUi::textStyleWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("style-ui.ini")); QVERIFY(settings.setLocale("en"));
    settings.setLastPage("text.style_converter");
    ToolRegistry tools; ToolDescriptor descriptor; descriptor.id = "text.style_converter"; descriptor.name = "Text Style Converter";
    int loads = 0; descriptor.factory = [&](QWidget* parent) { ++loads; return new TextStylePage(parent, &settings); }; QVERIFY(tools.registerTool(descriptor));
    NavigationManager navigation; QVERIFY(navigation.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10})); QVERIFY(navigation.addItem({.toolId = descriptor.id, .groupId = "encoding", .order = 30}));
    MainWindow window(settings,tools,navigation); window.setAttribute(Qt::WA_DontShowOnScreen); window.resize(1100,900); window.show();
    auto* page = window.findChild<TextStylePage*>(); QVERIFY(page); QCOMPARE(loads,1);
    QString copiedPayload; page->setClipboardWriter([&](const QString& value) { copiedPayload = value; return true; });
    auto* input = page->findChild<ElaPlainTextEdit*>("textStyleInput"); auto* output = page->findChild<ElaPlainTextEdit*>("textStyleOutput");
    auto* convert = page->findChild<ElaPushButton*>("textStyleConvert"); auto* dice = page->findChild<ElaIconButton*>("textStyleRandomSeed"); QVERIFY(dice);
    QVERIFY(!page->findChild<ElaPushButton*>("textStyleRegenerate"));
    auto* seed = page->findChild<ElaLineEdit*>("textStyleSeed"); auto* presets = page->findChild<ElaComboBox*>("textStylePreset");
    auto* copy = page->findChild<ElaPushButton*>("textStyleCopy"); auto* randomConvert = page->findChild<ElaPushButton*>("textStyleRandomConvert"); QVERIFY(randomConvert);
    QVERIFY(!page->findChild<ElaPushButton*>("textStyleAdvanced")); QVERIFY(!page->findChild<ElaPushButton*>("textStyleCopyParameters"));
    QVERIFY(!convert->isEnabled()); QVERIFY(output->isReadOnly()); QVERIFY(!seed->text().isEmpty());
    input->setPlainText("你好，我喜欢你。ABC 😀"); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000);
    QVERIFY(!seed->text().isEmpty()); const auto originalSeed = seed->text(); const auto first = output->document()->toRawText(); QVERIFY(copy->isEnabled());
    convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QCOMPARE(output->document()->toRawText(),first); QCOMPARE(seed->text(),originalSeed);
    dice->click(); QVERIFY(seed->text()!=originalSeed); QVERIFY(output->toPlainText().isEmpty()); QVERIFY(!copy->isEnabled());
    convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000);
    const auto beforeRoll = seed->text(); randomConvert->click(); QTRY_VERIFY_WITH_TIMEOUT(copy->isEnabled(),5000);
    QVERIFY(seed->text() != beforeRoll); QVERIFY(!output->toPlainText().isEmpty());
    const auto rolledOutput = output->document()->toRawText(); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QCOMPARE(output->document()->toRawText(), rolledOutput);
    QCoreApplication::processEvents();
    auto* styles = page->findChild<ElaComboBox*>("textStyleStyle");
    QCOMPARE(styles->mapTo(page, QPoint()).y(), presets->mapTo(page, QPoint()).y());
    QCOMPARE(convert->mapTo(page, QPoint()).y(), copy->mapTo(page, QPoint()).y());
    seed->setText("18446744073709551615"); QVERIFY(output->toPlainText().isEmpty()); QVERIFY(!copy->isEnabled()); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000);
    copy->click(); QCOMPARE(copiedPayload,output->document()->toRawText()); const auto retainedOutput = output->document()->toRawText();
    page->setClipboardWriter([](const QString&) { return false; }); copy->click(); QVERIFY(page->findChild<QLabel*>("textStyleStatus")->text().contains("retry copying"));
    page->setClipboardWriter([&](const QString& value) { copiedPayload = value; return true; });
    copy->click();
    QVERIFY(settings.setLocale("zh_CN")); QCoreApplication::processEvents(); QCOMPARE(convert->text(),QString("转换")); QCOMPARE(output->document()->toRawText(),retainedOutput);
    QCOMPARE(window.getNavigationNodeTitle(window.pageKey(descriptor.id)),QString("文本风格转换"));
    eTheme->setThemeMode(ElaThemeType::Dark); QTest::qWait(250); QCOMPARE(output->document()->toRawText(),retainedOutput); QVERIFY(testui::saveUiShot(&window, "text-style-dark.png"));
    QVERIFY(settings.setLocale("zh_TW")); QCoreApplication::processEvents(); QCOMPARE(convert->text(),QString("轉換")); QCOMPARE(output->document()->toRawText(),retainedOutput);
    eTheme->setThemeMode(ElaThemeType::Light); QTest::qWait(250); QVERIFY(testui::saveUiShot(&window, "text-style-light.png"));
    window.resize(640,480);
    QTRY_VERIFY(convert->mapTo(page, QPoint()).y() >= input->mapTo(page, QPoint()).y() + input->height());
    QTRY_VERIFY(copy->mapTo(page, QPoint()).y() >= output->mapTo(page, QPoint()).y() + output->height());
    QTest::qWait(100); QVERIFY(testui::saveUiShot(&window, "text-style-small.png"));
    seed->clear(); QVERIFY(!convert->isEnabled()); QVERIFY(randomConvert->isEnabled()); seed->insert("-1"); QVERIFY(seed->text().isEmpty());
    seed->insert("中文"); QVERIFY(seed->text().isEmpty()); seed->insert("18446744073709551616"); QVERIFY(seed->text().isEmpty());
    QTest::keyClicks(seed, "CAT42"); QCOMPARE(seed->text(), QString("cat42"));
    convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); const auto namedOutput = output->document()->toRawText();
    QCOMPARE(seed->text(), QString("cat42"));
    page->findChild<ElaPushButton*>("textStyleCopySeed")->click(); QCOMPARE(copiedPayload, QString("cat42"));
    seed->setText("CaT42"); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QCOMPARE(output->document()->toRawText(), namedOutput);
    seed->selectAll(); seed->insert("bad!"); QCOMPARE(seed->text(), QString("cat42"));
    seed->setText("00042"); presets->setCurrentIndex(presets->findData("heavy")); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QCOMPARE(seed->text(),QString("42"));
    page->findChild<ElaPushButton*>("textStyleClear")->click(); QVERIFY(input->toPlainText().isEmpty()); QCOMPARE(seed->text(),QString("42")); QCOMPARE(presets->currentData().toString(),QString("heavy"));
    QVERIFY(!convert->isEnabled()); QVERIFY(!copy->isEnabled());
    input->setPlainText(" \t\n"); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QCOMPARE(output->toPlainText(),QString(" \t\n"));
    input->setPlainText("<script>&ABC🙂</script>"); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QVERIFY(output->toPlainText().contains("<script>&ABC🙂</script>"));
    input->setPlainText(QString(100*1024,'x')); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); copy->click(); QCOMPARE(copiedPayload,output->document()->toRawText()); QVERIFY(copiedPayload.size()>=100*1024);
    auto entered = std::make_shared<QSemaphore>(), release = std::make_shared<QSemaphore>();
    page->setRunner([entered,release](const QString& text, auto style, const QString& preset, const uint64_t s, const textstyle::Control&) {
        entered->release(); release->acquire(); return textstyle::Engine::transform(text,std::move(style),preset,s);
    });
    input->setPlainText("late old input"); convert->click(); QTRY_VERIFY_WITH_TIMEOUT(entered->available()>0,5000); entered->acquire(); input->setPlainText("new current input");
    release->release(); QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QVERIFY(output->toPlainText().isEmpty()); QCOMPARE(input->toPlainText(),QString("new current input"));
    convert->click(); QTRY_VERIFY_WITH_TIMEOUT(entered->available()>0,5000); entered->acquire(); page->findChild<ElaPushButton*>("textStyleCancel")->click(); release->release();
    QTRY_VERIFY_WITH_TIMEOUT(convert->isEnabled(),5000); QVERIFY(output->toPlainText().isEmpty()); QVERIFY(!copy->isEnabled());
    auto ended = std::make_shared<QSemaphore>(); auto* closing = new TextStylePage();
    closing->setRunner([entered,release,ended](const QString& text, auto style, const QString& preset, const uint64_t s, const textstyle::Control& control) {
        entered->release(); release->acquire(); auto result = textstyle::Engine::transform(text,std::move(style),preset,s,control); ended->release(); return result;
    });
    closing->findChild<ElaPlainTextEdit*>("textStyleInput")->setPlainText("close while running"); closing->findChild<ElaPushButton*>("textStyleConvert")->click();
    QTRY_VERIFY_WITH_TIMEOUT(entered->available()>0,5000); entered->acquire(); delete closing; release->release(); QTRY_VERIFY_WITH_TIMEOUT(ended->available()>0,5000);
    settings.sync(); TextStylePage fresh(nullptr,&settings); QVERIFY(fresh.findChild<ElaPlainTextEdit*>("textStyleInput")->toPlainText().isEmpty());
    QVERIFY(!fresh.findChild<ElaLineEdit*>("textStyleSeed")->text().isEmpty());
    QCOMPARE(fresh.findChild<ElaComboBox*>("textStylePreset")->currentData().toString(),QString("heavy"));
}
void TestUi::characterArtWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("art.ini")); QVERIFY(settings.setLocale("en"));
    ToolDescriptor descriptor; descriptor.id="image.character_art"; descriptor.name="Character Art Generator";
    int loads=0; descriptor.factory=[&loads, &settings](QWidget* parent) { ++loads; return new CharacterArtPage(parent, &settings); };
    LazyToolPage lazy(descriptor); lazy.setAttribute(Qt::WA_DontShowOnScreen); lazy.resize(1050,900);
    QCOMPARE(loads,0); lazy.show(); QTRY_COMPARE(loads,1);
    auto* page=qobject_cast<CharacterArtPage*>(lazy.page()); QVERIFY(page);
    auto* generate=page->findChild<ElaPushButton*>("artGenerate"); auto* copy=page->findChild<ElaPushButton*>("artCopy");
    auto* columns=page->findChild<ElaSpinBox*>("artColumns"); auto* zoom=page->findChild<ElaSpinBox*>("artZoom");
    QVERIFY(generate && copy && columns && zoom); QVERIFY(!generate->isEnabled()); QVERIFY(!copy->isEnabled());
    QImage source(400,300,QImage::Format_RGB32); source.fill(Qt::white);
    { QPainter painter(&source); painter.setBrush(Qt::black); painter.drawEllipse(100,50,200,200); }
    const auto inputPath=dir.filePath("circle.png"); QVERIFY(source.save(inputPath)); page->openImage(inputPath);
    QTRY_VERIFY_WITH_TIMEOUT(generate->isEnabled(),3000); generate->click(); QTRY_VERIFY_WITH_TIMEOUT(copy->isEnabled(),3000);
    QVERIFY(page->result().success()); QCOMPARE(page->result().columns,80); const auto text=page->result().text;
    QString copied; page->setClipboardWriter([&copied](const QString& value) { copied=value; return true; }); copy->click(); QCOMPARE(copied,text);
    QVERIFY(page->saveText(dir.filePath("result.txt"))); QVERIFY(page->savePng(dir.filePath("result.png")));
    QFile file(dir.filePath("result.txt")); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(),text.toUtf8());
    QVERIFY(!page->saveText(dir.filePath("result.txt"))); QVERIFY(!QImage(dir.filePath("result.png")).isNull());
    zoom->setValue(50); QCOMPARE(page->result().text,text);
    eTheme->setThemeMode(ElaThemeType::Dark); QCOMPARE(page->result().text,text); QVERIFY(testui::saveUiShot(page, "character-art-dark.png"));
    QVERIFY(settings.setLocale("zh_CN")); QCoreApplication::processEvents(); QCOMPARE(generate->text(),QStringLiteral("生成")); QCOMPARE(page->result().text,text);
    QVERIFY(settings.setLocale("zh_TW")); QCoreApplication::processEvents(); QCOMPARE(generate->text(),QStringLiteral("產生"));
    QVERIFY(settings.setLocale("en")); columns->setValue(100); QVERIFY(!page->result().success()); QVERIFY(!copy->isEnabled());
    generate->click(); page->findChild<ElaPushButton*>("artCancel")->click(); QTRY_VERIFY(generate->isEnabled()); QVERIFY(!page->result().success());
    generate->click(); QTRY_VERIFY(copy->isEnabled()); page->findChild<ElaPushButton*>("artClear")->click(); QVERIFY(!generate->isEnabled()); QVERIFY(!copy->isEnabled());
    page->openImage(dir.filePath("missing.png")); QTRY_VERIFY(page->findChild<ElaPushButton*>("artOpen")->isEnabled()); QVERIFY(!generate->isEnabled());
    page->openImage(inputPath); QTRY_VERIFY(generate->isEnabled()); generate->click(); QTRY_VERIFY(copy->isEnabled());
    lazy.resize(560,850); QTest::qWait(100); QVERIFY(testui::saveUiShot(page, "character-art-small.png"));
    lazy.hide(); lazy.show(); QCOMPARE(loads,1); QVERIFY(page->result().success());
    auto* palette=page->findChild<ElaComboBox*>("artPalette"); auto* custom=page->findChild<ElaLineEdit*>("artCustomCharacters");
    QVERIFY(palette && custom); palette->setCurrentIndex(2); QVERIFY(custom->isVisible()); QVERIFY(!copy->isEnabled());
    custom->setText(QStringLiteral("春夏秋冬")); QVERIFY(generate->isEnabled()); generate->click(); QTRY_VERIFY(copy->isEnabled());
    QVERIFY(page->savePng(dir.filePath("custom.png"))); QVERIFY(testui::saveUiShot(page, "character-art-custom.png"));
    custom->setText(QStringLiteral("A\U0010ffff")); QVERIFY(!generate->isEnabled()); QVERIFY(!copy->isEnabled());
    QVERIFY(page->findChild<QLabel*>("artStatus")->text().contains(QStringLiteral("\U0010ffff")));
    palette->setCurrentIndex(0); QVERIFY(generate->isEnabled()); QVERIFY(!custom->isVisible());

    // Silhouette text mode workflow (Stage 1).
    auto* mode = page->findChild<ElaComboBox*>("artMode");
    auto* silhouetteText = page->findChild<ElaPlainTextEdit*>("artSilhouetteText");
    QVERIFY(mode && silhouetteText);
    mode->setCurrentIndex(1);
    QVERIFY(silhouetteText->isVisible());
    QVERIFY(!palette->isVisible());
    QCOMPARE(columns->value(), characterart::DefaultReadableColumns);
    QVERIFY(generate->isEnabled());
    generate->click();
    QTRY_VERIFY_WITH_TIMEOUT(copy->isEnabled(), 3000);
    QVERIFY(page->result().success());
    QCOMPARE(page->result().columns, characterart::DefaultReadableColumns);
    QVERIFY(page->saveText(dir.filePath("silhouette.txt")));
    QVERIFY(page->savePng(dir.filePath("silhouette.png")));
    QVERIFY(!QImage(dir.filePath("silhouette.png")).isNull());
    // Unsupported ASCII letters in silhouette mode must be rejected cleanly.
    silhouetteText->setPlainText(QStringLiteral("春风ABC"));
    generate->click();
    QVERIFY(!page->result().success());
    QVERIFY(page->findChild<QLabel*>("artStatus")->text().contains("A"));

    // Offline word mosaic mode workflow (Stage 2).
    mode->setCurrentIndex(2);
    QVERIFY(!silhouetteText->isVisible());
    QVERIFY(!palette->isVisible());
    QVERIFY(page->findChild<QWidget*>("artFluency")->isVisible());
    QVERIFY(generate->isEnabled());
    generate->click();
    QTRY_VERIFY_WITH_TIMEOUT(copy->isEnabled(), 5000);
    QVERIFY(page->result().success());
    QCOMPARE(page->result().columns, characterart::DefaultReadableColumns);
    QVERIFY(page->saveText(dir.filePath("poetic.txt")));
    QVERIFY(page->savePng(dir.filePath("poetic.png")));
    QVERIFY(!QImage(dir.filePath("poetic.png")).isNull());

    // AI readable art mode workflow (Stage 3 + Stage 4 vision theme recognition, loopback mock server).
    mode->setCurrentIndex(3);
    auto* aiTheme = page->findChild<ElaLineEdit*>("artAiTheme");
    auto* aiStyle = page->findChild<ElaComboBox*>("artAiStyle");
    auto* aiVision = page->findChild<ElaPushButton*>("artAiVision");
    auto* aiPolish = page->findChild<ElaPushButton*>("artAiPolish");
    QVERIFY(aiTheme && aiStyle && aiVision && aiPolish);
    QVERIFY(aiTheme->isVisible() && aiVision->isVisible());
    QVERIFY(!generate->isEnabled()); // AI not configured yet and theme is empty
    QVERIFY(!aiVision->isEnabled());
    TestHttpServer aiServer;
    bool visionUploaded = false;
    aiServer.onRequest = [&aiServer, &visionUploaded](const QByteArray& body) {
        const auto req = QJsonDocument::fromJson(body).object();
        const auto userContent = req.value("messages").toArray()[1].toObject().value("content");
        if (userContent.isArray()) {
            visionUploaded = true;
            aiServer.response = TestHttpServer::wrap(QStringLiteral(
                R"({"theme":"墨色圆月与秋夜山居，清风、孤影、松声","style":"classical","summary":"黑白高反差圆影"})"));
            return;
        }
        const auto payload = QJsonDocument::fromJson(userContent.toString().toUtf8()).object();
        QJsonArray out;
        for (const auto& sv : payload.value("spans").toArray()) {
            const auto sObj = sv.toObject();
            const int id = sObj.value("id").toInt();
            const int len = sObj.value("length").toInt();
            QString text;
            const QString pool = QStringLiteral("春风吹过山谷云影落在清溪之上远峰如墨近树含烟");
            for (int k = 0; k < len; ++k) text += pool[k % pool.size()];
            out.append(QJsonObject{{"id", id}, {"text", text}});
        }
        aiServer.response = TestHttpServer::wrap(QString::fromUtf8(
            QJsonDocument(QJsonObject{{"spans", out}}).toJson(QJsonDocument::Compact)));
    };
    QVERIFY(settings.setAiConfiguration({.baseUrl = aiServer.url(), .model = "mock-art", .apiKey = "test-key"}));
    QVERIFY(aiVision->isEnabled());
    QVERIFY(!visionUploaded); // Never upload automatically before clicking.
    aiVision->click();
    QTRY_VERIFY_WITH_TIMEOUT(aiTheme->text().contains(QStringLiteral("墨色圆月")), 5000);
    QVERIFY(visionUploaded);
    QCOMPARE(aiStyle->currentData().toString(), QString("classical"));
    columns->setValue(16);
    QVERIFY(generate->isEnabled());
    generate->click();
    QTRY_VERIFY_WITH_TIMEOUT(copy->isEnabled(), 5000);
    QVERIFY(page->result().success());
    QCOMPARE(page->result().columns, 16);
    QVERIFY(aiServer.requests >= 2);
    QVERIFY(page->saveText(dir.filePath("ai.txt")));
    QVERIFY(page->savePng(dir.filePath("ai.png")));
    QVERIFY(!QImage(dir.filePath("ai.png")).isNull());

    // Switch back to classic mode and confirm classic column count was preserved.
    mode->setCurrentIndex(0);
    QVERIFY(!silhouetteText->isVisible());
    QVERIFY(!aiTheme->isVisible());
    QVERIFY(palette->isVisible());
    QCOMPARE(columns->value(), 100);
}
void TestUi::voiceDesignerWorkflow()
{
    QTemporaryDir dir; TestHttpServer server; AppSettings settings(dir.filePath("voice.ini"));
    QVERIFY(settings.setLocale("en")); QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "text-model", .apiKey = "test-only-key"}));
    ToolRegistry tools; ToolDescriptor descriptor;
    descriptor.id = "speech.voice_designer"; descriptor.name = "Voice Designer";
    int loads = 0;
    descriptor.factory = [&loads, &settings](QWidget* parent) { ++loads; return new VoiceDesignerPage(parent, &settings); };
    QVERIFY(tools.registerTool(descriptor));
    LazyToolPage lazy(descriptor); lazy.setAttribute(Qt::WA_DontShowOnScreen); lazy.resize(1050, 750);
    QCOMPARE(loads, 0); lazy.show(); QTRY_COMPARE(loads, 1);
    auto* page = qobject_cast<VoiceDesignerPage*>(lazy.page()); QVERIFY(page);
    auto* description = page->findChild<ElaPlainTextEdit*>("voiceDescription");
    auto* preview = page->findChild<ElaPlainTextEdit*>("voicePreviewText");
    auto* generate = page->findChild<ElaPushButton*>("voiceGenerate");
    auto* cancel = page->findChild<ElaPushButton*>("voiceCancel");
    auto* clear = page->findChild<ElaPushButton*>("voiceClear");
    auto* status = page->findChild<QLabel*>("voiceStatus");
    QVERIFY(description && preview && generate && cancel && clear && status);
    QVERIFY(!generate->isEnabled()); QVERIFY(!cancel->isEnabled()); QCOMPARE(server.requests, 0);
    auto* connection = page->findChild<QLabel*>("voiceConnection"); QVERIFY(connection);
    // Voice API must NOT inherit Text AI credentials when unsaved.
    QVERIFY(!settings.hasVoiceConfiguration());
    QCOMPARE(settings.voiceConfiguration().baseUrl, AppSettings::defaultVoiceBaseUrl());
    QVERIFY(settings.voiceConfiguration().apiKey.isEmpty());
    QVERIFY(connection->text().contains("not saved"));
    QVERIFY(connection->text().contains(AppSettings::defaultVoiceModel()));
    description->setPlainText(QStringLiteral("温暖、沉稳的成年声音。")); preview->setPlainText(QStringLiteral("你好\nHello\u00a0world!"));
    QVERIFY(!generate->isEnabled()); QCOMPARE(server.requests, 0);
    // Configure an independent Voice API explicitly to enable generation.
    QVERIFY(settings.setVoiceConfiguration({.baseUrl = server.url(), .model = AppSettings::defaultVoiceModel(), .apiKey = "voice-test-key"}));
    QVERIFY(settings.hasVoiceConfiguration());
    QVERIFY(generate->isEnabled()); QCOMPARE(server.requests, 0);
    QVERIFY(!connection->text().contains("not saved"));
    QVERIFY(connection->text().contains(AppSettings::defaultVoiceModel()));
    const QByteArray audio = QByteArray::fromHex("524946460402000057415645666d74201000000001000100c05d000080bb00000200100064617461e0010000") + QByteArray(480, '\0');
    QVERIFY(speech::MiMoTtsService::validWav(audio));
    server.response = QJsonDocument(QJsonObject{{"choices", QJsonArray{QJsonObject{{"message", QJsonObject{
        {"audio", QJsonObject{{"data", QString::fromLatin1(audio.toBase64())}}}}}, {"finish_reason", "stop"}}}}}).toJson();
    generate->click(); QTRY_VERIFY_WITH_TIMEOUT(page->resultIsCurrent(), 3000);
    QCOMPARE(page->result()->audioData, audio); QCOMPARE(server.requests, 1);
    QCOMPARE(page->result()->snapshot.previewText, QStringLiteral("你好\nHello\u00a0world!"));
    QCOMPARE(QJsonDocument::fromJson(server.lastBody).object()["model"].toString(), AppSettings::defaultVoiceModel());
    QVERIFY(server.lastHeaders.contains("Bearer voice-test-key"));
    QVERIFY(status->text().contains("validated")); QVERIFY(status->text().contains("24000 Hz"));
    auto* play = page->findChild<ElaPushButton*>("voicePlay");
    auto* stop = page->findChild<ElaPushButton*>("voiceStop");
    auto* save = page->findChild<ElaPushButton*>("voiceSave");
    auto* time = page->findChild<QLabel*>("voiceTime");
    auto* notice = page->findChild<QLabel*>("voiceNotice");
    QVERIFY(play && stop && save && time && notice);
    QVERIFY(play->isEnabled()); QVERIFY(save->isEnabled()); QVERIFY(!stop->isEnabled());
    QCOMPARE(time->text(), QStringLiteral("0:00 / 0:00")); // 10 ms of silence
    // Playback starts asynchronously; a host without an audio device reports an error instead.
    play->click();
    QTRY_VERIFY_WITH_TIMEOUT(page->isPlaying() || notice->isVisible(), 5000);
    if (page->isPlaying()) {
        QCOMPARE(play->text(), QStringLiteral("Pause")); QVERIFY(stop->isEnabled());
        stop->click(); QTRY_VERIFY(!page->isPlaying()); QCOMPARE(play->text(), QStringLiteral("Play"));
    }
    QVERIFY(page->resultIsCurrent());
    const auto wavPath = dir.filePath("voice.wav");
    QVERIFY(page->saveWav(wavPath)); QVERIFY(notice->isVisible()); QVERIFY(notice->text().contains("voice.wav"));
    QFile saved(wavPath); QVERIFY(saved.open(QIODevice::ReadOnly)); QCOMPARE(saved.readAll(), audio); saved.close();
    QVERIFY(!page->saveWav(wavPath)); QVERIFY(notice->text().contains("never overwritten")); // Existing files are kept.
    QFile kept(wavPath); QVERIFY(kept.open(QIODevice::ReadOnly)); QCOMPARE(kept.readAll(), audio); kept.close();
    settings.setThemeMode(ElaThemeType::Dark); eTheme->setThemeMode(ElaThemeType::Dark);
    QVERIFY(page->resultIsCurrent()); QVERIFY(testui::saveUiShot(page, "voice-designer-dark.png"));
    QVERIFY(settings.setLocale("zh_CN")); QCoreApplication::processEvents();
    QCOMPARE(generate->text(), QStringLiteral("生成试听")); QVERIFY(page->resultIsCurrent());
    QVERIFY(status->text().contains(QStringLiteral("校验")));
    QVERIFY(settings.setLocale("zh_TW")); QCoreApplication::processEvents(); QCOMPARE(generate->text(), QStringLiteral("產生試聽"));
    QVERIFY(settings.setLocale("en"));
    QCoreApplication::processEvents(); QCOMPARE(play->text(), QStringLiteral("Play"));
    play->click(); QTRY_VERIFY_WITH_TIMEOUT(page->isPlaying() || notice->isVisible(), 5000);
    description->setPlainText("new description"); QVERIFY(!page->isPlaying()); // Editing stops stale playback.
    QVERIFY(!page->resultIsCurrent()); QVERIFY(status->text().contains("out of date"));
    QVERIFY(!play->isEnabled()); QVERIFY(!save->isEnabled()); QVERIFY(!notice->isVisible()); QVERIFY(!page->saveWav(dir.filePath("stale.wav")));
    QVERIFY(!QFile::exists(dir.filePath("stale.wav")));
    server.hold = true; generate->click(); QTRY_COMPARE(server.requests, 2); QVERIFY(cancel->isEnabled()); QVERIFY(!generate->isEnabled());
    preview->appendPlainText("edit during request"); QTRY_VERIFY(generate->isEnabled()); QVERIFY(!cancel->isEnabled()); QVERIFY(!page->resultIsCurrent());
    generate->click(); QTRY_COMPARE(server.requests, 3); cancel->click(); QTRY_VERIFY(generate->isEnabled()); QVERIFY(status->text().contains("cancelled"));
    generate->click(); QTRY_COMPARE(server.requests, 4);
    // Changing Text AI settings must NOT interrupt an independent Voice API request.
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "another-text-model", .apiKey = "other-test-key"}));
    QCoreApplication::processEvents();
    QVERIFY(cancel->isEnabled());
    // Changing Voice API settings cancels the in-flight request immediately.
    QVERIFY(settings.setVoiceConfiguration({.baseUrl = server.url(), .model = "custom-voicedesign", .apiKey = "voice-test-key-2"}));
    QTRY_VERIFY(generate->isEnabled()); QVERIFY(!cancel->isEnabled()); QCOMPARE(server.requests, 4);
    QVERIFY(connection->text().contains("custom-voicedesign")); QVERIFY(!connection->text().contains("not saved"));
    generate->click(); QTRY_COMPARE(server.requests, 5);
    QCOMPARE(QJsonDocument::fromJson(server.lastBody).object()["model"].toString(), QString("custom-voicedesign"));
    QVERIFY(server.lastHeaders.contains("Bearer voice-test-key-2"));
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "text-again", .apiKey = "text-test-key"})); QCoreApplication::processEvents();
    QVERIFY(cancel->isEnabled());
    QVERIFY(settings.setVoiceConfiguration({.baseUrl = server.url(), .model = "custom-voicedesign", .apiKey = "voice-test-key-2"}));
    QTRY_VERIFY(!cancel->isEnabled()); QVERIFY(generate->isEnabled());
    generate->click(); QTRY_COMPARE(server.requests, 6); lazy.hide(); QTRY_VERIFY(!cancel->isEnabled());
    lazy.show(); QCOMPARE(loads, 1); QCOMPARE(server.requests, 6);
    server.hold = false; server.status = 400; server.response = "private text and secret";
    generate->click(); QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("400"), 3000);
    QVERIFY(!status->text().contains("private")); QVERIFY(generate->isEnabled());
    clear->click(); QVERIFY(description->toPlainText().isEmpty()); QVERIFY(preview->toPlainText().isEmpty());
    QVERIFY(!page->result()); QVERIFY(!generate->isEnabled());
    lazy.resize(540, 720); description->setPlainText("small window"); preview->setPlainText("hello");
    QTRY_VERIFY(preview->mapTo(page, QPoint()).y() > description->mapTo(page, QPoint(0, description->height())).y());
    QTest::qWait(100); QVERIFY(testui::saveUiShot(page, "voice-designer-small.png"));
    QVERIFY(!page->findChild<QScrollArea*>()->horizontalScrollBar()->isVisible());
}
void TestUi::textStyleRestoreAiWorkflow()
{
    QTemporaryDir dir; TestHttpServer server; AppSettings settings(dir.filePath("style-ai.ini")); QVERIFY(settings.setLocale("en"));
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "model", .apiKey = "test-only-key"}));
    TextStylePage page(nullptr,&settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1100,850); page.show();
    auto* input=page.findChild<ElaPlainTextEdit*>("textStyleInput"); auto* output=page.findChild<ElaPlainTextEdit*>("textStyleOutput");
    auto* run=page.findChild<ElaPushButton*>("textStyleConvert"); auto* aiRun=page.findChild<ElaPushButton*>("textStyleAiRun");
    auto* local=page.findChild<ElaPushButton*>("textStyleLocalView"); auto* aiView=page.findChild<ElaPushButton*>("textStyleAiView");
    auto* status=page.findChild<QLabel*>("textStyleAiStatus");
    QString clipboard; page.setClipboardWriter([&](const QString& text) { clipboard=text; return true; });
    QCOMPARE(server.requests,0); page.findChild<ElaPushButton*>("textStyleRestoreMode")->click();
    QVERIFY(page.findChild<ElaLineEdit*>("textStyleSeed")->isHidden() || !page.findChild<ElaLineEdit*>("textStyleSeed")->isVisible());
    input->setPlainText("☆莪愛沵☆\n妑"); run->click(); QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(),5000);
    QVERIFY(!output->toPlainText().contains("☆")); QVERIFY(output->toPlainText().contains("妑")); const auto conservative=output->toPlainText();
    auto* choice=page.findChild<ElaPushButton*>("textStyleRestoreCandidate1"); QVERIFY(choice->isEnabled()); choice->click(); QVERIFY(output->toPlainText()!=conservative);
    page.findChild<ElaPushButton*>("textStyleRestoreCandidate0")->click(); QCOMPARE(output->toPlainText(),conservative);
    QCOMPARE(server.requests,0); server.response=TestHttpServer::success("我爱你\n把"); aiRun->click();
    QTRY_VERIFY_WITH_TIMEOUT(aiView->isEnabled(),5000); QCOMPARE(output->toPlainText(),QString("我爱你\n把"));
    QCOMPARE(server.requests,1); const auto body=QJsonDocument::fromJson(server.lastBody).object();
    const auto messages=body["messages"].toArray(); const auto payload=QJsonDocument::fromJson(messages.last().toObject()["content"].toString().toUtf8()).object();
    QCOMPARE(payload["task"].toString(),QString("text_style_restore")); QCOMPARE(payload["original_text"].toString(),QString("☆莪愛沵☆\n妑")); QVERIFY(!payload["ambiguities"].toArray().isEmpty());
    local->click(); QCOMPARE(output->toPlainText(),conservative); aiView->click();
    page.findChild<ElaPushButton*>("textStyleCopy")->click(); QCOMPARE(clipboard,QString("我爱你\n把"));
    input->setPlainText("new input"); QVERIFY(output->toPlainText().isEmpty()); QVERIFY(!aiView->isEnabled());
    server.hold=true; aiRun->click(); QTRY_COMPARE_WITH_TIMEOUT(server.requests,2,3000); input->setPlainText("changed during AI");
    QTRY_VERIFY_WITH_TIMEOUT(aiRun->isEnabled(),3000); QVERIFY(output->toPlainText().isEmpty()); QVERIFY(!aiView->isEnabled());
    aiRun->click(); QTRY_COMPARE_WITH_TIMEOUT(server.requests,3,3000); page.findChild<ElaPushButton*>("textStyleAiCancel")->click();
    QTRY_VERIFY_WITH_TIMEOUT(aiRun->isEnabled(),3000); QVERIFY(status->text().contains("cancelled"));
    server.hold=false; server.response=TestHttpServer::success("styled AI"); page.findChild<ElaPushButton*>("textStyleEncodeMode")->click();
    input->setPlainText("你好"); aiRun->click(); QTRY_VERIFY_WITH_TIMEOUT(aiView->isEnabled(),5000);
    const auto encodeBody=QJsonDocument::fromJson(server.lastBody).object(); const auto encodeMessages=encodeBody["messages"].toArray();
    QCOMPARE(QJsonDocument::fromJson(encodeMessages.last().toObject()["content"].toString().toUtf8()).object()["task"].toString(),QString("text_style_encode"));
    QVERIFY(!local->isEnabled());
    input->setPlainText(QString(16*1024+1,'x')); QVERIFY(!aiRun->isEnabled());
    input->setPlainText("莪愛沵"); page.findChild<ElaPushButton*>("textStyleRestoreMode")->click(); run->click(); QTRY_VERIFY_WITH_TIMEOUT(run->isEnabled(),5000);
    server.status=400; aiRun->click(); QTRY_VERIFY_WITH_TIMEOUT(status->text().contains("HTTP 400"),3000); QVERIFY(local->isEnabled()); QVERIFY(!output->toPlainText().isEmpty());
    QVERIFY(settings.setLocale("zh_CN")); QCoreApplication::processEvents(); QCOMPARE(run->text(),QString("本地还原")); QCOMPARE(aiRun->text(),QString("AI 还原"));
    QVERIFY(testui::saveUiShot(&page, "text-style-restore.png"));
    page.resize(400,650);
    QTRY_VERIFY(output->mapTo(&page,QPoint()).y()>=run->mapTo(&page,QPoint()).y()+run->height());
    QTRY_VERIFY(page.findChild<ElaPushButton*>("textStyleRestoreCandidate2")->mapTo(&page,QPoint()).y()>page.findChild<ElaPushButton*>("textStyleRestoreCandidate0")->mapTo(&page,QPoint()).y());
    QTest::qWait(100);
    QVERIFY(testui::saveUiShot(&page, "text-style-restore-small.png"));
}
