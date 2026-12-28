# `shaders/ubo/`

Canonical std140 uniform-block structs. Each file mirrors one CPU struct in [`src/render/gpu/ubo/`](../../vulkan/ubo/) with the same names, fields and offsets; the shader-side block declarations live in `SceneBindings.glsl`, the renderer shader or, for the wind field, in the sampling include.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---------------|---------|
| `UniformObject.glsl` | Shared scene UBO (2256 B): view/projection matrices, camera and light, triplanar and normal-mapping settings, debug mode, tessellation distance/factor, brushes, raymarch screen epsilon, seasonal foliage tint, scene light arrays, the appended surface-mapping block (`mappingFlags` stats/seed/chart counts, combined-table grid/header offsets, mapping parameters), and the appended derived `moonLight` directional Moonlight record. |
| `SkyUniform.glsl` | Sky, volumetric-cloud, atmosphere, celestial, dynamic-snow, selectable-aurora (IFS compute texture or procedural patterns), atmospheric-SDF, ground-flying-dust, derived Moon appearance/illusion/refraction/halo/Moonlight, thunderstorm/surface-water, spatial-climate and Phase 9 atmosphere/fog/precipitation UBO (1280 B, set 0 binding 6): horizon/zenith/night colours, star and sun flare, cloud coverage/density/wind per tier, cloud tint, moon/orbit fields, lunar-map enable, snow temperature/height/slope fields, raymarch step counts, the aurora block (`auroraType` @484 selecting IFS/ridged-noise/plasma/plasma-vortex/vertical-volumetric, enabled/intensity/colours/coverage/height/speed/twist/iterations/glow/time/frame, the last selecting the layer of the 3-layer 256×256 IFS texture array), the atmospheric-SDF block (mode/layout/material/colour/scale/rotation/primitive params/extras — seed, positioning mode, FBM frequency/octaves — plus `atmSdfMotion` at offset 800 for the wind-driven positions/organic rotation toggles, surface mode (solid/water) and brush index, and `atmSdfMask`/`atmSdfMaskParams` at offsets 816/832 for the repetition mask mode/frequency/octaves/threshold/min-scale, packed from `AtmosphericSdfSettings`), the ground flying-dust block (`dustMode`/`dustShape`/`dustWarp`/`dustMaterial`/`dustColor`/`dustWind` at offsets 704..784, packed from `DustSettings`), the derived Moon block at offsets 848..960 (`moonApparentDirection`, `moonApparentMagnification`, `moonIllusionParams`, `moonAtmosphereParams`, `moonHaloParams`, `moonLightColor`, `moonPhaseParams`, `moonShadowParams`, `moonTransmittance`, plus the pre-existing physical `moonDirection` at 336 which remains authoritative for Moonlight/shadows), the thunderstorm/surface-water tail at offsets 976..1088, the spatial-climate tail at offsets 1104..1152, and the Phase 9 atmosphere tail (`atmosphereModel` @1168, `atmosphereLighting` @1184, `atmosphereQualityParams` @1200, `atmosphereFog` @1216, `atmosphereFogMap` @1232, `atmosphereFogMapRect` @1248, `precipitationParams` @1264). |
| `SdfParamsUBO.glsl` | Global raymarch/debug parameters (80 B): time, step limits, epsilon, render mode, debug flags, water depth, screen size, impostor distances and SDF LoD bounds. |
| `CaptureUBO.glsl` | Impostor capture camera block (112 B): view-projection, eye position, light direction and colour; used by `ImpostorCapture.frag`. |
| `WaterUBO.glsl` | Water composite/frame block (176 B): matrices, view position, brush alpha/mode, screen size, blur toggle and vegetation scale; used by `PostProcessRenderer.frag`. |
| `WindField.glsl` | std140 member mirroring `WindField.hpp` (320 B): three ambient parameter vectors, four Rankine tornadoes and counts; embedded in the binding-27 block by `includes/weather/WindField.glsl`. |
| `WindParamsUBO.glsl` | Vegetation/impostor wind block (80 B): strength, frequencies, gust, skew, stiffness, flutter, density LOD and camera position. |
| `WindParticlesUBO.glsl` | Wind-trail block (224 B): view/inverse view-projection, timing, trail duration/interval, colour, spawn range and camera. |
| `WindRaymarchUBO.glsl` | Wind isosurface block (112 B): inverse view-projection, target speed/max distance/steps/opacity, viewport and camera position. |
| `VolumetricSunlightUniform.glsl` | Volumetric sunlight block (272 B std140): previous view-projection/camera, sun direction/day factor/radiance, phase/medium/range/shadow/temporal/debug/scattering-colour vectors; mirrors `src/render/gpu/ubo/VolumetricSunlightUniform.hpp` and is bound at set 3 binding 5. |

## Notes

- The headers document every component letter and the byte offsets; they are verified against the C++ `static_assert`s. Keep both sides identical when adding a field.
- `UniformObject` and `SkyUniform` are declared with their bindings in [`../includes/SceneBindings.glsl`](../includes/SceneBindings.glsl); `WaterUBO` is declared by the post-process shader; the wind blocks are declared by their owning shaders or includes.
- `CaptureUBO`, `WaterUBO` and the wind blocks are dedicated to a single pass or family, so a shader depends only on the data it reads.
- `src/render/gpu/ubo/` also contains host-side settings/constant headers (`WindFieldSettings.hpp`, `WindFieldConstants.hpp`, `TornadoSettings.hpp`, `BrushSdfUBO.hpp`) that have no separate GLSL file.
