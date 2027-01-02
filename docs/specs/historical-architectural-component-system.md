# Historical Architectural Component and Geometry System (TASK A3)

This specification defines the reusable, Vulkan-free architectural component
system added in TASK A3 on top of the existing `ArchitecturalComponents`,
`ReligiousComponents`, `ArchitecturalPlan`, `.vkmodel` and `ModelDocument`
pipeline. It does not introduce a second geometry pipeline, primitive
interpreter, model format, octree, city layout or renderer path. All components
emit ordered `ArchitecturalPrimitive` operations into an existing
`ArchitecturalPlan` in the plan-local frame, and all generators still export
through `ArchitecturalPlan::serializeModelDocument()` / `ModelDocument`.

## 1. Component architecture and contract

### 1.1 Shared files

| File | Responsibility |
|---|---|
| `src/world/civilizations/ArchitecturalComponents.hpp` | Public reusable component API, nested parameter structs, emission result and legacy helper declarations. |
| `src/world/civilizations/ArchitecturalComponentSystem.cpp` | Family implementations: foundations/floors/thresholds, walls/corners/intersections/ends, opening cuts/details, arches/portals/arcades, columns/piers/pilasters, roof assemblies, stairs/landings/railings, facade composition, ornament. |
| `src/world/civilizations/ArchitecturalComponents.cpp` | Low-level primitive append helpers and backwards-compatible legacy wrappers (now delegating to the shared implementations where geometry is common) plus domain features (chimney, balcony, veranda, hearth, espigueiro, eira, cistern, azulejo bench, fountain, half-timbering, outbuilding wing). |
| `src/world/civilizations/ArchitecturalComponentStyle.hpp` | Single compact component-style value object (`arch`, `column`, `cornice`, reveal/panel/frame flags and density) populated from the existing residential/religious profiles by their catalogs. |
| `src/world/civilizations/ReligiousComponents.{hpp,cpp}` | Religious-specific compositions (portal wrapper, rose window, stained/arched windows, buttresses, flying buttresses, towers, bell gables, domes, vault ribs, altar, choir stalls, pulpit, pews, cloister, monastic range) built on the shared components and shared style adapter. |

### 1.2 Contract

Every new component returns:

```cpp
struct Emission {
    std::size_t firstIndex;   // first primitive index appended to the plan
    int primitiveCount;       // number appended (0 on invalid input)
    int warningCount;         // diagnostics appended to plan.warnings
    bool valid() const;       // warningCount == 0 && primitiveCount > 0
};
```

- **Input:** destination `ArchitecturalPlan`, local placement/dimensions in
  metres, semantic `ArchitecturalMaterialRole`s and optional explicit
  parameters. Components never inspect generator configuration or global state.
- **Output:** append-only, deterministic ordered `ArchitecturalPrimitive`
  records with stable `group` / `label` metadata. No random numbers, unordered
  maps or pointer-order iteration are used.
- **Diagnostics:** invalid (zero, negative, non-finite, out-of-range,
  incompatible) parameters emit zero primitives for that call, increment
  `warningCount`, and append `component-warning:<component-id>: <message>` to
  `plan.warnings` where the offending condition is known before emission.
  `ArchitecturalPlan::warnings` is already part of the plan JSON schema (no new
  schema field).
- **Validation:** `ArchitecturalValidator` (residential) and
  `ReligiousArchitectureValidator` enforce primitive validity/metadata,
  opening record ↔ wall cut agreement, cut penetration through the host wall,
  roof coverage/support, column base/shaft/capital continuity and floor
  support, stair step monotonicity/continuity/landing elevation and portal
  cut/jamb/head/door coherence.

## 2. Coordinate, dimension, facing and offset conventions

The plan-local frame is unchanged: metres, `+Y` up, `X` east, `-Z` north,
`+Z` south.

| Convention | Definition |
|---|---|
| Primitive centre | All box/prism/pyramid/cylinder/ellipsoid `center` values are primitive bounding centres unless a parameter comment says `base bottom centre`; `ArchitecturalPrimitive::Pyramid::center` remains the base centre. |
| Component anchors | `FoundationParams::center` = footprint centre at the bottom of the footing (`y = baseY`); `FloorParams::center` = slab geometric centre; `ThresholdParams::center` = bottom centre at floor level; `WallParams::center` = wall run midpoint in X/Z with `y = wall base elevation`; `WallCornerParams::center` = outer corner point with `y = wall base`; `ArchParams::center` = opening bottom centre; `ColumnParams::base` = bottom centre of base; `RoofParams::center` = footprint centre with `y = wallTop`; `StairParams::start` = first riser bottom centre at base elevation; `FacadeParams::origin` = wall plane midpoint with `y = wall base`; `OrnamentParams::center` = geometric centre for linear/panel elements and base bottom centre for finials/portal ornament rows. |
| Axes/alongX | `alongX == true` means the element's length/run is along `+X` with wall normal `Z`; `alongX == false` means along `+Z` with wall normal `X`. Arcade `start`/`end` must be axis-aligned; diagonal arcades are rejected with a diagnostic. |
| Facing / outward | Existing `ResidentialOpening::WallSide` convention: South `+Z`, North `-Z`, East `+X`, West `-X`; a south/east opening leaf/glass is deep-set toward the interior (`-outward`). `PortalParams::westFacing` places the portal outward normal toward `-Z` (west) when true, `+Z` otherwise. `FacadeParams::side` selects the exterior normal and wall run axis. |
| Positive offsets | `eaveOverhang`, `footingOverhang`, `plinthOverhang`, `baseProjection`, `capProjection`, `ringProjection`, `corniceProjection`, `pilasterProjection` are positive distances outward from the nominal surface; offset components are added symmetrically in the wall normal where the component has no facing side (e.g. mouldings/cornices), or along the explicit outward direction for facade/portal/jamb/sill details. |
| Wall thickness | `WallParams::thickness` is the full wall depth; opening cuts use `opening.wallThickness + 0.24 m` so the cut passes completely through the wall; facade/sill/trim depths include their projection beyond the wall plane. |
| Floor/wall top | `FoundationParams::floorY` is the finished floor and wall base elevation; roof `center.y` is the supporting wall-top elevation. Gable/hip/flat roofs have their lowest supporting surface at `center.y` (no hidden gap). |
| Opening placement | `ResidentialOpening::center` is the sill/bottom centre on the wall plane; width is along the wall run; height is bottom to top/arch apex; `sillHeight` is metadata from floor to sill. Cuts are centered at `center.y + height/2` (rectangular) or springing-based (arched) and extend by exact clear width/height. |
| Rotation | No competing transform exists. Components use the existing `ArchitecturalPrimitive::rotationDeg` field (`x = yaw` about Y, `y = pitch` about X, `z = roll` about Z; existing `Transformation` yaw→pitch→roll order). Arch voussoirs, rotunda spokes, gable verges and rails compute their rotation in this existing field only. |
| Attachments | Roof assemblies sit on the wall top; chimney bases are supplied at roof/wall top by the caller; balconies attach at floor elevation outside the facade; stairs start at the lower elevation and land at `start.y + floorRise`; columns require a floor/foundation top under the base; openings cut walls emitted earlier and details are added after cuts (so later-added elaborate trims are not subtracted). |

## 3. Parameter contracts and families

All parameter structs are nested public PODs in `ArchitecturalComponents`
(`FoundationParams`, `FloorParams`, `ThresholdParams`, `WallParams`,
`WallCornerParams`, `OpeningParams`, `ArchParams`, `ArcadeParams`,
`PortalParams`, `ColumnParams`, `RoofParams`, `StairParams`, `FacadeParams`,
`OrnamentParams`) with documented defaults; they carry only local dimensions,
positions, material roles, style parameters and stable IDs.

### 4.1 Foundations/floors

`addFoundation`, `addFloorSlab`, `addThreshold`. Emits stepped or single
footing, one or more plinth courses (`plinthCourses`), an inner floor slab
(`floorSlab`, sized by `wallThickness`) and threshold slab/nosing with stone
trim/floor roles. Rejects non-positive footprint/thickness, floor below or
equal to footing top, footprint not wider than two wall thicknesses, negative
overhangs/courses.

### 4.2 Walls/structural sections

`addWall`, `addWallCorner`, `addWallIntersection`, `addWallEnd`. Straight walls
support material roles, base/cap courses, engaged pilasters (two-sided, order
metadata) and arbitrary `alongX`. Corners emit alternating interlocking quoin
blocks (course count/height, `signX/signZ` outward quadrant); intersections
emit a junction pier; wall ends emit return piers. Rejects zero/negative
length/height/thickness, non-positive projection, invalid signs.

### 4.3 Openings/doors/windows

`addOpeningCut`, `addOpeningDetailsEx`, `addOpeningAssembly` build on
`ResidentialOpening` and preserve opening IDs/cuts. Cuts are separate
`openings-cut` primitives with label equal to `opening.id`; arched cuts add a
`<id>-head` head cut (cylinder for semicircular/horseshoe, ellipsoid for
pointed/segmental). Details add deep-set reveal linings, stone jambs/lintels,
sills, timber single/double leaves with battens/astragal, glass/arched glass
head, timber window frames, mullions/transoms, shutters and lattice bars,
thresholds, optional flushed balcony-door transition (slab/rail/balusters) and
pointed/horseshoe/round arch rings. Shutters are emitted outside the wall face;
leaves/glass are inset near the interior face. An arched opening whose
dimensions cannot geometrically fit a valid head cut is rejected or falls back
to a rectangular cut with an explicit component warning (never silent).

### 4.4 Arches/portals/arcades

`addArch`: kinds Flat, Semicircular, Pointed, Segmental, Horseshoe. For curved
forms, emits the exact wall cut (rectangular lower part + cylinder/ellipsoid
head cut), discrete radial voussoir boxes with true ring depth/chord,
optional outer archivolt layer, impost blocks at springing and keystone. The
curved arch profile is necessarily a discrete-block approximation of the
continuous SDF wall (documented limitation); SDF vocabulary is not extended.
Pointed arches use a two-centred circular arc for voussoirs and an elliptical
head cut; segmental arches use a circular segment for voussoirs and an
elliptical cut; horseshoe arches use a >180° circular arc and circle cut.
`addPortal` composes cut, voussoir/archivolt ring, jambs, lintel/tympanum,
double/single timber leaves, entrance steps and optional portal ornament row
and records a `ResidentialOpening` (`main-portal`) when requested.
`addArcade` repeats columns and arches for `bays` intervals with common
entablature and stable per-bay labels.

### 4.5 Columns/piers/supports

`addColumn`, `addPilaster`, `addPier` and `addColumnRow`. Every column order
(None, Tuscan, Doric, Ionic, Corinthian, Composite, Romanesque, Gothic,
Manueline, Baroque, Islamic, TimberFrame) emits distinct base (plinth +
moulding), shaft (round/square, optional colonnettes/rings/bands) and capital
(echinus/bell tiers, abacus and order-specific volutes/leaves/tiers), with
separate base/shaft/capital roles and continuous vertical stack. Short columns
that cannot carry base + capital proportions are rejected.

### 4.6 Roof assemblies

`addRoofAssembly` supports Gable, SteepThatch, Hip, FlatTerrace (parapet +
terrace paving + tile copings) and CrossGable (perpendicular crossing gable
with overlap and roof-transition flashing). Gable/thatch forms sit exactly on
`wallTop`, add eave fascia, ridge cap and four slope-following gable verge
boards; hip adds eave cornice/apex cap; flat terrace adds slab/parapet/copings.
Material roles distinguish roof tile/slate/thatch vs trim/wall/terrace. Rejects
invalid pitch, span/length, overhang and flat parapet geometry. `addRoof` is the
profile-driven wrapper used by residential generation.

### 4.7 Stairs/circulation

`addStair` emits individual step boxes (auto step count from `maxRiser` or
explicit), a top landing (`landingLength`, `landingThickness`) whose top equals
`start.y + floorRise`, and optional railings (sloped handrails on both sides,
posts). Direction is normalized horizontal; vertical or zero direction, zero
rise/width/run, invalid landing/rail dimensions are rejected. Existing
`addInteriorStair`/`addExternalStoneStair` delegate to this shared
implementation; the external stair keeps its stone parapet detail.

### 4.8 Facade composition

`addFacadeComposition` composes wall (optional), upper-wall material
transition skin, engaged pilasters, opening-aware string courses (split
around `ArchitecturalPlan::openings` intervals so a band never crosses a
door/window), frieze, layered cornice, azulejo panels (skipped where an opening
overlaps the panel rectangle), and quoin strips. It consumes only facade
dims/axis/style/roles and the plan's existing opening records.

### 4.9 Ornament

`addOrnament` and named wrappers (`addCornice`, `addStringCourse`,
`addMoulding`, `addFrieze`, `addStoneBand`, `addAzulejoPanel`, `addFinial`,
`addRoofEdge`, `addPortalOrnament`) provide multi-layer mouldings, dentils,
frieze relief motifs, azulejo panel field/border/pattern tiles, finials
(base/stem/orb/tip) and roof-edge crockets/pinnacle rows. Repeated motif counts
scale with `density`/`length` and are bounded (`<= 24` per element) so detail
density is meaningful rather than arbitrary primitive inflation.

## 4. Metadata and identity

Every emitted primitive keeps existing `group` (validator-compatible families
such as `walls`, `roof`, `openings-cut`, `doors`, `glazing`, `columns`,
`portal`, `tower`, `dome`, `cloister`, `monastery`, `altar`, etc.) and uses a
stable hierarchical `label` path: e.g. `walls/storey-0/wall-south/wall`,
`facade/south/pilaster-02/base`, `portal/main/voussoir-07`,
`arcade/east/bay-03/column/shaft`, `roof/nave/ridge-cap`,
`cloister/arcade/north/bay-02/arch/voussoir-..`,
`nave/east-wall/window-bay-02/glass`. Index suffixes are zero-padded
(`twoDigits`) and deterministic. Opening cut labels remain exactly the opening
ID (`main-portal`, `door-N`, `interior-door-N`, etc.) so existing validation
and serialization keep their contract. No `box-1`/`detail-3`-style anonymous
labels are emitted by the new components.

## 5. Style/profile integration

`ArchitecturalStyleProfile` and `ReligiousArchitectureProfile` each carry one
`ArchitecturalComponentStyle componentStyle` populated by the existing
`ArchitecturalStyleCatalog` / `ReligiousStyleCatalog` from their existing
style, region, typology and feature fields. This is the single style source of
truth; there is no second style database.

- Residential: Roman classical → semicircular arches, Tuscan columns, classical
  cornice/string courses/pilasters; Renaissance/Neoclassical → semicircular,
  Composite/Ionic/Corinthian columns, pilasters, frieze/cornice; Baroque →
  semicircular (rococo segmental), Baroque cornice, azulejo panels, pilasters;
  Portuguese Romanesque/Gothic/Manueline → round/pointed/Manueline orders,
  quoins/string courses/portal ornament; Islamic/Mudéjar → horseshoe arches,
  Islamic column order/cornice, azulejo panels; medieval half-timbered →
  flat timber-frame columns, no stone quoins/pilasters; modern → flat,
  modern cornice, no pilasters/quoins/string courses; Portuguese vernacular
  regions set whitewash/stone quoins, Alentejo/Algarve/Ribatejo/Estremadura
  azulejo panels, Minho/Beira/Douro/Trás-os-Montes stone corners and regional
  wall/roof roles.
- Religious: Romanesque → semicircular/Romanesque order; Gothic → pointed/Gothic
  order/quoins; Manueline → pointed arches, Manueline columns, azulejo panels,
  double doors; Baroque → semicircular, Baroque order, azulejo panels, double
  doors; Italian Renaissance → semicircular/Corinthian/classical; Byzantine →
  semicircular/Composite; Islamic/Mudéjar/Mosque/Synagogue → horseshoe arches,
  Islamic order/cornice, azulejo panels. Profiles that cannot express an arch
  type (e.g. a short opening below the required spring/head geometry) fall
  back explicitly with diagnostics; no unsupported style is silently
  substituted.

## 6. Validation rules

Both validators keep their existing historical/material/regional checks and add:

1. Every primitive valid, finite and carrying non-empty group/label metadata.
2. Opening record ↔ cut: matching main cut label `<id>` (plus optional
   `<id>-head`); union cut bounds cover full opening width/height; the main cut
   covers the lower pane; a wall-like host primitive must exist at the opening
   and the cut must pass through the host wall's full thickness (no solid wall
   left across a window); height must fit the wall; exterior openings must lie
   within wall bounds (residential).
3. Roof coverage of footprint/nave and support at wall top (existing checks
   preserved; new roof assemblies satisfy them exactly).
4. Column/pilaster/view base-shaft-capital continuity (`/base`, `/shaft`,
   `/capital` labels) and, for `columns` group, support by an underlying
   floor/foundation primitive.
5. Stairs: sequential step indices, strictly increasing step elevations,
   overlapping consecutive treads, positive rise, landing elevation equal to
   top step and landing connected to top step.
6. Religious portal coherence: `main-portal` cut exists, left/right jambs
   flank the cut, lintel/arch ring/keystone reaches above the cut and a door
   leaf exists.

## 7. Serialization compatibility and determinism

- No `ArchitecturalPrimitive`/`ArchitecturalPlan` JSON schema change: existing
  fields (`shape`, `operation`, `material`, `center`, `size`, `rotationDeg`,
  `tileSize`, `simplifier`, `group`, `label`) and `openings`/`rooms`/`warnings`
  are reused. `.vkmodel` remains `vulkan-model` v1 with the same operation
  schema; ModelDocument validation is run on every new component/plan.
- Existing `ArchitecturalPlan::fromJson`/`toJson`, `serializeModelDocument`,
  `ModelDocument::stamp`/`stampInto`, A1 `BuildingRequest`/resolver and A2
  placement/batch/multi-root APIs are untouched; direct generator/lab APIs
  remain source-compatible.
- All loops use integer indices, sorted `std::map`/`std::set` where aggregation
  is needed and deterministic order; identical request/config/seed yields
  identical `contentHash()` and serialized JSON.

## 8. Performance and octree budget

Components add primitives but reuse the existing LOD/tile/simplifier fields;
callers keep existing `detailLevel` clamps. Dedicated measurements reuse
`BuildingBatchStamper::preflight`, `Octree::estimatedBytesPerNode()`,
`BuildingRootBudget`/`MemoryBudgetController` headroom and
`Octree::memoryStats()`; no second cost accounting exists. Measured values for
representative scenarios and stamped houses/chapels are recorded in
`docs/reports/historical_architectural_component_system_implementation.md` and
`logs/historical-city-task04/measurements/architectural_components_measurements.json`.

## 9. Future generator consumption

New generators (not part of A3) should consume these components directly:

1. Build local dims/anchors from the request/profile; resolve material roles
   through existing `ArchitecturalMaterialRole`/`ArchitecturalMaterialMapping`.
2. Populate style via the existing catalogs (or pass an explicit
   `ArchitecturalComponentStyle`) — never duplicate style tables.
3. Emit walls/foundations first, then opening cuts, then opening details,
   roofs/stairs/columns/facade composition/ornament in deterministic order.
4. Check `Emission::valid()`/`warningCount` and surface diagnostics; do not
   silently swallow invalid parameter warnings.
5. Keep opening records and cut labels aligned, and run the existing
   validator (`ArchitecturalValidator` or `ReligiousArchitectureValidator`) plus
   `.vkmodel` `ModelDocument::validate()` before returning the plan.
