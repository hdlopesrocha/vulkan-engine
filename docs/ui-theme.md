# Editor theme

The editor ships with two ImGui styles (`app/ImGuiTheme.*`):

- **Futuristic (default)** — minimal dark navy shell, cyan/teal accents, thin
  one-pixel borders, 1–2 px rounding, sharp scrollbars/tabs, compact spacing.
  It is applied at boot before the first editor frame and is the style of every
  panel (Settings, Weather, Scene tabs, overlays).
- **Classic** — the stock ImGui dark style, captured once from
  `VulkanApp::initImGui()` so switching back is lossless.

## Switching

Open `Windows → Settings → Editor Appearance` and change **UI Theme**. The
same choice is available from `View → Editor Theme` for quick switching. The
style applies immediately to the current context; `Settings::uiTheme`
(default `Futuristic`) stores the choice, and `Settings → resetToDefaults()`
also restores the futuristic default. `MyApp` applies the stored theme in the
`Env` boot stage; `SettingsWidget` re-applies it on change.

The theme only changes ImGui colours and layout variables. Fonts (the default
font plus the merged Font Awesome glyphs), panel content and the 3D viewport
are untouched.
