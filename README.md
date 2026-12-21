# Toolbox

**English** | [简体中文](README.zh-CN.md)

A portable **Windows x64** desktop utility suite (**28 tools across 9 categories**) built with Qt 6 / C++20 and ElaWidgetTools. Local-first, zero installer, ~26 MiB standalone ZIP with Qt and MSVC runtimes bundled.

> **Download**: Grab the latest portable ZIP from [GitHub Releases](https://github.com/vusiif/lolicon-toolbox/releases), extract, and run `Toolbox.exe`.

---

## Built-in Tools at a Glance (28 Tools · 9 Categories)

### Text and Encoding
| Tool | What it does |
|---|---|
| **Mojibake Repair** | Recover garbled text, single/batch text files, filenames, mixed-encoding ZIP archives, clipboard snapshots, and lossy GBK / UTF-8 damage (offline + optional AI). |
| **Base64** | Local Base64 encoding and decoding with validation and clipboard actions. |
| **Text Style Converter** | Classic Martian & stylized Chinese text converter/restorer (4,791 char + 38 phrase rules, reproducible seeds, optional AI). |
| **Case Converter** | Convert identifiers between `camelCase`, `snake_case`, `kebab-case`, `PascalCase`, and title styles. |
| **Delimiter & Bracket Checker** | Detect mismatched brackets, quotes, and paired delimiters across text or code. |
| **URL Repair & Codec** | Decode, repair garbled URLs, and inspect query strings and JSON parameters. |

### Image Tools
| Tool | What it does |
|---|---|
| **Character Art Generator** | Convert PNG/JPEG into Sarasa Fixed SC ASCII/Unicode art, Chinese silhouette text, offline DP word mosaic (`zh_wordlm.bin`), or AI readable art with optional vision theme detection. |
| **PDF Image Extractor** | Inspect and losslessly extract embedded images from PDF files (via trimmed MuPDF). |
| **Image Carrier** | Hide ZIP archives inside cover images (image-ZIP polyglot) or inspect/extract payloads. |
| **Phantom Tank** | Blend two images so light and dark backgrounds reveal different pictures. |
| **Prism Tank** | Embed hidden images in high-frequency bands or decode existing prism-tank images. |
| **Image Obfuscation** | Deterministically scramble and restore images with reversible pixel permutations. |
| **Image Cutout** | Remove solid or chroma backgrounds with live tolerance preview. |
| **EXIF Privacy Inspector** | Inspect camera EXIF/ICC metadata and strip privacy tags cleanly. |

### Developer & Logic
| Tool | What it does |
|---|---|
| **Karnaugh Map Solver** | Minimize Boolean logic expressions interactively with K-map truth tables. |
| **File Tree Generator** | Scan directories and generate clean ASCII or Markdown directory trees. |
| **Regex Assistant** | Test regular expressions, inspect capture groups, and explain pattern structure. |

### Mathematics & Computing
| Tool | What it does |
|---|---|
| **Prime Factorization** | Primality testing and large integer factorization. |
| **Polynomial Equation Solver** | Solve quadratic, cubic, and quartic equations with exact real and complex roots. |
| **Matrix Analysis & Solver** | Compute determinants, inverses, RREF, rank, linear systems, and eigenvalues. |

### Security & Checksum
| Tool | What it does |
|---|---|
| **Hash & Checksum** | Compute and verify MD5, SHA-family digests, and file checksums. |
| **Secure Vault** | Encrypt and decrypt sensitive notes and files locally using Windows CNG. |

### Utility, Physics, Audio & Casual
| Category | Tool | What it does |
|---|---|---|
| **Utility & Tools** | **Time & Date Calculator** | Convert timestamps and time zones; calculate date intervals and workdays. |
| **Utility & Tools** | **Batch Rename & Replace** | Preview batch rename rules, detect collisions, and rename files safely. |
| **Utility & Tools** | **Theme Studio** | Design custom UI themes with algorithmic color ramps, WCAG 2.1 contrast auditing, live window try-on, and shareable `.tbtheme` export. |
| **Physics & Electronics** | **Circuit & Impedance** | Calculate Ohm's law, RC/RL/RLC impedance, resonance frequency, and dividers. |
| **Audio & Speech** | **Voice Designer** | Online custom voice timbre design, WAV validation, playback/seek, and safe export. |
| **Casual & Utility** | **Dice Roller** | Roll polyhedral dice formulas (`2d20+5`, etc.) with roll history. |

---

## Highlights

- **Extensible UI Theme Platform & 5-Shell Multi-Skin Workspace**: Ships with **5 official built-in UI themes** (`Classic`, `Precision Workbench`, `Warm Craft & Paper`, `Braun Precision Instrument`, `Zenith Inset Canvas`), **5 live-switchable desktop shell skeletons** (`classic`, `workbench` IDE sidebar + bottom status bar, sidebar-free `top-nav`, `rail-drawer`, `inset-canvas`), **6 Home catalog views** (`cards`, `workbench`, `chapters`, `matrix`, `bento`, `list`), live typography & button skinning (`sans`/`serif`/`mono`, `fluent`/`flat`/`industrial`/`pill`), visual theme card picker in Settings, `Ctrl+K` Command Palette, persistent navigation visibility/order customization (`navigation.json`), and built-in **Theme Studio** for creating and sharing safe `.tbtheme` packages. See [Theme Authoring Guide](docs/Theme-Authoring-Guide.md).
- **Searchable Home & Modern Shell**: Keyword search, category filters, pinned favorites, recent tools, lazy-loaded pages, light/dark theme synced with Windows (manual override in title bar), pin-on-top, and live English / 简体中文 / 繁體中文 switching.
- **Mojibake Repair (6 Modes)**: Pasted text (up to 1 MiB), single text file (up to 10 MiB), batch directory conversion, filename/folder recovery with sibling directory priors, **mixed-encoding ZIP direct safe extraction**, and clipboard snapshot comparison—plus mixed-encoding line-by-line decoding, reverse lossy UTF-8 hole recovery (`Big5`, `Shift-JIS`, `EUC-KR`, CP1252 five-byte fill, GBK/GB18030 surviving-byte fill), lossy GBK reconstruction, and optional provider-adaptive AI refinement.
- **Character Art Generator**: Powered by bundled **Sarasa Fixed SC** for accurate CJK/ASCII fixed-width calibration, supporting custom Unicode grapheme palettes, Simplified Chinese silhouette text, offline dynamic-programming word mosaic (3,500 calibrated glyphs + shared `zh_wordlm.bin`), two-pass AI readable art with local Sarasa density auditing, and opt-in multimodal thumbnail theme recognition (≤512 px / ≤128 KiB JPEG only when clicked). See [usage and tests](docs/Character-Art-Testing.md).
- **Text Style Converter**: Classic Martian with three intensities, paired line decorations, reproducible seeds, 4,791 character and 38 phrase rules (614 with alternatives), local restoration, and optional AI styling/restoration (up to 16 KiB). Docs: [contract](docs/Text-Style-Converter.md), [manual testing](docs/Text-Style-Testing.md), [data sources](docs/Style-Data-Sources.md), [restoration & AI testing](docs/Text-Style-Restoration-AI-Testing.md).
- **Voice Designer**: Uses its own Voice API URL, key, and model in Settings (separate from text AI), keeping audio in memory until exported without overwriting existing files. Docs: [implementation progress](docs/Voice-Designer-Implementation.md), [manual testing](docs/Voice-Designer-Testing.md).

---

## Mojibake Repair Details

Open **Text and Encoding → Mojibake Repair**, paste the original garbled text, and choose **Analyze**. Click one of five candidate buttons (unused slots are disabled), inspect **Recovery process**, and copy the selected result. Editing the input invalidates old results; typing does not automatically run analysis. Local analysis stays offline. Optional AI assistance runs only when you explicitly click **AI deep analysis**.

The tested Qt 6.12.0 kit provides UTF-8, Latin-1, Windows-1252, GBK, GB18030, Big5, Shift-JIS, and EUC-KR via named `QStringEncoder`/`QStringDecoder` instances. Strict conversions check exact byte/text round-trips. Other Qt kits may provide fewer encodings; unavailable codecs are omitted at runtime.

Search is limited to two conversions, 100 unique candidates, and a 12-state beam. Scores are length-normalized quality indices from 0 to 100, with penalties for conversion steps and incomplete recovery, plus a preference for UTF-8 decoding. They are heuristics rather than calibrated probabilities. Plausible normal text stays the preferred result; close candidates and lost information remain uncertain. Mixed Western garbling and multi-line mixed-encoding text (e.g. normal lines alongside lines corrupted with different encodings) can be repaired independently per line/segment, with complete-text reversibility explicitly marked unproven for such paths.

Damaged UTF-8-as-GBK/GB18030/Big5/Shift-JIS/EUC-KR/Windows-1252 paragraphs can also yield partial or surviving-byte recovery: readable sections are decoded, Windows-1252 undefined-byte holes (`0x81, 0x8D, 0x8F, 0x90, 0x9D`), Shift-JIS unassigned single-byte holes (`0x80, 0xA0`), and GBK/GB18030 single-byte holes with surviving UTF-8 neighbor bytes are reconstructed locally using byte constraints and the bundled word model; unrecoverable regions remain marked `U+FFFD`, and the result is explicitly uncertain and not reversible. Search avoids paths that introduce more anomalies or create fresh mojibake from CJK text.

### Single text files
Switch to **Text file** to load original bytes (up to 10 MiB), compare up to five candidates, and save a repaired copy. File analysis additionally supports UTF-16LE, UTF-16BE, UTF-32LE, and UTF-32BE (12 encodings total). BOM markers are recognized before decoding; without a BOM, byte structure and text quality rank alternatives, and multi-line files mixing encodings across lines (such as UTF-8 alongside GBK or Shift-JIS) are decoded line by line (with 2-state Viterbi DP on mid-line transitions) when no single encoding reads the file cleanly. Already-garbled text stored in a valid encoding can undergo local repair search (up to 1 MiB UTF-8). Output never overwrites existing files, verifies source SHA-256 before export, and defaults to UTF-8 with preserved BOM/newlines. See [manual file-recovery checks](docs/File-Recovery-Testing.md).

### Batch text files
Switch to **Batch files** and choose (or drop) a source directory. Scans the tree locally (up to 10 MiB per text file; 1,000 entries, 32 levels, 256 MiB total; links/junctions are not followed), hashes every file, detects encodings and repair paths, and presents a reviewable tree with extension/source-encoding filters, per-file candidate selection, BOM/newline policy, and copy/skip options for binary files. Export writes to a new directory outside the source tree and re-verifies every source SHA-256 before and after export.

### File and folder names
Switch to **File and folder names** and choose a source directory. Generates name candidates locally while preserving final extensions, with two-pass sibling directory prior voting, bulk actions (**Apply all recommended**, **Restore all originals**, **Apply to folder**), and extractor-damage diagnostics (recommending **ZIP archive** mode when the original `.zip` is available). Blocks Windows-forbidden characters, reserved device names, trailing spaces/dots, and case-insensitive sibling conflicts; creates a verified directory copy without modifying originals. See [manual name-recovery checks](docs/Filename-Recovery-Testing.md).

### Mixed-encoding ZIP archives
Switch to **ZIP archive** and choose (or drop) a `.zip` file. Reads raw Central Directory bytes locally using `zlib` (supporting `Bit 11` UTF-8 flags, Info-ZIP `0x7075` Unicode Path extra fields with CRC-32 verification, and Store/Deflate decompression), splits paths on `/` without breaking Shift-JIS or Big5 `0x5C` trail bytes, and detects mixed encodings per path segment (UTF-8, GBK, Shift-JIS, Big5, EUC-KR, Windows-1252, Latin-1) with sibling directory prior voting. Review and override individual segments or folders, then extract safely to a new directory (blocking Zip Slip traversal, zip bombs, encrypted/unsupported entries, Windows reserved names, and case-insensitive conflicts, ignoring symlinks, and verifying SHA-256 and CRC-32).

### Clipboard sources
Switch to **Clipboard** and click **Read clipboard** to capture one snapshot (never monitors clipboard changes). Lists advertised MIME formats and compares plain text vs. HTML-extracted text side by side (up to 1 MiB UTF-8; external resources are never loaded). **Use selected text** transfers the chosen text to the pasted text tab without running analysis or calling AI. See [manual clipboard checks](docs/Clipboard-Testing.md).

### Diagnostic reports
Pasted text, single text file, file/folder names, and clipboard sources share a diagnostic summary and **Export diagnostic report** action (local JSON schema v1). Reports exclude file bodies, pasted/clipboard text, AI replies, and API keys. See [manual diagnostic checks](docs/Diagnostic-Testing.md).

### Optional AI assistance
In **Settings → AI API**, enter your provider's HTTPS base URL (typically ending in `/v1`), model ID (or click **Fetch models**), and API key. HTTP is allowed only for loopback services; redirects are not followed. Windows API keys are encrypted with current-user [DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata) and never logged or saved in plaintext.

Run local analysis first, then click **AI deep analysis** (or lossy GBK refinement / **Review with readable context…** / Pass 2 residual polish). AI suggestions are displayed separately and never replace local candidates; lossy GBK proposals are accepted only when reconstructed bytes still reproduce the damaged source. Official MiMo and OpenAI/DeepSeek-compatible providers receive provider-adaptive reasoning controls (Off / Low / Medium / High in the shared AI panel) using each endpoint's supported parameter (`thinking.type` or `reasoning_effort`). Non-JSON streaming output aborts early with structured JSON rescue and chunk fallback. Limits: 16 KiB input, 128 KiB request, 1 MiB response, 90 s timeout.

---

## Build from Source

Requirements: Windows, a Qt 6 MSVC 2022 64-bit kit with Widgets private headers and Qt Multimedia (tested with Qt 6.12.0), MSVC Build Tools, CMake, Ninja, and Python 3 (build-time JSON validation only). Initialize the MSVC x64 environment before running CMake from PowerShell 7 (`pwsh`). The PDF Image Extractor uses a trimmed PDF-only MuPDF build via `vcpkg.json` and `cmake/vcpkg-overlays/libmupdf` (configured automatically by `CMakePresets.json`). Set `VCPKG_ROOT` and `CMAKE_TOOLCHAIN_FILE` before first configure. Secure Vault uses Windows CNG.

On first configure, CMake picks the Qt kit in this order:
1. Explicit `-DCMAKE_PREFIX_PATH=...` / `-DQt6_DIR=...`, or `Qt6_ROOT` / `CMAKE_PREFIX_PATH` environment variables;
2. `QTDIR` environment variable (e.g. `C:\Qt\6.12.0\msvc2022_64`);
3. Newest `C:\Qt\6.*\msvc2022_64` that includes Qt Multimedia.

```powershell
$env:CMAKE_TOOLCHAIN_FILE = Join-Path $env:VCPKG_ROOT 'scripts/buildsystems/vcpkg.cmake'
cmake --preset default
cmake --build cmake-build-debug
windeployqt cmake-build-debug/app/Toolbox.exe
ctest --test-dir cmake-build-debug --output-on-failure
```

### Packaging a Portable Windows Release

```powershell
./scripts/Package-Windows.ps1 -CMakePath cmake
```

The script reads the version from `CMakeLists.txt`, runs Release build + CTest, deploys Qt and MSVC x64 CRT DLLs, writes `VERSION.txt`, and produces `dist/Toolbox-<version>-windows-x64-release-<stamp>.zip` alongside its `.sha256`. Pass `-SkipArchive` to keep older builds in `dist/` locally, or `-LocalOnly` to prune without uploading to the `dist-archive` prerelease (`./scripts/Archive-Old-Dist.ps1 -PlanOnly` to inspect retention).

---

## Project Structure

```text
app/             Application lifetime, tool registration and ElaWindow integration
core/ai/         OpenAI-compatible SSE client, reasoning guard and model discovery
core/navigation/ Group/item configuration, validation and ordering
core/services/   AppSettings, DPAPI key protection and safe file I/O helpers
core/text/       Shared ZhWordLm trie loader and text utilities
core/tool/       Tool descriptors, registry and page lifecycle
ui/              HomePage, LazyToolPage, SettingsPage and shared Ela layout helpers
tools/           27 tools grouped by category (encoding, text, image, speech,
                 security, dev, math, utility, physics, casual)
resources/       Built-in style dictionaries (styles/) and zh_wordlm.bin (charlm/)
translations/    Simplified and Traditional Chinese Qt translation sources
tests/           45 unit, corpus, benchmark and native Windows UI regression suites
third_party/     Vendored ElaWidgetTools, SarasaFixedSC font and base64.hpp
```

Ela owns navigation selection and the page stack; lazy wrappers instantiate each tool page on demand, and language/theme changes refresh existing controls live. MSVC builds use `cmake/Invoke-Msvc.cmd` to emit UTF-8 diagnostics and detect localized `/showIncludes` prefixes cleanly.

---

## Third-Party Software & License

Copyright (C) 2026 Toolbox contributors.

Toolbox is free software licensed under the **GNU General Public License v3.0 or later** (SPDX: `GPL-3.0-or-later`). Distributed WITHOUT ANY WARRANTY; see [LICENSE](LICENSE).

Bundled third-party components keep their own licenses:
- [ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) (MIT, linked statically from `third_party/ElaWidgetTools-main/ElaWidgetTools` with local navigation/animation lifetime fixes; uses Qt Widgets private APIs, so rebuild together when upgrading Qt)
- **Sarasa Fixed SC** font (SIL OFL 1.1)
- **jieba**-derived word frequency model in `resources/charlm/` (MIT)
- Text style data in `resources/styles/` (MIT, see `LICENSE.txt` and `DATA-NOTICES.txt`)
- `third_party/base64.hpp`
- **zlib** (zlib License), **MuPDF** (AGPL-3.0, compatible with `GPL-3.0-or-later`), and **Qt 6** (LGPL-3.0)
