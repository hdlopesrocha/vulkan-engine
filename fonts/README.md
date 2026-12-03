# `fonts/`

Runtime font assets copied into `bin/fonts/` by the build. The folder holds a
single committed Font Awesome icon font used by the ImGui UI.

## Contents

| File / folder | Purpose |
|---|---|
| `fa-solid-900.ttf` | Font Awesome 6 Solid TTF; glyphs in `0xF000`-`0xF8FF` are merged into the default ImGui font. |

## Notes

- `VulkanApp` merges the font at 16 px with `ImFontConfig::MergeMode` and falls
  back to placeholder glyphs with a log message when the file is missing.
- `widgets/RadialMenuIcons.hpp` maps radial-menu icons to codepoints from this
  font.
- The Makefile copies `fonts/` next to the executable during a build.
