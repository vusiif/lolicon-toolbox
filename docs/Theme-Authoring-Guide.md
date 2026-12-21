# Toolbox UI Theme Authoring Guide (`.tbtheme` Schema v1)

Toolbox ships with **5 official built-in UI themes** powered by the exact same declarative engine available to community creators:

| Theme ID | Display Name | Shell Layout | Default Home View | Character |
|---|---|---|---|---|
| `classic` | Toolbox Classic | `classic` | `cards` | Original ElaWidgetTools Fluent appearance |
| `obsidian-workbench` | Obsidian Workbench | `sidebar` | `cards` | High-density developer workbench with cool charcoal surfaces and emerald accent |
| `editorial-paper` | Warm Editorial Paper | `sidebar` | `chapters` | Warm newsprint paper tones, chapter headings, and terracotta ink |
| `braun-instrument` | Braun Precision Instrument | `rail-drawer` | `matrix` | Swiss industrial 56px icon rail + collapsible drawer, numbered matrix, Signal Orange |
| `zenith-inset` | Zenith Inset Canvas | `inset-canvas` | `cards` | Tinted pine-slate outer shell cradling a rounded inset workspace + 4 live accent dots |

---

## Quick Start with Built-in Theme Studio

1. Open **Utility & Tools → Theme Studio** (or click **Open Theme Studio** in **Settings → Appearance & Themes**).
2. Choose **Blank Starter** or clone any of the 5 official themes as a starting point.
3. In **Identity & Layout**, set a unique Theme ID (`[a-z0-9][a-z0-9_-]{0,47}`), localized names, `shell`, `home_layout`, corner radii, and border width.
4. In **Colors & Accents**, either enter a single brand primary color + grey temperature (`Cool` / `Neutral` / `Warm`) to generate balanced Light & Dark palettes automatically, or fine-tune any of the 17 semantic color tokens and add live accent presets.
5. Check the live **WCAG 2.1 Contrast Audit** strip at the top; click **Fix Contrast** to automatically adjust foreground tokens to at least `4.5:1` (AA).
6. Click **Try on Window** to preview your theme live on the real application window (leaving Theme Studio automatically restores your saved theme if unsaved).
7. Click **Save & Activate** to install locally, or **Export .tbtheme** to share a single portable ZIP package with others.

---

## `.tbtheme` Package Format

A `.tbtheme` file is a standard ZIP archive (Store or Deflate) containing:

```text
my-theme.tbtheme
├── theme.json          # Required, Schema v1 manifest (<= 256 KiB)
├── override.qss        # Optional tokenized Qt stylesheet (<= 128 KiB)
└── assets/             # Optional static .png / .svg images (total <= 4 MiB uncompressed)
```

### Security Sandbox Rules
- **Zero code execution**: No JavaScript, Lua, Python, DLLs, or external binaries.
- **Zero network access**: `override.qss` is statically scanned; `@import` and external `url(http://...)`, `url(https://...)`, `url(ftp://...)`, `url(file://...)`, or `url(//...)` references are rejected.
- **Zip Safety**: Zip Slip (`..` or absolute paths), symlinks, >64 entries, >2 MiB archive size, >4 MiB uncompressed total, CRC-32 mismatches, and non-whitelisted extensions are rejected on import.
- **Built-in protection**: Imported themes cannot collide with or overwrite the 5 official built-in IDs.

---

## `theme.json` Schema v1 Reference

### Supported `layout` Values
- `shell`: `"classic"` | `"sidebar"` | `"rail-drawer"` | `"inset-canvas"`
- `home_layout`: `"cards"` | `"chapters"` | `"matrix"` | `"list"`
- `sidebar_width`: integer in `[180, 320]`
- `density`: `"compact"` | `"comfortable"` | `"spacious"`

### Semantic Palette Tokens (`palettes.light` and `palettes.dark`)
All 17 tokens are exposed to `override.qss` as `{{token_name}}`:
- Surfaces: `shell_bg`, `canvas_bg`, `surface_bg`, `well_bg`
- Borders: `border`, `border_strong`
- Typography: `text_primary`, `text_secondary`, `text_muted`
- Brand & Accent: `primary`, `primary_hover`, `primary_text`, `primary_tint`, `primary_tint_text`
- Semantic Status: `success`, `danger`, `warning`

Metrics tokens available in `override.qss`: `{{radius_sm}}`, `{{radius_md}}`, `{{radius_lg}}`, `{{border_width}}`.

### Example `override.qss`
```css
QFrame[card="true"] {
    border: {{border_width}}px solid {{border}};
    border-radius: {{radius_lg}}px;
}
```
