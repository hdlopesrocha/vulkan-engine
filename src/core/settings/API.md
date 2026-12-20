# `src/core/settings/` API

Public header contracts for this module. Include the owning header directly.

| Header | Public types / contract |
|---|---|
| `FoliageCardLod.hpp` | `FoliageCardLod` |
| `FoliageLeafType.hpp` | `LeafType` |
| `FoliageSettings.hpp` | `FoliageSettings` |
| `Settings.hpp` | `Settings`, `GrassMode`, `UiTheme` |
| `SdfWallDestructionSettings.hpp` | `SdfWallDestructionSettings` (`enabled`, nested `Wall`, `Sphere`, `Fracture`, `Physics`, `Visual`; `clamp()`, `validate(error)`, `contentHash()`, `writeJson()`, `readJson(node,out,error)`, `substepSeconds()`, `fixedStepsForDuration(seconds)`). |
