# Editor theme

The editor ships with two ImGui styles (`app/ImGuiTheme.*`):

- **Futuristic (default)** — minimal dark navy shell, cyan/teal accents, thin
  one-pixel borders, 1–2 px rounding, sharp scrollbars/tabs, compact spacing,
  and the narrow Rajdhani Medium UI font (SemiBold for headings). It is applied
  at boot before the first editor frame and is the style of every panel
  (Settings, Weather, Scene tabs, overlays).
- **Classic** — the stock ImGui dark style and stock ImGui font, captured once
  from `VulkanApp::initImGui()` so switching back is lossless.

## Switching

Open `Windows → Settings → Editor Appearance` and change **UI Theme**. The
same choice is available from `View → Editor Theme` for quick switching. The
style applies immediately to the current context; `Settings::uiTheme`
(default `Futuristic`) stores the choice, and `Settings → resetToDefaults()`
also restores the futuristic default. `MyApp` applies the stored theme in the
`Env` boot stage; `SettingsWidget` re-applies it on change.

## Fonts

`ImGuiTheme::loadFonts()` runs inside `VulkanApp::initImGui()` while the
font atlas is still editable. It registers the stock ImGui family and the
Rajdhani family, merges Font Awesome into both, and leaves the atlas upload to
the existing first-frame path. `ImGuiTheme::apply()` switches `io.FontDefault`:

- **Futuristic** — `Rajdhani-Medium.ttf` at 16 px; `Rajdhani-SemiBold.ttf` at
  19 px is exposed through `ImGuiTheme::headingFont()` for the boot title and
  emphasised text.
- **Classic** — the stock ImGui font at 13 px; `headingFont()` returns the same
  face.

The switch takes effect on the next ImGui frame. Panel content, icon
codepoints and the 3D viewport are untouched. Font files, sources and the
SIL OFL licence live in [`assets/fonts/`](../../assets/fonts/README.md).
