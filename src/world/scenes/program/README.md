# Scene program

Vulkan-free `.vkscene` scene program compiler/runner. A document with a
`sceneConfiguration.program` object is executed generically by
`SceneProgramScene` through the generic `SceneDocumentScene` builder. The program replaces enumerated object lists with
compact expressions, user functions, loops/conditionals, materials, generic
composite brushes, shapes, finite repetition, impostor definitions/instances
and a root/layer reset policy. The full Football Stadium scene is authored this
way in `assets/scenes/football-stadium.vkscene` (no dedicated C++ loader or C++
brush catalog).

| File | Role |
|------|------|
| `SceneProgram.hpp/.cpp` | Parses/validates a program object into immutable static config; accessors for `graphicsPolicy()`, `graphicsPolicyValue()`, `proceduralMaterialBases()`, `materialBaseHsv()`; parses/validates `BrushEntry` JSON via `brushEntryFromJson` + composite compile check. |
| `SceneProgramScene.hpp/.cpp` | `SceneContentBuilder` subclass. Reads `sceneConfiguration.program` from the attached `SceneDocument` or an explicit `setProgram()/setProgramJson()`, resets layers, executes steps/functions, stamps SDFs, emits impostor instances, bakes SDF-model atlases and returns `LayerImpostorBinding`s ordered by positional layer index. |
| `detail/SceneProgramData.hpp` | Internal parsed program data shared by parser and runner only. |

## Program schema (`sceneConfiguration.program`)

- `root`: `{min: [x,y,z], length: number}` required. Every octree gets this
  min/length and `reset()` once at `loadScene()` start. Layers referenced by
  the program are left usable; all others have root set to
  `SpaceType::Empty` + `DISCARD_BRUSH_INDEX`. A runtime expression may target a
  layer not visible to the static scan; it is reset on first use.
- `defaults`: `{layer?: "Opaque", simplifier?: 0.035, painterScale?: 1.0,
  sdfBias?: 0.25, tile?: 1.0, material?: name, detailBuckets?: [...],
  thicknessBuckets?: [...]}`. The default detail and thickness buckets are the
  historical Football Stadium resolver defaults now embedded in the document's
  `defaults` block (9 detail buckets from 0.12 m/0.12 m to the open 8 m tail,
  7 thickness buckets from 7.0 m/8.0 m to 0.0 m/0.05 m). Detail buckets accept
  `{max, minSize}` (`max` optional only on the last bucket) or flat
  `[threshold, minSize]` pairs. Thickness buckets accept `{min|minThickness,
  minSize}` records or flat `[min, minSize]` pairs. `painterScale` defaults to
  `1.0`, the real-world one-triplanar-texture-cycle-per-metre convention
  (`OpenWorldTerrainConfig::kTextureUvScale`), and is also read from the
  stadium model programs' `defaults.painterScale`; `painterScale` and `tile`
  must be positive and all numeric defaults are finite.
- `limits`: optional overrides `{maxParseDepth, maxParseNodes, maxEvalDepth,
  maxEvalSteps, maxCallDepth, maxArrayLength, maxLoopIterations, maxStamps,
  maxInstances}`. Expression limits default to 128 parse depth, 16384 parse
  nodes, 256 eval depth, 10,000,000 eval steps, 64 call depth and 100,000
  array length; execution limits default to 1,000,000 loop iterations, 100,000
  stamps and 2,000,000 instances/repeat counts.
- `constants`: name -> JSON literal (number/bool/string/array/record),
  exposed as top-level variables; nested fields via `.field`.
- `materials`: name -> `{base: int (or index: int), procedural?: true,
  hsv?: [h,s,v], impostorTint?: [r,g,b], contourRainbow?: {...}}`.
  `procedural` defaults to true (procedural MSB brush); `hsv` defaults to
  `[0, 0.5, 0.5]`; `impostorTint` defaults to white. Environment
  `VULKAN_SCENE_LOADED_MATERIALS` forces every program material to its loaded
  brush base instead. Optional `contourRainbow` adds appearance-only,
  position-aware continuous rainbow shading: `{center?: [x,z],
  halfExtents: [hx,hz], cornerRadius, hueOffsetDegrees?,
  sourceBaseHueDegrees?, brushSaturation?, brushValue?,
  impostorSaturation?, impostorValue?}` maps world XZ to a periodic
  rounded-rectangle arc-length hue shared by per-node SDF
  `ContourRainbowBrushPainter` HSV tints and per-instance impostor RGB tints
  (`src/geometry/sdf/operations/ContourRainbow.*`). For repeated props the
  hue sample snaps to each finite-repetition cell centre so all nodes of one
  propagated instance carry one constant tint while the hue remains continuous
  around the full contour. The stadium seat material uses this path with no
  change to seat geometry, instances, definitions or atlases.
- `brushes`: name -> `BrushEntry` JSON parsed with `brushEntryFromJson` and
  validated/compiled when `useComposite` is true (the generic codec and
  compiler paths; there is no C++ built-in brush catalog).
- `functions`: name -> `{params?: [names], expr?: "..."}` or
  `{params?: [names], steps?: [...]}`. Names must be valid identifiers and must
  not collide with built-ins or `resolvedDetail`/`thicknessDetail`; a function
  defines exactly one of `expr` or `steps`. Expression functions may be called
  as `fn(args)` / `call("fn", args...)`. Statement functions can call actions
  (`stamp`, `repeat`, `emitInstances`), use `let/set/if/for/return/break/
  continue/call`, and return any value.
- `steps`: array of statements. A step is `{op: "...", ...}` or a single-key
  shorthand `{"op": {...}}`. Ops:
  - `let {name, expr | value}` or `let {vars: {name: literal | {expr: ...}}}`
  - `set {name, expr | value}`
  - `if {cond, then: [...], else?: [...]}` (`cond` bool/expression string/
    `{expr: ...}`; `condition`/`body` are accepted aliases)
  - `for {var, from, to, step?, body: [...]}` (`index` aliases `var`; `step`
    defaults to 1)
  - `call {name, args?: [...]}`
  - `return {expr | value}`; `break`; `continue`
  - `stamp {shape, layer?, material?, tile?, minSize?, simplifier?, sdfBias?,
    label?}`
  - `repeat {shape|model, layer?, count|counts, spacing, origin?, transform?,
    material?, tile?, minSize?, simplifier?, sdfBias?, label?, impostor?}`
  - `emitInstances {count|counts, spacing, origin?, transform?, material?,
    impostor, layer?}`
- `impostors`: map or array of `{name?, layer, model: <shape>, boundsMin,
  boundsMax, linearAlbedo?, seed?, maxSteps?, surfaceEpsilon?,
  tileResolution?, handoffDistance?}`. One definition per layer; array entries
  require `name`. Defaults: `linearAlbedo` `[0.8,0.8,0.8]`, `seed` 0,
  `maxSteps` 56 (valid 1..4096), `surfaceEpsilon` 0.004 (positive),
  `tileResolution` 128 (valid 16..256), `handoffDistance` 0 (non-negative;
  `LayerImpostor` treats 0 as the engine-wide Settings hand-off distance).
  `boundsMax` must exceed `boundsMin` on every axis. Definitions referenced by
  `repeat`/`emitInstances` are baked into `LayerImpostor` assets after steps,
  bound by positional layer index, logged as `[SceneProgram] impostor ...`
  (including atlas bytes and `impostorDistance`) and returned sorted by
  positional layer index.
- `graphicsPolicy`: arbitrary object exposed through `graphicsPolicy()`
  (raw `geojson::Value`) and `graphicsPolicyValue()` (`ExpressionValue`
  record). The program runner does not interpret it; `MyApp` applies the
  recognized presentation keys after the headless preset for any program
  document: `droplets`, `windParticles`, `windRaymarch`, `vegetation`
  (`true` selects `GrassMode::Sdf` with `vegetationEnabled=false`; `false`
  selects `None` and disables `sdfVegetation`), `grassMode`
  (`"sdf"`/`"bladed"`/`"none"`), `displacement` and `tessellation`.
  Explicit headless env overrides win: `VULKAN_DROPLETS`/`VULKAN_NO_DROPLETS`,
  `VULKAN_WIND_RAYMARCH`, `VULKAN_DISPLACEMENT`, `VULKAN_TESSELLATION` and
  `VULKAN_GRASS_MODE`/`VULKAN_GRASS`/`VULKAN_NO_VEG`. Unknown keys are preserved as metadata (the
  Football Stadium document retains a `windRaymarchDebug` flag).
  `proceduralMaterialBases` is read from top-level first, then
  `graphicsPolicy.proceduralMaterialBases`; `MyApp::prepareLoadOptions()`
  warms those source bases in the procedural cache before content build for
  every program document.

### Field conventions

- Shape fields take JSON numbers/arrays, expression strings (`"x * 2"`) or
  `{expr: "..."}` / `{value: literal}`. Name fields (`layer`, `material`,
  `label`, `text`, `fontPath`, `brush`) treat a plain string as a literal and
  accept `{expr: "..."}` for dynamic values.
- Shapes: `{type: "box", ...}` or shorthand `{box: {...}}`. Types: `box`
  (`center` or `min`/`max`, `half`, yaw/pitch/roll deg or yawRad with
  `yawDeg`/`pitchDeg`/`rollDeg` and rad variants), `sphere` (`center`, `radius`
  or `radii`), `capsule` (`a`, `b`, `radius`), `torus` (`center`, `radii:
  [major, minor]`), `cylinder` (`center`, `radius`, `height`, rotation),
  `taperedCapsule` (`a`, `b`, `radii` or `r1`/`r2`), `roundedBox`
  (`center`/`min`/`max`, `half`, `radius`, rotation), `stadiumBowl`
  (`outerHalfExtents`, `outerCornerRadius`, `innerHalfExtents`,
  `innerCornerRadius`, `halfHeight`, `position`/`center`, rotation),
  `terracedStand` (`innerHalfExtents`, `innerCornerRadius`, `rowCount`,
  `treadDepth`, `rowHeight`, `baseHeight`, position, rotation), `stadiumRoof`
  (`outerHalfExtents`, `outerCornerRadius`, `innerHalfExtents`,
  `innerCornerRadius`, `halfThickness`, position, rotation), `goalNet`
  (`halfExtents`, `cordRadius`, `cellSize`, position, rotation), `composite`
  (`brush`, `position`, `rotation` deg `[yaw,pitch,roll]` or
  `yaw/pitch/roll/yawRad`, `scale` number or vec3), `finiteRepeat` (`shape`,
  `counts`, `spacing`, `origin`, `transform`), `multiUnion` (`shapes`), `text`
  (`text`, `fontPath`, `heightMeters`, `widthMeters`, `depthMeters`,
  `position`, `rotation`/`euler` radians (TextObject convention), `rotationDeg`,
  or yaw/pitch/roll deg).
- `transform` fields: `translate` or `position` (not both), `scale` positive
  scalar/vec3, and either `rotation`/`rotationDeg`/`rotationRad` (Euler vec3)
  or per-axis `yaw`/`yawDeg`/`yawRad` + `pitch`/`pitchDeg`/`pitchRad` +
  `roll`/`rollDeg`/`rollRad` (degrees unless suffixed `Rad`).
- Composite placement uses the same rigid-placement arithmetic the editor uses
  for placed graphs (`translate = position + rot*(p.translate * scale)`,
  `rot = normalize(rot * p.rot)`, `scale *= scale`), generalized to a
  component scale; the outer composite graph has no transform node.
- `repeat` emits one `FiniteRepetitionDistanceFunction` stamp for the child
  shape in the lattice frame `Transformation(scale, translate, quat)` and, if
  `impostor` is present, count `LayerImpostorInstance`s at
  `translate + quat * (scale * (origin + index * spacing))`. Omitted `origin`
  is centered: `-0.5 * (counts - 1) * spacing`. Instances are emitted in `ix`
  outer, `iy`, `iz` inner order; `transform.scale` must be uniform when
  impostor instances are requested. `emitInstances` emits only instances (no
  SDF stamp) and requires an `impostor` object.
- `impostor` emission object: `definition` or `name` (the definition name),
  optional `normal` vec3 (default up), `yaw`/`yawDeg`/`yawRad` (only one;
  defaults to the transform yaw), `scale` positive (default 1, multiplied by
  the uniform lattice scale), `sway` (default 0, rigid) and `tint` vec3
  (falls back to the material's `impostorTint` then white). A `repeat` with an
  impostor definition requires its resolved `layer` to match the definition's
  `layer`; one impostor asset can be bound per layer.
- Detail policy: explicit `minSize` wins; otherwise `stamp` uses
  `resolvedDetail(tile)`, additionally clamped by `thicknessDetail(2 *
  minHalf/radius)` for box/capsule/taperedCapsule/roundedBox; `repeat` uses
  `resolvedDetail(tile)`. Both helpers are callable from expressions, with
  optional bucket arrays as a second argument.

## Execution limits and behavior

- Expressions are parsed once per unique source into the evaluator's AST
  cache; `SceneProgram::parse` also syntax-checks all program expressions up
  front.
- Scalar/vector finite checks run after every evaluation; unknown
  variables/functions/materials/layers/brushes, malformed shapes, arity/type
  errors, division by zero and non-finite results produce contextual errors.
- Loop iterations (`maxLoopIterations` total), stamps (`maxStamps`) and
  instances/repeat counts (`maxInstances`) are bounded.
- Output order is deterministic: ordered records/vectors, authored material/
  brush/function order, sorted impostor bindings and sorted label log order.
- A runtime error after some steps have already stamped leaves those partial
  octree edits in place; parse/static-reference errors and missing-layer
  errors fail before resetting layers. SceneProgramScene reports the error via
  `error()` and stderr, with `layerImpostors()` empty on failure.

## Tests

- `scripts/test_scene_program.sh` (`tests/scene_program_test.cpp`, 176 checks,
  0 failures) covers the expression engine, user functions/actions, shapes,
  composites, finite repetition, impostor baking/instances, layer reset,
  `VULKAN_SCENE_LOADED_MATERIALS`, determinism and error handling.
- `scripts/test_football_stadium_scene.sh` (`tests/football_stadium_scene_test.cpp`,
  98 checks, 0 failures) loads the built-in stadium through `SceneProgramScene`
  and checks the compact program counts, octree/node budget, 6,000 seat
  instances with one shared atlas at 15 m hand-off, unchanged placement hash,
  full-period contour rainbow hue sectors on both SDF leaf HSV data and
  impostor tints, and deterministic rebuild.
- `scripts/test_football_stadium_sdf.sh` (`tests/football_stadium_sdf_test.cpp`,
  171 checks, 0 failures) parses the eight brush definitions from
  `sceneConfiguration.program.brushes` via `BrushEntryJson` and covers the
  stadium SDF fields and generic SDF impostor baker.
