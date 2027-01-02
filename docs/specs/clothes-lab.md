# Clothes Lab — Phase 0 technical implementation contract

This specification is the concise engineering contract for the Clothes Lab. The
full architecture, audit evidence, trade-offs and implementation roadmap live in
[`docs/clothes_lab_architecture.tex`](../clothes_lab_architecture.tex).

**Status: architecture/specification only.** No C++ source, GLSL shader, test,
build script, scene/character asset or existing documentation index was changed
by Phase 0. The repository audit is pinned to baseline commit
`a94e4f8362540567c573c3704c6a8a527060d50c`. Statements tagged **[verified]** are
backed by inspected source files listed below; statements tagged **[proposed]**
are new design and are not implemented.

## 1. Scope and non-goals

The Clothes Lab is a dedicated scene where a user inspects the existing human
character and browses, selects, equips, removes and combines reusable clothing
items. Garments must have realistic silhouettes, thickness, clearance and body
relative fit; follow the existing skeleton; support layering, fit profiles and
independent material variation; and remain inexpensive to evaluate using the
engine's SDF architecture.

Non-goals for the first implementation: full cloth physics/fabric simulation,
a second character system, procedural garment authoring at runtime beyond the
documented parameters, complete catalogue authoring in Phase 0, and any change
to existing stable enum numeric IDs or existing serialization formats.

## 2. Verified baseline reused by the design

| Existing system | Contract relevant to Clothes Lab | Inspected sources |
| --- | --- | --- |
| Articulated skeleton | 133 stable bone IDs at baseline (`kCharacterBoneLegacyBoneCount = 18`), per-instance `SkeletonPose` with root position/rotation and per-bone local rotations/offsets, world evaluation with joint clamping, stable string keys. | `src/core/character/CharacterBoneId.hpp/.cpp`, `CharacterSkeleton.hpp/.cpp`, `SkeletonBone.hpp`, `SkeletonPose.hpp` |
| Editable body regions | 36 stable region IDs at baseline (17 legacy + granular face/hand/foot regions), region masks and owning bones. | `src/core/character/CharacterRegion.hpp/.cpp` |
| Character identity/serialization | `CharacterDefinition` holds stable id/name, height scale, skeleton, `CharacterAnatomyProfile` (current `schemaVersion = 3` with legacy schema-1/2 migrations, identifier-keyed `skin.regions` and persistent `generation` metadata), voice and per-region template keys; deterministic JSON with unknown-field/default migration and content hash. | `src/core/character/CharacterDefinition.hpp/.cpp`, `CharacterAnatomyProfile.hpp/.cpp`, `CharacterAnatomySchema.hpp/.cpp`, `GeometryTemplateKey.hpp` |
| Anatomy geometry/deformation | `CharacterAnatomyBuilder::buildAll/buildRegion/effectivePose`; `CharacterAnatomyDeformer` caches primitives by 36 regions, tracks per-region bone dependencies, rebuilds only dirty regions on pose/profile/activation/time changes, and keeps a rigid root-motion shortcut. | `src/geometry/character/CharacterAnatomyDeformer.hpp/.cpp`, `CharacterAnatomyBuilder.hpp` |
| Shared character templates | `CharacterGeometryLibrary` owns immutable content-hashed `CharacterGeometryTemplate`s with reference counting, duplicate content detection and copy-on-write `cloneForEdit`. `CharacterInstance` acquires/releases region templates and owns its pose/deformer. | `src/geometry/character/CharacterGeometryLibrary.hpp/.cpp`, `CharacterGeometryTemplate.hpp/.cpp`, `src/world/characters/CharacterInstance.hpp/.cpp` |
| Organic SDF primitives | 6 primitive kinds: `TaperedCapsule`, `Ellipsoid`, `Sphere`, `RoundedBox`, `SweptTube` (≤32 stations, variable elliptical/superelliptical sections), `CurvedPlate`. Per-primitive regional/bone/style/layer tags, blend radius, bevel, curvature, subtractive flag. | `src/geometry/character/CharacterPrimitive.hpp`, `CharacterPrimitiveKind.hpp`, `CharacterSweepSample.hpp` |
| Character SDF model | Groups primitives into `(anatomical layer, material style, surface group)` domains; ordered polynomial smooth union inside a domain, hard minimum across domains; two-level BVH with conservative bounds/cull slopes; max 8 subtractive cuts per domain. CPU/GPU packed word format: 112 B primitive, 64 B sweep segment, 64 B group, 64 B BVH node; CPU `evaluatePackedWords` parity helper. | `src/geometry/character/CharacterSdfModel.hpp/.cpp`, `CharacterSdfGpuPrimitive.hpp`, `CharacterSdfGpuSweepSegment.hpp`, `CharacterSdfGpuGroup.hpp`, `CharacterSdfGpuBvhNode.hpp`, `CharacterSdfPackedField.hpp` |
| Tissue layers / surface groups | 15 anatomical layers; `AnatomicalLayer::HairClothing` is used for hair/eyebrows/eyelashes and optional legacy shirt/pants/shoes silhouette, not a garment catalogue. `CharacterSurfaceGroupId` has stable groups for body/hair/teeth/etc.; no garment groups. | `src/core/character/AnatomicalLayer.hpp`, `src/geometry/character/CharacterSurfaceGroup.hpp`, `CharacterAnatomyBuilder.cpp` |
| Character GPU shading | `CharacterMaterialStyle` baseline values 0..26 (incl. legacy `Shirt=1`, `Pants=2`, `Shoes=3`) mirrored in `shaders/includes/octree/RaymarchDynamicSdf.glsl`; `Shirt/Pants/Shoes` are flat default colours plus generic character shading—not per-garment materials. | `src/geometry/character/CharacterMaterialStyle.hpp/.cpp`, `shaders/includes/octree/RaymarchDynamicSdf.glsl` |
| Dynamic SDF rendering | `DynamicSdfBodyGpu` is 192 B; `kCharacterField = 12` packs offsets/counts into unused fields; one character field pointer per character; shared word buffer binding set=2 binding=7 capped at `kCharacterSdfMaxWords = 65536` words; `kDynamicSdfMaxBodies = 2048`; `OctreeRaymarchRenderer::uploadDynamicSdf` copies bodies/words; water-only legacy branch frozen. | `src/render/passes/octree/DynamicSdfRecord.hpp`, `OctreeRaymarchRenderer.cpp`, `shaders/includes/octree/RaymarchDynamicSdf.glsl` |
| Skin material sidecar | Versioned 212-word `CharacterSkinGpuSidecar` appended after character words (8 header + 36×4 region words + 20×3 nail frames at baseline), referenced by `DynamicSdfBodyGpu::cutMax.z`. | `src/geometry/character/CharacterSkinGpuSidecar.hpp/.cpp` |
| Character Studio runtime | `HumanCharacterStudioController` configures one primary `CharacterInstance` from `sceneConfiguration.character` (plus optional social participants sharing the same library), publishes `bodies()`/`characterSdfWords()`, every dirty update calls anatomy deformer then repacks the character field and skin sidecar, exposes validation cameras/landmarks/diagnostics and `Character.*` animation properties. `HumanCharacterStudioWidget` edits the live controller in a non-tabbed section layout. | `src/app/controllers/HumanCharacterStudioController.hpp/.cpp`, `src/ui/widgets/HumanCharacterStudioWidget.hpp/.cpp` |
| Animation channels | Stable `Character.<CompactBoneName>.Rotation` property IDs (`CharacterPropertyChannels`) mapped to bones; controller applies `Character.*` values and exposes readback. | `src/world/characters/CharacterPropertyChannels.hpp/.cpp`, `HumanCharacterStudioController.cpp` |
| Scene documents | `.vkscene` format `vulkan-scene` v1, deterministic JSON, validation rejects generated state (`octree`, GPU buffers, caches), built-in library enumerates `*.vkscene`; `SceneTypeRegistry` derives a `SceneType` per document and uses the generic `SceneDocumentScene` builder; `sceneConfiguration` is free-form validated recipe data. Human scene uses `sceneType = "human-character"`, `sceneKind = "human-character"`. | `src/world/scenes/document/SceneDocument.hpp/.cpp`, `SceneDocumentLibrary.hpp/.cpp`, `SceneDocumentScene.cpp`, `src/app/scenes/SceneTypeRegistry.cpp`, `assets/scenes/human-character.vkscene` |
| Model/material/procedural assets | `.vkmodel` `vulkan-model` v1 with validation/round-trip/unknown-field preservation; `.vkprocedural` `vulkan-procedural` v1 catalogue with `ProceduralTextureSettings`; `ProceduralTextureParamsGpu` is 288 B std430; curated procedural material recipes map to categorized GLSL files; `SceneMaterialTable` owns stable material layer indices and `MaterialProperties`. | `src/world/landmarks/document/ModelDocument.hpp/.cpp`, `src/geometry/procedural/ProceduralTextureDocument.hpp`, `ProceduralTextureSettings.hpp`, `gpu_types/ProceduralTextureParamsGpu.hpp`, `ProceduralMaterialRecipeCatalog.hpp`, `src/geometry/materials/SceneMaterialTable.hpp` |
| Widgets/labs | `Widget` base (title/category/icon/visibility/availability), `WidgetManager` categorized Panels menu; dedicated labs use a `.vkscene` + controller + widget, with scene-specific activation in `MyApp`. Existing widgets are non-tabbed sections. | `src/ui/widgets/Widget.hpp`, `WidgetManager.hpp/.cpp`, `WidgetCategory.hpp`, `ProceduralTextureLabWidget.hpp`, `TreeWidget.hpp`, `MyApp.cpp/.hpp` |
| CPU tests | Standalone `g++` tests under `tests/` with custom `check()` counters, compiled by `scripts/test_*.sh`, log under `logs/<task>/`; no Vulkan device required for CPU contracts. | `tests/human_character_test.cpp`, `scripts/test_human_character.sh`, `tests/README.md` |

No garment definition, garment category, `.vkclothing`/`.vkoutfit` document,
garment library, clothes controller/widget, Clothes Lab scene or garment shader
path exists at baseline.

## 3. Proposed module ownership and boundaries

All new concepts are separate from anatomical tissue data; `AnatomicalLayer::HairClothing`
and legacy `Shirt/Pants/Shoes` primitive tags are not used as a garment model.

| Layer | Proposed module | Responsibility |
| --- | --- | --- |
| Core (Vulkan-free) | `src/core/clothing/` | Stable string/enum IDs, categories, garment definition recipe, fit profile, material profile, layering/coverage rules, `.vkclothing`/`.vkoutfit` codecs, validation and deterministic content hashes. |
| Geometry (Vulkan-free) | `src/geometry/clothing/` | Immutable procedural garment geometry templates, reusable garment components, garment SDF model/evaluator and BVH, body-relative fitting/fill/clearance solver, garment deformation bindings, content-hashed template library. Reuses `CharacterPrimitive`, `CharacterSweepSample`, `CharacterSdfModel` concepts and conservative SDF conventions where appropriate. |
| World | `src/world/clothing/` (or `src/world/characters/clothing/`) | Per-character wardrobe/outfit state, garment instances, layer resolution, compatibility, replacement semantics, per-character fitted template cache keyed by body/fit/material hashes. |
| Application/UI | `src/app/controllers/ClothesLabController.*`, `src/ui/widgets/ClothesLabWidget.*` | Dedicated Clothes Lab scene wiring to `CharacterInstance`/`HumanCharacterStudioController` infrastructure, catalogue listing, equip/remove/replace, fit/material editing, outfit save/load, validation poses/cameras. |
| Assets | `assets/clothing/*.vkclothing`, optional `assets/outfits/*.vkoutfit`, `assets/scenes/clothes-lab.vkscene` | Versioned reusable garment assets, outfits and the isolated lab scene. |
| Renderer/shader (additive later) | Existing dynamic SDF binding plus additive garment word/material path | Upload fitted garment fields with conservative BVH and garment material sidecar; preserve 192 B dynamic body record and legacy character field/water shader semantics. No parallel renderer unless evidence demands it. |

Dependency rule: `core` never includes `geometry/world/render`; garment geometry
never includes app/UI/render; existing character primitive/SDF headers are
consumed as public dependencies, not modified to contain garment semantics.

## 4. Data contracts

### 4.1 Concepts

- **Garment definition** `[proposed]`: persistent authored recipe identified by
  a stable semantic string ID (for example `garment.top.tshirt.crew`). Contains
  metadata, category/subcategory, body attachment regions, coordinate/rest
  reference, ordered reusable component descriptors, material slots, layer
  class/priority, default fit profile, structural variation groups, compatibility
  rules and asset dependencies. It never contains world transforms, fitted
  geometry caches, GPU buffers or octree state.
- **Garment geometry template** `[proposed]`: immutable, content-hashed
  compiled geometry (component primitives + BVH/group metadata) produced from a
  garment definition and (when body-relative) a canonical body-profile key.
  Stored in `GarmentGeometryLibrary` similar to `CharacterGeometryLibrary`
  (immutable `shared_ptr<const>`, content hash, duplicate detection by content
  hash, reference counting, clone/derive by new version). One template can be
  referenced by many characters and instances without duplicating geometry.
- **Garment instance** `[proposed]`: one equipped garment on one character:
  instance ID, definition/template keys, selected structural variation,
  fit profile + per-region overrides, material overrides per slot, layer
  override (if permitted), enabled/visible state and a fitted-variant cache key
  derived from `(template content hash, body profile hash, pose-independent fit
  parameters)`. A character can equip several compatible instances at once.
- **Garment category/subcategory** `[proposed]`: stable semantic keys (never
  numeric-only IDs). Initial top-level categories: `upper_body`, `lower_body`,
  `footwear`, `accessories`; subcategory keys per catalogue section below.
- **Body attachment regions** `[proposed]`: garment-defined semantic regions
  with explicit reference to existing character regions/bones and landmarks,
  e.g. `neck`, `shoulders`, `chest`, `abdomen`, `waist`, `hips`, `upper_arm`,
  `elbow`, `forearm`, `wrist`, `thigh`, `knee`, `calf`, `ankle`, `foot`, `head`.
  Attachment records declare allowed regions, boundary loops/landmarks,
  coordinate frame and how each geometry component binds to the skeleton.
- **Skeleton/bone bindings** `[proposed]`: per component or component station,
  a weighted set of stable `CharacterBoneId` keys (plus synthetic garment-only
  pivot refs where needed, e.g. a hem driven by pelvis/spine) and rest-space
  placements. Use stable bone keys in assets, never dense runtime bone indices.
  Blend zones cover shoulder, elbow, wrist, spine, hip, knee and ankle.
- **Clothing layer and layering priority** `[proposed]`: layer classes
  `undershirt_inner`/`base`/`mid`/`outer`/`footwear`/`accessory` with explicit
  integer priority and a body-coverage slot mask (upper torso, arms, lower body,
  feet, head, neck, hands, waist). Instance replacement is scoped to the
  garment's primary slot(s): replacing a shirt removes only a compatible primary
  upper-body item, never trousers, shoes or accessories.
- **Material profile** `[proposed]`: named fabric profile
  (`cotton`, `denim`, `wool`, `leather`, `polyester`, `linen`, `knitted`,
  `synthetic_sportswear`, ...) plus per-garment independent parameters: base
  colour, roughness, weave scale, normal detail, surface variation, pattern,
  seam/stitching parameters, buttons/zippers/details. Profiles resolve to
  existing engine material/procedural material references where practical and
  fall back to garment shading parameters; no second material graph engine.
- **Fit profile** `[proposed]`: named profile `fitted`, `regular`, `loose`,
  `oversized` with per-region defaults (chest, abdomen, waist, hips, shoulders,
  upper arms, forearms, thighs, calves, hems) and independent overrides for
  fabric thickness, skin clearance, ease allowance, volume, sleeve volume,
  waist/hip allowance, shoulder clearance, hem shape and collar shape. New
  profiles are data, not code branches.
- **Garment variations** `[proposed]`: structural variation groups (for example
  `sleeve_length = short|long`, `neckline = crew|v_neck|polo`, `hem = straight|curved`,
  `fit_family = fitted|relaxed`) that select different component parameters;
  colour/material changes are independent material/variation parameters, not
  new geometric designs.
- **Catalogue metadata** `[proposed]`: stable ID, display name, category,
  subcategory, design tags, description, thumbnail asset reference, default
  material profile, default fit, layer/coverage, supported body proportions /
  size flags and compatibility tags. Catalogue indexing is deterministic and
  sorted by stable ID.
- **Serialization/versioning** `[proposed]`: `.vkclothing` v1 and `.vkoutfit`
  v1 JSON documents (section 7), matching repository conventions: format string,
  explicit version, validation errors, deterministic serialization, content
  hash, unknown-field preservation and explicit migrations for future versions.
  Runtime dense indices/GPU words/octree caches are never serialized.

### 4.2 Stable IDs

- Existing enum values (`CharacterBoneId`, `CharacterRegion`,
  `CharacterPrimitiveKind`, `CharacterMaterialStyle`, `AnatomicalLayer`,
  `CharacterSurfaceGroupId`, `DynamicSdfBodyGpu` type IDs, widget categories)
  must not be renumbered or repurposed. New values/ranges append only, with
  stable string keys and round-trip tests.
- Garment IDs, category/subcategory keys, layer names, material profile keys,
  variation values and component IDs are dot-separated semantic strings with
  documented namespaces. Renaming is a new ID; aliases/migrations are explicit.

## 5. Garment geometry model

### 5.1 SDF-first representation

Garments are procedural analytic geometry compiled from reusable components into
compact SDF primitives and evaluated with a grouped/BVH model in the same spirit
as `CharacterSdfModel`. No triangle mesh reconstruction, marching cubes,
surface nets, QEF, or cloth simulation is part of the design.

- Reuse existing `CharacterPrimitive` kinds where they efficiently express a
  shape: ellipsoids/tapered capsules (volumes, limbs, hood/crown masses),
  rounded boxes (soles/waistbands/structured panels where appropriate), swept
  tubes (sleeves, trouser legs, scarves, collars, cuffs/waistband rings with
  elliptical/superelliptical cross-sections and cap scales), curved plates
  (collars, pockets, hood panels, shoe sidewalls, structured jacket fronts).
- Add garment-specific primitive kinds only where existing kinds cannot
  represent cloth shells/openings/layered thickness efficiently. The planned
  additions are a **garment shell/loft primitive** (multi-station closed or open
  cross-section shell with explicit inner/outer thickness and caps/openings),
  and (if needed) a **garment panel/ribbon** primitive for thin doubly-curved
  panels with open boundaries. Each must have an exact/declared conservative
  distance convention, derived bounds, conservative BVH slopes and CPU/GPU
  parity tests; enumeration values append to `CharacterPrimitiveKind`.
- Geometry is composed from typed, parameterized components rather than one
  hand-written SDF expression per garment: torso shell, sleeve, leg shell,
  neckline/opening, collar, cuff, waistband/hem, hood, front opening/zipper,
  pocket, shoe sole/upper/shaft, headwear crown/brim, belt band/buckle, glove,
  scarf. Components accept metric dimensions, attachment region/frame, fit
  parameters and material slot; a garment definition is a list of component
  instances with these parameters.
- Domain composition: union / smooth union inside a component/material
  group; subtraction for neck, sleeve, hem, ankle, front and pocket openings;
  intersection/clipping where a component must stay within a panel region.
  Smooth-union radii are bounded (for example millimetre-scale seam blends, not
  large inflating blends that erase collars/cuffs/hems). Distinct material
  slots/components remain separated by hard-min domains so material attribution
  stays unambiguous. Layer ordering is enforced by fitted clearance, not by
  z-fighting hacks.
- Hollow shells and openings make inner walls/air gaps real geometry rather
  than rendering offsets: a garment has inner boundary (skin clearance), fabric
  thickness, and outer visible surface. When outer garments have openings, the
  ray enters the empty interior/air gap and can see the body or inner garment.
- Each component computes tight local bounds; the compiled garment model builds
  primitive/group BVHs with conservative lower bounds and cull slopes.
  Primitive counts are kept bounded; weave, stitching, seams, wrinkles and
  normal detail are material/shading or low-frequency shell parameters, not
  thousands of primitives.

### 5.2 Required reusable components and examples

Component building blocks (reusable across definitions):

- Upper body: torso volume/shell; short sleeve; long sleeve; sleeveless
  armhole/opening; neck opening; collar (stand, fold, lapel, polo, hood edge);
  cuff; waist hem.
- Lower body: trouser leg (independent left/right); shorts leg; waistband;
  ankle opening; leg hem; hip/thigh/knee/calf volume transitions; optional
  cargo pocket / pleat / fly-front detail.
- Footwear: sole (including heel/outsole contour), upper, toe box, tongue/laces
  placeholder geometry or detail, ankle collar/shaft (boots); kept separate
  from foot/body geometry where clearance requires.
- Accessories: belt band + buckle; hat/cap crown + brim; glove hand/thumb
  (extensible finger components); scarf loop/tails.

Example definitions built only from shared components (not one-off code):

- T-shirt = torso shell + two short sleeves + neck opening + bottom hem.
- Sweatshirt/hoodie = torso shell (larger volume) + two long sleeves + hood +
  cuffs + waist hem (hoodie adds hood construction, kangaroo pocket later).
- Trousers = waistband + two independent legs + hems/ankle openings.
- Jacket = torso shell + sleeves + collar + front opening + cuffs + hem
  (optionally pockets/lapels).
- Dress shirt = torso + long sleeves + collar + cuffs + placket/front opening.
- Boots = sole + upper + ankle shaft.

## 6. Fitting, clearance, air gaps and deformation

### 6.1 World-space parameter ranges `[proposed]`

All geometry units are metres in the character rest frame (1.75 m reference,
+Y up, +Z character forward), scaled/adapted by body measurements, not uniform
world scale. Representative ranges (clamped and validated; defaults per
garment/material):

| Parameter | Meaning | Range (m unless noted) |
| --- | --- | --- |
| `fabricThickness` | physical cloth thickness between inner and outer surface | 0.0005–0.008; T-shirt ~0.001, sweater/hoodie ~0.003–0.006, structured jacket ~0.002–0.005, footwear ~0.002–0.006 |
| `skinClearance` | minimum gap from skin at reference region (per-side, normal direction) | 0.001–0.120; fitted 0.001–0.006, regular 0.006–0.020, loose 0.020–0.050, oversized 0.040–0.090 |
| `easeAllowance` | additional regional girth/width/depth allowance added to body contour | 0.0–0.150 per side (or dimensionless 1.0–1.5 volume multiplier separately) |
| `volume` | shape fullness multiplier for torso/garment volume | 1.00–1.60 |
| `sleeveVolume` | additional sleeve fullness multiplier | 1.00–1.70 |
| `waistHipAllowance` | waist/hip girth allowance relative to body measurements | 0.0–0.120 per side |
| `shoulderClearance` | vertical/outward shoulder clearance | 0.0–0.060 |
| `hemShape` | hem flare/taper/drop parameters | normalized shape 0.0–1.0 + metric drop ±0.0–0.25 |
| `collarShape` | collar height/fold/openness/stand | metric height 0.01–0.12, angle 0–90° |
| `airGap` | designed separation between shell inner wall and body/inner layer in relaxed regions | derived from fit/volume; minimum 0.0–0.070, never negative |

Fit profiles are data-driven regional parameter presets; independent parameter
overrides allow local target values while sanitization clamps to valid ranges.
Fabric thickness is independent of skin clearance: a thin fitted tee can have
small thickness and small clearance, while a thick oversized sweater has both
larger thickness and larger air gap.

### 6.2 Fitting algorithm `[proposed]`

1. Derive regional body measurements from the existing skeleton/landmarks/body
   profile (heights, joint positions, torso/arm/leg segment lengths, regional
   radial extents from the existing anatomy SDF or cached body probes; no
   per-frame full anatomy rebuild). Cache by body-profile/anatomy hash and
   invalidate on profile/pose-space changes.
2. Construct each garment component in a body-relative coordinate frame attached
   to its anatomical region(s), using independent regional scale/offset factors
   (chest width/depth, shoulder width/clearance, waist, hips, limb lengths,
   limb girths, foot length/width). A wider chest changes torso shell depth/width
   without lengthening sleeves; longer arms extend sleeve stations without
   changing torso; wider hips change waistband/trouser hip volume without
   inflating calves. Left/right components are evaluated independently so
   asymmetric inputs are representable.
3. For each component, combine designed shape (base cross-sections, collar/
   cuff/hem construction) with regional clearance/ease/volume/thickness to place
   the inner and outer shell boundaries. This is a construction-time operation,
   not a ray-march-time offset around the skin SDF.
4. Compute hollow shells with open boundaries (neck, sleeve ends, hems, ankle
   openings, jacket front) and inner wall thickness. Ensure inner wall clears
   the body/inner garment by local clearance checks; apply bounded local
   corrections (push/smooth stations along the local body normal or region
   frame) only where penetration/excess gap is detected, preserving silhouette
   parameters. Reject/flag unsolvable combinations instead of globally inflating.
5. Apply skeleton bindings: primitives/stations are expressed in rest-space
   local skeletal coordinates with bone weights; on pose updates, transform
   bound stations/primitives through bone matrices with smooth joint blends and
   volume preservation at elbows/knees/shoulders/hips/wrists/ankles/spine.
   Incremental updates use dirty-bone/region masks similar to
   `CharacterAnatomyDeformer`; the immutable template and fitted cache are not
   rebuilt every frame. No cloth simulation is used for air gaps or motion.

Air gaps are geometric voids between the hollow shell inner surface and the
body/inner garment. They are controlled by fit/volume/shoulder/sleeve/hip/hem
parameters and local corrections, not by rendering hacks or per-vertex offsets.

## 7. Layering and compatibility

- Each garment has a primary coverage slot (upper torso/arms, lower body, feet,
  head, waist, hands, neck) and a layer class/priority. Compatible combinations
  must have strictly increasing layer priority from inner to outer where they
  overlap; clearances are accumulated inward from the body through garment
  thicknesses plus minimum gaps (for example socks → trousers → shoes;
  undershirt → shirt → sweater/jacket).
- Replacing an item in a slot removes only the existing compatible primary item
  for that slot (a shirt replaces a shirt; trousers and shoes remain). An outer
  garment may layer over an existing inner garment rather than replacing it
  when both are compatible and the user chooses "layer over"; conflicting
  occupancy is reported by the compatibility validator.
- Inner/outer interaction: outer fit uses accumulated inner layer thickness and
  clearance per region; inner garments are hidden where opaque outer geometry
  covers them by natural ray hit order (outer surface is nearer) and are
  revealed at openings/neck/cuffs/hems. Optional visibility masks are
  optimization/debug only. Material attribution follows the hit primitive's
  garment/material slot, never the inner layer.
- Compatibility rules are data-driven: allowed layer range, coverage conflicts,
  required/optional inner layers, body-region requirements, length/size class.
  Validation returns deterministic diagnostics; the UI shows why an item cannot
  be equipped.

## 8. Materials and appearance

- Material profiles: Cotton, Denim, Wool, Leather, Polyester, Linen, Knitted
  fabric, Synthetic sportswear (extensible). Each profile supplies defaults for
  base colour, roughness, weave/structure scale, normal/micro detail, sheen/
  specular response, thickness/volume influence on fit defaults where relevant.
- Per-garment independent controls: base colour, roughness, fabric/weave scale,
  normal detail strength, surface variation, pattern (solid/stripe/check/print
  recipe reference), seam/stitching visibility/scale, buttons, zippers, other
  details. Each material slot (e.g. body fabric, ribbing, collar, sole) can
  override parameters/patterns independently.
- Reuse existing procedural material infrastructure (`ProceduralTextureSettings`,
  `ProceduralTextureParamsGpu`, recipe catalogue, `SceneMaterialTable` material
  indices and shader shading) where practical. The preferred implementation is
  a compact garment material sidecar/parameter record resolved into existing
  procedural shader inputs, rather than a second material graph. The legacy
  `CharacterMaterialStyle` values 0..26 and shader constants remain untouched;
  garment primitives are attributed via garment/material slot metadata.
- Distinguish geometric folds (low-frequency shape authored by component
  parameters: sleeve bunching at cuffs, hood drape, hem flare, waistband pleats)
  from material-level wrinkles/weave/stitching (procedural shading/normal detail
  with no extra geometry primitives). Buttons/zippers/buckles may be small
  geometric components where silhouette or close-up inspection needs them.

## 9. Clothes Lab scene and UI `[proposed]`

- New isolated scene `assets/scenes/clothes-lab.vkscene` (`sceneType`/`sceneKind`
  `clothes-lab`), registered automatically through `.vkscene` discovery and
  `SceneDocumentScene`, following the Human Character Studio pattern; scene
  config holds the mannequin character definition reference, default outfit or
  none, catalogue/asset manifest reference, camera/lighting and validation pose
  presets.
- Use existing human character infrastructure to display one default mannequin
  (`HumanCharacterStudioController` / `CharacterInstance`), extended with a
  wardrobe/clothing runtime; no separate character system.
- Layout: centre large 3D viewport freely rotatable, with front/rear/side/
  three-quarter preset views and optional validation poses. Left panel:
  category selector, search, garment catalogue with visual thumbnails and
  multiple distinct items per category. Right panel: equipped garment list
  with remove/replace, fit adjustment (profile + independent thickness/clearance/
  volume/sleeve volume/waist-hip/shoulder/hem/collar), material/pattern/colour
  and garment-specific options (collar/cuff/hem/pockets/etc.), layer order,
  compatibility diagnostics. Outfit management: clear, save, load, replace
  individual items, combine compatible garments. All edits apply immediately to
  the viewport and use existing ImGui theme/widget conventions and non-tabbed
  section structure. Widget category: reuse an existing `WidgetCategory` unless
  adding an appended category is justified; `ClothesLabWidget` is registered
  and shown only in the Clothes Lab scene.

## 10. Initial asset catalogue plan `[proposed]`

Colour swaps are not new designs. Each design below differs in silhouette,
panels, collar, sleeves, cuffs, hems, pockets, closures or volume. Phase 0
creates no asset files; this is the implementation target.

| Category / subcategory | Planned initial designs (semantic IDs) | Structural distinction |
| --- | --- | --- |
| Upper body / T-shirt | `garment.top.tshirt.crew` crew-neck fitted/regular; `garment.top.tshirt.vneck` V-neck; `garment.top.tshirt.boxy` boxy short sleeve with dropped shoulder; `garment.top.tshirt.pocket` chest-pocket hem | neckline, sleeve length/cap, shoulder seam, hem |
| Upper body / Polo | `garment.top.polo.classic` folded collar + placket; `garment.top.polo.longsleeve` long sleeve ribbed cuffs; `garment.top.polo.sport` zip placket | collar, sleeve, cuff, closure |
| Upper body / Long-sleeved shirt | `garment.top.longsleeve.crew`; `garment.top.longsleeve.henley` buttoned placket; `garment.top.longsleeve.tunic` longer curved hem | neckline, placket, hem length/shape |
| Upper body / Dress shirt | `garment.top.dressshirt.classic` spread collar, cuffs, front placket, curved hem; `garment.top.dressshirt.oxford` button-down collar; `garment.top.dressshirt.slim` tapered torso | collar, cuffs, placket, fit |
| Upper body / Sweater | `garment.top.sweater.crew` ribbed neck/cuffs/hem; `garment.top.sweater.vneck`; `garment.top.sweater.cable` textured knit pattern + wider body | knit material, neckline, ribbing, volume |
| Upper body / Hoodie | `garment.top.hoodie.pullover` hood + kangaroo pocket + cuffs/hem; `garment.top.hoodie.zip` front zip + hood; `garment.top.hoodie.oversized` dropped shoulders + longer body | hood, pocket, closure, shoulder/body volume |
| Upper body / Sweatshirt | `garment.top.sweatshirt.crew` crew rib; `garment.top.sweatshirt.mockneck`; `garment.top.sweatshirt.cropped` shorter hem | neck, hem length, volume |
| Upper body / Jacket | `garment.top.jacket.bomber` ribbed collar/cuffs/hem, blouson; `garment.top.jacket.field` collar + chest pockets; `garment.top.jacket.leather` structured panel/zip; `garment.top.jacket.hooded` hood + front zip | collar, closures, pockets, material/leather structure, hem |
| Upper body / Coat | `garment.top.coat.trench` long lapels/belt/double-breasted front; `garment.top.coat.overcoat` long silhouette + wide lapels; `garment.top.coat.duffle` hood + toggles | length, lapels, belt/closures, silhouette |
| Lower body / Shorts | `garment.bottom.shorts.chino`; `garment.bottom.shorts.cargo` side pockets; `garment.bottom.shorts.sport` elastic waistband + short hem | length, waistband, pockets |
| Lower body / Jeans | `garment.bottom.jeans.straight`; `garment.bottom.jeans.slim`; `garment.bottom.jeans.wide`; `garment.bottom.jeans.cargo` | leg taper/width, pockets, seams |
| Lower body / Casual trousers | `garment.bottom.casual.chino`; `garment.bottom.casual.jogger` ribbed ankle cuffs; `garment.bottom.casual.pleated` | leg opening/cuffs, waist, pleats |
| Lower body / Formal trousers | `garment.bottom.formal.flatfront`; `garment.bottom.formal.pleated`; `garment.bottom.formal.tuxedo` satin side stripe (material/trim) + tapered leg | pleats, crease/trim, taper |
| Lower body / Cargo trousers | `garment.bottom.cargo.classic` bellows side pockets; `garment.bottom.cargo.tapered`; `garment.bottom.cargo.short` | pocket volume/placement, leg taper, length |
| Footwear / Sneakers | `garment.foot.sneaker.low`; `garment.foot.sneaker.high` ankle collar; `garment.foot.sneaker.chunky` thick sole | sole height/profile, collar height, toe box |
| Footwear / Casual shoes | `garment.foot.casual.loafer` low vamp; `garment.foot.casual.derby` lace/upper panel; `garment.foot.casual.boot` ankle shaft | upper construction, opening, shaft |
| Footwear / Formal shoes | `garment.foot.formal.oxford` closed lacing; `garment.foot.formal.derby` open lacing; `garment.foot.formal.heel` raised heel | lacing/upper, heel, sole |
| Footwear / Boots | `garment.foot.boot.work` high shaft + lug sole; `garment.foot.boot.chelsea` elastic side panel; `garment.foot.boot.riding` tall shaft | shaft height, panels, sole |
| Accessories / Hats | `garment.acc.hat.fedora` crown + brim; `garment.acc.hat.bucket` tapered crown + downward brim; `garment.acc.hat.beanie` fitted knit cap | crown shape, brim, material |
| Accessories / Caps | `garment.acc.cap.baseball` dome + curved peak; `garment.acc.cap.flat` flat peak; `garment.acc.cap.trucker` structured front | crown/peak shape |
| Accessories / Belts | `garment.acc.belt.classic` band + buckle; `garment.acc.belt.wide` wide waistband belt; `garment.acc.belt.webbing` utility webbing | width, buckle, material |
| Accessories / Gloves | `garment.acc.glove.fingerless` open fingers; `garment.acc.glove.full` full fingers; `garment.acc.glove.lined` cuffed warm glove | finger coverage, cuff thickness |
| Accessories / Scarves | `garment.acc.scarf.wrap` neck loop + short tail; `garment.acc.scarf.longs` long draped ends; `garment.acc.scarf.snood` closed cowl loop | wrap topology, length, thickness |

## 11. Serialization and asset library `[proposed]`

### 11.1 `.vkclothing` v1

UTF-8 JSON document, format string `vulkan-clothing`, version `1`, matching
repository document conventions (deterministic key order, validation, atomic
save/load, content hash):

```json
{
  "format": "vulkan-clothing",
  "version": 1,
  "metadata": {
    "id": "garment.top.tshirt.crew",
    "name": "Crew-neck T-shirt",
    "category": "upper_body",
    "subcategory": "tshirt",
    "description": "...",
    "engineVersion": "0.1.0",
    "createdUtc": "..."
  },
  "schemaVersion": 1,
  "coordinateReference": {
    "units": "metres",
    "referenceStature": 1.75,
    "upAxis": "+Y",
    "forwardAxis": "+Z"
  },
  "attachment": {
    "regions": ["neck", "shoulders", "chest", "abdomen", "hips",
                "upper_arm", "elbow", "forearm", "wrist"],
    "bones": ["skeleton.spine", "skeleton.chest", "..."],
    "primaryCoverage": ["upper_torso", "arms"]
  },
  "layer": {
    "class": "base",
    "priority": 10,
    "slot": "upper_body",
    "compatibleLayers": ["base", "mid", "outer"]
  },
  "fit": {
    "defaultProfile": "regular",
    "defaults": {
      "fabricThickness": 0.0012,
      "skinClearance": 0.008,
      "easeAllowance": 0.012,
      "volume": 1.0,
      "sleeveVolume": 1.0,
      "waistHipAllowance": 0.0,
      "shoulderClearance": 0.006,
      "hemShape": { "flare": 0.0, "drop": 0.0 },
      "collarShape": { "type": "crew", "height": 0.02, "openness": 0.0 }
    },
    "regionalOverrides": {}
  },
  "variations": {
    "sleeveLength": ["short"],
    "neckline": ["crew"]
  },
  "materialSlots": [
    { "slot": "body", "profile": "cotton", "materialRef": null },
    { "slot": "ribbing", "profile": "cotton", "materialRef": null }
  ],
  "components": [
    {
      "id": "torso",
      "type": "torso_shell",
      "attachment": "torso",
      "parameters": { "easeScale": 1.0, "length": 0.62, "hem": "straight" },
      "materialSlot": "body",
      "boneBindings": ["skeleton.spine", "skeleton.chest"]
    }
  ],
  "compatibility": {
    "requires": [],
    "conflicts": [],
    "supportedBodies": ["reference_human"]
  },
  "dependencies": [],
  "extensions": {}
}
```

Validation rules: finite metric values inside documented ranges; unique
non-empty component/slot IDs; referenced material slots/profiles exist; all
attachment bone/region keys resolve against stable character keys; at least one
component and one material slot; component types/parameters known or preserved
as extensions; no generated state keys (`octree*`, `gpu_buffers`, `mesh_cache`,
world/transient caches) anywhere; content hash covers canonical geometry,
attachment, fit, material and component data. Future format/schema versions
reject unknown future versions cleanly and migrate older ones explicitly.

### 11.2 `.vkoutfit` v1 (optional)

Used by Clothes Lab save/load; format `vulkan-outfit`, version `1`: outfit id/
name, ordered garment references by stable asset ID + optional content hash,
per-instance fit profile/overrides, material/variation selections, layer order
and optional scene/character reference. Outfits reference immutable garment
assets; they never embed generated fitted geometry or GPU/octree state.

### 11.3 Library/catalogue loading

`GarmentDefinitionLibrary` scans `assets/clothing/*.vkclothing`, validates each
document and stable-ID uniqueness, builds catalogue metadata and rejects broken
dependencies deterministically (similar to `.vkmodel`/`.vkscene` libraries).
`GarmentGeometryLibrary` compiles/caches immutable templates and keys fitted
variants; the catalogue environment can reference the active library through a
`.vkscene` asset manifest entry. Runtime generated state stays in memory only.

## 12. Performance rules and diagnostics `[proposed]`

- Immutable garment templates are compiled once per content key and shared by
  all characters/instances; fitted variants are cached by body/fit key; only
  dirty garments/regions are recompiled when fit or body profile changes.
- Per-frame CPU work is limited to dirty-bone garment deformation and repacking
  only when a character pose/visibility/geometry version changes; no per-frame
  heap churn in update/evaluation hot paths (reuse buffers/scratch storage).
- SDF evaluation reuses grouped domains and conservative BVH pruning. Garment
  primitives use compact packed records analogous to existing character records
  (112 B primitive / 64 B sweep segment / 64 B group/node) and avoid one GPU
  object/buffer per garment primitive; evaluate costs with diagnostics rather
  than assuming linearity.
- Respect existing limits/budgets: `kCharacterSdfMaxWords = 65536` words shared
  by character fields at baseline, `kDynamicSdfMaxBodies = 2048`. Adding
  garments must not silently blow per-character word budgets; diagnostics report
  word/primitive/BVH counts and per-character garment cost.
- Distinguish compile/fitting-time work from per-ray evaluation: no anatomy
  rebuild, no template recompilation, no expensive global SDF sampling inside
  ray-march/shading loops. Local clearance corrections run at fit/update time.
- No performance-improvement claims without fresh measurements; plan CPU
  benchmarks (build/fit/deform/pack), GPU timing/diagnostic counters and
  scaling with garment count.

## 13. Testing and validation plan

CPU tests follow `tests/*.cpp` + `scripts/test_*.sh` conventions (deterministic
standalone `g++`, check counters, logs under `logs/clothes-lab/`): garment
component construction and parameters; definition validation and invalid/
incomplete inputs; SDF evaluation/gradient/bounds/conservative step; component
transforms; combinations (T-shirt/hoodie/jacket/trousers/boots); component
reuse across garments; fit profiles/body proportions/regional independence;
thickness vs clearance independence; air-gap preservation; local body
penetration/correction; layer compatibility/replacement; multiple simultaneous
garments; self-intersection checks; serialization round-trip/content
hash/migration rejection; catalogue loading/uniqueness; determinism; material
attribution; CPU/GPU packed-word parity; performance scaling with garment count.
Future visual validation poses: arms raised, elbows bent, torso rotation,
forward/side bending, squatting, walking, running, viewed front/rear/side/three-
quarter and close-ups of chest/shoulders/sleeves/waist/hips/knees; examples:
T-shirt, hoodie, jacket, trousers and boots across Fitted/Regular/Loose/
Oversized. GPU captures and Maximum graphics quality verification occur only
after the shared worktree lock is released and are reported explicitly when
run.

## 14. Implementation phases

| Phase | Deliverable | Exit criteria |
| --- | --- | --- |
| 0 | Architecture report + this specification | Documentation-only; audit and contracts grounded in inspected sources; LaTeX compiles. |
| 1 | Core garment geometry engine (garment definitions/library, reusable components, garment SDF model/evaluator, basic garments) | Reusable components compose T-shirt/hoodie/jacket/trousers/boots silhouettes; CPU evaluation, bounds, conservative distance, determinism tests; scene-validation hook prepared. |
| 2 | Body fitting, clearance and air gaps | Regional body measurements; fitted/regular/loose/oversized profiles; independent thickness/clearance parameters; local intersection correction; layered clearance foundations; CPU tests; validation scene. |
| 3 | Skeleton-driven garment deformation + rendering integration | Bone-bound garments follow poses; incremental dirty updates; GPU word packing/BVH/shader material attribution; CPU/GPU parity and Maximum-mode validation. |
| 4 | Expanded asset catalogue + `.vkclothing`/`.vkoutfit` serialization/library | Multiple distinct designs per category, versioned validation/round-trip, catalogue loading. |
| 5 | Clothes Lab scene and UI | Isolated Clothes Lab scene, catalogue/equip/replace/outfit editor, fit/material controls, immediate viewport update. |
| 6 | Validation, materials polish, diagnostics/performance measurement | Animation pose validation, material/pattern set, measured performance diagnostics and documentation/PDF/feed updates. |

## 15. Runtime validation, closure and capture controls

The standalone Clothes Lab CPU suites (`scripts/test_clothes_lab.sh` phases
1--10 and `scripts/test_clothes_lab_showcase.sh`) cover the data, geometry,
fitting, deformation, material-record, outfit, controller, widget-contract and
showcase-project layers without a GPU. Runtime Maximum-quality validation uses
`scripts/capture_clothes_lab_validation.py` with the manifest
`scripts/clothes_lab_validation_manifest.json`; it launches the real Vulkan
agent server/direct hidden-window app under the shared build/GPU lock, captures
1280x720 PNGs through `/render`, records build/device/RSS/hash metadata and
scans every server log for validation/device-loss errors. Evidence lives under
`logs/clothes-lab-validation/` (preserving the earlier blocked-phase evidence
and `logs/clothes-lab/` captures).

Narrow capture-only environment overrides in `MyApp::syncClothesLabRuntime`
drive the same `ClothesLabController`/`OutfitRuntime` paths as the UI and never
alter runs when unset: `VULKAN_CLOTHES_CAPTURE_OUTFIT`,
`VULKAN_CLOTHES_CAPTURE_GARMENTS` (comma-separated garment IDs),
`VULKAN_CLOTHES_CAPTURE_FIT`, `..._LAYER_MODE`, `..._DISPLAY_MODE`,
`..._DETAIL_LOD`, `..._CAMERA`, `..._ANIMATION`, `..._ROTATION` and
`..._POSE` (skeleton pose preset key). The scene document's
`clothesLab.defaultOutfit`/`outfitDirectory` values are now read instead of a
hard-coded casual outfit. `OutfitRuntime::deformOutfit` and
`ClothesLabController::updatePose` accept an optional `const CharacterSdfModel*`
collision body (default `nullptr`, preserving all existing callers), and
`HumanCharacterStudioController::characterFieldModel()` exposes the published
anatomy field. The optional path runs radial local clearance correction (only
on major shell sweeps and changed poses) and has a CPU regression; the default
`MyApp::syncClothesLabRuntime` sync passes `nullptr` in this closure so the
captures exercise the geometric fit margins without runtime radius
over-expansion. The published-field -> runtime collision correction path is
therefore API-complete and unit-tested but opt-in/not enabled by default.

Runtime closure fixes within the existing SDF-first architecture: hollow
sleeve/leg/boot-shell cavities now follow the local outer profile with a
uniform fabric wall and thin CSG cut blend (previously a minimum-radius capsule
or fixed ellipsoid eroded or cut through thin shells); the GPU combined-field
evaluator now subtracts kind-4 swept-tube cuts with `rmCharSweptTube` instead
of the legacy round-cone fallback; torso/leg/arm envelopes use calibrated
anatomical soft-tissue margins and never shrink below the calibrated body when
a design requests a slim `widthScale`/`depthScale`/`thighScale`/`kneeScale`/
`calfScale` below 1; Fitted-profile regional clearances preserve a positive
margin for the real avatar; shoulder/arm axes sit on the skeleton with the
minimum outward offset needed to clear the chest envelope and profile-matched
cavities; collar/cuff/hem rings orient along the parent limb/torso axis; boot
sole/upper/heel/toe-spring placement uses the foot coordinate frame (`ankleZ`)
instead of ankle height; coat pockets sit at waist/hip height, mirrored chest
pockets follow the shell width envelope and cargo/knee detail placement
follows the local fitted leg surface; lower-body pelvis rise closes the crotch
gap; oversized/loose ease/volume terms are weighted to avoid torso ballooning.
The exported `assets/clothing/*.vkclothing` documents are regenerated from the
built-in catalogue after the shoe/parameter changes. Fabric shader appearance
remains the documented pending blocker (`GarmentFabric.glsl` include not wired
into the RADV-safe shade baseline, see `docs/clothes_lab_fabric_materials.tex`
and `docs/clothes_lab_runtime_validation_closure.tex`).
