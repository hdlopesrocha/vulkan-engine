# `src/core/theme/` API

| Class / method | Contract |
|---|---|
| `ImGuiTheme::loadFonts()` | Builds the classic and futuristic font families and merges Font Awesome into both; call once while the font atlas is editable. |
| `ImGuiTheme::apply(Settings::UiTheme)` | Applies the editor style and selects the font family in the current ImGui context. |
| `ImGuiTheme::headingFont()` | SemiBold heading face under Futuristic, classic body face under Classic; null before `loadFonts()`. |
