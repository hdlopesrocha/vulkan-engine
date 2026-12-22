# `assets/fonts/`

Runtime font assets copied into `bin/assets/fonts/` by the build. The folder
holds the two ImGui font families plus the Font Awesome icon font; the same
TTF/OTF files are valid inputs for the font-to-SDF text object, which can also
load any other font path available to the process.

## Contents

| File / folder | Purpose |
|---|---|
| `Rajdhani-Medium.ttf` | Rajdhani Medium body font used by the default futuristic editor theme. |
| `Rajdhani-SemiBold.ttf` | Rajdhani SemiBold heading font used for the boot title and emphasised section text. |
| `fa-solid-900.ttf` | Font Awesome 6 Solid TTF; glyphs in `0xF000`-`0xF8FF` are merged into every ImGui font family. |
| `RussoOne-Regular.ttf` | Russo One bold rounded display font used by `scripts/generate_branding_banner.py` for the smooth rounded 3D "developed by" / "hdlopesrocha" wordmark. |
| `OFL-Rajdhani.txt` | SIL Open Font License 1.1 for the Rajdhani files. |
| `OFL-RussoOne.txt` | SIL Open Font License 1.1 for `RussoOne-Regular.ttf`. |

## Notes

- `app::loadImGuiThemeFonts()` (called from `VulkanApp::initImGui()`) builds
  the classic stock-ImGui family and the Rajdhani family, merging the icon
  font into both at 16 px.
- The classic theme keeps the stock ImGui font; the futuristic theme switches
  `io.FontDefault` to Rajdhani Medium. `app::headingFont()` returns the
  SemiBold face (or the classic body font under the classic theme).
- `widgets/RadialMenuIcons.hpp` maps radial-menu icons to codepoints from the
  Font Awesome font.
- The Makefile copies `assets/fonts/` next to the executable during a build.
- `text::FontFace` (Font-to-SDF 3D text) loads TTF/OTF outlines through
  FreeType and shapes with HarfBuzz. The default text font is
  `assets/fonts/Rajdhani-Medium.ttf`; the text widget/agent may point at any
  other font file. See [`../../docs/specs/text-sdf.md`](../../docs/specs/text-sdf.md).

## Sources

- Rajdhani, Indian Type Foundry — SIL Open Font License 1.1
  (`OFL-Rajdhani.txt`, <https://fonts.google.com/specimen/Rajdhani>).
- Russo One, Jovanny Lemonad — SIL Open Font License 1.1
  (`OFL-RussoOne.txt`, <https://fonts.google.com/specimen/Russo+One>).
- Font Awesome 6 Free Solid — SIL Open Font License 1.1 / CC BY 4.0
  (<https://fontawesome.com/license/free>).
