#include "NoteCalcStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

namespace notecalc {

namespace {

PadDocument makePad(const QString& id, const QString& title, const QString& content, bool pinned = false) {
    PadDocument pad;
    pad.id = id;
    pad.title = title;
    pad.content = content;
    pad.pinned = pinned;
    pad.updatedAtMs = QDateTime::currentMSecsSinceEpoch();
    return pad;
}

QString escapeMdCell(QString s) {
    s.replace(QLatin1Char('|'), QStringLiteral("\\|"));
    return s;
}

} // namespace

QList<PadDocument> NoteCalcStore::defaultTemplates(const QString& locale) {
    const bool isZhTw = (locale == QLatin1String("zh_TW"));
    const bool isZhCn = (locale == QLatin1String("zh_CN"));

    if (isZhCn) {
        return {
            makePad(
                QStringLiteral("tpl_budget"),
                QStringLiteral("月度预算与分账"),
                QStringLiteral(
                    "# 月度预算与日常分账\n"
                    "月薪 = 18,500 元\n"
                    "房租 = 3,500 元\n"
                    "水电网 = 320 元\n"
                    "餐饮: 午饭 35 + 奶茶 18 + 晚饭 42\n"
                    "月餐饮 = prev * 30 元\n"
                    "\n"
                    "# 固定开销汇总\n"
                    "房租\n"
                    "水电网\n"
                    "月餐饮\n"
                    "合计\n"
                    "储蓄率: (月薪 - prev) as % of 月薪\n"),
                true),
            makePad(
                QStringLiteral("tpl_quote"),
                QStringLiteral("项目报价单（含税/折扣）"),
                QStringLiteral(
                    "# 项目报价单\n"
                    "1 USD = 7.25 CNY\n"
                    "设计开发 = 12,000 CNY\n"
                    "云服务年费 = $180 -> CNY\n"
                    "小计 = 设计开发 + 云服务年费\n"
                    "老客户折扣: 小计 - 10%\n"
                    "含税总价 (6%): prev + 6%\n"
                    "定金 (30%): 30% of prev\n")),
            makePad(
                QStringLiteral("tpl_units"),
                QStringLiteral("单位与工期换算"),
                QStringLiteral(
                    "# 单位、存储与工期\n"
                    "跑步距离: 5 km + 800 m -> mi\n"
                    "体温换算: 36.8 C -> F\n"
                    "镜像体积: 2 GiB + 512 MiB -> GB\n"
                    "巡航速度: 120 km/h -> m/s\n"
                    "\n"
                    "# 排期计算\n"
                    "上线日 = today + 3 weeks\n"
                    "净工作日: workdays(today, 上线日)\n")),
            makePad(
                QStringLiteral("tpl_scratch"),
                QStringLiteral("日常自由草稿"),
                QStringLiteral(
                    "# 自由草稿\n"
                    "// 任意输入算式、中文备注或单位，右侧实时出结果\n"
                    "100 + 20%\n"
                    "0.1 + 0.2\n"
                    "sqrt(144) + 2^10\n")),
            makePad(
                QStringLiteral("tpl_fn_table"),
                QStringLiteral("自定义函数与表格"),
                QStringLiteral(
                    "# 自定义函数\n"
                    "fn afterTax(x) = x * 0.87\n"
                    "fn split(total, n) = total / n\n"
                    "税后到手: afterTax(18,000 CNY)\n"
                    "四人AA: split(prev, 4)\n"
                    "\n"
                    "# Markdown 表格公式\n"
                    "| 采购项 | 数量 | 单价 | 小计 |\n"
                    "| :--- | ---: | ---: | ---: |\n"
                    "| 云主机 | 3 | 120 USD | = col2 * col3 |\n"
                    "| 对象存储 | 2 | 45 USD | = col2 * col3 |\n"
                    "| 合计 | | | = colsum |\n")),
        };
    }

    if (isZhTw) {
        return {
            makePad(
                QStringLiteral("tpl_budget"),
                QStringLiteral("月度預算與分帳"),
                QStringLiteral(
                    "# 月度預算與日常分帳\n"
                    "月薪 = 65,000 TWD\n"
                    "房租 = 18,000 TWD\n"
                    "水電網 = 1,800 TWD\n"
                    "餐飲: 午餐 140 + 飲料 65 + 晚餐 180\n"
                    "月餐飲 = prev * 30 TWD\n"
                    "\n"
                    "# 固定開銷彙總\n"
                    "房租\n"
                    "水電網\n"
                    "月餐飲\n"
                    "合計\n"
                    "儲蓄率: (月薪 - prev) as % of 月薪\n"),
                true),
            makePad(
                QStringLiteral("tpl_quote"),
                QStringLiteral("專案報價單（含稅/折扣）"),
                QStringLiteral(
                    "# 專案報價單\n"
                    "1 USD = 32.3 TWD\n"
                    "設計開發 = 80,000 TWD\n"
                    "雲端年費 = $180 -> TWD\n"
                    "小計 = 設計開發 + 雲端年費\n"
                    "老客戶折扣: 小計 - 10%\n"
                    "含稅總價 (5%): prev + 5%\n"
                    "訂金 (30%): 30% of prev\n")),
            makePad(
                QStringLiteral("tpl_units"),
                QStringLiteral("單位與工期換算"),
                QStringLiteral(
                    "# 單位、儲存與工期\n"
                    "跑步距離: 5 km + 800 m -> mi\n"
                    "體溫換算: 36.8 C -> F\n"
                    "映像體積: 2 GiB + 512 MiB -> GB\n"
                    "巡航速度: 120 km/h -> m/s\n"
                    "\n"
                    "# 排程計算\n"
                    "上線日 = today + 3 weeks\n"
                    "工作日數: workdays(today, 上線日)\n")),
            makePad(
                QStringLiteral("tpl_scratch"),
                QStringLiteral("日常自由草稿"),
                QStringLiteral(
                    "# 自由草稿\n"
                    "// 自由輸入算式、備註或單位，右側即時顯示結果\n"
                    "100 + 20%\n"
                    "0.1 + 0.2\n"
                    "sqrt(144) + 2^10\n")),
            makePad(
                QStringLiteral("tpl_fn_table"),
                QStringLiteral("自訂函式與表格"),
                QStringLiteral(
                    "# 自訂函式\n"
                    "fn afterTax(x) = x * 0.87\n"
                    "fn split(total, n) = total / n\n"
                    "稅後實領: afterTax(60,000 TWD)\n"
                    "四人分攤: split(prev, 4)\n"
                    "\n"
                    "# Markdown 表格公式\n"
                    "| 採購項 | 數量 | 單價 | 小計 |\n"
                    "| :--- | ---: | ---: | ---: |\n"
                    "| 雲端主機 | 3 | 120 USD | = col2 * col3 |\n"
                    "| 物件儲存 | 2 | 45 USD | = col2 * col3 |\n"
                    "| 合計 | | | = colsum |\n")),
        };
    }

    return {
        makePad(
            QStringLiteral("tpl_budget"),
            QStringLiteral("Monthly Budget & Split"),
            QStringLiteral(
                "# Monthly Budget\n"
                "salary = $5,200\n"
                "rent = $1,650\n"
                "utilities = $140\n"
                "daily_food: coffee 6 + lunch 14 + dinner 18\n"
                "monthly_food = prev * 30 USD\n"
                "\n"
                "# Fixed Expenses\n"
                "rent\n"
                "utilities\n"
                "monthly_food\n"
                "total\n"
                "savings_rate: (salary - prev) as % of salary\n"),
            true),
        makePad(
            QStringLiteral("tpl_quote"),
            QStringLiteral("Project Quote (Tax & Discount)"),
            QStringLiteral(
                "# Project Quote\n"
                "1 USD = 7.25 CNY\n"
                "engineering = $4,500\n"
                "cloud_hosting = 1,450 CNY -> USD\n"
                "subtotal = engineering + cloud_hosting\n"
                "after_discount: subtotal - 12%\n"
                "with_tax: prev + 8.5%\n"
                "deposit: 30% of prev\n")),
        makePad(
            QStringLiteral("tpl_units"),
            QStringLiteral("Units, Data & Schedule"),
            QStringLiteral(
                "# Units & Conversions\n"
                "run: 5 km + 800 m -> mi\n"
                "temp: 36.8 C to F\n"
                "bundle: 2 GiB + 512 MiB -> GB\n"
                "cruise: 120 km/h -> m/s\n"
                "\n"
                "# Schedule\n"
                "launch = today + 3 weeks\n"
                "business_days: workdays(today, launch)\n")),
        makePad(
            QStringLiteral("tpl_scratch"),
            QStringLiteral("Quick Scratchpad"),
            QStringLiteral(
                "# Scratchpad\n"
                "// Write natural notes, variables, units, or dates\n"
                "100 + 20%\n"
                "0.1 + 0.2\n"
                "sqrt(144) + 2^10\n")),
        makePad(
            QStringLiteral("tpl_fn_table"),
            QStringLiteral("Functions & Table Sheet"),
            QStringLiteral(
                "# Custom Functions\n"
                "fn afterTax(x) = x * 0.87\n"
                "fn split(total, n) = total / n\n"
                "take_home: afterTax($6,000)\n"
                "per_person: split(prev, 4)\n"
                "\n"
                "# Markdown Table Formulas\n"
                "| Item | Qty | Price | Subtotal |\n"
                "| :--- | ---: | ---: | ---: |\n"
                "| Cloud VM | 3 | 120 USD | = col2 * col3 |\n"
                "| Object Storage | 2 | 45 USD | = col2 * col3 |\n"
                "| Total | | | = colsum |\n")),
    };
}

NotebookState NoteCalcStore::defaultState(const QString& locale) {
    NotebookState state;
    state.schemaVersion = 1;
    state.pads = defaultTemplates(locale);
    if (!state.pads.isEmpty()) {
        state.activePadId = state.pads.first().id;
    }
    return state;
}

NotebookState NoteCalcStore::loadFromFile(const QString& filePath,
                                          const QString& locale,
                                          bool* recoveredFromError) {
    if (recoveredFromError) *recoveredFromError = false;
    QFile file(filePath);
    if (!file.exists()) {
        return defaultState(locale);
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (recoveredFromError) *recoveredFromError = true;
        return defaultState(locale);
    }

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (recoveredFromError) *recoveredFromError = true;
        return defaultState(locale);
    }

    const QJsonObject root = doc.object();
    NotebookState state;
    state.schemaVersion = root.value(QStringLiteral("schemaVersion")).toInt(1);
    state.activePadId = root.value(QStringLiteral("activePadId")).toString();

    const QString pm = root.value(QStringLiteral("percentMode")).toString(QStringLiteral("business"));
    state.options.percentMode = (pm == QLatin1String("math")) ? PercentMode::Math : PercentMode::Business;
    const int prec = root.value(QStringLiteral("precision")).toInt(-1);
    state.options.precision = (prec == 0 || prec == 2 || prec == 4 || prec == 6) ? prec : -1;
    state.options.thousandsSeparator = root.value(QStringLiteral("thousandsSeparator")).toBool(true);

    const QJsonArray padsArr = root.value(QStringLiteral("pads")).toArray();
    for (const QJsonValue& val : padsArr) {
        if (!val.isObject()) continue;
        const QJsonObject obj = val.toObject();
        PadDocument pad;
        pad.id = obj.value(QStringLiteral("id")).toString().trimmed();
        if (pad.id.isEmpty()) {
            pad.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        }
        pad.title = obj.value(QStringLiteral("title")).toString().trimmed();
        if (pad.title.isEmpty()) {
            pad.title = QStringLiteral("Untitled");
        }
        pad.content = obj.value(QStringLiteral("content")).toString();
        pad.pinned = obj.value(QStringLiteral("pinned")).toBool(false);
        pad.updatedAtMs = static_cast<qint64>(obj.value(QStringLiteral("updatedAtMs")).toDouble(0));
        state.pads.push_back(std::move(pad));
    }

    if (state.pads.isEmpty()) {
        if (recoveredFromError) *recoveredFromError = true;
        return defaultState(locale);
    }

    bool activeFound = false;
    for (const auto& p : state.pads) {
        if (p.id == state.activePadId) {
            activeFound = true;
            break;
        }
    }
    if (!activeFound) {
        state.activePadId = state.pads.first().id;
    }
    return state;
}

bool NoteCalcStore::saveToFile(const QString& filePath, const NotebookState& state, QString* error) {
    const QFileInfo fi(filePath);
    if (!fi.dir().exists() && !QDir().mkpath(fi.absolutePath())) {
        if (error) *error = QStringLiteral("Failed to create directory: %1").arg(fi.absolutePath());
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("schemaVersion"), 1);
    root.insert(QStringLiteral("activePadId"), state.activePadId);
    root.insert(QStringLiteral("percentMode"),
                state.options.percentMode == PercentMode::Math ? QStringLiteral("math") : QStringLiteral("business"));
    root.insert(QStringLiteral("precision"), state.options.precision);
    root.insert(QStringLiteral("thousandsSeparator"), state.options.thousandsSeparator);

    QJsonArray padsArr;
    for (const auto& pad : state.pads) {
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), pad.id);
        obj.insert(QStringLiteral("title"), pad.title);
        obj.insert(QStringLiteral("content"), pad.content);
        obj.insert(QStringLiteral("pinned"), pad.pinned);
        obj.insert(QStringLiteral("updatedAtMs"), static_cast<double>(pad.updatedAtMs));
        padsArr.append(obj);
    }
    root.insert(QStringLiteral("pads"), padsArr);

    QSaveFile saveFile(filePath);
    if (!saveFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) *error = saveFile.errorString();
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (saveFile.write(payload) != payload.size()) {
        saveFile.cancelWriting();
        if (error) *error = saveFile.errorString();
        return false;
    }
    if (!saveFile.commit()) {
        if (error) *error = saveFile.errorString();
        return false;
    }
    return true;
}

QString NoteCalcStore::exportAsMarkdownComments(const QString& content, const DocumentResult& result) {
    const QStringList lines = content.split(QLatin1Char('\n'));
    QStringList out;
    out.reserve(lines.size());
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (i < result.lines.size() && result.lines.at(i).hasResult) {
            out.push_back(QStringLiteral("%1  // => %2").arg(line, result.lines.at(i).formatted));
        } else {
            out.push_back(line);
        }
    }
    return out.join(QLatin1Char('\n'));
}

QString NoteCalcStore::exportAsMarkdownTable(const QString& content, const DocumentResult& result) {
    const QStringList lines = content.split(QLatin1Char('\n'));
    QStringList out;
    out.push_back(QStringLiteral("| Note / Expression | Result |"));
    out.push_back(QStringLiteral("| :--- | ---: |"));
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        const QString trimmed = line.trimmed();
        if (trimmed.isEmpty()) continue;
        QString res;
        if (i < result.lines.size() && result.lines.at(i).hasResult) {
            res = result.lines.at(i).formatted;
        }
        out.push_back(QStringLiteral("| %1 | %2 |").arg(escapeMdCell(trimmed), escapeMdCell(res)));
    }
    return out.join(QLatin1Char('\n'));
}

QString NoteCalcStore::exportAsPlainText(const QString& content, const DocumentResult& result) {
    const QStringList lines = content.split(QLatin1Char('\n'));
    QStringList out;
    out.reserve(lines.size());
    for (int i = 0; i < lines.size(); ++i) {
        QString line = lines.at(i);
        if (line.endsWith(QLatin1Char('\r'))) line.chop(1);
        if (i < result.lines.size() && result.lines.at(i).hasResult) {
            out.push_back(QStringLiteral("%1  =  %2").arg(line, result.lines.at(i).formatted));
        } else {
            out.push_back(line);
        }
    }
    return out.join(QLatin1Char('\n'));
}

} // namespace notecalc
