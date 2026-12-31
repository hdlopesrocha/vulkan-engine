# `src/render/gpu/ubo/`

CPU mirrors of the engine's `std140` uniform blocks. The GPU block structs here have a GLSL twin with the same name, field order and offsets under `../../shaders/ubo/` (the brush block lives in `../../shaders/includes/brush/BrushSdf.glsl`); the widget-facing settings structs are packed into `WindField` by `VegetationRenderer`. GPU blocks are uploaded verbatim with `memcpy` into host-visible buffers, and their sizes/offsets are pinned by `static_assert`; reordering a field requires changing both sides in the same commit.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `UniformObject.hpp` | Canonical scene UBO (2288 B, set 0 binding 0): view/projection, camera, light, triplanar, tessellation, brush, displacement, debug flags, seasonal foliage tint, the scene-owned light array (`DirectionalLightUniform[4]`, `PointLightUniform[32]`, counts) the appended surface-mapping block (`mappingFlags` stats/seed/chart counts, combined-data grid/header offsets and `mappingParams`), the appended derived `DirectionalLightUniform moonLight` Moonlight record and the appended unified ray transport controls (`uvec4 rayTransport` @2256 flags/medium steps, `vec4 rayTransportParams` @2272 contribution epsilon). |
| `DirectionalLightUniform.hpp` | GPU directional-light record (48 B) and `kMaxDirectionalLights = 4`, embedded in `UniformObject`. |
| `PointLightUniform.hpp` | GPU point-light record (48 B) and `kMaxPointLights = 32`, embedded in `UniformObject`. |
| `SkyUniform.hpp` | Sky, volumetric cloud, atmosphere, celestial, dynamic snow, selectable aurora (`auroraType` @484: IFS compute texture or procedural patterns; 256×256 3-layer IFS array incl. per-frame texture layer `auroraFrame`), repeated atmospheric-SDF parameters (incl. positioning mode, FBM frequency/octaves and the `atmSdfMotion` wind-position/organic-rotation toggles plus surface mode/brush index and the repetition mask fields), procedural ground flying-dust parameters (`dustMode`/`dustShape`/`dustWarp`/`dustMaterial`/`dustColor`/`dustWind`), the derived Moon appearance/illusion/refraction/halo/Moonlight fields (`moonApparentDirection` @848 through `moonTransmittance` @960), the thunderstorm/surface-water tail (`lightningColorFlash` @976 .. `surfaceWaterWeather` @1088), the Phase 8 spatial-climate tail (`climateSnow` @1104, `climateAtmosphere` @1120, `climateSnowMelt` @1136, `climateSolar` @1152) and the Phase 9 atmosphere/fog/precipitation tail (`atmosphereModel` @1168, `atmosphereLighting` @1184, `atmosphereQualityParams` @1200, `atmosphereFog` @1216, `atmosphereFogMap` @1232, `atmosphereFogMapRect` @1248, `precipitationParams` @1264; 1280 B = 80 x `vec4`, set 0 binding 6); `SkySphere` packs it. |
| `WaterUBO.hpp` | Post-process composite block (176 B): view data, screen size, brush mode, water blur and vegetation-scale flags. |
| `BrushSdfUBO.hpp` | Per-frame brush SDF description (set 1 binding 0) shared by the brush preview and the solid PAINT/REMOVE test. |
| `CaptureUBO.hpp` | Impostor-capture camera block (112 B), uploaded into per-view dynamic-offset slots. |
| `SdfParamsUBO.hpp` | Global generic-SDF raymarch/debug parameters (80 B): render mode, steps, max distance and smoke sample tier. |
| `WindField.hpp` | Shared ambient + tornado wind field (320 B, set 0 binding 27) consumed by vegetation, fire, SDF and clouds. |
| `WindTornado.hpp` | One tornado wire record: 4 x `vec4` = 64 bytes, every component letter documented. |
| `WindFieldConstants.hpp` | Max tornado count, descriptor binding (27) and fBm octave cap mirrored into GLSL. |
| `WindFieldSettings.hpp` | Widget-facing tornado array and wind debug-mode selection. |
| `TornadoSettings.hpp` | Editable parameters for one tornado, packed into `WindTornado`. |
| `WindParamsUBO.hpp` | Vegetation/impostor sway parameters (80 B, set 1 binding 0 for blade/depth pipelines and set 2 binding 0 for the impostor pipeline). |
| `WindParticlesUBO.hpp` | Wind-trail particle parameters (224 B), read by both the simulation and the trail draw. |
| `WindRaymarchUBO.hpp` | Wind-isosurface overlay parameters (112 B): target speed, march distance, steps, opacity. |
| `MatrixSphereUniform.hpp` | Per-frame Matrix Digital Rain Sphere UBO (672 B std140, own set 0 binding 0): camera/time/viewport, analytic sphere radius/shell/emission/internal/rain/shadow params, six face view-projections; GLSL twin `shaders/ubo/MatrixSphereUniform.glsl`. |
| `MatrixLensFlareUniform.hpp` | Post-process Matrix lens-flare UBO (80 B std140, post set 0 binding 42): sphere center/radius, emission tint/intensity, threshold/halo/streak/ghost/chromatic/starburst/occlusion flags; GLSL twin `shaders/ubo/MatrixLensFlareUniform.glsl`. |
| `VolumetricSunlightUniform.hpp` | Per-frame volumetric-sunlight UBO (272 B std140, set 3 binding 5): previous view-projection/camera, sun direction/day factor and radiance, phase/medium/range/shadow/temporal/debug/scattering-colour parameter vectors; offsets pinned by `static_assert`, GLSL twin `shaders/ubo/VolumetricSunlightUniform.glsl`. |
| `ProceduralLighting.hpp` | Header-only CPU mirrors of the physical lighting helpers shared with GLSL: directional spot encoding (`directionEnabled.w = 1 + cos(outerHalfAngle)`, `params.yzw = fixture position`, fixed 35% softness), Schlick/dielectric Fresnel and energy-bounded roughness-aware `reflectionMix()` used by the validation suite and `LightingUpload`. |
| `LightingUpload.hpp/.cpp` | Packs a scene's `LightCollection` into `UniformObject` (enabled lights only, first enabled directional mirrored into the legacy single-sun fields), with optional extra unshadowed point light (tree emitter) appended when its radiance is non-zero and a slot is free, plus optional spot-light encoding and daylight/night scaling via the trailing `spotLightFactor` argument. |

## Notes

- `std140` rules apply: `vec3`/`vec4`/`mat4` align to 16 bytes, so scalars are placed explicitly and padded where needed.
- GLSL `bool` is not host-shareable; flags are `uint32_t` on the CPU and `uint`/`int` on the GPU.
- The canonical scene block is `UniformObject`; renderers that need a subset still bind the same full block.
