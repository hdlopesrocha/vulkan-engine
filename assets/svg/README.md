# `assets/svg/`

Sample SVG documents used by the SVG extrusion brush and the SVG loader. The
folder is committed and copied into `bin/assets/svg/` by the build so relative lookups
work from the app's working directory.

## Contents

| File / folder | Purpose |
|---|---|
| `test_logo.svg` | Sample 200x200 SVG exercising path polygons, cubic curves, even-odd circle holes, rect, polygon and an open stroke line. |

## Notes

- The SVG brush defaults in `types/BrushSdfTarget.hpp` and `types/BrushEntry.hpp`
  point at `assets/svg/test_logo.svg`; `scenes/TestObjectCatalog.hpp` also loads it.
- `SvgShape::loadFromFileResolved()` tries the path directly, then with `bin/`
  and `../` prefixes, so the staged copy is found when running from `bin/`.
- Editing this asset changes the brush test shapes; keep it valid XML/SVG.
