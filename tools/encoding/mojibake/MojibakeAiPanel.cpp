#include "MojibakeAiPanel.h"
#include "LossyGbkRecovery.h"
#include "MojibakeAi.h"
#include "MojibakePage.h"
#include "RecoveryWorkspace.h"
#include "UiTheme.h"
#include "fun_progress/FunProgressBar.h"
#include "ai/AiService.h"
#include "services/AppSettings.h"
#include <ElaComboBox.h>
#include <ElaPushButton.h>
#include <QHBoxLayout>
#include <QLabel>
#include <QSignalBlocker>
#include <QVBoxLayout>
#include <algorithm>

MojibakeAiPanel::MojibakeAiPanel(const QString& objectPrefix, QWidget* hostCard, QWidget* dialogParent,
                                 MojibakeAi* ai, AppSettings* settings, QObject* parent)
    : QObject(parent), m_dialogParent(dialogParent), m_ai(ai), m_settings(settings) {
    const auto button = [hostCard, &objectPrefix](const char* suffix) {
        auto* b = new ElaPushButton(hostCard);
        b->setObjectName(objectPrefix + QLatin1String(suffix));
        return b;
    };
    m_analyze = button("AiAnalyze");
    m_mode = new ElaComboBox(hostCard);
    m_mode->setObjectName(objectPrefix + QLatin1String("AiMode"));
    m_mode->addItem({}, static_cast<int>(MojibakeAi::RefinementMode::WholeSection));
    m_mode->addItem({}, static_cast<int>(MojibakeAi::RefinementMode::MarkedUnits));
    m_mode->setCurrentIndex(0);
    m_mode->hide();
    m_ai->setRefinementMode(MojibakeAi::RefinementMode::WholeSection);

    m_attempts = new ElaComboBox(hostCard);
    m_attempts->setObjectName(objectPrefix + QLatin1String("AiAttempts"));
    m_attempts->addItem({}, 1);
    m_attempts->addItem({}, MojibakeAi::VoteAttempts);
    m_attempts->setCurrentIndex(0);  // voting costs several times as much: never without being asked
    m_attempts->hide();

    m_reasoning = new ElaComboBox(hostCard);
    m_reasoning->setObjectName(objectPrefix + QLatin1String("AiReasoning"));
    m_reasoning->hide();

    m_polish = button("AiPolish");
    m_polish->hide();
    m_review = button("AiReview");
    m_review->hide();
    m_cancel = button("AiCancel");
    m_cancel->hide();
    m_received = button("AiReceived");
    m_received->hide();

    m_hint = ui::label({}, 9, ui::Tone::Secondary, hostCard);
    m_hint->setObjectName(objectPrefix + QLatin1String("AiHint"));
    m_status = ui::label({}, 10, ui::Tone::Secondary, hostCard);
    m_status->setObjectName(objectPrefix + QLatin1String("AiStatus"));
    m_progress = new ui::FunProgressBar(hostCard);
    m_progress->setObjectName(objectPrefix + QLatin1String("AiProgress"));
    m_progress->setTextVisible(false);
    m_progress->hide();

    connect(m_analyze, &ElaPushButton::clicked, this, &MojibakeAiPanel::analyzeRequested);
    connect(m_mode, &QComboBox::currentIndexChanged, this, [this](const int idx) {
        if (idx < 0 || m_ai->busy()) return;
        m_ai->setRefinementMode(static_cast<MojibakeAi::RefinementMode>(m_mode->itemData(idx).toInt()));
        update(m_lastState);
    });
    connect(m_attempts, &QComboBox::currentIndexChanged, this, [this](const int idx) {
        if (idx < 0 || m_ai->busy()) return;
        m_ai->setAttempts(m_attempts->itemData(idx).toInt());
        update(m_lastState);
    });
    connect(m_reasoning, &QComboBox::currentIndexChanged, this, [this](const int idx) {
        if (idx < 0 || m_ai->busy()) return;
        m_ai->setReasoningOption(m_reasoning->itemData(idx).toString());
        update(m_lastState);
    });
    connect(m_review, &ElaPushButton::clicked, this, [this] { MojibakePage::requestReadableContext(m_dialogParent, m_ai); });
    connect(m_polish, &ElaPushButton::clicked, m_ai, &MojibakeAi::polish);
    connect(m_cancel, &ElaPushButton::clicked, m_ai, &MojibakeAi::cancel);
    connect(m_received, &ElaPushButton::clicked, this, [this] { MojibakePage::showReceivedOutput(m_dialogParent, m_ai->receivedText()); });
    if (m_settings) {
        connect(m_settings, &AppSettings::aiConfigurationChanged, this, [this] { m_ai->reset(); });
    }
}

void MojibakeAiPanel::addPrimaryActions(QHBoxLayout* layout) {
    layout->addWidget(m_analyze);
    layout->addWidget(m_mode);
    layout->addWidget(m_attempts);
    layout->addWidget(m_reasoning);
    layout->addWidget(m_cancel);
    layout->addWidget(m_received);
}

QHBoxLayout* MojibakeAiPanel::createFollowUpLayout() {
    auto* layout = new QHBoxLayout;
    layout->setSpacing(8);
    layout->addWidget(m_polish);
    layout->addWidget(m_review);
    layout->addStretch();
    return layout;
}

void MojibakeAiPanel::addFeedback(QVBoxLayout* layout) {
    layout->addWidget(m_hint);
    layout->addWidget(m_status);
    layout->addWidget(m_progress);
}

WorkspaceCandidate MojibakeAiPanel::card() const {
    WorkspaceCandidate ai;
    if (m_ai->hasResult()) {
        ai.title = m_ai->refined() ? MojibakePage::tr("AI refined text") : MojibakePage::tr("AI suggestion");
        ai.badge = "AI";
        ai.text = m_ai->text();
        ai.evidence = m_ai->evidence();
        ai.subtitle = m_ai->refined() ? MojibakePage::tr("Checked against the surviving bytes")
                                      : MojibakePage::tr("Semantic guess, not byte-verified");
    }
    return ai;
}

void MojibakeAiPanel::syncReasoningCombo(const QStringList& options, const QString& selected) {
    const QSignalBlocker blocker(m_reasoning);
    if (m_reasoningOptions != options) {
        m_reasoningOptions = options;
        m_reasoning->clear();
        for (const auto& option : options) {
            m_reasoning->addItem(tr("Reasoning: %1").arg(ai::AiService::reasoningOptionLabel(option)), option);
        }
    }
    if (!options.isEmpty()) {
        m_reasoning->setCurrentIndex(std::max(0, m_reasoning->findData(selected)));
    }
}

void MojibakeAiPanel::update(const State& state) {
    m_lastState = state;
    const bool configured = m_ai->configured();
    const bool busy = m_ai->busy();
    const bool lossyTop = state.lossy != nullptr;
    const int chunks = lossyTop ? m_ai->cachedChunkCount(state.lossy) : 0;
    const auto config = m_ai->effectiveConfiguration();
    const auto reasoningOptions = configured ? ai::AiService::reasoningEfforts(config) : QStringList{};
    const auto selectedReasoning = configured ? ai::AiService::effectiveReasoningOption(config) : QString();
    const auto reasoningNote = configured ? MojibakeAi::reasoningHint(config) : QString();

    m_analyze->setText(lossyTop ? MojibakePage::tr("AI refinement (%n chunk(s))", nullptr, chunks)
                                : MojibakePage::tr("AI deep analysis"));
    m_analyze->setEnabled(configured && !busy && !state.analyzing && (lossyTop ? chunks > 0 : state.canSuggest));

    m_mode->setVisible(lossyTop && !state.analyzing);
    m_mode->setEnabled(!busy && !state.analyzing);

    m_attempts->setVisible(lossyTop && !state.analyzing && m_ai->refinementMode() == MojibakeAi::RefinementMode::WholeSection);
    m_attempts->setEnabled(!busy && !state.analyzing);

    syncReasoningCombo(reasoningOptions, selectedReasoning);
    m_reasoning->setVisible(configured && !state.analyzing && !reasoningOptions.isEmpty());
    m_reasoning->setEnabled(!busy && !state.analyzing);
    m_reasoning->setToolTip(reasoningNote);

    const int polishChunks = lossyTop ? m_ai->polishCount() : 0;
    m_polish->setText(MojibakePage::tr("Residual polish (%n section(s))", nullptr, polishChunks));
    m_polish->setVisible(configured && lossyTop && !state.analyzing && m_ai->canPolish());
    m_review->setText(MojibakePage::tr("Review with readable context…"));
    m_review->setVisible(configured && lossyTop && !state.analyzing && m_ai->canReview());
    m_cancel->setVisible(busy);
    m_received->setText(MojibakePage::tr("Received AI output"));
    m_received->setVisible(!m_ai->receivedText().isEmpty());

    if (!configured) {
        m_hint->setText(MojibakePage::tr("Configure the AI API address and model in Settings first. Local analysis does not upload text."));
    } else if (lossyTop) {
        QString hint = m_ai->refinementMode() == MojibakeAi::RefinementMode::WholeSection
            ? MojibakePage::tr("AI refinement sends the raw damaged text in %n section(s) to %1, three at a time, then realigns each reply to surviving bytes; this may take a while and cost API fees.", nullptr, chunks).arg(m_ai->target())
            : MojibakePage::tr("AI refinement sends the marked local draft in %n chunk(s) to %1, three at a time. Each reply is checked against the surviving bytes; this may take a while and cost API fees.", nullptr, chunks).arg(m_ai->target());
        if (m_ai->attempts() > 1)
            hint += '\n' + MojibakePage::tr("Voting asks for each section %1 times, for about %1 times the requests and tokens. A character that lost all its bytes is filled only if at least two replies agree; otherwise it stays □. In our December 2026 tests with deepseek-flash (low reasoning) this left about 70% fewer wrong fills than asking once, while about as many characters were right overall.").arg(m_ai->attempts());
        hint += '\n' + m_ai->consumptionEstimate(state.lossy);
        if (!reasoningNote.isEmpty()) hint += '\n' + reasoningNote;
        if (const auto warning = MojibakeAi::heavyDamageWarning(*state.lossy); !warning.isEmpty())
            hint += '\n' + warning + '\n' + MojibakeAi::modelExpectation(config, m_ai->refinementMode());
        m_hint->setText(hint);
    } else {
        QString hint = state.nonLossyHint;
        if (state.canSuggest && !reasoningNote.isEmpty()) hint += '\n' + reasoningNote;
        m_hint->setText(hint);
    }

    m_status->setText(m_ai->status());
    m_status->setVisible(!m_ai->status().isEmpty());
    m_progress->setVisible(busy && m_ai->refined());
    m_progress->setRange(0, std::max(1, m_ai->progressMaximum()));
    m_progress->setValue(m_ai->progress());
}

void MojibakeAiPanel::retranslate() {
    m_cancel->setText(MojibakePage::tr("Cancel AI"));
    m_mode->setItemText(0, MojibakePage::tr("Whole-section alignment (recommended)"));
    m_mode->setItemText(1, MojibakePage::tr("Span-by-span fills (legacy)"));
    m_attempts->setItemText(0, MojibakePage::tr("Ask once"));
    m_attempts->setItemText(1, MojibakePage::tr("Ask %1 times and vote").arg(MojibakeAi::VoteAttempts));
    m_reasoningOptions.clear();
}
