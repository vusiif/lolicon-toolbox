# Toolbox

A Qt 6 / C++20 desktop toolbox using ElaWidgetTools for its window, title bar,
navigation, theme and controls.

## Features

- One window with collapsible tool categories, lazy-loaded pages and a Settings footer
- Base64 lives under Text and Encoding; navigation configuration controls group/tool order and visibility
- Title bar: menu, app icon/title, theme, pin, minimize, maximize, close
- Light/dark theme follows the system by default; the title bar provides a manual override
- Automatically detects system UI language (English / simplified or traditional Chinese);
  Settings allows following the system or choosing an explicit language
- Persisted theme, language, window geometry, navigation state and last page
- Base64 encoding/decoding with validation, clear and clipboard actions
- Local Mojibake Repair with ranked candidates, reversible paths, background
  analysis, cancellation and a maximum input size of 1 MiB
- Local Text Style Converter: Classic Martian, three intensities, paired line
  decorations, reproducible numeric or case-insensitive ASCII alphanumeric seeds
  with a compact seed row. Convert uses the displayed seed; Random convert changes
  the seed and converts in one click; the dice only changes the seed.
  The attributed merged pack contains 4,791 character and 38 phrase rules
  (614 with alternatives), combining three reference dictionaries and the original
  curation. Data license status is mixed; see the source records and packaged notices.
  Unknown Unicode graphemes remain intact; only line endings are normalized.
  Input is limited to 256 KiB UTF-8 and output to 2 MiB; tasks run in the background
  with cancellation. Text and seeds are not persisted.
  Local restoration offers conservative and alternative dictionary candidates,
  optional paired-decoration removal, and an unchanged original comparison.
  Explicit AI styling/restoration uses the shared API settings, with separate
  result views, progress and cancellation. AI input is limited to 16 KiB;
  suggestions are contextual inferences rather than verified originals.

Text Style Converter documentation: [contract](docs/Text-Style-Converter.md),
[manual testing](docs/Text-Style-Testing.md), [data sources](docs/Style-Data-Sources.md).
[Restoration and AI testing](docs/Text-Style-Restoration-AI-Testing.md) includes
local ambiguity examples and real-service acceptance steps.
Core and hidden native UI regressions are automated; real clipboard acceptance
for the new page remains manual because SogouCloud held the clipboard during testing.

## Build

Character Art Generator is available under Image Tools. It converts local PNG/JPEG
images into calibrated Sarasa Fixed SC character art, with column count, palette, brightness,
contrast and inversion controls. Copy plain text, save UTF-8 TXT, or export a PNG
matching the bundled font preview. See [usage and tests](docs/Character-Art-Testing.md).
Custom character sets are also supported: Unicode grapheme segmentation, native
Sarasa Fixed SC shaping/density calibration and fixed-width padding for mixed ASCII/CJK TXT.
Silhouette text mode fills detected image foreground spans with Simplified Chinese and full-width
punctuation on a unified full-width Sarasa grid (`U+3000` blank background), with auto/manual
blank threshold, speck smoothing, repeat/truncate options, and on-demand glyph tile rendering.
Offline word mosaic mode calibrates 3,500 frequent Simplified Chinese glyphs against Sarasa Fixed SC
and runs a deterministic dynamic-programming word solver over the shared `zh_wordlm.bin` lexicon
with anti-repetition and fluency controls to match image shading offline without AI.
AI readable art mode reuses the shared text AI settings (without uploading image pixels during
drafting) to draft coherent Simplified Chinese prose/poetry along chunked foreground span density
profiles, with local Sarasa density auditing, optional Pass 2 targeted shading polish, monotonic
error guards, offline fallback to preserve strict grid alignment, and an explicit multimodal
"Recognize theme from image" button (uploading a compressed ≤512 px / ≤128 KiB JPEG thumbnail only
when clicked, with manual theme fallback for text-only models).

Voice Designer is available under Audio and Speech as an online tool:
describe a voice, enter preview text, generate/cancel and validate the returned WAV,
then play, pause, stop and seek it in the app or save it as a new WAV file
(existing files are never overwritten). It uses its own Voice API address, key and model in Settings, separate from the
text AI API; Fetch models picks the voice design model from the provider's list.
Audio stays in memory until you save it. Prompt
building and A/B comparison are planned next. See
[implementation progress](docs/Voice-Designer-Implementation.md) and
[manual acceptance steps](docs/Voice-Designer-Testing.md).

Requirements: Windows, a Qt 6 MSVC 2022 64-bit kit with Widgets private headers
and Qt Multimedia (tested with Qt 6.12.0), MSVC Build Tools, CMake, Ninja and
Python 3 (build-time JSON validation only). Initialize the MSVC x64 environment
before running CMake from PowerShell 7 (`pwsh`). The PDF Image Extractor uses a trimmed PDF-only MuPDF build via the repository's
`vcpkg.json` manifest and `cmake/vcpkg-overlays/libmupdf` overlay port (set
automatically by `CMakePresets.json`). Set `VCPKG_ROOT` to your vcpkg
installation and `CMAKE_TOOLCHAIN_FILE` before the first configure so CMake
builds/finds the trimmed package and deploys its runtime DLLs. An existing
MuPDF installation that exports `unofficial-libmupdf` can also be selected
through CMake's package search paths.
Secure Vault uses Windows CNG and is available on Windows.

The presets contain no machine paths. On the first configure of a build
directory, CMake picks the Qt kit in this order:

1. an explicit `-DCMAKE_PREFIX_PATH=...` / `-DQt6_DIR=...`, or the `Qt6_ROOT` /
   `CMAKE_PREFIX_PATH` environment variables;
2. the `QTDIR` environment variable (for example `C:\Qt\6.12.0\msvc2022_64`);
3. the newest `C:\Qt\6.*\msvc2022_64` that includes Qt Multimedia.

The configure log prints `Using Qt <version> from <path>`. The kit is cached in
the build directory; delete the directory to switch kits. A personal
`CMakeUserPresets.json` (ignored by git) can also inherit `default`/`release`
and set `CMAKE_PREFIX_PATH`.

```powershell
$env:CMAKE_TOOLCHAIN_FILE = Join-Path $env:VCPKG_ROOT 'scripts/buildsystems/vcpkg.cmake'
cmake --preset default
cmake --build cmake-build-debug
windeployqt cmake-build-debug/app/Toolbox.exe
ctest --test-dir cmake-build-debug --output-on-failure
```

For a Release build, use the `release` configure/build/test presets. To build,
test and create a fresh Windows x64 ZIP containing Qt and MSVC runtime files,
run the following in PowerShell 7 after initializing the MSVC x64 environment:

```powershell
./scripts/Package-Windows.ps1 -CMakePath cmake
```

The script reads the version from the CMake project and runs `windeployqt` from
the same Qt kit the Release build was configured with; `-QtBin` overrides it.
Each package contains `VERSION.txt` with the commit and Qt version. Pass
`-SkipArchive` to leave older builds in `dist/` instead of running the
GitHub archive step described below. `-LocalOnly` explicitly opts into pruning
verified local packages without uploading them.

The output lives in `dist/`, with a SHA256 checksum beside the ZIP. Extract the
archive and run `Toolbox.exe` in its folder. No Qt installation or separate
VC++ redistributable installer is needed on Windows 10/11: the matching MSVC
x64 C++ runtime DLLs are bundled beside `Toolbox.exe`. This is a portable
development package, not an installer.

Packaging keeps the newest three local builds. Older ZIPs and checksum files are
temporarily retained when that build's Toolbox executable is still running;
close it before the next retention run to permit cleanup. Otherwise they are
uploaded to the GitHub `dist-archive` prerelease; local directories/ZIPs/checksums
are removed only after remote size and SHA-256 verification. GitHub CLI authentication
is required; an upload failure preserves the affected local build. Inspect or run
retention separately in PowerShell 7:

```powershell
./scripts/Archive-Old-Dist.ps1 -PlanOnly
./scripts/Archive-Old-Dist.ps1
```

In CLion, open the project root and select the `default` or `release` CMake preset
with an MSVC x64 toolchain. Build/run the `Toolbox` target; the test targets
are also available. The preset's Qt path is local and can be overridden.

## Structure

```text
app/             Application lifetime and ElaWindow integration
core/tool/       Tool descriptors, registry and page lifecycle
core/navigation/ Group/item configuration, validation and ordering
core/services/   AppSettings: validated settings and translation installation
ui/              LazyToolPage, SettingsPage and small Ela palette helpers
tools/encoding/  Base64 page and unchanged Base64Codec
tools/text/style/ Text style page, strict rule loader and deterministic engine
resources/styles/ Built-in style data and scoped data license
translations/    Chinese translation sources
tests/           Codec tests and native Windows UI regression tests
third_party/     base64.hpp and vendored ElaWidgetTools
```

Ela owns navigation selection and the page stack. Toolbox does not maintain a
second stack or duplicate sidebar. Lazy wrappers create each tool page once;
language changes update existing controls. Settings changes update one store,
and the title bar uses the same ElaTheme instance as the pages. System changes
update automatic preferences without saving them as manual overrides.

Register a tool in `Application.cpp`, then add its stable ID to a navigation group.
`NavigationManager` keeps placement separate from the tool registry: groups and
items sort by `order` with stable IDs breaking ties. Hidden/unregistered tools and
empty groups are omitted. The window renders these sections using Ela expanders;
group titles refresh when the language changes. The current defaults live in code;
user-editable groups and JSON persistence are future work.

The UI tests use temporary settings files and hidden native windows. They verify
system defaults and overrides, button placement, the native topmost flag, theme synchronization, lazy loading,
page switching, three-language refresh, Base64 actions and restart restoration.
Rendered previews are saved as `cmake-build-debug/tests/rebuilt-*.png`.

## Third-party software

[ElaWidgetTools](https://github.com/Liniyous/ElaWidgetTools) is linked statically
from `third_party/ElaWidgetTools-main/ElaWidgetTools`; its example is not built.
MIT license, copyright (c) 2024 Liniyous; the original license is retained in
`third_party/ElaWidgetTools-main/LICENSE`.

Local Ela adaptation: the navigation view owns its style, and navigation animations
are parented to that style, preventing callbacks into a destroyed viewport when a
window closes during a group animation.
Group visibility and selected markers update immediately. Arrow/fade effects use
one cancellable 140ms animation each; mouse clicks bypass kinetic scrolling.
Child rows use a 32px indent and guide lines, while group titles are bold.

Ela uses Qt Widgets private APIs: deploy the same Qt version used for the build,
and rebuild Ela and Toolbox together after upgrading Qt.

The Base64 codec uses the vendored `third_party/base64.hpp` implementation.

## Mojibake Repair

Open **Text and Encoding → Mojibake Repair**, paste the original garbled text,
and choose **Analyze**. Click one of five candidate buttons (unused slots are disabled), inspect **Recovery process**
and copy the selected result. Editing the input invalidates old results; typing
does not automatically run analysis. Local analysis stays offline. Optional AI
assistance runs only when you explicitly click **AI deep analysis**.

The tested Qt 6.11.2 kit provides UTF-8, Latin-1, Windows-1252, GBK, GB18030,
Big5, Shift-JIS and EUC-KR via named QStringEncoder/QStringDecoder instances.
Strict conversions check exact byte/text round-trips. Other Qt kits may provide
fewer encodings; unavailable codecs are omitted at runtime.

Search is limited to two conversions, 100 unique candidates and a 12-state beam.
Scores are length-normalized quality indices from 0 to 100, with penalties for
conversion steps and incomplete recovery, plus a preference for UTF-8 decoding.
They are heuristics rather than calibrated probabilities. Plausible normal
text stays the preferred result; close candidates and lost information remain
uncertain. Mixed Western garbling and multi-line mixed-encoding text (e.g. normal lines
alongside lines corrupted with different encodings) can be repaired
independently per line/segment, with complete-text reversibility explicitly
marked unproven for such paths.
Damaged UTF-8-as-GBK/GB18030/Big5/Shift-JIS/EUC-KR/Windows-1252 paragraphs can
also yield partial or surviving-byte recovery: readable sections are decoded,
Windows-1252 undefined-byte holes (`0x81, 0x8D, 0x8F, 0x90, 0x9D`) and
single-byte holes with surviving UTF-8 neighbor bytes are reconstructed locally
using byte constraints and the bundled word model, unrecoverable regions remain
marked `�`, and the result is explicitly uncertain and not reversible. Search avoids paths
that introduce more anomalies or create fresh mojibake from CJK text.

### Single text files

Switch to **Text file** to load the original bytes (up to 10 MiB), compare up
to five candidates and save a repaired copy. File analysis additionally supports
UTF-16LE, UTF-16BE, UTF-32LE and UTF-32BE, giving twelve source/output encodings
on the tested Qt kit. BOM markers are recognized before decoding; without a BOM,
byte structure and text quality rank alternatives, and multi-line files mixing
encodings across lines (such as UTF-8 alongside GBK or Shift-JIS) are decoded
line by line when no single encoding reads the file cleanly. You can explicitly choose a
source encoding when automatic comparison is inconclusive. An encoding that
passes validation does not prove the original meaning.

Already-garbled text stored in a valid encoding can undergo the existing local
repair search after decoding. This extra search is skipped when a decoded
candidate exceeds 1 MiB in UTF-8; direct decoding remains available up to the
10 MiB file limit. Analysis runs in the background with cancellation. The preview
shows at most 32,768 UTF-16 code units, while export uses the complete candidate.
File contents are not sent to AI.

Choose the output encoding, BOM and newline convention before saving. Defaults
are UTF-8, the source BOM's presence and preserved newlines. Unrepresentable
output characters cause an error instead of substitution. Saving requires a new
destination: existing files, including the source, are never overwritten. The
source's SHA-256 is checked again before export; changed sources require another
analysis.

See [manual file-recovery checks](docs/File-Recovery-Testing.md) for reproducible
fixtures and acceptance steps.

### Batch text files

Switch to **Batch files** and choose (or drop) a source directory. The app scans
the tree locally, hashes every file, detects source encodings and mojibake repair
paths for text files (up to 10 MiB per text file; tree limits of 1,000 entries,
32 levels and 256 MiB total; links and junctions are not followed), and displays
a reviewable tree with per-file candidate selection and decoded previews.

Filter by extension or forced source encoding, choose which files to convert
(with quick actions for all text or repaired-only files), select output encoding,
newline convention and BOM policy (preserve source BOM, strip BOM, or write BOM),
and decide whether non-converted/binary files are copied verbatim or skipped.
Export writes to a new directory outside the source tree without overwriting any
existing file, re-verifies every source SHA-256 before and after export, and
stays completely offline.

### File and folder names

Switch to **File and folder names** and choose a source directory. The app scans
the complete tree, hashes file bytes and generates name candidates locally.
Original names remain selected until you choose a candidate, apply a manual
name, or use the bulk actions (**Apply all recommended**, **Restore all
originals**, or **Apply to folder** for a specific decoding). Sibling directory
prior voting helps disambiguate short names using confident entries in the same
folder, and diagnostic details warn when external extraction appears to have
irreversibly damaged bytes (recommending **ZIP archive** mode when the original
`.zip` is available). Generated file-name candidates preserve the final extension. The tree
shows original names, proposed names and errors; changing a folder name updates
its descendants' planned output paths. Five candidate buttons and inverse paths
help compare alternatives. Unicode names offer less evidence than original
encoding bytes; even reversible suggestions can have the wrong meaning.

Windows-forbidden characters, device names, trailing spaces/dots and sibling
conflicts (case-insensitive, including file/folder conflicts) block export.
Review the plan, then choose **Create directory copy** and specify a new path
outside the source tree. Every scanned entry is copied, including unchanged
names, hidden entries and empty directories; file contents are not converted.
The output must not exist. The source tree is verified before and after copying,
and each copied file is checked against its scanned hash. File timestamps,
permissions and other filesystem metadata are not preserved by this feature.

Scanning and copying run in the background with cancellation and progress.
This stage limits a tree to 1,000 entries, 32 levels and 256 MiB of file contents;
links, junctions and special files cause the scan to stop rather than skip entries
silently. No names or contents are uploaded. Cancellation or errors after output
creation leave a clearly reported partial copy; another attempt requires a new
destination. Original entries are never renamed or deleted.

See [manual name-recovery checks](docs/Filename-Recovery-Testing.md).

### Mixed-encoding ZIP archives

Switch to **ZIP archive** and choose (or drop) a `.zip` file. The app reads the
raw Central Directory bytes locally using `zlib` (supporting `Bit 11` UTF-8
flags, Info-ZIP `0x7075` Unicode Path extra fields with CRC-32 verification, and
Store/Deflate decompression), splits paths on `/` without breaking Shift-JIS or
Big5 `0x5C` trail bytes, and detects mixed encodings per path segment (UTF-8,
GBK, Shift-JIS, Big5, EUC-KR, Windows-1252, Latin-1) with sibling directory
prior voting. Review decoded paths in the tree, override individual segments or
folders if needed, and extract safely to a new directory (blocking Zip Slip
traversal, zip bombs, encrypted/unsupported entries, Windows reserved names and
case-insensitive conflicts, ignoring symlinks, and verifying SHA-256 and CRC-32).

### Clipboard sources

Switch to **Clipboard** and click **Read clipboard** to capture one snapshot.
The app does not monitor clipboard changes. It lists advertised MIME formats,
then compares plain text and text extracted from HTML side by side, including
anomaly and replacement-character counts. Plain text is selected when usable;
HTML is the fallback when no usable plain text is offered. Different strings
can reflect formatting differences as well as encoding damage: review them
before choosing a source.

HTML extraction runs in the background and preserves NBSP, line breaks and
Unicode text; external images, stylesheets and other resources are not loaded.
Non-text objects retain placeholders. RTF and unknown formats are listed but
their payloads are not retrieved or parsed. Each accepted text or HTML input is
limited to 1 MiB in UTF-8 (HTML markup counts toward the limit); previews show
at most 32,768 UTF-16 units. Clipboard providers may allocate/convert their data
before the app can reject an oversized offered representation.

**Use selected text** transfers the complete chosen text to the existing pasted
text page, invalidating previous results. It does not run analysis or call AI.
Run **Analyze** to compare five recovery candidates and inspect their paths;
AI still requires its own explicit action and sends only the current analysis
input and local candidates. Reading a snapshot does not replace pasted input.
Clearing it does not clear the system clipboard or your analysis input. The
text editor normalizes paragraph/newline separators; no original-byte claim is
made for clipboard sources. Even more readable HTML text is not proof of the
original meaning.

See [manual clipboard checks](docs/Clipboard-Testing.md).

### Diagnostic reports

All four sources share a diagnostic summary and **Export diagnostic report**
action. Reports distinguish original-byte evidence from Unicode text/names,
verified inverses from unverified/manual choices, blocked plans from usable
results, and possible loss from confirmed facts. Close candidate scores (within
five points), equivalent encoding aliases and differing clipboard representations
are ambiguity signals, not calibrated confidence estimates. A clipboard-source
report explicitly states that repair analysis has not run yet.

Export creates a new local JSON file using schema version 1. It records source
kind, assessment, metrics, evidence, candidate scores/paths and the selected
candidate. File reports include the source path and SHA-256; name-plan reports
include the source root, original/proposed names, parent indices, validation
errors and file hashes. They represent the analyzed snapshot, not a fresh scan
or proof that a later export succeeded. File bodies, pasted/clipboard text,
AI replies and API configuration are excluded. Report export does not run
analysis, call AI or overwrite an existing file.

Reports update after candidate/name/source selection. Editing text, clearing a
clipboard snapshot or starting a new analysis invalidates the old report.
See [manual diagnostic checks](docs/Diagnostic-Testing.md) for field meanings
and acceptance steps.

### Optional AI assistance

In **Settings → AI API**, enter your provider's HTTPS base URL (normally ending
in `/v1`), model identifier and API key, then save. The app uses the
[OpenAI-compatible Chat Completions protocol](https://developers.openai.com/api/reference/resources/chat/subresources/completions/methods/create),
appending `/chat/completions` unless already present. Saving settings sends no
request. HTTP is accepted only for loopback services; leave the key empty only
for services that do not require authentication. Redirects are not followed.

Enter the base URL and key, then click **Fetch models** to query the provider's
[model list](https://developers.openai.com/api/reference/resources/models/methods/list)
using `GET /models`. Choose an exact model ID from the editable list and save;
a provider/product name such as `MiMo` is not a model ID. Discovery sends only
authentication, never tool input, and does not require a model ID beforehand.
The current typed selection is preserved, and changing the address/key clears
the old catalog and cancels pending discovery. Services without a model-list
endpoint retain manual entry. Listed models may include non-chat models or models
outside your account's permissions; listing is not a guarantee of chat access.
MiMo also documents a [models endpoint](https://mimo.mi.com/docs/en-US/api/model/list-models).

Run local analysis first, then click **AI deep analysis**. The original text and
local candidates (including scores, paths and inverse verification) are sent to
the configured service. AI suggestions and explanations are displayed separately;
they never replace the five local candidates. Contextual completions are guesses,
not proven recovery of lost bytes. Invalid/empty JSON replies, authorization,
quota, connection and timeout failures are reported without displaying server
error bodies or API keys. Cancel is supported; editing text/settings discards
old suggestions and cancels in-flight requests.

After AI refinement of lossy GBK in pasted text or a text file, choose **Review
with readable context…** to run an optional second pass. Paste readable text from
before or after the damaged section, up to 1,000 characters per field. Starting
review sends the reference passages and damaged chunks to the configured model.
The model can propose alternatives for damaged spans. The app keeps changes only
if the reconstructed bytes still reproduce the damaged source. The quality of
the guesses depends on the model and the available context.

When a diagnostic run explicitly enables MiMo thinking for lossy GBK, each
thinking attempt is capped at 2,048 completion tokens. If streamed reasoning
loops, takes a minute without starting an answer, or reaches the output cap
without a usable reply, the same model retries once with thinking disabled.
Complete structured replies at the cap still go through byte verification.
`DiagnoseAiRefinement --thinking` also switches its remaining unsent chunks to
non-thinking mode after a fallback.

Windows API keys are encrypted with current-user
[DPAPI](https://learn.microsoft.com/en-us/windows/win32/api/dpapi/nf-dpapi-cryptprotectdata)
before storing them in settings. They are not saved in plaintext or written to
logs. This protects the stored configuration, not a compromised Windows account
or a provider to which you deliberately send the key. Non-Windows builds refuse
to persist nonempty keys rather than falling back to plaintext.

AI input is limited to 16 KiB, the complete request to 128 KiB, the response to
1 MiB, and the request duration to 90 seconds. A model must follow the requested
JSON structure. Replies are received as SSE streams with elapsed-time and
character-count progress; providers returning ordinary JSON remain supported.
Official MiMo endpoints receive `thinking.type=disabled` for this task, as
documented in [MiMo's thinking-mode guide](https://mimo.mi.com/docs/en-US/quick-start/usage-guide/other/deep-thinking).
Other providers do not receive this nonstandard parameter. A completed stream
is validated before showing a final suggestion; truncated output is rejected.
Real-provider behavior
must be verified with your configured service; automated tests use loopback only.

Regression coverage includes verified byte fixtures, Chinese/Japanese/Big5/Korean
cases, double mojibake, original preservation, invalid/lossy input, inverse paths,
size/performance bounds and asynchronous page lifecycle. `TestMojibake` results
are saved in the build's `tests/mojibake-results.txt`.

MSVC builds use a small compiler launcher to emit UTF-8 diagnostics and detect
the actual `/showIncludes` prefix. This avoids stale objects caused by localized
include output being parsed with the wrong codepage.

## License

Copyright (C) 2026 Toolbox contributors.

Toolbox is free software: you can redistribute it and/or modify it under the
terms of the GNU General Public License as published by the Free Software
Foundation, either version 3 of the License, or (at your option) any later
version (SPDX: `GPL-3.0-or-later`). It is distributed WITHOUT ANY WARRANTY;
see [LICENSE](LICENSE) for the full text.

Bundled third-party components keep their own licenses: ElaWidgetTools (MIT),
the Sarasa Fixed SC font (SIL OFL 1.1), the text style data in `resources/styles/`
(MIT, see its `LICENSE.txt` and `DATA-NOTICES.txt`) and Qt (LGPL-3.0).
