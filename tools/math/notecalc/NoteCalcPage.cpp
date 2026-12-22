#include "NoteCalcPage.h"
#include "NoteCalcEditor.h"
#include "NoteCalcEngine.h"
#include "NoteCalcRates.h"
#include "NoteCalcStore.h"
#include "UiTheme.h"
#include "services/AppSettings.h"

#include <ElaComboBox.h>
#include <ElaFlowLayout.h>
#include <ElaPushButton.h>
#include <ElaScrollArea.h>

#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QResizeEvent>
#include <QSaveFile>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>
#include <algorithm>

namespace notecalc {

namespace {

constexpr int kWideSidebarThreshold = 840;

} // namespace

NoteCalcPage::NoteCalcPage(QWidget* parent, AppSettings* settings)
    : ToolPage(parent), m_settings(settings) {
    setObjectName(QStringLiteral("noteCalcPage"));

    if (m_settings && !m_settings->settingsDirectory().isEmpty()) {
        m_storePath = QDir(m_settings->settingsDirectory()).filePath(QStringLiteral("note_calc_pads.json"));
        m_ratesCachePath = QDir(m_settings->settingsDirectory()).filePath(QStringLiteral("note_calc_rates.json"));
    }

    m_rateFetcher = new ExchangeRateFetcher(this);
    connect(m_rateFetcher, &ExchangeRateFetcher::finished, this,
            [this](bool ok, const ExchangeRateCache& cache, const QString& err) {
                if (m_refreshRatesBtn) {
                    m_refreshRatesBtn->setEnabled(true);
                    ui::setButtonText(m_refreshRatesBtn, tr("Refresh Rates"));
                }
                if (ok) {
                    m_rateCache = cache;
                    m_state.options.baseCurrencyUnitsPerUsd = cache.unitsPerUsd;
                    if (!m_ratesCachePath.isEmpty()) {
                        NoteCalcRates::saveCacheToFile(m_ratesCachePath, cache);
                    }
                    evaluateCurrentPad();
                    showStatusFeedback(
                        tr("Updated %1 live currencies (%2)").arg(cache.unitsPerUsd.size()).arg(cache.source));
                } else {
                    showStatusFeedback(tr("Rate refresh failed (%1); using cached/offline rates").arg(err));
                }
            });

    m_saveTimer = new QTimer(this);
    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(400);
    connect(m_saveTimer, &QTimer::timeout, this, &NoteCalcPage::flushSave);

    m_statusResetTimer = new QTimer(this);
    m_statusResetTimer->setSingleShot(true);
    m_statusResetTimer->setInterval(2600);
    connect(m_statusResetTimer, &QTimer::timeout, this, [this] {
        m_transientStatus.clear();
        updateSummaryBar();
    });

    buildUi();
    loadState();
    retranslate();
    applyTheme();
    updateResponsiveLayout();

    ui::onThemeChanged(this, [this] { applyTheme(); });
}

NoteCalcPage::~NoteCalcPage() {
    flushSave();
}

void NoteCalcPage::onDeactivated() {
    flushSave();
}

void NoteCalcPage::buildUi() {
    auto scrollPage = ui::makeToolPageScroll(this, {20, 18, 20, 18}, 12);
    auto* root = scrollPage.layout;

    // Header
    m_titleLabel = ui::label({}, 18, ui::Tone::Primary, scrollPage.content);
    m_titleLabel->setWordWrap(true);
    m_hintLabel = ui::label({}, 10, ui::Tone::Secondary, scrollPage.content);
    m_hintLabel->setWordWrap(true);
    root->addWidget(m_titleLabel);
    root->addWidget(m_hintLabel);

    // Toolbar card
    m_toolbarCard = ui::makeCard(scrollPage.content);
    m_toolbarCard->setProperty("tbCard", true);
    auto* toolbarFlow = new ElaFlowLayout(m_toolbarCard, 10, 8, 8);

    m_padCombo = new ElaComboBox(m_toolbarCard);
    m_padCombo->setObjectName(QStringLiteral("noteCalcPadCombo"));
    m_padCombo->setMinimumWidth(140);
    m_padCombo->setMaximumWidth(210);
    connect(m_padCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_updatingUi || idx < 0) return;
        selectPadById(m_padCombo->itemData(idx).toString());
    });
    toolbarFlow->addWidget(m_padCombo);

    m_newPadBtn = new ElaPushButton(m_toolbarCard);
    m_newPadBtn->setObjectName(QStringLiteral("noteCalcNewBtn"));
    ui::primaryButton(m_newPadBtn);
    connect(m_newPadBtn, &QPushButton::clicked, this, [this] { createNewPad(); });
    toolbarFlow->addWidget(m_newPadBtn);

    m_renamePadBtn = new ElaPushButton(m_toolbarCard);
    connect(m_renamePadBtn, &QPushButton::clicked, this, &NoteCalcPage::renameCurrentPad);
    toolbarFlow->addWidget(m_renamePadBtn);

    m_pinPadBtn = new ElaPushButton(m_toolbarCard);
    connect(m_pinPadBtn, &QPushButton::clicked, this, &NoteCalcPage::togglePinCurrentPad);
    toolbarFlow->addWidget(m_pinPadBtn);

    m_deletePadBtn = new ElaPushButton(m_toolbarCard);
    connect(m_deletePadBtn, &QPushButton::clicked, this, &NoteCalcPage::deleteCurrentPad);
    toolbarFlow->addWidget(m_deletePadBtn);

    m_templateBtn = new ElaPushButton(m_toolbarCard);
    m_templateMenu = new QMenu(this);
    connect(m_templateBtn, &QPushButton::clicked, this, [this] {
        m_templateMenu->exec(m_templateBtn->mapToGlobal(QPoint(0, m_templateBtn->height())));
    });
    toolbarFlow->addWidget(m_templateBtn);

    m_percentModeBtn = new ElaPushButton(m_toolbarCard);
    m_percentModeBtn->setObjectName(QStringLiteral("noteCalcPercentModeBtn"));
    connect(m_percentModeBtn, &QPushButton::clicked, this, [this] {
        m_state.options.percentMode = (m_state.options.percentMode == PercentMode::Business)
            ? PercentMode::Math
            : PercentMode::Business;
        retranslate();
        evaluateCurrentPad();
        scheduleSave();
    });
    toolbarFlow->addWidget(m_percentModeBtn);

    m_precisionCombo = new ElaComboBox(m_toolbarCard);
    m_precisionCombo->setObjectName(QStringLiteral("noteCalcPrecisionCombo"));
    m_precisionCombo->setMinimumWidth(96);
    for (int i = 0; i < 5; ++i) m_precisionCombo->addItem({});
    connect(m_precisionCombo, &QComboBox::currentIndexChanged, this, [this](int idx) {
        if (m_updatingUi) return;
        static constexpr int kPrecisions[] = {-1, 0, 2, 4, 6};
        if (idx >= 0 && idx < 5) {
            m_state.options.precision = kPrecisions[idx];
            evaluateCurrentPad();
            scheduleSave();
        }
    });
    toolbarFlow->addWidget(m_precisionCombo);

    m_thousandsBtn = new ElaPushButton(m_toolbarCard);
    m_thousandsBtn->setObjectName(QStringLiteral("noteCalcThousandsBtn"));
    connect(m_thousandsBtn, &QPushButton::clicked, this, [this] {
        m_state.options.thousandsSeparator = !m_state.options.thousandsSeparator;
        ui::styleSegmentedButton(m_thousandsBtn, m_state.options.thousandsSeparator);
        evaluateCurrentPad();
        scheduleSave();
    });
    toolbarFlow->addWidget(m_thousandsBtn);

    m_refreshRatesBtn = new ElaPushButton(m_toolbarCard);
    m_refreshRatesBtn->setObjectName(QStringLiteral("noteCalcRefreshRatesBtn"));
    connect(m_refreshRatesBtn, &QPushButton::clicked, this, &NoteCalcPage::refreshLiveRates);
    toolbarFlow->addWidget(m_refreshRatesBtn);

    m_exportBtn = new ElaPushButton(m_toolbarCard);
    m_exportMenu = new QMenu(this);
    m_exportMdCommentsAct = m_exportMenu->addAction({}, this, &NoteCalcPage::exportMarkdownComments);
    m_exportMdTableAct = m_exportMenu->addAction({}, this, &NoteCalcPage::exportMarkdownTable);
    m_exportPlainAct = m_exportMenu->addAction({}, this, &NoteCalcPage::exportPlainText);
    m_exportMenu->addSeparator();
    m_exportSaveFileAct = m_exportMenu->addAction({}, this, &NoteCalcPage::saveMarkdownFile);
    connect(m_exportBtn, &QPushButton::clicked, this, [this] {
        m_exportMenu->exec(m_exportBtn->mapToGlobal(QPoint(0, m_exportBtn->height())));
    });
    toolbarFlow->addWidget(m_exportBtn);

    root->addWidget(m_toolbarCard);

    // Main workspace (Sidebar + Split Editor)
    auto* workspaceRow = new QHBoxLayout();
    workspaceRow->setSpacing(12);

    m_sidebarCard = ui::makeCard(scrollPage.content);
    m_sidebarCard->setProperty("tbCard", true);
    m_sidebarCard->setFixedWidth(196);
    auto* sideLayout = new QVBoxLayout(m_sidebarCard);
    sideLayout->setContentsMargins(10, 10, 10, 10);
    sideLayout->setSpacing(8);

    m_sidebarTitle = ui::label({}, 10, ui::Tone::Secondary, m_sidebarCard);
    m_sidebarTitle->setWordWrap(true);
    sideLayout->addWidget(m_sidebarTitle);

    m_padList = new QListWidget(m_sidebarCard);
    m_padList->setObjectName(QStringLiteral("noteCalcPadList"));
    m_padList->setFrameShape(QFrame::NoFrame);
    m_padList->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_padList->setTextElideMode(Qt::ElideRight);
    m_padList->setMinimumHeight(280);
    connect(m_padList, &QListWidget::currentRowChanged, this, [this](int row) {
        if (m_updatingUi || row < 0) return;
        auto* item = m_padList->item(row);
        if (item) selectPadById(item->data(Qt::UserRole).toString());
    });
    sideLayout->addWidget(m_padList, 1);

    m_editor = new NoteCalcEditor(scrollPage.content);
    m_editor->setMinimumHeight(340);
    connect(m_editor, &NoteCalcEditor::textChanged, this, [this] {
        if (m_updatingUi) return;
        if (auto* pad = activePad()) {
            pad->content = m_editor->text();
            pad->updatedAtMs = QDateTime::currentMSecsSinceEpoch();
        }
        evaluateCurrentPad();
        scheduleSave();
    });
    connect(m_editor, &NoteCalcEditor::selectionLinesChanged, this, &NoteCalcPage::updateSummaryBar);
    connect(m_editor, &NoteCalcEditor::resultCopied, this, [this](int, const QString& copied) {
        showStatusFeedback(tr("Copied to clipboard: %1").arg(copied));
    });

    workspaceRow->addWidget(m_sidebarCard);
    workspaceRow->addWidget(m_editor, 1);
    root->addLayout(workspaceRow, 1);

    // Bottom Summary & Offline Rate Status Bar
    m_summaryCard = ui::makeCard(scrollPage.content);
    m_summaryCard->setProperty("tbCard", true);
    auto* summaryVBox = new QVBoxLayout(m_summaryCard);
    summaryVBox->setContentsMargins(12, 10, 12, 10);
    summaryVBox->setSpacing(6);

    auto* metricsHost = new QWidget(m_summaryCard);
    auto* metricsFlow = new ElaFlowLayout(metricsHost, 0, 8, 6);

    m_sumBtn = new ElaPushButton(metricsHost);
    m_sumBtn->setObjectName(QStringLiteral("noteCalcSumBtn"));
    connect(m_sumBtn, &QPushButton::clicked, this, [this] {
        if (m_activeSummary.numericCount <= 0) return;
        if (auto* cb = QGuiApplication::clipboard()) {
            cb->setText(m_activeSummary.formattedSum);
        }
        showStatusFeedback(tr("Copied sum: %1").arg(m_activeSummary.formattedSum));
    });
    metricsFlow->addWidget(m_sumBtn);

    m_avgBtn = new ElaPushButton(metricsHost);
    m_avgBtn->setObjectName(QStringLiteral("noteCalcAvgBtn"));
    connect(m_avgBtn, &QPushButton::clicked, this, [this] {
        if (m_activeSummary.numericCount <= 0) return;
        if (auto* cb = QGuiApplication::clipboard()) {
            cb->setText(m_activeSummary.formattedAvg);
        }
        showStatusFeedback(tr("Copied average: %1").arg(m_activeSummary.formattedAvg));
    });
    metricsFlow->addWidget(m_avgBtn);

    m_countLabel = ui::label({}, 10, ui::Tone::Secondary, metricsHost);
    m_countLabel->setWordWrap(true);
    m_countLabel->setAlignment(Qt::AlignVCenter | Qt::AlignLeft);
    m_countLabel->setMinimumHeight(34);
    metricsFlow->addWidget(m_countLabel);

    summaryVBox->addWidget(metricsHost);

    m_statusLabel = ui::label({}, 9, ui::Tone::Secondary, m_summaryCard);
    m_statusLabel->setWordWrap(true);
    summaryVBox->addWidget(m_statusLabel);

    root->addWidget(m_summaryCard);
}

void NoteCalcPage::applyTheme() {
    ui::styleCard(m_toolbarCard);
    ui::styleCard(m_sidebarCard);
    ui::styleCard(m_summaryCard);
    ui::primaryButton(m_newPadBtn);
    ui::styleSegmentedButton(m_thousandsBtn, m_state.options.thousandsSeparator);

    const auto p = ui::activePalette();
    const auto m = ui::activeMetrics();
    if (m_padList) {
        m_padList->setStyleSheet(QStringLiteral(
            "QListWidget#noteCalcPadList {"
            "  background-color: transparent;"
            "  color: %1;"
            "  outline: none;"
            "}"
            "QListWidget#noteCalcPadList::item {"
            "  padding: 6px 8px;"
            "  border-radius: %2px;"
            "}"
            "QListWidget#noteCalcPadList::item:selected {"
            "  background-color: %3;"
            "  color: %4;"
            "  font-weight: 600;"
            "}"
            "QListWidget#noteCalcPadList::item:hover:!selected {"
            "  background-color: %5;"
            "}")
            .arg(p.textPrimary.name())
            .arg(m.radiusSm)
            .arg(p.primaryTint.name(), p.primaryTintText.name(), p.wellBg.name()));
    }
    if (m_editor) {
        m_editor->applyTheme();
    }
}

void NoteCalcPage::resizeEvent(QResizeEvent* event) {
    ToolPage::resizeEvent(event);
    updateResponsiveLayout();
}

void NoteCalcPage::updateResponsiveLayout() {
    const bool wide = width() >= kWideSidebarThreshold;
    if (m_sidebarCard) m_sidebarCard->setVisible(wide);
    if (m_padCombo) m_padCombo->setVisible(!wide);
}

void NoteCalcPage::loadState() {
    const QString locale = m_settings ? m_settings->locale() : QStringLiteral("en");
    if (!m_storePath.isEmpty()) {
        bool recovered = false;
        m_state = NoteCalcStore::loadFromFile(m_storePath, locale, &recovered);
        if (recovered) {
            showStatusFeedback(tr("Previous notebook data was corrupted and restored to defaults."));
        }
    } else {
        m_state = NoteCalcStore::defaultState(locale);
    }

    if (!m_ratesCachePath.isEmpty()) {
        m_rateCache = NoteCalcRates::loadCacheFromFile(m_ratesCachePath);
        if (m_rateCache.isLive) {
            m_state.options.baseCurrencyUnitsPerUsd = m_rateCache.unitsPerUsd;
        }
    }

    m_updatingUi = true;
    int precIdx = 0;
    if (m_state.options.precision == 0) precIdx = 1;
    else if (m_state.options.precision == 2) precIdx = 2;
    else if (m_state.options.precision == 4) precIdx = 3;
    else if (m_state.options.precision == 6) precIdx = 4;
    m_precisionCombo->setCurrentIndex(precIdx);
    ui::styleSegmentedButton(m_thousandsBtn, m_state.options.thousandsSeparator);
    m_updatingUi = false;

    refreshPadSelectors();
    if (const auto* pad = activePad()) {
        m_updatingUi = true;
        m_editor->setText(pad->content);
        m_updatingUi = false;
    }
    evaluateCurrentPad();
}

void NoteCalcPage::scheduleSave() {
    if (m_storePath.isEmpty()) return;
    m_dirty = true;
    m_saveTimer->start();
}

void NoteCalcPage::flushSave() {
    if (!m_dirty || m_storePath.isEmpty()) return;
    m_saveTimer->stop();
    m_dirty = false;
    NoteCalcStore::saveToFile(m_storePath, m_state);
}

void NoteCalcPage::refreshPadSelectors() {
    // Keep pinned pads first while preserving relative order
    std::stable_sort(m_state.pads.begin(), m_state.pads.end(), [](const PadDocument& a, const PadDocument& b) {
        return a.pinned && !b.pinned;
    });

    m_updatingUi = true;
    m_padList->clear();
    m_padCombo->clear();

    int activeIdx = 0;
    for (int i = 0; i < m_state.pads.size(); ++i) {
        const auto& pad = m_state.pads.at(i);
        const QString display = pad.pinned ? (QStringLiteral("★ ") + pad.title) : pad.title;

        auto* item = new QListWidgetItem(display, m_padList);
        item->setData(Qt::UserRole, pad.id);
        m_padCombo->addItem(display, pad.id);

        if (pad.id == m_state.activePadId) {
            activeIdx = i;
        }
    }

    if (!m_state.pads.isEmpty()) {
        m_state.activePadId = m_state.pads.at(activeIdx).id;
        m_padList->setCurrentRow(activeIdx);
        m_padCombo->setCurrentIndex(activeIdx);
    }
    m_updatingUi = false;

    if (m_deletePadBtn) {
        m_deletePadBtn->setEnabled(m_state.pads.size() > 1);
    }
    if (m_pinPadBtn) {
        const bool isPinned = activePad() && activePad()->pinned;
        ui::setButtonText(m_pinPadBtn, isPinned ? tr("Unpin") : tr("Pin"));
    }
}

void NoteCalcPage::selectPadById(const QString& id) {
    if (id.isEmpty() || id == m_state.activePadId) return;
    m_state.activePadId = id;
    refreshPadSelectors();
    if (const auto* pad = activePad()) {
        m_updatingUi = true;
        m_editor->setText(pad->content);
        m_updatingUi = false;
    }
    evaluateCurrentPad();
    scheduleSave();
}

PadDocument* NoteCalcPage::activePad() {
    for (auto& pad : m_state.pads) {
        if (pad.id == m_state.activePadId) return &pad;
    }
    return m_state.pads.isEmpty() ? nullptr : &m_state.pads.first();
}

const PadDocument* NoteCalcPage::activePad() const {
    for (const auto& pad : m_state.pads) {
        if (pad.id == m_state.activePadId) return &pad;
    }
    return m_state.pads.isEmpty() ? nullptr : &m_state.pads.first();
}

void NoteCalcPage::evaluateCurrentPad() {
    const QString text = m_editor ? m_editor->text() : QString();
    m_lastResult = NoteCalcEngine::evaluateDocument(text, m_state.options);
    if (m_editor) {
        m_editor->setEvaluationResult(m_lastResult);
    }
    updateSummaryBar();
}

void NoteCalcPage::updateSummaryBar() {
    bool isSelection = false;
    int s = 0, e = -1;
    if (m_editor && m_editor->hasMultiLineSelection()) {
        m_editor->selectionLineRange(&s, &e);
        isSelection = true;
        m_activeSummary = NoteCalcEngine::computeSummary(
            m_lastResult.lines, m_state.options, m_lastResult.currencyUnitsPerUsd, s, e);
    } else {
        m_activeSummary = m_lastResult.summary;
    }

    const QString dash = QStringLiteral("—");
    const QString sumVal = m_activeSummary.numericCount > 0 ? m_activeSummary.formattedSum : dash;
    const QString avgVal = m_activeSummary.numericCount > 0 ? m_activeSummary.formattedAvg : dash;

    ui::setButtonText(m_sumBtn, isSelection ? tr("Selected Sum: %1").arg(sumVal) : tr("Sum: %1").arg(sumVal));
    ui::setButtonText(m_avgBtn, isSelection ? tr("Selected Avg: %1").arg(avgVal) : tr("Avg: %1").arg(avgVal));
    m_sumBtn->setEnabled(m_activeSummary.numericCount > 0);
    m_avgBtn->setEnabled(m_activeSummary.numericCount > 0);

    m_countLabel->setText(tr("%1 values").arg(m_activeSummary.numericCount));

    if (!m_transientStatus.isEmpty()) {
        m_statusLabel->setText(m_transientStatus);
    } else if (m_rateCache.isLive) {
        const QString stamp = m_rateCache.updatedAtIso.isEmpty()
            ? m_rateCache.source
            : m_rateCache.updatedAtIso.left(16).replace(QLatin1Char('T'), QLatin1Char(' '));
        m_statusLabel->setText(
            tr("Live rates (%1 currencies, %2) · Override inline with \"1 USD = 7.25 CNY\" · Click any result to copy")
                .arg(m_rateCache.unitsPerUsd.size())
                .arg(stamp));
    } else {
        m_statusLabel->setText(
            tr("Offline reference rates · Override inline with \"1 USD = 7.25 CNY\" · Click any result to copy"));
    }
}

void NoteCalcPage::showStatusFeedback(const QString& message) {
    m_transientStatus = message;
    m_statusLabel->setText(message);
    m_statusResetTimer->start();
}

void NoteCalcPage::createNewPad(const QString& title, const QString& content) {
    PadDocument pad;
    pad.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    pad.title = title.isEmpty() ? tr("Note %1").arg(m_state.pads.size() + 1) : title;
    pad.content = content;
    pad.updatedAtMs = QDateTime::currentMSecsSinceEpoch();
    m_state.pads.push_back(pad);
    m_state.activePadId = pad.id;
    refreshPadSelectors();

    m_updatingUi = true;
    m_editor->setText(pad.content);
    m_updatingUi = false;
    evaluateCurrentPad();
    scheduleSave();
}

void NoteCalcPage::renameCurrentPad() {
    auto* pad = activePad();
    if (!pad) return;
    bool ok = false;
    const QString name = QInputDialog::getText(
        this, tr("Rename Note"), tr("Note title:"), QLineEdit::Normal, pad->title, &ok).trimmed();
    if (!ok || name.isEmpty()) return;
    pad->title = name;
    pad->updatedAtMs = QDateTime::currentMSecsSinceEpoch();
    refreshPadSelectors();
    scheduleSave();
}

void NoteCalcPage::togglePinCurrentPad() {
    auto* pad = activePad();
    if (!pad) return;
    pad->pinned = !pad->pinned;
    pad->updatedAtMs = QDateTime::currentMSecsSinceEpoch();
    refreshPadSelectors();
    scheduleSave();
}

void NoteCalcPage::deleteCurrentPad() {
    if (m_state.pads.size() <= 1) return;
    const auto* pad = activePad();
    if (!pad) return;
    if (!pad->content.trimmed().isEmpty()) {
        const auto reply = QMessageBox::question(
            this,
            tr("Delete Note"),
            tr("Delete \"%1\"? This cannot be undone.").arg(pad->title),
            QMessageBox::Yes | QMessageBox::No,
            QMessageBox::No);
        if (reply != QMessageBox::Yes) return;
    }

    const QString targetId = pad->id;
    for (int i = 0; i < m_state.pads.size(); ++i) {
        if (m_state.pads.at(i).id == targetId) {
            m_state.pads.removeAt(i);
            break;
        }
    }
    m_state.activePadId = m_state.pads.first().id;
    refreshPadSelectors();
    if (const auto* next = activePad()) {
        m_updatingUi = true;
        m_editor->setText(next->content);
        m_updatingUi = false;
    }
    evaluateCurrentPad();
    scheduleSave();
}

void NoteCalcPage::insertTemplate(int index) {
    const QString locale = m_settings ? m_settings->locale() : QStringLiteral("en");
    const auto templates = NoteCalcStore::defaultTemplates(locale);
    if (index < 0 || index >= templates.size()) return;
    const auto& tpl = templates.at(index);

    auto* cur = activePad();
    if (cur && cur->content.trimmed().isEmpty()) {
        cur->title = tpl.title;
        cur->content = tpl.content;
        cur->updatedAtMs = QDateTime::currentMSecsSinceEpoch();
        refreshPadSelectors();
        m_updatingUi = true;
        m_editor->setText(cur->content);
        m_updatingUi = false;
        evaluateCurrentPad();
        scheduleSave();
    } else {
        createNewPad(tpl.title, tpl.content);
    }
}

void NoteCalcPage::exportMarkdownComments() {
    const QString md = NoteCalcStore::exportAsMarkdownComments(m_editor->text(), m_lastResult);
    if (auto* cb = QGuiApplication::clipboard()) cb->setText(md);
    showStatusFeedback(tr("Copied Markdown with inline results."));
}

void NoteCalcPage::exportMarkdownTable() {
    const QString md = NoteCalcStore::exportAsMarkdownTable(m_editor->text(), m_lastResult);
    if (auto* cb = QGuiApplication::clipboard()) cb->setText(md);
    showStatusFeedback(tr("Copied Markdown table."));
}

void NoteCalcPage::exportPlainText() {
    const QString txt = NoteCalcStore::exportAsPlainText(m_editor->text(), m_lastResult);
    if (auto* cb = QGuiApplication::clipboard()) cb->setText(txt);
    showStatusFeedback(tr("Copied plain text."));
}

void NoteCalcPage::saveMarkdownFile() {
    const QString defaultName = activePad() ? (activePad()->title + QStringLiteral(".md")) : QStringLiteral("note.md");
    const QString filePath = QFileDialog::getSaveFileName(
        this, tr("Export Markdown"), defaultName, tr("Markdown Files (*.md);;Text Files (*.txt)"));
    if (filePath.isEmpty()) return;

    const QString md = NoteCalcStore::exportAsMarkdownComments(m_editor->text(), m_lastResult);
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        showStatusFeedback(tr("Failed to save file: %1").arg(file.errorString()));
        return;
    }
    const QByteArray utf8 = md.toUtf8();
    if (file.write(utf8) != utf8.size() || !file.commit()) {
        file.cancelWriting();
        showStatusFeedback(tr("Failed to save file: %1").arg(file.errorString()));
        return;
    }
    showStatusFeedback(tr("Saved to %1").arg(QFileInfo(filePath).fileName()));
}

void NoteCalcPage::refreshLiveRates() {
    if (!m_rateFetcher || m_rateFetcher->isFetching()) return;
    if (m_refreshRatesBtn) {
        m_refreshRatesBtn->setEnabled(false);
        ui::setButtonText(m_refreshRatesBtn, tr("Refreshing..."));
    }
    showStatusFeedback(tr("Refreshing live exchange rates..."));
    m_rateFetcher->fetchLatest();
}

void NoteCalcPage::retranslate() {
    m_titleLabel->setText(tr("Note Calculator"));
    m_hintLabel->setText(
        tr("Write natural notes, variables, units, dates, and currencies on the left to see live results on the right."));
    m_sidebarTitle->setText(tr("Notebooks"));
    m_editor->setPlaceholderText(
        tr("Type expressions, variables (rent = 3500), units (5 km + 300 m -> mi), dates (today + 14 days), or notes..."));

    ui::setButtonText(m_newPadBtn, tr("New"));
    ui::setButtonText(m_renamePadBtn, tr("Rename"));
    const bool isPinned = activePad() && activePad()->pinned;
    ui::setButtonText(m_pinPadBtn, isPinned ? tr("Unpin") : tr("Pin"));
    ui::setButtonText(m_deletePadBtn, tr("Delete"));
    ui::setButtonText(m_templateBtn, tr("Templates"));
    ui::setButtonText(
        m_percentModeBtn,
        m_state.options.percentMode == PercentMode::Business ? tr("Percent: Business") : tr("Percent: Math"));
    m_percentModeBtn->setToolTip(
        m_state.options.percentMode == PercentMode::Business
            ? tr("Business mode: 100 + 20% = 120, 500 - 15% = 425")
            : tr("Math mode: 100 + 20% = 100.2, 500 - 15% = 499.85"));

    m_updatingUi = true;
    m_precisionCombo->setItemText(0, tr("Auto"));
    m_precisionCombo->setItemText(1, tr("0 dec"));
    m_precisionCombo->setItemText(2, tr("2 dec"));
    m_precisionCombo->setItemText(3, tr("4 dec"));
    m_precisionCombo->setItemText(4, tr("6 dec"));
    m_updatingUi = false;

    ui::setButtonText(m_thousandsBtn, QStringLiteral("1,000"));
    m_thousandsBtn->setToolTip(tr("Toggle thousands separator"));
    if (m_refreshRatesBtn) {
        ui::setButtonText(m_refreshRatesBtn,
                          (m_rateFetcher && m_rateFetcher->isFetching()) ? tr("Refreshing...") : tr("Refresh Rates"));
        m_refreshRatesBtn->setToolTip(tr("Fetch 160+ live exchange rates on demand (offline unless clicked)"));
    }
    ui::setButtonText(m_exportBtn, tr("Export"));

    m_exportMdCommentsAct->setText(tr("Copy Markdown (// => results)"));
    m_exportMdTableAct->setText(tr("Copy Markdown Table"));
    m_exportPlainAct->setText(tr("Copy Plain Text"));
    m_exportSaveFileAct->setText(tr("Save as Markdown File..."));

    m_templateMenu->clear();
    m_templateMenu->addAction(tr("Monthly Budget & Split"), this, [this] { insertTemplate(0); });
    m_templateMenu->addAction(tr("Project Quote (Tax & Discount)"), this, [this] { insertTemplate(1); });
    m_templateMenu->addAction(tr("Units, Data & Schedule"), this, [this] { insertTemplate(2); });
    m_templateMenu->addAction(tr("Quick Scratchpad"), this, [this] { insertTemplate(3); });
    m_templateMenu->addAction(tr("Functions & Table Sheet"), this, [this] { insertTemplate(4); });

    updateSummaryBar();
}

} // namespace notecalc
