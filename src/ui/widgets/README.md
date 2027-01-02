# `src/ui/widgets/`

ImGui editor panels built on the standardized `Widget` base
(`title`, `WidgetCategory`, icon, visibility, `render()`). Every panel is
registered with `WidgetManager`, which sorts by category and builds the
categorized **Panels** menu (`Panels > <Category> > <Widget>`) in
`Widget::Widget` category order: Scene & Objects, World & Environment,
Rendering, Materials & Textures, Geometry & Procedural, Input & Controls,
Media, Diagnostics, Animation.

Tabbed panel windows were removed: Editor sections use the shared
submenu-style `ImGuiComponents::SelectionMenuField` selector, and the main
Environment menu exposes Weather sections directly as categorized submenus.
Labeled controls use `components/InputHelpers.hpp` (checkbox, slider, drag,
input text/number, combo, color, button/toggle, radio and selection menu
helpers with consistent labels, widths, IDs and tooltips).

**API reference:** [API.md](API.md)

## Panels by category

| Category | Panels |
|---|---|
| Scene & Objects | Camera View, Scene Layers, Test Object Selector, SDF Compression, Vehicle Lab (Scene, available only for the active `vehicle-lab` scene; sections Overview, Hierarchy, Component & Transform, Materials & Paint, Inspection Modes & Views, Interaction & Animation, Vehicle Library, Vehicle Creator and Component Library; all edits go through `VehicleLabController`), Architecture Lab, Religious Architecture Lab, Historical Gardens Lab, Historical Agriculture Lab (each auto-shown and available only for its matching lab scene) |
| World & Environment | Weather & Environment (with Environment menu sections), Open World Terrain (available only while the active scene type is `open-world`), Tree Foliage Settings, Tree Generator (procedural tree lab with `.vktree` import/export, `.vkmodel` model export and authored-write callback that notifies the app cache invalidation hook), Grass Settings, Water Droplets |
| Rendering | Renderer Settings (Grass mode selector `Bladed`/`None`/`SDF Repetition`, **SDF Vegetation** section with SDF Leaves, Patch Size, Grass Height, Coverage, Wind Response, Flowers, Small Plants, Leaf Density and Leaf Wind, plus render/SDF/raycast/mapping controls), Graphics Quality Presets, Render Target Viewer, Raymarch Quality, Impostor Atlas Viewer |
| Materials & Textures | Texture & Material Editor, Procedural Material Generator (Material Library / Recipes selector with category grouping and Apply Recipe, Continuous 3D Coordinates section, True SDF Displacement section with effective bound readout, disabled-surface-channel note, Displacement & Surface Diagnostics quick views), Procedural Texture Lab (default Plane test shape with left→right rock/sand/water biome bands; selected entry Biome Region drag/slider interval, Size/Center drag inputs, Intensity and Edge Softness sliders), Video Texture Manager, Texture Mixer Editor |
| Geometry & Procedural | Octree Inspector, Text SDF Editor, Brush Editor (per-entry Render Brush toggle plus Opacity), Composite Brush Editor |
| Input & Controls | Controller Bindings, Gamepad & Nunchuk |
| Media | Music Player & Analyzer |
| Diagnostics | GPU Profiling, Performance Stats, GPU Queue Timeline, Vulkan Memory & Resources |
| Animation | Animation Studio (project/sequences + project controls, Bullet Animation / Particle Physics / Wall Destruction / Real Brick Wall Destruction presets, SDF Wall Destruction and Real Brick Wall Destruction per-sequence control sections, per-sequence and batch MP4 render controls, recoverable/interrupted export panel with Resume Export / confirmed Restart Export, Scene Recipe editor, Action Log with filters/grouping/multi-select/edit/inspect/jump, playback clock/scrubbing/speed, Simulation Timeline fixed-step/seed editor, zoomable property timeline with extrapolation/constraints, keyframe/track/modifier editing, camera presets/path overlay, 2D overlay layer editor (add/remove/reorder image, video or text layers, per-animation opacity, Blend Mode combo (Normal/Screen/Multiply/... all `MaterialBlendMode` modes with Screen formula hint; added banner videos default Screen, image/text Normal), position/size, image path, WebM/MP4 video path/loop/start, chroma key, multiline text, font/size/line-height/color/shadow, reset branding defaults (single 480 px tall bottom-left transparent VP9-alpha WebM Screen-blended banner video), clear overlays), audio clips/waveforms, export settings, render progress/diagnostics) |

`AnimationStudioUiHost.hpp` defines the narrow interface between the Animation Studio panel and the app controller (keeping the UI layer independent of `src/app/`).

Subfolders: `weather/` (weather page widgets and components), `textures/`
(texture/material editor sections), `mixer/` (hierarchy mixer panel),
`botanical/` (`BotanicalLabPanel`, embedded as the **Botanical engine labs**
section inside the existing Tree Lab for species/layer presets, bark/wood,
leaf morphology + close-up preview, branch/root/reproduction previews, growth
playback, wind, ground cover, ecology/succession, LOD streaming diagnostics,
leaf optics/lighting, forest atmosphere and planetary/environment previews)
and `components/` (`InputHelpers.hpp`, `ColumnLayout.hpp`, `ColumnSection.hpp`,
`FilePicker`, `MaterialEditor`, `PaginatedTexturePicker`,
`SecondarySdfControls`, `WindowGuard`).


## Procedural Materials panel

`ProceduralMaterialsWidget` (Materials category, title **Procedural Materials**)
renders non-tabbed sections: Material Selector, GPU preview, Material Library
/ Recipes (category-grouped recipe combo from
`ProceduralMaterialRecipeCatalog`, shader-file readout, Apply Recipe to the
selected base profile with optional subtype retarget, calls
`generator->notifyEdited()`), Material Info, Continuous 3D Coordinates (world /
local space combo, coordinate frequency, local origin, local yaw), Colours,
3D SDF Components, True SDF Displacement (SDF enable, positive/negative gain,
overall strength, amplitude/SDF relief, detail scale, noise intensity, detail
scale count 1..4, blend influence, non-tabbed meter of raw amplitude, effective
max `|h|` and conservative `L' <= Ld + Lh`), Structure, Imperfections, Surface
(including appearance-channel and wetness notes), and Displacement & Surface
Diagnostics quick buttons for original/displaced/final-normal/magnitude/bounds/
residual/iterations/weights/Lipschitz/LOD debug modes. The shared
`ProceduralSettingsEditor` adds matching collapsible **Continuous 3D
Coordinates** and **True SDF Displacement** groups.

## Open World Terrain panel

`OpenWorldTerrainWidget` (World category, title **Open World Terrain**) edits a
local draft copy of the active Open World tab's `OpenWorldTerrainSettings`.
`MyApp::syncOpenWorldTerrainWidget()` derives availability from the actual
active scene type every frame and calls `Widget::setAvailable()`/`setSceneActive()`
so the panel is rendered and listed in `Panels > World & Environment` only in
Open World; it is hidden/unavailable in Main, Test, Dynamic Materials, SDF
Materials and every other scene. The panel exposes **Terrain Generation
Algorithm** (`Classic fBM` default / `Fibonacci Curves`), shows the existing
Classic fBM parameters when selected, and organized Fibonacci sections
(General, Curve Structure, Fibonacci Hierarchy, Branching, Ridge and Valley,
Performance, Terrain Adaptation) when selected. Edits stay local until
**Apply / Regenerate Terrain**; the button is disabled while loading/streaming
and while there are no pending changes. Applying snapshots the sanitized
settings on the main thread, stores them on the active Open World tab
(`SceneManager::setActiveOpenWorldTerrain`), keeps the current camera and
queues the existing deferred `requestGenerate` path; Reset to Defaults only
resets the draft. The widget is not a global settings panel and has no effect
on Dynamic Materials.

The Open World panel also includes a live **Atmosphere, Sky & Volumetric Weather
(Phase 9)** section (borrowed live blocks, disabled gracefully without an Open
World scene): atmospheric model (Artistic Gradient/Physical Scattering),
atmosphere quality (Low/Medium/High/Ultra), scattering density, Rayleigh/Mie/
Mie anisotropy, absorption, multiple scattering, sky exposure, sun attenuation,
ambient sky light, global/terrain fog density/height/range/wind response,
atmosphere enable, sun flare/azimuth/elevation/intensity, observer altitude,
time of day/weather preset/atmospheric visibility scale, low cloud coverage/
altitude/thickness/density plus cloud density scale/wind response/time scale/
shadow strength, shared wind speed/evolution and the Phase 9 atmosphere debug
view selector (AtmosphereScattering, CloudFinalDensity, CloudShadows,
AtmosphereFogDensity, AtmosphereExtinction, PrecipitationDensity). These live
controls are wired by `MyApp::syncOpenWorldTerrainWidget()` through
`OpenWorldTerrainWidget::setAtmosphereWeatherLive()`.

It also includes the **Ecosystems, Ecological Niches and Emergent Biomes
(Phase 10)** section when an applied Open World field is available: enable,
nine ecological presets, simulation years/regeneration/species diversity/
competition radius/intensity/forest density/canopy/disturbance/seasonal/
root-soil/grid-step controls, initial succession stage, disturbance type/fire
mortality mode, one-way root/soil feedback, seed, per-species toggles,
12-channel cached CPU diagnostic preview map (species suitability/biome
composition/species density/canopy/competition/root-soil/succession/
disturbance/forest floor/ground cover/seasonal response/species richness),
debug resolution/profile selection, world X/Z sample readout and applied
field summary. `MyApp::syncOpenWorldTerrainWidget()` publishes the active
builder's `ecosystemField()`; `setEcosystemField()` invalidates the cached
preview. These are CPU diagnostic channels, not new GPU debug views or
render passes.

The panel also opens with **World Genesis - Integrated Procedural World
Formation (Phase 11)** controls (enable, world seed, quality, resolution scale,
chunk size, stage A-I enable toggles, regeneration stage selection, Generate
World, Regenerate Selected Stages, Rebuild Invalidated Stages, Reset to
Original Generated Terrain, Restore Saved Configuration, Cancel Generation,
progress/manifest stage readout and 13-channel cached CPU debug preview:
geological regions, elevation, slope, climate, precipitation, watersheds,
rivers, erosion, soil, materials, biomes, species density and stage/chunk
boundaries). `MyApp::syncOpenWorldTerrainWidget()` supplies the applied
surface-formation field, manifest/progress and cancel callback. The channel
map is a CPU diagnostic preview, not a new GPU debug pass/texture.

The default-open **Performance Stats** panel also shows a compact SDF
compression summary for the active scene (ratio, original/compressed KiB,
templates/instances/symbols/reuse, CPU ms, max/RMS error and GPU cost estimate)
whenever analysis stats exist, with a pointer to the detailed SDF Compression
panel.

`Widget` also exposes an availability flag (`isAvailable()`/`setAvailable()`)
independent of user visibility; `WidgetManager` skips unavailable widgets in
rendering and in the Panels menu.

## SDF Compression panel

`SdfCompressionWidget` (Scene category) edits the active scene's
`SdfCompressionConfig` (enabled, all nine algorithms, quality preset,
error/displacement/normal/RMS thresholds, sampling density/depth, Fourier/
wavelet/low-rank/symbol/Lorenzo/BlockFloat/AdaptiveQuant parameters, optimizer
weights including memory-access weight, GPU runtime strategy, predecode
resolution, compact topology, Morton experiment, LOD/automatic/explicit/
hysteresis/debug view 0..12) and shows
the full `SdfCompressionStats` performance breakdown in-app: formatted original/
compressed bytes and ratio, source/surface/compressed node counts, templates,
instances, symbol count/reuse, max/RMS SDF error, surface displacement, normal
deviation, GPU cost estimate, payload bytes (templates/instances/coefficients/
residuals), region counts, total/phase timings (hashing, candidate search,
symbol, Fourier, wavelet, low-rank, optimization, serialization/deserialization)
and a per-layer results table from the last scene analysis.
"Analyze Active Scene Layers" runs `SdfCompressionEngine` over non-global layers,
updates the aggregate/per-layer stats and publishes the analyzed documents into
the active scene via `Scene::setCompressedLayerDocuments()` (keyed by
`Layer::Id`) so the host packs and uploads the live compressed GPU table; the
original octrees remain the exact fallback. Config edits call
`Scene::markSdfCompressionChanged()`, sanitizing the config and bumping
`sdfCompressionRevision()` so the renderer repacks/re-uploads the GPU table.
The **Algorithm Benchmark (All Nine Methods)** section runs the synthetic
benchmark in-app for a selectable octree depth (1–3) and displays a measured
table (compressed bytes, ratio, templates, instances, symbol reuse, max/RMS
error, displacement, GPU cost estimate, CPU ms) for Recursive, Symbol, Fourier,
Wavelet, LowRank and Hybrid.

| `HumanCharacterStudioWidget.hpp/.cpp` | Human Character Studio (including the appended **Skeletal Profile, Dentition & Brain** section for male/female/custom skeletal presets, centralized morphology measurements, dental/profile and per-tooth visibility controls, skeletal/dental/brain inspection modes and single-bone inspection) editor panel (WidgetCategory::World), non-tabbed Section selector with 26 dedicated sections: Character Overview; Visualization Modes (all 100 mode/layer toggles including skin inspection, muscular, connective and Task 13 adipose/dermis/epidermis/appendage/cross-section modes + granular region visibility); Body Editor (body type, height/trunk widths/depths, limb scales, asymmetry, posture); Surface & Morphology (blend scale/continuity, torso/shoulder/limb volume, joint definition, facial softness, hand/foot volume); Skeleton Editor (bone selector, dimensions/joint positions/axes/limits, pose orientation); Joint Editor (limits/stiffness/damping/local+world axes); Muscle Editor (global belly length, pennation scale, skin contour influence, tone and resting activation; per-muscle volume/shape/contraction/activation plus architecture, attachment-footprint, tendon/aponeurosis metadata); Tendon and Fascia Editor; Fat Distribution (global/regional/visceral/facial/deep/superficial/septa/asymmetry/presets); Skin Editor (inspection-mode combo with channel legend including Task 04 eumelanin/pheomelanin/blood/carotenoid diagnostics; dedicated dermatological pigmentation section with chromophore-model toggle, legacy scalar compatibility state/explicit conversion button, eumelanin/pheomelanin/oxyhaemoglobin/deoxyhaemoglobin/carotenoid sliders in [0,1], stored-legacy readout, derived linear-RGB/undertone/warmth/saturation readout and swatch; global original + procedural controls; per-region thickness/texture/material and chromophore multiplier sliders; effective chromophore/value readout and sample deformation wrinkle mask/depth preview; pure material edits commit through sidecar-only `commitSkinMaterialEdit()`, geometry-affecting edits through `commitAnatomyEdit()`); Face Editor (grouped facial workflow with a non-tabbed facial-group selector: Proportions & Symmetry incl. faceWidth/faceHeight/foreheadHeight/asymmetry; Eyes & Brows incl. eyeDepth/browProminence; Eyelids & Eyelashes; Nose incl. noseTipShape; Lips & Mouth; Cheeks, Jaw & Chin incl. chinWidth; Ears incl. earProjection; continuous Action Units with all 46 left/right-explicit action sliders and combined/asymmetric editing; and Presets & Reset with every dynamic expression preset, reset actions/expressions and reset facial proportions); Ear and Nose Editor; Hand Editor (palm/digits/thumb/nails with length, width, transverse/longitudinal curvature, plate thickness, free edge, roughness and lunula visibility/tendons/creases/gestures); Foot Editor (arch/heel/toes/nails with the same six nail anatomy controls); Pose and Expression Presets; Biomechanics & Movement (persisted biomechanics profile sliders/toggles, anatomy/skin+muscle/joint layer presets, full-body validation pose buttons, joint selector/slider, hand/foot presets, antagonist sliders with effective activation readouts, self-intersection analysis/issue/max-penetration/correction diagnostics and reset/clear buttons); Locomotion (persisted `CharacterMovementProfile` sliders + reset, enable/pause/reset/seek controls, ground preset/parameter combo, movement intent sliders/checkboxes/gesture combo/object-reach target, balance impulse + clear buttons, and runtime/gait/contact/COM/support/IK/penetration/activation diagnostics); Human Interaction (persisted `CharacterInteractionProfile` sliders + reset, runtime enable/pause/reset/seek, scene object target combo + role/id, action combo, grasp-family combo, per-hand/two-handed/contact/grasp/release/environmental flags, strength/mass scale, direct reach target, quick Reach/Grasp/Lift/Carry/Release/Transfer/Push/Pull/Lean/Sit/Stand/Kneel/Inspect buttons, live action/target/held/ownership/contact counts/phase/blends/reach errors/finger closure/thumb opposition/grip force/stability/load/penetration/manipulation/environmental/balance/fallback diagnostics); Social Interaction (multi-character runtime enable/pause/reset/seek, participant selector and spawn/remove, interaction type/arrangement/conversation/turn/interruption/distance/turn-duration/greeting-duration controls, attention target and participant/object targeting, gesture/greeting/expression/action triggers, start/stop conversation, behavioural variation sliders/seed/greeting style, optional top-down debug visualization of gaze rays/relationships/personal-space circles/contact constraints, and live social diagnostics); Voice & Speech (per-character voice profile editing, language/accent/pitch/rate/resonance/breathiness/roughness/intensity/expressiveness/pause/pronunciation dictionary, provider selection, dialogue input, expression/rate/pitch/volume controls, Generate & Play/Synthesize Now, interrupt/pause/resume/stop, phoneme/viseme/word readback and viseme timeline, articulation values, breathing/vocalization/conversation controls and opt-in microphone/speech-recognition controls); Anatomy Explorer (regions, landmarks); Validation Cameras (camera list + landmarks + joint axes); Digestive (18 mode buttons for complete/oral/tongue/teeth/salivary/pharynx-oesophagus/stomach/small/large intestine/liver/biliary/pancreas/peritoneum/tract-only/accessory/internal-lumens/process/cross-section, process enable/speed/phase/stage/LOD/distension controls and isolated structure combo over 171 digestive structures); Character Diagnostics (single combined-field body, word/BVH counts, candidate/query timings, deformer rebuild counts/layer counts, biomechanics timing, partial/unitary rebuilds, intersection statistics and locomotion mode/speed/balance/contact/IK readouts and interaction action/held/contact/grasp/load/penetration/balance/fallback readouts). Controls mutate the controller's actual anatomy/pose and trigger incremental rebuilds. |

Phase 12 **Geological Time Machine - Deep-Time Evolution** section:
enable; preset (8 real histories); seed; start/end age; simulation resolution;
checkpoint interval/max; simulation speed; fallback temperature; event
add/remove/select + per-type editor with enabled/intensity/start/duration/
spatial influence; timeline preview play/pause/reset, age scrub, snapshot
selector, checkpoint marker create/restore, location sample/column/layer/
event history; cross-section line controls/render; 22-channel cached CPU
debug map (including RiverIncision, SoilDepth and Drainage).
All previews use actual `GeologicalEvolutionResult` states; no new GPU
pass/texture. `OpenWorldTerrainWidget::setGeologicalEvolution()` accepts the
active result and `setGeologicalHistoryDiagnostics()` accepts the Task 29
runtime timeline diagnostics. Setting `VULKAN_GEOLOGY_VALIDATION_VIEW` (with
optional `VULKAN_GEOLOGY_SNAPSHOT_INDEX`, `VULKAN_GEOLOGY_DEBUG_CHANNEL`,
`VULKAN_GEOLOGY_DEBUG_RES`) opens the compact validation overlay used by the
Memory/Geology runtime closure captures. The **Performance Stats** widget
renders the Task 27 memory budget snapshot/octree rows and is auto-shown when
`VULKAN_MEMORY_WIDGET` is set.


Phase 13 **Dynamic Hydrological Landscapes and River Evolution** section
(additive to the Open World panel): enable/preset/simulation period/time step/
max steps/resolution/channel spacing; migration/bank erosion/cutoff/curvature;
erosion/rock resistance/uplift/waterfall threshold+retreat/existing erosion
solver; sediment transport/deposition/grain sorting; flood frequency/
deposition/natural levees/soil; lake evolution/sediment filling; wetland/
groundwater/seasonal flooding/water table; delta development/coastal
redistribution; applied summary, sample readout (channel/flood/groundwater/
wetland/lake/delta/alluvium/provenance/grain), compact history readout and a
12-channel cached CPU debug map. Driven by
`OpenWorldTerrainWidget::setHydrologicalEvolution()`; no new GPU preview/texture.

Phase 14 **Persistent Living Worlds and Long-Term Ecological Evolution**
section (additive to the Open World panel): enable, preset, initial condition,
simulation years/time step/max steps, resolution, speed, growth, regeneration,
environmental stress, population density, disturbance type/intensity/auto
event/fire gate, decomposition, nutrient recycling, climate response/static
forcing/drift/precipitation/moisture scales, hierarchical simulation radii and
detail focus center, per-species mask; applied world ID/region/time/count/
biomass/carbon/canopy/richness/diversity/stability/deadwood/litter/
regeneration/mortality/structural readout, pause/resume/step/reset/focus
controls, world X/Z sample and nearest-organism inspection and a 12-channel
cached CPU debug map. Driven by `OpenWorldTerrainWidget::setEcologicalWorld()`;
no new GPU preview/texture.


Phase 15 **Persistent Wildlife and Animal Ecosystem** section (additive to the
Open World panel): enable, initial simulation warm-up years, runtime time
scale/speed, population density and individual/cohort/group caps, movement/
reproduction/predator-prey/migration toggles, perception quality, render
quality, near/far LOD distances, body cap, climate response/forcing/drought,
hierarchical radii/focus center, species mask and per-species population
scales; applied world ID/region/time/count/group/carcass/health/energy/hunger/
hydration/births/deaths/predation/starvation/dehydration/age/disease/matings/
migrations/region metrics, focus/reset/pause/resume/step/advance 1/5 years
controls, world X/Z sample and nearest-animal inspection (species/age/health/
energy/hunger/hydration/behaviour/group/environment), and a 12-channel cached
CPU debug map. Driven by `OpenWorldTerrainWidget::setWildlifeWorld()`; no new
GPU preview/texture.


## Phase 16 insect ecology controls

`OpenWorldTerrainWidget` adds `setInsectEcologyWorld()`/
`insectEcologyWorld()`, a collapsible Phase 16 section with enable/warm-up/
runtime controls, pollinator/insect/colony/soil/decomposition/herbivory/fungal/
mycorrhizal scales and toggles, caps/intervals, render quality/LOD/body cap,
climate forcing, hierarchy radii/focus, species mask/scales, applied metrics,
reset/pause/resume/step/advance 1/5 years/focus detail, location/entity
inspection, and all 14 `InsectDebugChannel` CPU debug maps. See
`docs/specs/insect-ecology-pollination-soil-networks.md`.


## Task 05 Hair Editor section
`HumanCharacterStudioWidget` appends a 27th **Hair Editor** section (existing section indices unchanged): shaded/hair diagnostic mode combo (density/direction/roots/pigment/hairline coverage/LOD), scalp grooming controls (density, length, hairline height/shape, temporal recession, crown coverage, sideburn length, asymmetry), fibre shaft controls (diameter, curl radius/amount, independent waviness, taper, inclination, growth bias, roughness, directional specular, clumping, per-strand variation, continuous vellus fraction, variation intensity, stable seed), independent hair pigmentation sliders + derived linear/sRGB swatch, facial hair lengths/grooming/regional density, existing eyebrow/eyelash controls (no duplicate generators), per-domain regional modifier selector, and derived Strand/BVH/GPU-memory/LOD/build readouts from `CharacterHairSystem::estimateMetrics` and controller diagnostics. Material/fibre edits use incremental `commitHairMaterialEdit()`; cap-shape/facial brow/lash geometry edits use `commitAnatomyEdit()`.
