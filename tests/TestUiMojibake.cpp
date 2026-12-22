#include "TestUi.h"

#include <QTest>
#include <ElaComboBox.h>
#include <ElaLineEdit.h>
#include <ElaPlainTextEdit.h>
#include <ElaPushButton.h>
#include <ElaTheme.h>
#include <QApplication>
#include <QCoreApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QScopeGuard>
#include <QStackedWidget>
#include <QStringConverter>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeView>

#include "TestHttpServer.h"
#include "MainWindow.h"
#include "SettingsPage.h"
#include "MojibakePage.h"
#include "RecoveryWorkspace.h"
#include "TextFileRecoveryPage.h"
#include "BatchFileRecoveryPage.h"
#include "ByteEncodingAnalyzer.h"
#include "MojibakeAi.h"
#include "FilenameRecoveryPage.h"
#include "ZipArchiveRecoveryPage.h"
#include "ClipboardSourcePage.h"
#include "DiagnosticReportWidget.h"
#include "services/AppSettings.h"
#include "tool/ToolRegistry.h"
#include "navigation/NavigationManager.h"

void TestUi::mojibakeWorkflow()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("mojibake.ini"));
    QVERIFY(settings.setLocale("en"));
    settings.setLastPage("encoding.mojibake");
    ToolRegistry tools;
    ToolDescriptor descriptor;
    descriptor.id = "encoding.mojibake"; descriptor.name = "Mojibake Repair";
    descriptor.factory = [](QWidget* parent) { return new MojibakePage(parent); };
    QVERIFY(tools.registerTool(descriptor));
    NavigationManager config;
    QVERIFY(config.addGroup({.id = "encoding", .name = "Text and Encoding", .order = 10}));
    QVERIFY(config.addItem({.toolId = descriptor.id, .groupId = "encoding", .order = 20}));
    MainWindow window(settings, tools, config);
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.show(); QTest::qWait(50);
    auto* input = window.findChild<ElaPlainTextEdit*>("mojibakeInput");
    auto* output = window.findChild<ElaPlainTextEdit*>("mojibakeOutput");
    auto* process = window.findChild<ElaPlainTextEdit*>("mojibakeProcess");
    auto* analyze = window.findChild<ElaPushButton*>("mojibakeAnalyze");
    QVERIFY(input && output && process && analyze);
    input->setPlainText(QString::fromUtf8("ä½ å¥½"));
    analyze->click();
    QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QCOMPARE(output->toPlainText(), QString::fromUtf8("你好"));
    QVERIFY(process->toPlainText().contains("UTF-8"));
    QVERIFY(process->toPlainText().contains("Yes"));
    auto* first = window.findChild<ElaPushButton*>("mojibakeCandidate1");
    auto* second = window.findChild<ElaPushButton*>("mojibakeCandidate2");
    QVERIFY(first && second && first->isChecked() && second->isEnabled());
    second->click();
    QVERIFY(second->isChecked() && !first->isChecked());
    QVERIFY(output->toPlainText() != QString::fromUtf8("你好"));
    // Capture copies instead of using the system clipboard, which clipboard
    // managers and IMEs can hold open (CLIPBRD_E_CANT_OPEN).
    QString copied;
    window.findChild<MojibakePage*>()->setClipboardWriter([&copied](const QString& text) { copied = text; return true; });
    window.findChild<ElaPushButton*>("mojibakeCopy")->click();
    const auto alternative = copied;
    first->click();
    QVERIFY(first->isChecked() && !second->isChecked());
    QCOMPARE(output->toPlainText(), QString::fromUtf8("你好"));
    window.findChild<ElaPushButton*>("mojibakeCopy")->click();
    QCOMPARE(copied, QString::fromUtf8("你好"));
    QVERIFY(alternative != copied);
    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents();
    QCOMPARE(window.getNavigationNodeTitle(window.pageKey(descriptor.id)), QString::fromUtf8("乱码恢复"));
    QCOMPARE(analyze->text(), QString::fromUtf8("智能分析"));
    QCOMPARE(output->toPlainText(), QString::fromUtf8("你好"));
    input->setPlainText("normal text");
    QVERIFY(output->toPlainText().isEmpty());
    for (int i = 1; i <= 5; ++i) {
        auto* b = window.findChild<ElaPushButton*>(QString("mojibakeCandidate%1").arg(i));
        QVERIFY(b && !b->isEnabled() && !b->isChecked());
    }
    analyze->click();
    QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QCOMPARE(output->toPlainText(), QString("normal text"));
    QVERIFY(testui::saveUiShot(&window, "mojibake-normal.png"));
    input->setPlainText(QString::fromUtf8("浣犲ソ"));
    analyze->click();
    QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QCOMPARE(output->toPlainText(), QString::fromUtf8("你好"));
    window.findChild<ElaPushButton*>("mojibakeDetails")->click();
    QCoreApplication::processEvents();
    QVERIFY(testui::saveUiShot(&window, "mojibake-repair.png"));
    input->setPlainText(QString::fromUtf8("璇峰皬缁勮礋璐ｄ汉鍦ㄧ兢鍐呮眹鎶ュ綋鍓嶉」鐩繘搴︿互鍙婇亣鍒扮殑闂锛屾柟渚挎寚瀵艰�佸笀鎺屾彙椤圭洰鎯呭喌銆佸強鏃剁粰鍑烘寚瀵煎缓璁�傜鍚勪綅椤圭洰鎺ㄨ繘椤哄埄"));
    analyze->click();
    QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QCOMPARE(output->toPlainText(), QString::fromUtf8("请小组负责人在群内汇报当前项目进度以及遇到的问题，方便指导老师掌握项目情况、及时给出指导建议。祝各位项目推进顺利"));
    QVERIFY(process->toPlainText().contains("丢失的字节区域以 � 标记"));
    QVERIFY(testui::saveUiShot(&window, "mojibake-partial-repair.png"));
    input->setPlainText(QString::fromUtf8("ä½ å¥½ ").repeated(16000));
    analyze->click();
    input->setPlainText("changed during analysis");
    QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QVERIFY(output->toPlainText().isEmpty());
    window.close();
    // Destruction while a worker is running must not capture a dangling page.
    auto* page = new MojibakePage;
    page->findChild<ElaPlainTextEdit*>("mojibakeInput")->setPlainText(QString::fromUtf8("ä½ å¥½ ").repeated(16000));
    page->findChild<ElaPushButton*>("mojibakeAnalyze")->click();
    delete page;
    QTest::qWait(100);
}
void TestUi::aiWorkflow()
{
    QTemporaryDir dir;
    AppSettings settings(dir.filePath("ai-ui.ini"));
    QVERIFY(settings.setLocale("en"));
    TestHttpServer server; server.response = TestHttpServer::success(QString::fromUtf8("你好！"));
    SettingsPage config(settings);
    config.findChild<ElaLineEdit*>("aiApiUrl")->setText(server.url());
    config.findChild<ElaComboBox*>("aiApiModel")->setEditText("test-model");
    auto* key = config.findChild<ElaLineEdit*>("aiApiKey");
    QCOMPARE(key->echoMode(), QLineEdit::Password); key->setText("test-only-key");
    config.findChild<ElaPushButton*>("aiSaveSettings")->click();
    QCOMPARE(settings.aiConfiguration().model, QString("test-model"));
    QCOMPARE(server.requests, 0);
    config.resize(850, 750); config.setAttribute(Qt::WA_DontShowOnScreen); config.show();
    QVERIFY(testui::saveUiShot(&config, "ai-settings.png"));
    MojibakePage page(nullptr, &settings);
    page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(900, 1100); page.show();
    auto* input = page.findChild<ElaPlainTextEdit*>("mojibakeInput");
    auto* output = page.findChild<ElaPlainTextEdit*>("mojibakeOutput");
    auto* analyze = page.findChild<ElaPushButton*>("mojibakeAnalyze");
    auto* aiAnalyze = page.findChild<ElaPushButton*>("mojibakeAiAnalyze");
    auto* aiCard = page.findChild<ElaPushButton*>("mojibakeAiCandidate");
    auto* localCard = page.findChild<ElaPushButton*>("mojibakeCandidate1");
    QVERIFY(aiCard && localCard);
    input->setPlainText(QString::fromUtf8("浣犲ソ"));
    QVERIFY(!aiAnalyze->isEnabled());
    analyze->click(); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QVERIFY(aiAnalyze->isEnabled()); QCOMPARE(server.requests, 0); QVERIFY(!aiCard->isEnabled());
    // The AI reply becomes its own card, shown at once; local candidates stay available.
    aiAnalyze->click(); QTRY_VERIFY_WITH_TIMEOUT(aiCard->isEnabled(), 3000);
    QVERIFY(aiCard->isChecked()); QCOMPARE(output->toPlainText(), QString::fromUtf8("你好！"));
    QString copied; page.setClipboardWriter([&copied](const QString& text) { copied = text; return true; });
    page.findChild<ElaPushButton*>("mojibakeCopy")->click();
    QCOMPARE(copied, QString::fromUtf8("你好！"));
    QVERIFY(testui::saveUiShot(&page, "mojibake-ai.png"));
    auto* received = page.findChild<ElaPushButton*>("mojibakeAiReceived");
    QVERIFY(received && received->isVisible());
    bool inspected = false;
    QTimer::singleShot(0, &page, [&] {
        for (auto* dialog : page.findChildren<QDialog*>()) {
            auto* text = dialog->findChild<QPlainTextEdit*>("aiReceivedText");
            if (!text) continue;
            inspected = text->isReadOnly() && text->toPlainText().contains(QString::fromUtf8("你好！"));
            dialog->reject();
        }
    });
    received->click(); QVERIFY(inspected);
    localCard->click(); QCOMPARE(output->toPlainText(), QString::fromUtf8("你好"));
    aiCard->click(); QCOMPARE(output->toPlainText(), QString::fromUtf8("你好！"));
    QVERIFY(settings.setLocale("zh_CN"));
    QCoreApplication::processEvents(); QCOMPARE(aiAnalyze->text(), QString::fromUtf8("AI 深度分析"));
    QCOMPARE(output->toPlainText(), QString::fromUtf8("你好！"));
    server.hold = true;
    aiAnalyze->click(); QTRY_COMPARE_WITH_TIMEOUT(server.requests, 2, 3000);
    QVERIFY(page.findChild<QLabel*>("mojibakeAiStatus")->text().contains(QString::fromUtf8("已等待")));
    QVERIFY(!aiCard->isEnabled()); // A new request replaces the previous suggestion.
    input->setPlainText("changed input");
    QTRY_VERIFY_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), 3000);
    QVERIFY(output->toPlainText().isEmpty()); QVERIFY(!aiAnalyze->isEnabled()); QVERIFY(!aiCard->isEnabled());
}
void TestUi::lossyVoteColours()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("vote-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    TestHttpServer server;
    const QString truth = QString::fromUtf8("那天傍晚下着小雨，我撑着伞走过旧城区的石板路。街角的面包店还亮着灯。");
    QStringEncoder gbk("GBK"); QStringDecoder utf8(QStringConverter::Utf8);
    const QString damaged = utf8(gbk(truth));
    const auto local = mojibake::LossyGbkRecovery::recover(damaged);
    QCOMPARE(local.text.size(), truth.size());
    // The third reply disagrees on every other lost character and is alone in filling the last one.
    const auto last = local.evidence.lastIndexOf(static_cast<char>(mojibake::CharEvidence::Unknown));
    QString expected = truth; expected[last] = QChar(0x25a1);
    server.onRequest = [&](const QByteArray&) {
        QString text = server.requests == 3 ? truth : expected;
        if (server.requests == 3)
            for (qsizetype i = 0, lost = 0; i < last; ++i)
                if (static_cast<mojibake::CharEvidence>(local.evidence[i]) == mojibake::CharEvidence::Unknown && lost++ % 2) text[i] = u'人';
        server.response = TestHttpServer::success(text);
    };
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-model", .apiKey = "test-only-key"}));
    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1100, 1000); page.show();
    auto* analyze = page.findChild<ElaPushButton*>("mojibakeAnalyze");
    page.findChild<ElaPlainTextEdit*>("mojibakeInput")->setPlainText(damaged); analyze->click();
    QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 10000);
    page.findChild<ElaComboBox*>("mojibakeAiAttempts")->setCurrentIndex(1);
    page.findChild<ElaPushButton*>("mojibakeAiAnalyze")->click();
    QTRY_COMPARE_WITH_TIMEOUT(page.findChild<ElaPlainTextEdit*>("mojibakeOutput")->toPlainText(), expected, 10000);
    QTRY_VERIFY_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), 10000);
    QCOMPARE(server.requests, 3);
    // The vote left a □ on purpose: no single reply is offered to fill it. Review brings new context and stays.
    QVERIFY(!page.findChild<ElaPushButton*>("mojibakeAiPolish")->isVisible());
    QVERIFY(page.findChild<ElaPushButton*>("mojibakeAiReview")->isVisible());
    // Both kinds are in the legend, each with its own colour; the count holds them together.
    QString legend;
    for (const auto* label : page.findChildren<QLabel*>()) if (label->text().contains(QString::fromUtf8("AI（3 次一致）"))) legend = label->text();
    QVERIFY(legend.contains(QString::fromUtf8("AI（不足 3 次）")));
    const auto colour = [](const mojibake::CharEvidence e, const bool dark) { return EvidenceView::color(static_cast<char>(e), dark); };
    for (const bool dark : {false, true}) QVERIFY(colour(mojibake::CharEvidence::Agreed, dark) != colour(mojibake::CharEvidence::Guided, dark));
    const auto* stats = page.findChild<QLabel*>("mojibakeEvidenceStats");
    QVERIFY(stats->text().contains(QString::fromUtf8("AI 补全 %1 字，丢失 1 字").arg(local.unknown - 1)));
    QTRY_VERIFY(stats->height() < 2 * stats->fontMetrics().height());  // one line, not squeezed beside the legend
    const auto mode = eTheme->getThemeMode();
    const auto restore = qScopeGuard([mode] { eTheme->setThemeMode(mode); });
    eTheme->setThemeMode(ElaThemeType::Light); QCoreApplication::processEvents();
    QVERIFY(testui::saveUiShot(&page, "mojibake-vote-colours-light.png"));
    eTheme->setThemeMode(ElaThemeType::Dark); QCoreApplication::processEvents();
    QVERIFY(testui::saveUiShot(&page, "mojibake-vote-colours-dark.png"));
    // Asked once, the same gap can still be polished.
    server.onRequest = [&](const QByteArray&) { server.response = TestHttpServer::success(expected); };
    page.findChild<ElaComboBox*>("mojibakeAiAttempts")->setCurrentIndex(0);
    page.findChild<ElaPushButton*>("mojibakeAiAnalyze")->click();
    QTRY_VERIFY_WITH_TIMEOUT(page.findChild<ElaPushButton*>("mojibakeAiPolish")->isVisible(), 10000);
    QCOMPARE(server.requests, 4);
}
void TestUi::lossyRecoveryWorkflow()
{
    // GBK text read as UTF-8 with replacement characters and saved again.
    QTemporaryDir dir; AppSettings settings(dir.filePath("lossy-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    TestHttpServer server;
    const QString truth = QString::fromUtf8("那天傍晚下着小雨，我撑着伞走过旧城区的石板路。街角的面包店还亮着灯。");
    QStringEncoder gbk("GBK"); QStringDecoder utf8(QStringConverter::Utf8);
    const QString damaged = utf8(gbk(truth));
    bool spanReplies = true;
    server.response = TestHttpServer::success(truth);
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "test-model", .apiKey = "test-only-key"}));
    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1100, 1000); page.show();
    auto* input = page.findChild<ElaPlainTextEdit*>("mojibakeInput");
    auto* analyze = page.findChild<ElaPushButton*>("mojibakeAnalyze");
    auto* output = page.findChild<ElaPlainTextEdit*>("mojibakeOutput");
    auto* aiAnalyze = page.findChild<ElaPushButton*>("mojibakeAiAnalyze");
    input->setPlainText(damaged); analyze->click(); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 10000);
    auto* review = page.findChild<ElaPushButton*>("mojibakeAiReview");
    QVERIFY(review && !review->isVisible());
    QVERIFY(page.findChild<QLabel*>("mojibakeStatus")->text().contains(QString::fromUtf8("受损的 GBK")));
    QVERIFY(page.findChild<QLabel*>("mojibakeStatus")->text().contains(QString::fromUtf8("无法可靠")));  // heavy damage: no AI promise
    QVERIFY(output->toPlainText().contains(QChar(0x25a1)));
    QVERIFY(page.findChild<QLabel*>("mojibakeEvidenceStats")->text().contains(QString::fromUtf8("丢失")));
    QVERIFY(aiAnalyze->text().contains(QString::fromUtf8("AI 精修")));
    // Most characters of this sentence lost every byte: the hint says AI will not make it accurate.
    QVERIFY(page.findChild<QLabel*>("mojibakeAiHint")->text().contains(QString::fromUtf8("损坏严重")));
    {
        mojibake::LossyRecovery light; light.text = QString(10, u'字'); light.unknown = 1;
        QVERIFY(MojibakeAi::heavyDamageWarning(light).isEmpty());
        light.unknown = 5;
        QVERIFY(MojibakeAi::heavyDamageWarning(light).contains("50%"));
        QVERIFY(MojibakeAi::heavyDamageWarning(mojibake::LossyRecovery{}).isEmpty());
    }
    QVERIFY(testui::saveUiShot(&page, "mojibake-lossy.png"));
    // Default mode is WholeSection (Route A): sends raw damaged sections and realigns replies.
    auto* aiMode = page.findChild<ElaComboBox*>("mojibakeAiMode");
    auto* aiReasoning = page.findChild<ElaComboBox*>("mojibakeAiReasoning");
    auto* polish = page.findChild<ElaPushButton*>("mojibakeAiPolish");
    QVERIFY(aiMode && aiMode->isVisible() && aiMode->currentIndex() == 0);
    // Asking three times and voting is offered, but only on request, and says what it costs.
    {
        auto* attempts = page.findChild<ElaComboBox*>("mojibakeAiAttempts");
        const auto* hint = page.findChild<QLabel*>("mojibakeAiHint");
        QVERIFY(attempts && attempts->isVisible() && attempts->currentIndex() == 0);
        QCOMPARE(attempts->itemText(1), QString::fromUtf8("请求 3 次并投票"));
        QVERIFY(!hint->text().contains(QString::fromUtf8("投票会")));
        attempts->setCurrentIndex(1);
        QVERIFY(hint->text().contains(QString::fromUtf8("约为 3 倍")));
        QTRY_VERIFY2(hint->height() >= hint->heightForWidth(hint->width()), qPrintable(QStringLiteral("hint %1 px, needs %2").arg(hint->height()).arg(hint->heightForWidth(hint->width()))));  // not cut off
        QVERIFY(testui::saveUiShot(&page, "mojibake-lossy-vote.png"));
        aiMode->setCurrentIndex(1);
        QVERIFY(!attempts->isVisible());
        aiMode->setCurrentIndex(0);
        attempts->setCurrentIndex(0);
    }
    QVERIFY(aiReasoning && !aiReasoning->isVisible()); // unknown mock endpoint hides reasoning selector
    QVERIFY(polish && !polish->isVisible());
    // Expected results follow the configured model; only measured setups get figures.
    {
        using Mode = MojibakeAi::RefinementMode;
        const auto hint = page.findChild<QLabel*>("mojibakeAiHint");
        QVERIFY(hint->text().contains(QString::fromUtf8("尚未实测")));
        const auto expect = [](const char* url, const char* model, const bool thinking, const Mode mode, const char* effort = "low") {
            return MojibakeAi::modelExpectation({.baseUrl = url, .model = model, .thinking = thinking, .reasoningEffort = effort}, mode);
        };
        const auto measured = QString::fromUtf8("8–42%");
        QVERIFY(expect("https://api.deepseek.com", "deepseek-flash", true, Mode::WholeSection).contains(measured));
        QVERIFY(expect("https://api.deepseek.com", "deepseek-flash", true, Mode::MarkedUnits).contains(QString::fromUtf8("整段语义对齐")));
        QVERIFY(expect("https://api.deepseek.com", "deepseek-flash", false, Mode::WholeSection).contains(QString::fromUtf8("关闭思考")));
        QVERIFY(expect("https://api.xiaomimimo.com/v1", "mimo-v2.6-flash", true, Mode::WholeSection).contains("10%"));
        QVERIFY(expect("https://open.bigmodel.cn/api/paas/v4", "glm-5.3-flash", false, Mode::WholeSection).contains(QString::fromUtf8("输出上限")));
        const auto unmeasured = expect("https://example.com/v1", "unknown", false, Mode::WholeSection);
        QVERIFY(unmeasured.contains(QString::fromUtf8("尚未实测")));
        QCOMPARE(expect("https://example.com/v1", "deepseek-flash", true, Mode::WholeSection), unmeasured);
        QCOMPARE(expect("https://api.deepseek.com", "deepseek-other", true, Mode::WholeSection), unmeasured);
        QCOMPARE(expect("https://api.xiaomimimo.com/v1", "mimo-v2.6-pro-ultraspeed", true, Mode::WholeSection), unmeasured);
    }
    // Verify reasoning hints across provider tiers without network calls.
    QVERIFY(MojibakeAi::reasoningHint({.baseUrl = "https://example.com/v1", .model = "unknown"}).isEmpty());
    QVERIFY(MojibakeAi::reasoningHint({.baseUrl = "https://api.deepseek.com", .model = "deepseek-flash", .thinking = false}).contains(QString::fromUtf8("思考已关闭")));
    QVERIFY(MojibakeAi::reasoningHint({.baseUrl = "https://api.deepseek.com", .model = "deepseek-flash", .thinking = true, .reasoningEffort = "high"}).contains(QString::fromUtf8("高")));
    QVERIFY(MojibakeAi::reasoningHint({.baseUrl = "https://api.xiaomimimo.com/v1", .model = "mimo-v2.6-flash", .thinking = true}).contains(QString::fromUtf8("限额思考")));
    {
        const auto local = mojibake::LossyGbkRecovery::recover(damaged);
        QCOMPARE(local.text.size(), truth.size());  // Qt's decoder replaces per byte: counts are exact
        const auto secChunks = MojibakeAi::sectionChunks(local);
        const auto unitChunks = MojibakeAi::refinementChunks(local);
        bool injectPolishGap = true;
        server.onRequest = [&, local, secChunks, unitChunks, injectPolishGap](const QByteArray& body) mutable {
            const auto messages = QJsonDocument::fromJson(body).object().value("messages").toArray();
            const auto request = QJsonDocument::fromJson(messages.last().toObject().value("content").toString().toUtf8()).object();
            const QString task = request.value("task").toString();
            if (task == "lossy_gbk_section") {
                const auto& chunk = secChunks.at(request.value("chunk").toInt() - 1);
                // Return a partial Pass 1 reply once so the Residual Polish button is exercised too.
                QString pass1 = truth.mid(chunk.textBegin, chunk.textEnd - chunk.textBegin);
                if (injectPolishGap) {
                    injectPolishGap = false;
                    const qsizetype uIdx = local.evidence.indexOf(static_cast<char>(mojibake::CharEvidence::Unknown), chunk.textBegin);
                    if (uIdx >= chunk.textBegin && uIdx < chunk.textEnd) pass1[uIdx - chunk.textBegin] = QChar(mojibake::LossyGbkRecovery::UnknownMark);
                }
                server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
                    {"status", "recovered"}, {"confidence", "high"}, {"reason", "Section."},
                    {"recovered_text", pass1}
                }).toJson(QJsonDocument::Compact)));
                return;
            }
            if (task == "lossy_gbk_polish") {
                const auto& chunk = secChunks.at(request.value("chunk").toInt() - 1);
                server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
                    {"status", "recovered"}, {"confidence", "high"}, {"reason", "Polished."},
                    {"recovered_text", truth.mid(chunk.textBegin, chunk.textEnd - chunk.textBegin)}
                }).toJson(QJsonDocument::Compact)));
                return;
            }
            const auto& chunk = unitChunks.at(request.value("chunk").toInt() - 1);
            if (!spanReplies) {
                server.response = TestHttpServer::success(truth.mid(chunk.textBegin, chunk.textEnd - chunk.textBegin));
                return;
            }
            const auto units = mojibake::LossyGbkRecovery::repairUnits(local, chunk.textBegin, chunk.textEnd, MojibakeAi::UnitCharacters);
            QJsonObject fills;
            for (qsizetype k = 0; k < units.size(); ++k) fills.insert(QString::number(k + 1), truth.mid(units[k].textBegin, units[k].textEnd - units[k].textBegin));
            server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{{"status", "recovered"}, {"confidence", "medium"},
                {"reason", "Context."}, {"fills", fills}}).toJson(QJsonDocument::Compact)));
        };
    }
    aiAnalyze->click();
    auto* aiCard = page.findChild<ElaPushButton*>("mojibakeAiCandidate");
    QTRY_VERIFY2_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), qPrintable(page.findChild<QLabel*>("mojibakeAiStatus")->text()), 10000);
    QVERIFY(aiCard->isEnabled() && aiCard->isChecked());
    QCOMPARE(server.requests, MojibakeAi::chunkCount(mojibake::LossyGbkRecovery::recover(damaged), MojibakeAi::RefinementMode::WholeSection));
    QVERIFY(server.lastBody.contains("lossy_gbk_section") && server.lastBody.contains("\\\"damaged\\\""));
    QVERIFY(page.findChild<QLabel*>("mojibakeAiStatus")->text().contains(QString::fromUtf8("校验")));
    // Residual Polish button appears when Pass 1 leaves □ or rejected positions, and clears them on click.
    QVERIFY(polish->isVisible());
    QVERIFY(polish->text().contains(QString::fromUtf8("残差补修")));
    polish->click();
    QTRY_VERIFY2_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), qPrintable(page.findChild<QLabel*>("mojibakeAiStatus")->text()), 10000);
    QVERIFY(server.lastBody.contains("lossy_gbk_polish"));
    QVERIFY(page.findChild<QLabel*>("mojibakeAiStatus")->text().contains(QString::fromUtf8("残差补修完成")));
    QCOMPARE(output->toPlainText(), truth);
    QVERIFY(!polish->isVisible());
    // Switching to legacy span-by-span fills mode still works end-to-end.
    const int afterSection = server.requests;
    aiMode->setCurrentIndex(1);
    aiAnalyze->click();
    QTRY_VERIFY2_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), qPrintable(page.findChild<QLabel*>("mojibakeAiStatus")->text()), 10000);
    QCOMPARE(output->toPlainText(), truth);
    QCOMPARE(server.requests - afterSection, MojibakeAi::chunkCount(mojibake::LossyGbkRecovery::recover(damaged), MojibakeAi::RefinementMode::MarkedUnits));
    QVERIFY(server.lastBody.contains("glossary") && server.lastBody.contains("before") && server.lastBody.contains("after"));
    QVERIFY(server.lastBody.contains("lossy_gbk_units") && server.lastBody.contains("\\\"units\\\""));
    QVERIFY(page.findChild<QLabel*>("mojibakeAiStatus")->text().contains(QString::fromUtf8("校验")));
    QVERIFY(review->isVisible());
    QCOMPARE(review->text(), QStringLiteral("用可读邻段复审…"));
    // Null inputs are ignored safely; clicking review opens the readable-context dialog and sends lossy_gbk_review.
    MojibakePage::requestReadableContext(nullptr, nullptr);
    const auto chunkedOnRequest = server.onRequest;
    server.onRequest = [&](const QByteArray&) {
        server.response = TestHttpServer::wrap(QStringLiteral(R"({"replacements":{}})"));
    };
    QTimer::singleShot(0, &page, [] {
        QDialog* dialog = nullptr;
        for (auto* w : QApplication::topLevelWidgets()) {
            if ((dialog = qobject_cast<QDialog*>(w)) && dialog->findChild<QPlainTextEdit*>("readableContextBefore")) break;
            dialog = nullptr;
        }
        QVERIFY(dialog);
        auto* before = dialog->findChild<QPlainTextEdit*>("readableContextBefore");
        auto* after = dialog->findChild<QPlainTextEdit*>("readableContextAfter");
        auto* buttons = dialog->findChild<QDialogButtonBox*>();
        QVERIFY(before && after && buttons);
        auto* ok = buttons->button(QDialogButtonBox::Ok);
        QVERIFY(ok && !ok->isEnabled());
        before->setPlainText(QString::fromUtf8("石板路尽头的老茶馆。"));
        after->setPlainText(QString::fromUtf8("茶香顺着巷口飘过来。"));
        QVERIFY(ok->isEnabled());
        ok->click();
    });
    review->click();
    QTRY_VERIFY2_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), qPrintable(page.findChild<QLabel*>("mojibakeAiStatus")->text()), 10000);
    QVERIFY(server.lastBody.contains("lossy_gbk_review") && server.lastBody.contains("neighbor_context"));
    QVERIFY(server.lastBody.contains(QByteArray("石板路尽头的老茶馆。")));
    QVERIFY(page.findChild<QLabel*>("mojibakeAiStatus")->text().contains(QString::fromUtf8("复审完成")));
    QCOMPARE(output->toPlainText(), truth);
    server.onRequest = chunkedOnRequest;
    // A chunk is sent with the local text on both sides as read-only context.
    {
        const auto local = mojibake::LossyGbkRecovery::recover(damaged);
        const qsizetype begin = 10, end = 20;
        const auto request = MojibakeAi::refineRequest(local, begin, end, 2, 3, {QString::fromUtf8("石板路")});
        QCOMPARE(request.value("draft").toString(), mojibake::LossyGbkRecovery::markup(local, begin, end, MojibakeAi::Options));
        QCOMPARE(request.value("before").toString(), mojibake::LossyGbkRecovery::markup(local, 0, begin));
        QCOMPARE(request.value("after").toString(), mojibake::LossyGbkRecovery::markup(local, end, local.text.size()));
        QCOMPARE(request.value("glossary").toArray().first().toString(), QString::fromUtf8("石板路"));
        QCOMPARE(request.value("chunk").toInt(), 2);
    }
    QVERIFY(testui::saveUiShot(&page, "mojibake-lossy-ai.png"));
    // The file mode offers the same refinement and saves the AI text as a copy. This reply
    // rewrites the whole chunk instead of filling spans, as a model ignoring the protocol does:
    // it is still used, as a guide for the whole chunk.
    server.response = TestHttpServer::success(truth);
    spanReplies = false;
    const auto source = dir.filePath("damaged.txt"), copy = dir.filePath("repaired.txt");
    { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(damaged.toUtf8()); }
    page.findChild<ElaPushButton*>("mojibakeFileMode")->click();
    auto* filePage = page.findChild<TextFileRecoveryPage*>();
    filePage->openFile(source);
    QTRY_VERIFY_WITH_TIMEOUT(page.findChild<ElaPushButton*>("fileRecoveryAnalyze")->isEnabled(), 10000);
    QVERIFY(page.findChild<ElaPlainTextEdit*>("fileRecoveryPreview")->toPlainText().contains(QChar(0x25a1)));
    auto* fileAi = page.findChild<ElaPushButton*>("fileRecoveryAiAnalyze");
    auto* fileReview = page.findChild<ElaPushButton*>("fileRecoveryAiReview");
    QVERIFY(fileReview && !fileReview->isVisible());
    QVERIFY(fileAi->isEnabled());
    QVERIFY(page.findChild<QLabel*>("fileRecoveryAiHint")->text().contains(QString::fromUtf8("损坏严重")));
    fileAi->click();
    QTRY_VERIFY_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("fileRecoveryAiCancel")->isVisible(), 10000);
    QVERIFY(fileReview->isVisible());
    QCOMPARE(page.findChild<ElaPlainTextEdit*>("fileRecoveryPreview")->toPlainText(), truth);
    filePage->exportCopy(copy); QTRY_VERIFY_WITH_TIMEOUT(page.findChild<ElaPushButton*>("fileRecoverySave")->isEnabled(), 5000);
    { QFile file(copy); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(QString::fromUtf8(file.readAll()), truth); }
    QVERIFY(testui::saveUiShot(&page, "file-recovery-lossy-ai.png"));
    // Verified model enables per-page reasoning selector, updates hint, and sends thinking on the wire.
    QVERIFY(settings.setAiConfiguration({.baseUrl = server.url(), .model = "mimo-v2.6-flash", .apiKey = "test-only-key", .thinking = false, .reasoningEffort = "off"}));
    page.findChild<ElaPushButton*>("mojibakeTextMode")->click();
    QVERIFY(aiReasoning->isVisible());
    QCOMPARE(aiReasoning->currentData().toString(), QString("off"));
    QVERIFY(page.findChild<QLabel*>("mojibakeAiHint")->text().contains(QString::fromUtf8("思考已关闭")));
    aiReasoning->setCurrentIndex(aiReasoning->findData("on"));
    QCOMPARE(aiReasoning->currentData().toString(), QString("on"));
    QVERIFY(page.findChild<QLabel*>("mojibakeAiHint")->text().contains(QString::fromUtf8("限额思考")));
    server.onRequest = [&](const QByteArray&) {
        server.response = TestHttpServer::wrap(QString::fromUtf8(QJsonDocument(QJsonObject{
            {"status", "recovered"}, {"confidence", "high"}, {"reason", "Section."}, {"recovered_text", truth}
        }).toJson(QJsonDocument::Compact)));
    };
    aiMode->setCurrentIndex(0);
    aiAnalyze->click();
    QTRY_VERIFY2_WITH_TIMEOUT(!page.findChild<ElaPushButton*>("mojibakeAiCancel")->isVisible(), qPrintable(page.findChild<QLabel*>("mojibakeAiStatus")->text()), 10000);
    const auto sentWithThinking = QJsonDocument::fromJson(server.lastBody).object();
    QCOMPARE(sentWithThinking.value("thinking").toObject().value("type").toString(), QString("enabled"));
    QCOMPARE(sentWithThinking.value("max_completion_tokens").toInt(), ai::AiService::MiMoRepairMaxOutput);
}
void TestUi::modelListingWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("models.ini"));
    QVERIFY(settings.setLocale("en"));
    TestHttpServer server; server.response = R"({"data":[{"id":"model-a"},{"id":"model-b"}]})";
    SettingsPage page(settings);
    auto* url = page.findChild<ElaLineEdit*>("aiApiUrl");
    auto* key = page.findChild<ElaLineEdit*>("aiApiKey");
    auto* models = page.findChild<ElaComboBox*>("aiApiModel");
    auto* fetch = page.findChild<ElaPushButton*>("aiFetchModels");
    auto* effort = page.findChild<ElaComboBox*>("aiReasoningEffort");
    QVERIFY(effort); QVERIFY(!effort->isEnabled());
    url->setText("https://open.bigmodel.cn/api/paas/v4/"); models->setEditText("glm-5.3-flash");
    QVERIFY(effort->isEnabled()); effort->setCurrentIndex(effort->findData("high"));
    page.findChild<ElaPushButton*>("aiSaveSettings")->click();
    QCOMPARE(settings.aiConfiguration().reasoningEffort, QString("high"));
    QVERIFY(!settings.aiConfiguration().thinking);
    url->setText("https://api.deepseek.com"); models->setEditText("deepseek-flash");
    QVERIFY(effort->isEnabled()); QCOMPARE(effort->count(), 4);
    effort->setCurrentIndex(effort->findData("low"));
    page.findChild<ElaPushButton*>("aiSaveSettings")->click();
    QVERIFY(settings.aiConfiguration().thinking);
    QCOMPARE(settings.aiConfiguration().reasoningEffort, QString("low"));
    url->setText("https://api.xiaomimimo.com/v1"); models->setEditText("mimo-v2.6-flash");
    QVERIFY(effort->isEnabled()); QCOMPARE(effort->count(), 2);
    effort->setCurrentIndex(effort->findData("on"));
    page.findChild<ElaPushButton*>("aiSaveSettings")->click();
    QVERIFY(settings.aiConfiguration().thinking);
    QCOMPARE(settings.aiConfiguration().reasoningEffort, QString("on"));
    QCOMPARE(server.requests, 0);
    url->setText(server.url()); key->setText("test-only-key");
    models->setEditText("glm-5.3-flash");
    QVERIFY(!effort->isEnabled());
    models->setEditText("");
    QVERIFY(!effort->isEnabled());
    QVERIFY(models->isEditable()); QCOMPARE(server.requests, 0);
    fetch->click(); QTRY_COMPARE_WITH_TIMEOUT(models->count(), 2, 3000);
    QVERIFY(models->currentText().isEmpty());
    models->setCurrentIndex(1);
    page.findChild<ElaPushButton*>("aiSaveSettings")->click();
    QCOMPARE(settings.aiConfiguration().model, QString("model-b"));
    fetch->click(); QTRY_COMPARE_WITH_TIMEOUT(server.requests, 2, 3000);
    QTRY_COMPARE_WITH_TIMEOUT(fetch->text(), QString("Fetch models"), 3000);
    QCOMPARE(models->currentText(), QString("model-b"));
    page.resize(850, 750); page.setAttribute(Qt::WA_DontShowOnScreen); page.show();
    QVERIFY(testui::saveUiShot(&page, "ai-model-list.png"));
    key->setText("changed-test-key"); QCOMPARE(models->count(), 0);
    QCOMPARE(models->currentText(), QString("model-b"));
    server.hold = true; fetch->click(); QTRY_COMPARE_WITH_TIMEOUT(server.requests, 3, 3000);
    url->setText(server.url() + "/other");
    QTRY_COMPARE_WITH_TIMEOUT(fetch->text(), QString("Fetch models"), 3000);
    QCOMPARE(models->count(), 0);
    models->setEditText("manual-model");
    QCOMPARE(models->currentText(), QString("manual-model"));
    // Voice API: an independent form that never inherits Text AI credentials.
    auto* voiceUrl = page.findChild<ElaLineEdit*>("voiceApiUrl");
    auto* voiceKey = page.findChild<ElaLineEdit*>("voiceApiKey");
    auto* voiceModels = page.findChild<ElaComboBox*>("voiceApiModel");
    auto* voiceFetch = page.findChild<ElaPushButton*>("voiceFetchModels");
    auto* voiceSave = page.findChild<ElaPushButton*>("voiceSaveSettings");
    auto* voiceStatus = page.findChild<QLabel*>("voiceApiStatus");
    QVERIFY(voiceUrl && voiceKey && voiceModels && voiceFetch && voiceSave && voiceStatus && voiceUrl != url);
    QVERIFY(!settings.hasVoiceConfiguration());
    QCOMPARE(voiceModels->currentText(), AppSettings::defaultVoiceModel()); // Never the text model.
    QCOMPARE(voiceUrl->text(), AppSettings::defaultVoiceBaseUrl());
    QVERIFY(voiceKey->text().isEmpty()); // Never prefills Text AI's key.
    QVERIFY(settings.voiceConfiguration().apiKey.isEmpty());
    // Editing Voice URL clears any unsaved key (including path-only changes).
    voiceKey->setText("unsaved-voice-key");
    voiceUrl->setText(AppSettings::defaultVoiceBaseUrl() + "/alt");
    QVERIFY(voiceKey->text().isEmpty());
    QVERIFY(!voiceStatus->text().isEmpty());
    TestHttpServer voiceServer;
    voiceServer.response = R"({"data":[{"id":"mimo-v2.6-flash"},{"id":"mimo-v2.5-tts"},{"id":"mimo-v2.5-tts-voicedesign"}]})";
    voiceKey->setText("another-unsaved-key");
    voiceUrl->setText(voiceServer.url());
    QVERIFY(voiceKey->text().isEmpty());
    QVERIFY(!voiceStatus->text().isEmpty());
    // Re-saving text API after voice URL was edited must not inject the text key into the voice form or config.
    QVERIFY(settings.setAiConfiguration(settings.aiConfiguration()));
    QVERIFY(voiceKey->text().isEmpty());
    QVERIFY(settings.voiceConfiguration().apiKey.isEmpty());
    voiceKey->setText("voice-test-key");
    voiceFetch->click(); QTRY_COMPARE_WITH_TIMEOUT(voiceModels->count(), 3, 3000);
    QCOMPARE(voiceModels->itemText(0), QString("mimo-v2.5-tts-voicedesign")); // Voice design models are listed first.
    QCOMPARE(voiceModels->currentText(), QString("mimo-v2.5-tts-voicedesign"));
    voiceServer.response = R"({"data":[{"id":"other-tts"},{"id":"Acme-Voice_Design-2"}]})";
    voiceFetch->click(); QTRY_COMPARE_WITH_TIMEOUT(voiceModels->itemText(0), QString("Acme-Voice_Design-2"), 3000);
    QCOMPARE(voiceModels->currentText(), QString("Acme-Voice_Design-2")); // A model this endpoint does not offer is replaced.
    voiceServer.response = R"({"data":[{"id":"text-only"}]})";
    voiceFetch->click(); QTRY_COMPARE_WITH_TIMEOUT(voiceModels->count(), 1, 3000);
    QCOMPARE(voiceModels->currentText(), QString("Acme-Voice_Design-2")); // Nothing suitable: keep the entered model.
    voiceSave->click();
    QVERIFY(settings.hasVoiceConfiguration());
    QCOMPARE(settings.voiceConfiguration().model, QString("Acme-Voice_Design-2"));
    QCOMPARE(settings.voiceConfiguration().apiKey, QString("voice-test-key"));
    QCOMPARE(settings.aiConfiguration().model, QString("model-b")); // The text API is untouched.
    QVERIFY(testui::saveUiShot(&page, "settings-voice-api.png"));
}
void TestUi::fileRecoveryWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("file-ui.ini")); QVERIFY(settings.setLocale("en"));
    const auto source = dir.filePath("input.log"), destination = dir.filePath("output.log");
    const QString text = "你好\r\nNBSP 😀\n";
    const auto original = mojibake::ByteEncodingAnalyzer::bom(mojibake::Encoding::Utf16LE) + *mojibake::EncodingConverter::encode(text, mojibake::Encoding::Utf16LE);
    { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(original); }
    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1000, 1000); page.show();
    auto* pasted = page.findChild<ElaPlainTextEdit*>("mojibakeInput"); pasted->setPlainText("preserve pasted input");
    page.findChild<ElaPushButton*>("mojibakeFileMode")->click();
    auto* filePage = page.findChild<TextFileRecoveryPage*>(); QVERIFY(filePage);
    auto* analyze = page.findChild<ElaPushButton*>("fileRecoveryAnalyze");
    auto* save = page.findChild<ElaPushButton*>("fileRecoverySave");
    auto* preview = page.findChild<ElaPlainTextEdit*>("fileRecoveryPreview");
    auto* details = page.findChild<ElaPlainTextEdit*>("fileRecoveryDetails");
    auto* status = page.findChild<QLabel*>("fileRecoveryStatus");
    filePage->openFile(source); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QVERIFY(preview->toPlainText().startsWith(QString::fromUtf8("你好"))); QVERIFY(save->isEnabled());
    QVERIFY(details->toPlainText().contains("UTF-16LE")); QVERIFY(details->toPlainText().contains("CRLF 1"));
    QVERIFY(testui::saveUiShot(&page, "file-recovery-preview.png"));
    filePage->exportCopy(destination); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(), 5000);
    QVERIFY(status->text().contains("Created copy"));
    { QFile file(destination); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), mojibake::ByteEncodingAnalyzer::bom(mojibake::Encoding::Utf8) + text.toUtf8()); }
    filePage->exportCopy(source); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(), 5000);
    QVERIFY(status->text().contains("never overwritten"));
    { QFile file(source); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), original); }
    QVERIFY(settings.setLocale("zh_CN")); QCoreApplication::processEvents();
    QCOMPARE(page.findChild<ElaPushButton*>("mojibakeFileMode")->text(), QString::fromUtf8("文本文件"));
    QCOMPARE(save->text(), QString::fromUtf8("另存修复副本…"));
    page.findChild<ElaPushButton*>("mojibakeTextMode")->click(); QCOMPARE(pasted->toPlainText(), QString("preserve pasted input"));
    const auto large = dir.filePath("large.txt"), largeCopy = dir.filePath("large-copy.txt");
    const QByteArray bytes(100 * 1024, 'a');
    { QFile file(large); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(bytes); }
    filePage->openFile(large); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QVERIFY(preview->toPlainText().size() <= 32768); QVERIFY(details->toPlainText().contains(QString::fromUtf8("完整候选")));
    filePage->exportCopy(largeCopy); QTRY_VERIFY_WITH_TIMEOUT(save->isEnabled(), 5000);
    { QFile file(largeCopy); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(file.readAll(), bytes); }
}
void TestUi::filenameRecoveryWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("names-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    const auto root = dir.filePath("source"), output = dir.filePath("repaired");
    QVERIFY(QDir().mkpath(root + "/浣犲ソ"));
    { QFile f(root + "/浣犲ソ/浣犲ソ.txt"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("bytes stay unchanged\r\n"); }
    { QFile f(root + "/浣犲ソ/other.txt"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("other"); }
    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1000, 1000); page.show();
    auto* mode = page.findChild<ElaPushButton*>("mojibakeNameMode"); QCOMPARE(mode->text(), QString("文件与文件夹名")); mode->click();
    auto* names = page.findChild<FilenameRecoveryPage*>(); QVERIFY(names);
    auto* rescan = page.findChild<ElaPushButton*>("filenameRescan");
    auto* exportButton = page.findChild<ElaPushButton*>("filenameExport");
    auto* tree = page.findChild<QTreeView*>("filenameTree");
    auto* details = page.findChild<ElaPlainTextEdit*>("filenameDetails");
    auto* field = page.findChild<ElaLineEdit*>("filenameProposedName");
    auto* status = page.findChild<QLabel*>("filenameStatus");
    names->scanDirectory(root); QTRY_VERIFY_WITH_TIMEOUT(rescan->isEnabled(), 5000); QVERIFY(exportButton->isEnabled());
    // One-click apply recommended & restore originals work cleanly on the scanned tree.
    page.findChild<ElaPushButton*>("filenameApplyRecommended")->click();
    QCOMPARE(tree->model()->index(0, 1).data().toString(), QString::fromUtf8("你好"));
    page.findChild<ElaPushButton*>("filenameRestoreOriginals")->click();
    QCOMPARE(tree->model()->index(0, 1).data().toString(), QString::fromUtf8("浣犲ソ"));
    const auto folder = tree->model()->index(0, 0); QCOMPARE(folder.data().toString(), QString("浣犲ソ"));
    auto choose = [&page](const QString& name) {
        for (int i = 1; i <= 5; ++i) {
            if (auto* b = page.findChild<ElaPushButton*>(QString("filenameCandidate%1").arg(i)); b->isEnabled() && b->toolTip() == name) {
                b->click(); return true;
            }
        }
        return false;
    };
    tree->setCurrentIndex(folder); QVERIFY(choose("你好"));
    QModelIndex file;
    for (int i = 0; i < tree->model()->rowCount(folder); ++i) {
        const auto index = tree->model()->index(i, 0, folder);
        if (index.data().toString() == "浣犲ソ.txt") file = index;
    }
    QVERIFY(file.isValid()); tree->setCurrentIndex(file); QVERIFY(choose("你好.txt"));
    QVERIFY(details->toPlainText().contains("你好/你好.txt"));
    field->setText("other.txt"); page.findChild<ElaPushButton*>("filenameApplyName")->click();
    QVERIFY(!exportButton->isEnabled()); QVERIFY(details->toPlainText().contains("名称冲突"));
    field->setText("../escape"); page.findChild<ElaPushButton*>("filenameApplyName")->click(); QVERIFY(!exportButton->isEnabled());
    QVERIFY(choose("你好.txt")); QVERIFY(exportButton->isEnabled());
    QVERIFY(testui::saveUiShot(&page, "filename-recovery-preview.png"));
    names->exportCopy(output); QTRY_VERIFY_WITH_TIMEOUT(rescan->isEnabled(), 5000);
    QVERIFY2(status->text().contains("已创建目录副本"), qPrintable(status->text()));
    { QFile f(output + "/你好/你好.txt"); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), QByteArray("bytes stay unchanged\r\n")); }
    QVERIFY(QFileInfo::exists(root + "/浣犲ソ/浣犲ソ.txt")); QVERIFY(!QFileInfo::exists(root + "/你好"));
    names->exportCopy(output); QTRY_VERIFY_WITH_TIMEOUT(rescan->isEnabled(), 5000); QVERIFY2(status->text().contains("输出已存在"), qPrintable(status->text()));
    QVERIFY(settings.setLocale("en")); QCoreApplication::processEvents(); QCOMPARE(mode->text(), QString("File and folder names"));
    QCOMPARE(tree->model()->headerData(1, Qt::Horizontal).toString(), QString("Proposed name"));
}
void TestUi::clipboardSourceWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("clipboard-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1000, 900); page.show();
    auto* mode = page.findChild<ElaPushButton*>("mojibakeClipboardMode"); QCOMPARE(mode->text(), QString("剪贴板")); mode->click();
    auto* clipboardPage = page.findChild<ClipboardSourcePage*>(); QVERIFY(clipboardPage);
    auto* input = page.findChild<ElaPlainTextEdit*>("mojibakeInput"); input->setPlainText("keep current input");
    auto* read = page.findChild<ElaPushButton*>("clipboardRead");
    auto* use = page.findChild<ElaPushButton*>("clipboardUse");
    auto* plain = page.findChild<ElaPushButton*>("clipboardPlain");
    auto* html = page.findChild<ElaPushButton*>("clipboardHtml");
    auto* details = page.findChild<ElaPlainTextEdit*>("clipboardDetails");
    auto* status = page.findChild<QLabel*>("clipboardStatus");
    QVERIFY(!use->isEnabled()); QVERIFY(status->text().contains("不会自动监听"));
    QMimeData mime; mime.setText("浣犲ソ"); mime.setHtml("<p>你好</p>"); mime.setData("text/rtf", "{not parsed}");
    clipboardPage->inspect(mime); QTRY_VERIFY_WITH_TIMEOUT(read->isEnabled(), 5000);
    QVERIFY(use->isEnabled()); QVERIFY(plain->isChecked()); QVERIFY(!html->isChecked());
    QVERIFY(status->text().contains("内容不同")); QVERIFY(details->toPlainText().contains("暂不解析")); QCOMPARE(input->toPlainText(), QString("keep current input"));
    html->click(); QVERIFY(html->isChecked()); QVERIFY(!plain->isChecked());
    QVERIFY(testui::saveUiShot(&page, "clipboard-source-preview.png"));
    use->click(); QCOMPARE(input->toPlainText(), QString("你好")); QCOMPARE(page.findChild<QStackedWidget*>("mojibakeSources")->currentIndex(), 0);
    QVERIFY(!page.findChild<ElaPushButton*>("mojibakeCandidate1")->isEnabled()); // Reading/importing does not start analysis.
    auto* analyze = page.findChild<ElaPushButton*>("mojibakeAnalyze"); analyze->click(); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QCOMPARE(page.findChild<ElaPlainTextEdit*>("mojibakeOutput")->toPlainText(), QString("你好"));
    mode->click(); plain->click(); use->click(); QCOMPARE(input->toPlainText(), QString("浣犲ソ"));
    analyze->click(); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000); QCOMPARE(page.findChild<ElaPlainTextEdit*>("mojibakeOutput")->toPlainText(), QString("你好"));
    mode->click(); mime.setText(QString("ä½ å¥½")); mime.setHtml("<p>ä½&nbsp;å¥½</p>"); clipboardPage->inspect(mime); QTRY_VERIFY_WITH_TIMEOUT(read->isEnabled(), 5000);
    QVERIFY(details->toPlainText().contains("相同的 Unicode")); html->click(); use->click();
    QVERIFY(input->document()->toRawText().contains(QChar(0xa0))); analyze->click(); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    QCOMPARE(page.findChild<ElaPlainTextEdit*>("mojibakeOutput")->toPlainText(), QString("你好"));
    mode->click(); mime.clear(); mime.setHtml("<p>HTML only</p>"); clipboardPage->inspect(mime); QTRY_VERIFY_WITH_TIMEOUT(read->isEnabled(), 5000);
    QVERIFY(!plain->isEnabled()); QVERIFY(html->isChecked()); QVERIFY(use->isEnabled());
    mime.clear(); mime.setData("application/x-unknown", "opaque"); clipboardPage->inspect(mime); QTRY_VERIFY_WITH_TIMEOUT(read->isEnabled(), 5000); QVERIFY(!use->isEnabled());
    mime.setText(QString(100 * 1024, 'a')); clipboardPage->inspect(mime); QTRY_VERIFY_WITH_TIMEOUT(read->isEnabled(), 5000);
    QVERIFY(page.findChild<ElaPlainTextEdit*>("clipboardPlainPreview")->toPlainText().size() <= 32768); QVERIFY(details->toPlainText().contains("完整文本"));
    use->click(); QCOMPARE(input->toPlainText().size(), 100 * 1024);
    mode->click(); page.findChild<ElaPushButton*>("clipboardClear")->click(); QVERIFY(!use->isEnabled()); QCOMPARE(input->toPlainText().size(), 100 * 1024);
    QVERIFY(settings.setLocale("en")); QCoreApplication::processEvents(); QCOMPARE(mode->text(), QString("Clipboard")); QCOMPARE(read->text(), QString("Read clipboard"));
    page.resize(640, 480); QCoreApplication::processEvents(); QVERIFY(testui::saveUiShot(&page, "clipboard-source-small.png"));
    // A worker only owns captured values; destroying a page during extraction is safe.
    auto* closing = new ClipboardSourcePage(); mime.setHtml("<p>" + QString(200 * 1024, 'x') + "</p>"); closing->inspect(mime); delete closing;
}
void TestUi::diagnosticReportWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("report-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1000, 1100); page.show();
    auto* input = page.findChild<ElaPlainTextEdit*>("mojibakeInput"); auto* analyze = page.findChild<ElaPushButton*>("mojibakeAnalyze");
    auto* report = page.findChild<DiagnosticReportWidget*>("textDiagnosticReport"); QVERIFY(report);
    auto* exportButton = report->findChild<ElaPushButton*>("diagnosticExport"); QVERIFY(!exportButton->isEnabled());
    input->setPlainText("浣犲ソ"); analyze->click(); QTRY_VERIFY_WITH_TIMEOUT(analyze->isEnabled(), 5000);
    page.findChild<ElaPushButton*>("mojibakeDetails")->click(); // The report sits with the recovery process.
    QVERIFY(exportButton->isEnabled()); QVERIFY(report->findChild<QLabel*>("diagnosticSummary")->text().contains("Unicode 文本"));
    const auto destination = dir.filePath("diagnostic.json"); QVERIFY(report->exportReport(destination));
    QVERIFY(report->findChild<QLabel*>("diagnosticExportStatus")->isVisible());
    { QFile file(destination); QVERIFY(file.open(QIODevice::ReadOnly)); const auto bytes = file.readAll(); QVERIFY(!bytes.contains(QString("浣犲ソ").toUtf8())); QCOMPARE(QJsonDocument::fromJson(bytes).object()["selected_candidate"].toInt(), 1); }
    page.findChild<ElaPushButton*>("mojibakeCandidate2")->click(); QVERIFY(report->exportReport(dir.filePath("alternative.json")));
    { QFile file(dir.filePath("alternative.json")); QVERIFY(file.open(QIODevice::ReadOnly)); QCOMPARE(QJsonDocument::fromJson(file.readAll()).object()["selected_candidate"].toInt(), 2); }
    QVERIFY(!report->exportReport(destination)); input->setPlainText("changed"); QVERIFY(!exportButton->isEnabled());
    const auto source = dir.filePath("utf8.txt"); { QFile file(source); QVERIFY(file.open(QIODevice::WriteOnly)); file.write(QString("正常文字").toUtf8()); }
    page.findChild<ElaPushButton*>("mojibakeFileMode")->click(); page.findChild<TextFileRecoveryPage*>()->openFile(source);
    QTRY_VERIFY_WITH_TIMEOUT(page.findChild<ElaPushButton*>("fileRecoveryAnalyze")->isEnabled(), 5000);
    auto* fileReport = page.findChild<DiagnosticReportWidget*>("fileDiagnosticReport"); QVERIFY(fileReport->findChild<QLabel*>("diagnosticSummary")->text().contains("原始文件字节"));
    QVERIFY(!fileReport->exportReport(source));
    page.findChild<ElaPushButton*>("mojibakeClipboardMode")->click(); QMimeData mime; mime.setText("normal");
    page.findChild<ClipboardSourcePage*>()->inspect(mime); QTRY_VERIFY_WITH_TIMEOUT(page.findChild<ElaPushButton*>("clipboardRead")->isEnabled(), 5000);
    auto* clipboardReport = page.findChild<DiagnosticReportWidget*>("clipboardDiagnosticReport");
    QVERIFY(clipboardReport->findChild<QLabel*>("diagnosticSummary")->text().contains("尚未运行"));
    page.findChild<ElaPushButton*>("clipboardClear")->click(); QVERIFY(!clipboardReport->findChild<ElaPushButton*>("diagnosticExport")->isEnabled());
    page.findChild<ElaPushButton*>("mojibakeNameMode")->click(); const auto root = dir.filePath("names"); QVERIFY(QDir().mkdir(root));
    { QFile file(root + "/浣犲ソ.txt"); QVERIFY(file.open(QIODevice::WriteOnly)); file.write("body"); }
    page.findChild<FilenameRecoveryPage*>()->scanDirectory(root); QTRY_VERIFY_WITH_TIMEOUT(page.findChild<ElaPushButton*>("filenameRescan")->isEnabled(), 5000);
    auto* nameReport = page.findChild<DiagnosticReportWidget*>("nameDiagnosticReport"); QVERIFY(nameReport->exportReport(dir.filePath("names.json")));
    auto* field = page.findChild<ElaLineEdit*>("filenameProposedName"); field->setText("CON.txt"); page.findChild<ElaPushButton*>("filenameApplyName")->click();
    QVERIFY(nameReport->findChild<QLabel*>("diagnosticSummary")->text().contains("操作受阻"));
    QVERIFY(testui::saveUiShot(&page, "diagnostic-report-preview.png"));
    QVERIFY(settings.setLocale("en")); QCoreApplication::processEvents(); QCOMPARE(nameReport->findChild<ElaPushButton*>("diagnosticExport")->text(), QString("Export diagnostic report…"));
    QVERIFY(nameReport->findChild<QLabel*>("diagnosticSummary")->text().contains("Blocked"));
}
void TestUi::batchFileRecoveryWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("batch-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    const QString root = dir.filePath("src"); QVERIFY(QDir().mkpath(root));
    const QString gbkText = QString::fromUtf8("批量文件转码界面测试内容，检验中文编码还原。");
    const auto gbkBytes = mojibake::EncodingConverter::encode(gbkText, mojibake::Encoding::Gbk);
    QVERIFY(gbkBytes.has_value());
    { QFile f(root + "/a_gbk.txt"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(*gbkBytes); }
    const QString cleanText = QString::fromUtf8("这段文字保存成了乱码，批量修复应当自动恢复。");
    const auto garbled = mojibake::EncodingConverter::decode(cleanText.toUtf8(), mojibake::Encoding::Latin1);
    QVERIFY(garbled.has_value());
    { QFile f(root + "/b_garbled.txt"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(garbled->toUtf8()); }
    { QFile f(root + "/c_bin.dat"); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(QByteArray("\x00\x01\x02\x03\x04\x05", 6)); }

    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1000, 1000); page.show();
    auto* mode = page.findChild<ElaPushButton*>("mojibakeBatchMode");
    QVERIFY(mode); QCOMPARE(mode->text(), QString::fromUtf8("批量文件"));
    mode->click();
    auto* batch = page.findChild<BatchFileRecoveryPage*>();
    QVERIFY(batch);
    batch->scanDirectory(root);
    auto* exportBtn = batch->findChild<ElaPushButton*>("batchExport");
    QTRY_VERIFY_WITH_TIMEOUT(exportBtn->isEnabled(), 8000);
    QVERIFY(batch->findChild<QLabel*>("batchSummary")->text().contains("2"));
    QVERIFY(!batch->findChild<ElaPlainTextEdit*>("batchPreview")->toPlainText().isEmpty());

    // Select repaired only -> deselects plain GBK file, keeps garbled file.
    batch->findChild<ElaPushButton*>("batchSelectRepaired")->click();
    QVERIFY(batch->findChild<QLabel*>("batchSummary")->text().contains(QString::fromUtf8("已选 1 个转换")));
    // Select all text -> back to 2 files.
    batch->findChild<ElaPushButton*>("batchSelectAll")->click();
    QVERIFY(batch->findChild<QLabel*>("batchSummary")->text().contains(QString::fromUtf8("已选 2 个转换")));

    const QString out = dir.filePath("converted");
    batch->exportCopy(out);
    QTRY_VERIFY_WITH_TIMEOUT(batch->findChild<QLabel*>("batchStatus")->text().contains(QString::fromUtf8("已创建目录副本")), 8000);
    { QFile f(out + "/a_gbk.txt"); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(QString::fromUtf8(f.readAll()), gbkText); }
    { QFile f(out + "/b_garbled.txt"); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(QString::fromUtf8(f.readAll()), cleanText); }
    { QFile f(out + "/c_bin.dat"); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), QByteArray("\x00\x01\x02\x03\x04\x05", 6)); }
    QVERIFY(settings.setLocale("en")); QCoreApplication::processEvents();
    QCOMPARE(mode->text(), QString("Batch files"));
}
void TestUi::zipArchiveRecoveryWorkflow()
{
    QTemporaryDir dir; AppSettings settings(dir.filePath("zip-ui.ini")); QVERIFY(settings.setLocale("zh_CN"));
    const QString zipPath = dir.filePath("mixed.zip");
    const auto sjisDir = mojibake::EncodingConverter::encode(QString::fromUtf8("日本語"), mojibake::Encoding::ShiftJis);
    const auto sjisFile = mojibake::EncodingConverter::encode(QString::fromUtf8("表示テスト.txt"), mojibake::Encoding::ShiftJis);
    const auto gbkFile = mojibake::EncodingConverter::encode(QString::fromUtf8("中文说明.txt"), mojibake::Encoding::Gbk);
    QVERIFY(sjisDir && sjisFile && gbkFile);

    // Build a minimal valid Store ZIP with mixed Shift-JIS + GBK entries.
    auto appendLE16 = [](QByteArray& b, quint16 v) { b.append(static_cast<char>(v & 0xFF)); b.append(static_cast<char>((v >> 8) & 0xFF)); };
    auto appendLE32 = [](QByteArray& b, quint32 v) { for (int i = 0; i < 4; ++i) b.append(static_cast<char>((v >> (i * 8)) & 0xFF)); };
    auto crc32Simple = [](const QByteArray& d) {
        quint32 c = 0xFFFFFFFFu;
        for (unsigned char byte : d) {
            c ^= byte;
            for (int k = 0; k < 8; ++k) c = (c & 1u) ? (c >> 1) ^ 0xEDB88320u : (c >> 1);
        }
        return c ^ 0xFFFFFFFFu;
    };
    QByteArray archive, cd;
    const QList<QPair<QByteArray, QByteArray>> items{
        {*sjisDir + '/' + *sjisFile, QByteArray("sjis data")},
        {*sjisDir + '/' + *gbkFile, QByteArray("gbk data")},
    };
    for (const auto& [name, data] : items) {
        const quint32 off = static_cast<quint32>(archive.size());
        const quint32 crc = crc32Simple(data);
        const quint32 sz = static_cast<quint32>(data.size());
        appendLE32(archive, 0x04034b50u); appendLE16(archive, 20); appendLE16(archive, 0); appendLE16(archive, 0);
        appendLE16(archive, 0); appendLE16(archive, 0); appendLE32(archive, crc); appendLE32(archive, sz); appendLE32(archive, sz);
        appendLE16(archive, static_cast<quint16>(name.size())); appendLE16(archive, 0); archive.append(name); archive.append(data);
        appendLE32(cd, 0x02014b50u); appendLE16(cd, 20); appendLE16(cd, 20); appendLE16(cd, 0); appendLE16(cd, 0);
        appendLE16(cd, 0); appendLE16(cd, 0); appendLE32(cd, crc); appendLE32(cd, sz); appendLE32(cd, sz);
        appendLE16(cd, static_cast<quint16>(name.size())); appendLE16(cd, 0); appendLE16(cd, 0); appendLE16(cd, 0);
        appendLE16(cd, 0); appendLE32(cd, 0); appendLE32(cd, off); cd.append(name);
    }
    const quint32 cdOff = static_cast<quint32>(archive.size()), cdSz = static_cast<quint32>(cd.size());
    archive.append(cd);
    appendLE32(archive, 0x06054b50u); appendLE16(archive, 0); appendLE16(archive, 0);
    appendLE16(archive, static_cast<quint16>(items.size())); appendLE16(archive, static_cast<quint16>(items.size()));
    appendLE32(archive, cdSz); appendLE32(archive, cdOff); appendLE16(archive, 0);
    { QFile f(zipPath); QVERIFY(f.open(QIODevice::WriteOnly)); QCOMPARE(f.write(archive), archive.size()); }

    MojibakePage page(nullptr, &settings); page.setAttribute(Qt::WA_DontShowOnScreen); page.resize(1000, 1000); page.show();
    auto* mode = page.findChild<ElaPushButton*>("mojibakeZipMode");
    QVERIFY(mode); QCOMPARE(mode->text(), QString::fromUtf8("ZIP 压缩包"));
    mode->click();
    auto* zipPage = page.findChild<ZipArchiveRecoveryPage*>();
    QVERIFY(zipPage);
    zipPage->openArchive(zipPath);
    auto* exportBtn = zipPage->findChild<ElaPushButton*>("zipExport");
    QTRY_VERIFY_WITH_TIMEOUT(exportBtn->isEnabled(), 8000);
    auto* tree = zipPage->findChild<QTreeView*>("zipTree");
    QVERIFY(tree && tree->model()->rowCount() == 1);
    const auto folderIdx = tree->model()->index(0, 0);
    QCOMPARE(folderIdx.data().toString(), QString::fromUtf8("日本語"));
    QCOMPARE(tree->model()->rowCount(folderIdx), 2);

    const QString out = dir.filePath("extracted");
    zipPage->extractTo(out);
    QTRY_VERIFY_WITH_TIMEOUT(zipPage->findChild<QLabel*>("zipStatus")->text().contains(QString::fromUtf8("安全解压")), 8000);
    { QFile f(out + QString::fromUtf8("/日本語/表示テスト.txt")); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), QByteArray("sjis data")); }
    { QFile f(out + QString::fromUtf8("/日本語/中文说明.txt")); QVERIFY(f.open(QIODevice::ReadOnly)); QCOMPARE(f.readAll(), QByteArray("gbk data")); }
    QVERIFY(settings.setLocale("en")); QCoreApplication::processEvents();
    QCOMPARE(mode->text(), QString("ZIP archive"));
}
