# Toolbox 桌面工具箱

[English](README.md) | **简体中文**

一款基于 Qt 6 / C++20 与 ElaWidgetTools 构建的 **Windows x64 便携桌面工具箱**，内置 **9 大分类、28 款实用工具**。本地优先、无需安装、不写注册表，解压约 26 MiB 独立压缩包即可直接运行（已内置 Qt 与 MSVC x64 运行库）。

> **立即下载**：前往 [GitHub Releases](https://github.com/vusiif/lolicon-toolbox/releases) 下载最新版 Windows x64 便携包，解压后双击 `Toolbox.exe` 即可使用。

---

## 内置工具一览（28 款工具 · 9 大分类）

### 文本与编码
| 工具名称 | 功能简介 |
|---|---|
| **乱码恢复** | 修复粘贴文本、单文件、多文件批量转码、文件名/目录名、**混血编码 ZIP 压缩包**、剪贴板快照及有损 GBK / UTF-8 乱码（纯离线 + 可选 AI 深度精修）。 |
| **Base64 编解码** | 本地 Base64 编码与解码，支持合法性校验与剪贴板快捷操作。 |
| **文本风格转换** | 经典火星文与多种风格转换/还原（内置 4,791 条单字 + 38 条词组规则、可复现随机种子、可选 AI 风格化与还原）。 |
| **大小写转换** | 在驼峰（`camelCase`）、下划线（`snake_case`）、短横线（`kebab-case`）、大驼峰与标题格式间互转。 |
| **引号与括号闭合检测器** | 检查文本或代码中的括号、引号及成对分隔符不匹配位置。 |
| **URL编解码与乱码复原** | URL 编解码、修复多重转义/编码错误，并拆解查看查询参数与 JSON 参数。 |

### 图片工具
| 工具名称 | 功能简介 |
|---|---|
| **字符画生成器** | 基于 Sarasa Fixed SC 字体标定，支持 ASCII/Unicode 字符画、简体中文剪影填字、纯离线动态规划词网拼图（`zh_wordlm.bin`）与双阶段 AI 可读字符画（支持可选识图提取主题），可导出文本或 PNG。 |
| **PDF 图片提取** | 预览并无损提取 PDF 中嵌入的原始图像（内置精简版 MuPDF）。 |
| **图种制作与解离** | 将 ZIP 压缩包隐藏至封面图末尾（图种合成），或检视与提取图种载荷。 |
| **幻影坦克制作与预览** | 合成双图幻影效果，在亮色与暗色背景下分别呈现不同画面。 |
| **光棱坦克制作与显示** | 将隐藏图像写入高频分量或还原已有的光棱坦克图片。 |
| **图片混淆与逆向** | 基于密钥或确定性算法对图像像素进行可逆置乱与还原。 |
| **简易抠图工具** | 按容差实时抠除纯色或指定色度背景并预览效果。 |
| **EXIF 隐私与元数据** | 查看相机 EXIF / ICC 元数据并彻底剥离隐私标签。 |

### 开发与逻辑工具
| 工具名称 | 功能简介 |
|---|---|
| **卡诺图求解器** | 通过交互式真值表与卡诺图化简布尔逻辑表达式。 |
| **文件树生成器** | 扫描指定目录并生成整洁的 ASCII 或 Markdown 目录树。 |
| **正则表达式助手** | 实时测试正则表达式、查看捕获分组并解释匹配结构。 |

### 数学与计算
| 工具名称 | 功能简介 |
|---|---|
| **分解质因数与素数判定** | 大整数素性判定与质因数分解。 |
| **四次以内方程求解器** | 求解一元二次、三次、四次方程的全部实根与复数根。 |
| **矩阵分析与计算器** | 计算行列式、逆矩阵、行最简形（RREF）、秩、线性方程组与特征值。 |

### 安全与校验
| 工具名称 | 功能简介 |
|---|---|
| **哈希计算与校验** | 计算并比对文本或文件的 MD5、SHA 系列哈希摘要。 |
| **安全保险箱与加密容器** | 基于 Windows CNG 在本地高强度加密与解密敏感笔记与文件。 |

### 实用工具 · 物理电子 · 音频语音 · 休闲趣味
| 分类 | 工具名称 | 功能简介 |
|---|---|---|
| **实用工具** | **时间与日期计算器** | 换算时间戳与时区，计算日期差与工作日天数。 |
| **实用工具** | **批量重命名与替换** | 预览改名规则、提前检测重名冲突并安全批量重命名文件。 |
| **实用工具** | **主题工作室** | 零代码创作自定义界面主题，支持品牌色算法配色、WCAG 2.1 对比度审查、实时窗口试穿与 `.tbtheme` 主题包导入导出分享。 |
| **物理与电子工程** | **并联与阻抗电路计算器** | 计算欧姆定律、RC/RL/RLC 阻抗、谐振频率与分压网络。 |
| **音频与语音** | **音色设计** | 在线定制语音音色，支持 WAV 校验、应用内播放/拖动进度与安全导出。 |
| **休闲与趣味** | **多面骰子模拟器** | 投掷多面骰子表达式（如 `2d20+5`）并记录历史结果。 |

---

## 核心特性亮点

- **可扩展 UI 主题平台与多壳层工作区**：内置 **5 套官方 UI 主题**（经典、`Obsidian Workbench` 极客工作台、`Warm Editorial Paper` 暖纸编辑室、`Braun Precision Instrument` 博朗精密仪器台、`Zenith Inset Canvas` 清透悬浮画布舱），支持 **4 种外壳骨架热切换**（经典 / 侧栏 / 图标轨道抽屉 / 悬浮圆角画布）、**4 种首页视图**（卡片 / 章节 / 编号矩阵 / 紧凑列表）、`Ctrl+K` 全局命令面板、可视化导航分类/工具显隐与排序（`navigation.json`）以及内置 **主题工作室** 一键打包分享 `.tbtheme`。详见 [主题创作指南](docs/Theme-Authoring-Guide.md)。
- **可搜索首页与现代界面**：首页支持关键字搜索、分类筛选、置顶收藏与最近使用；工具页按需懒加载；支持跟随系统或手动切换浅色/深色主题、窗口置顶，以及 **English / 简体中文 / 繁體中文** 实时无缝切换。
- **乱码恢复（6 大工作模式）**：覆盖粘贴文本（最大 1 MiB）、单个文本文件（最大 10 MiB）、批量目录转码、文件名/目录名修复（含同目录兄弟先验与外部解压损毁提示）、**混血编码 ZIP 压缩包安全直解**、剪贴板快照对比；内置混合多编码逐行/分段解码、反向有损 UTF-8 恢复（`Big5` / `Shift-JIS` / `EUC-KR`、Windows-1252 五未定义字节精确回补、GBK/GB18030 单字节残存坏洞回补）、有损 GBK 重建（字节兼容 NW 全局对齐）与可选厂商自适应 AI 精修。
- **字符画生成器**：内置 **Sarasa Fixed SC** 字体确保中英文严格等宽标定，提供普通/自定义字符集、中文剪影填字、纯离线词网拼图（3,500 高频字标定 + 共享 `zh_wordlm.bin` 动态规划求解）以及双阶段 AI 可读字符画（本地密度审计 + Pass 2 定点润色 + 显式点击才触发的 ≤512 px 缩略图主题识别）。详见 [使用与测试说明](docs/Character-Art-Testing.md)。
- **文本风格转换**：支持三档火星文强度、成对行装饰、可复现种子、4,791 单字与 38 词组规则（614 组多候选项）、本地保守/备选还原及可选 AI 风格化与还原（最大 16 KiB）。相关文档：[规格说明](docs/Text-Style-Converter.md)、[手工测试](docs/Text-Style-Testing.md)、[数据来源](docs/Style-Data-Sources.md)、[还原与 AI 测试](docs/Text-Style-Restoration-AI-Testing.md)。
- **音色设计**：在设置中独立配置语音 API 地址、密钥与模型（与文本 AI 分离），音频仅保留在内存中直至手动导出为新 WAV 文件，绝不覆盖已有文件。详见 [实现进度](docs/Voice-Designer-Implementation.md) 与 [手工验收步骤](docs/Voice-Designer-Testing.md)。

---

## 乱码恢复能力说明

打开 **文本与编码 → 乱码恢复**，粘贴原始乱码并点击 **分析**，即可在 5 个候选方案中切换对比并查看 **还原路径**。编辑输入会自动使旧结果失效，不会在输入时擅自触发分析；所有本地分析均完全离线，仅在主动点击 **AI 深度分析** 时才会调用外部接口。

在已测试的 Qt 6.12.0 套件下，支持 UTF-8、Latin-1、Windows-1252、GBK、GB18030、Big5、Shift-JIS、EUC-KR（文件模式额外支持 UTF-16LE/BE 与 UTF-32LE/BE，共 12 种编码），所有严格转换均校验精确字节往返可逆性。

- **单文件与批量转码**：自动识别 BOM；无 BOM 时综合字节结构与文本质量排序，并在单编码无法干净读取时启用**逐行混合解码**（对单行内 UTF-8 ↔ 传统东亚编码切换行使用 2 状态 `O(N)` Viterbi DP）。所有导出均写入新文件或源目录外的新目录，绝不覆盖源文件，并在导出前后二次校验 SHA-256。详见 [文件恢复测试](docs/File-Recovery-Testing.md)。
- **混血编码 ZIP 压缩包直解**：直接用 `zlib` 解析 Central Directory 原始字节（支持 `Bit 11` UTF-8 标志与 `0x7075` Unicode 路径扩展字段 CRC-32 校验、Store / Deflate 解压），仅按 `/` 切分路径以防破坏 Shift-JIS / Big5 的 `0x5C` 尾字节，逐段判定编码并结合同目录兄弟先验投票；解压全程防御 Zip Slip 路径穿越、压缩炸弹、加密/不支持条目、Windows 保留名与大小写重名冲突，忽略符号链接并执行 SHA-256 + CRC-32 双校验。
- **文件名与目录名修复**：自动保留最终扩展名，支持同目录兄弟先验投票、一键应用全部推荐 / 全部恢复原名 / 按目录应用编码，并自动提示疑似被外部解压器永久破坏的目录（引导改用「ZIP 压缩包」原包直解）。导出为全新目录副本，不改动原目录。详见 [文件名恢复测试](docs/Filename-Recovery-Testing.md)。
- **反向有损 UTF-8 局部恢复与坏洞回补**：针对 UTF-8 被误按 GBK / GB18030 / Big5 / Shift-JIS / EUC-KR / Windows-1252 读坏产生的 `U+FFFD` 坏洞，自动解码可读片段，并对 Windows-1252 五个未定义字节（`0x81, 0x8D, 0x8F, 0x90, 0x9D`）、Shift-JIS 未分配单字节（`0x80, 0xA0`）及 GBK/GB18030 单字节残存坏洞结合字节物理约束与内置 `zh_wordlm.bin` 词频树进行本地回补；无法恢复处如实保留 `U+FFFD` 并标注为非可逆。
- **剪贴板快照与 JSON 诊断报告**：按需抓取一次剪贴板（不后台监听），并列对比纯文本与 HTML 提取文本；粘贴文本、单文件、文件名与剪贴板四种模式支持导出本地 JSON（schema v1）诊断报告（不含正文、AI 回复与 API 密钥）。详见 [剪贴板测试](docs/Clipboard-Testing.md) 与 [诊断报告测试](docs/Diagnostic-Testing.md)。
- **可选 AI 辅助**：在 **设置 → AI API** 配置兼容 OpenAI Chat Completions 协议的 HTTPS 接口（仅本地回环地址允许 HTTP），Windows 下使用当前用户 [DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata) 加密存储密钥，绝不以明文落盘或写入日志。支持模型列表自动拉取、厂商自适应思考强度控制（关闭/低/中/高）、有损 GBK 整段语义对齐 + 可读上下文复审 + Pass 2 残差补修（全部修改须通过严格字节回放校验）。

---

## 从源码构建与打包

构建环境：Windows、Qt 6 MSVC 2022 64 位套件（含 Widgets 私有头文件与 Qt Multimedia，已在 Qt 6.12.0 验证）、MSVC Build Tools、CMake、Ninja、Python 3（仅用于构建期 JSON 校验）及 vcpkg（用于构建精简版 PDF-only MuPDF，配置由 `CMakePresets.json` 自动接入）。

在初始化 MSVC x64 环境的 PowerShell 7（`pwsh`）中执行：

```powershell
$env:CMAKE_TOOLCHAIN_FILE = Join-Path $env:VCPKG_ROOT 'scripts/buildsystems/vcpkg.cmake'
cmake --preset default
cmake --build cmake-build-debug
windeployqt cmake-build-debug/app/Toolbox.exe
ctest --test-dir cmake-build-debug --output-on-failure
```

一键编译 Release、运行全部 45 套自动化测试并生成 Windows x64 便携 ZIP 与 `.sha256`：

```powershell
./scripts/Package-Windows.ps1 -CMakePath cmake
```

---

## 项目结构

```text
app/             应用生命周期、28 款工具注册与 ElaWindow 多壳层集成
core/ai/         OpenAI 兼容 SSE 流式客户端、思考防死循环守卫与模型发现
core/navigation/ 导航分组/排序配置、JSON 持久化与校验
core/services/   AppSettings、Windows DPAPI 密钥加密与安全文件写入
core/theme/      声明式 UI 主题引擎、WCAG 色彩数学与 .tbtheme 安全包管理
core/text/       共享 ZhWordLm 词频前缀树与文本工具
core/tool/       工具描述符、注册表与页面生命周期
ui/              可搜索首页、懒加载容器、设置页与统一 Ela 布局组件
tools/           按分类组织的 27 款工具（encoding、text、image、speech、
                 security、dev、math、utility、physics、casual）
resources/       内置火星文字典（styles/）与中文词频模型（charlm/zh_wordlm.bin）
translations/    简体中文与繁体中文 Qt 翻译源文件（2,076 条全覆盖）
tests/           45 套单元、乱码语料库、性能基准与原生 Windows UI 回归测试
third_party/     内置 ElaWidgetTools、Sarasa Fixed SC 字体与 base64.hpp
```

---

## 开源许可与第三方致谢

Copyright (C) 2026 Toolbox contributors.

本项目采用 **GNU General Public License v3.0 or later**（SPDX：`GPL-3.0-or-later`）开源，不提供任何担保，完整条款见 [LICENSE](LICENSE)。

内置第三方组件保留各自许可协议：
- [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools)（MIT，静态链接并包含本地导航动画生命周期修复）
- **Sarasa Fixed SC** 等宽字体（SIL OFL 1.1）
- `resources/charlm/` 词频模型（衍生自 jieba，MIT）
- `resources/styles/` 火星文词典数据（MIT，详见目录内 `LICENSE.txt` 与 `DATA-NOTICES.txt`）
- `third_party/base64.hpp`
- **zlib**（zlib License）、**MuPDF**（AGPL-3.0，与 `GPL-3.0-or-later` 兼容）与 **Qt 6**（LGPL-3.0）
