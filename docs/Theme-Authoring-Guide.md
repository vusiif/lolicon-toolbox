# Toolbox UI Theme Authoring Guide (`.tbtheme` Schema v1)

Toolbox ships with **5 official built-in UI themes** powered by the exact same declarative engine available to community creators — each combining a distinct desktop shell skeleton, typography voice, button surface style, and Home dashboard layout:

| Theme ID | Display Name | Shell Layout | Default Home View | Typography / Buttons | Character |
|---|---|---|---|---|---|
| `classic` | Classic Default | `classic` | `cards` | `sans` / `fluent` | Original ElaWidgetTools Windows 11 Fluent baseline |
| `obsidian-workbench` | Precision Workbench | `workbench` | `workbench` | `mono` / `flat` | IDE-style filterable compact sidebar + 26px bottom status bar + dense telemetry launchpad |
| `editorial-paper` | Warm Craft & Paper | `top-nav` | `chapters` | `serif` / `flat` | Sidebar-free horizontal top navigation + centered ~1040px reading canvas + serif chapter headers |
| `braun-instrument` | Braun Precision Instrument | `rail-drawer` | `matrix` | `mono` / `industrial` | Swiss industrial 56px icon rail + 216px numbered drawer + sharp square matrix + Signal Orange |
| `zenith-inset` | Zenith Inset Canvas | `inset-canvas` | `bento` | `sans` / `pill` | Tinted 12px outer frame cradling a 14px rounded floating canvas + Bento Hero banner + 4 live accent dots |

---

## Quick Start with Built-in Theme Studio

1. Open **Utility & Tools → Theme Studio** (or click **Open Theme Studio** in **Settings → Appearance & Themes**).
2. Choose **Blank Starter** or clone any of the 5 official themes as a starting point.
3. In **Identity & Layout**, set a unique Theme ID (`[a-z0-9][a-z0-9_-]{0,47}`), localized names, `shell`, `home_layout`, `typography`, `button_style`, corner radii, and border width.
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
└── assets/             # Optional static .png / .webp images (total <= 4 MiB uncompressed)
```

### Security Sandbox Rules
- **Zero code execution**: No JavaScript, Lua, Python, DLLs, or external binaries.
- **Zero network access**: `override.qss` is statically scanned; `@import` and external `url(http://...)`, `url(https://...)`, `url(ftp://...)`, `url(file://...)`, or `url(//...)` references are rejected.
- **Zip Safety**: Zip Slip (`..` or absolute paths), symlinks, >64 entries, >2 MiB archive size, >4 MiB uncompressed total, CRC-32 mismatches, and non-whitelisted extensions are rejected on import.
- **Built-in protection**: Imported themes cannot collide with or overwrite the 5 official built-in IDs.

---

## `theme.json` Schema v1 Reference

### Supported `layout` Values
- `shell`: `"classic"` | `"workbench"` | `"top-nav"` | `"rail-drawer"` | `"inset-canvas"` (legacy `"sidebar"` remains accepted for backward compatibility)
- `home_layout`: `"cards"` | `"workbench"` | `"chapters"` | `"matrix"` | `"bento"` | `"list"`
- `sidebar_width`: integer in `[180, 320]`
- `density`: `"compact"` | `"comfortable"` | `"spacious"`

### Supported `metrics` Values
- `radius_sm`, `radius_md`, `radius_lg`: integers in `[0, 20]`
- `border_width`: integer in `[0, 3]`
- `shadow_style`: `"none"` | `"subtle"` | `"soft"` | `"elevated"`
- `typography` *(optional, defaults to `"sans"`)*: `"sans"` | `"serif"` | `"mono"`
- `button_style` *(optional, defaults to `"fluent"`)*: `"fluent"` | `"flat"` | `"industrial"` | `"pill"`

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
