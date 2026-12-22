# `src/geometry/procedural/lab/` — Procedural Texture Lab data model

Vulkan-free, ImGui-free document and support code for the Procedural Texture
Lab built-in scene. See [`docs/specs/procedural_texture_lab.md`](../docs/specs/procedural_texture_lab.md)
for the architecture, shader/GPU contract, UI and validation workflow, and
[`API.md`](API.md) for exact signatures.

| File | Role |
|------|------|
| `LabShape.hpp`, `.cpp` | Viewer shape enum, names and shape count. |
| `LabMappingSpace.hpp`, `.cpp` | World/object mapping-space enum and names. |
| `LabNoiseAlgorithm.hpp`, `.cpp` | Distribution noise algorithm enum (Perlin fBm, Voronoi cells, periodic wave) and names. |
| `LabDistributionStyle.hpp`, `.cpp` | Transition style enum (smooth, organic, sharp, noise-driven) and names. |
| `LabPreviewMode.hpp`, `.cpp` | Lab preview mode enum (Final + all shader-evaluated debug previews) and names. |
| `LabDistributionSettings.hpp` | Spatial distribution/noise/background/max-active settings (defaults tuned for broad organic transitions: noise scale 0.018, domain warp 0.80, transition softness 0.55) plus `flowTimeSeconds` (0 = static; packed to `biome.z` and consumed by `procLabFlowOffset()` to animate detail/distribution coordinates in the shader without moving geometry). |
| `LabCompositionEntry.hpp` | One independent material instance: base id, coverage amount, scale/blend/seed controls, normalized left→right biome region `{start, end}` plus `regionIntensity`/`regionSoftness`, full `ProceduralTextureSettings` and its live editable `ProceduralSdfGraph` (`graphEdited`, `graphEnabled`). |
| `LabViewerSettings.hpp` | Shape, object scale/rotation, mapping scale and mapping space plus the shared Plane slab constants (`kLabPlaneHalfExtentXZ = 128`, half thickness 4, corner radius 2). |
| `LabStudioLight.hpp` | One studio lamp (directional or point). |
| `LabStudioSettings.hpp` | Key/fill/rim studio rig, ambient, background/zenith colours and shadow gate. |
| `ProceduralTextureLabState.hpp`, `.cpp` | Complete lab document with deterministic add/remove/duplicate/reset/select mutators and revision counter. |
| `LabCompositionMath.hpp`, `.cpp` | Coverage normalization, active-entry selection/cap, background coverage and sanitization. |
| `LabGpuPack.hpp`, `.cpp` | CPU document -> fixed `ProceduralLabGpuTable` packing via the existing procedural profile packer plus all 113 definition graphs and per-entry live graphs; untouched entry graphs map flat colour/PBR settings onto material slots 0–4. |
| `LabPreset.hpp`, `.cpp` | Versioned `PTLABP01` v3 preset serialization including per-entry SDF graphs/materials/flags and biome regions, user file save/load, eight built-in representative presets and deterministic randomizer. |

Related folders: [`src/geometry/procedural/`](../services/README.md) (procedural catalogue/settings/evaluator profile packing), [`src/app/controllers/ProceduralTextureLabGpu.hpp`](../app/README.md) (GPU table buffer owner), [`shaders/includes/procedural/ProceduralTextureLab.glsl`](../shaders/includes/procedural/README.md), [`src/geometry/procedural/gpu_types/ProceduralLabGpuTable.hpp`](../vulkan/ssbo/API.md), [`src/ui/widgets/ProceduralTextureLabWidget.hpp`](../widgets/README.md), [`src/world/scenes/document/SceneDocumentScene.hpp`](../scenes/README.md).
