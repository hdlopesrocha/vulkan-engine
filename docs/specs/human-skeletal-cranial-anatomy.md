# Human skeletal reconstruction, dentition, cranial/brain anatomy and skeletal profiles

This specification covers the complete adult skeletal reconstruction upgrade of
the Human Character Studio: shared anthropometric male/female/custom profiles,
complete bone inventory and geometry, vertebral column and discs, individual
ribs/costal cartilages/sternum, shoulder girdle, pelvis, skull and facial
skeleton, permanent and optional primary dentition, internal brain anatomy,
skeletal visualization modes and Validation Studio controls.

## Authoritative profile model

`CharacterAnatomyProfile` persists two new blocks:

- `skeletal` (`SkeletalMorphology`): `preset` (`custom`, `male`, `female`),
  robusticity (`0.80..1.20`), shoulder/clavicle/thoracic width/depth/length
  scales, independent humerus/forearm/hand/femur/tibia/foot length scales,
  pelvic width/depth/inlet-AP/inlet-transverse scales, `subpubicAngleDeg`
  (55..110), `iliacFlareDeg` (4..28), sacrum width/length/tilt, ischial
  tuberosity spacing, acetabular spacing/anteversion, femoral neck angle/head
  scale, cranial length/width/height, facial width/height, forehead slope,
  brow ridge, chin projection, brain length/width/height/volume scales,
  `asymmetry` (-1..1), `ageYears` (18..85) and `variationSeed`.
- `dental` (`CharacterDentalProfile`): `permanentDentition` (default true),
  `primaryDentition` (default false), `thirdMolarsPresent` (default true),
  `visibleTeethMask` (32 bits, default all), `archWidthScale`,
  `toothSizeScale`, `spacingScale`, `rotationVariationDeg`, `overjetMm`,
  `overbiteMm`, `variationSeed`.

Missing blocks default to the backward-compatible neutral custom profile and
complete permanent dentition. Both blocks sanitize, validate, serialize
deterministically and participate in `CharacterAnatomyProfile::contentHash()`.
Anatomy profiles use explicit schema versioning: current schema `3` is migrated
from legacy schema `1`/`2` (including positional skin-region arrays and
generation metadata defaults) by `CharacterAnatomySchema` before parsing; see
[`human-anatomy-persistence.md`](human-anatomy-persistence.md).
`applySkeletalPreset(preset)` loads the centralized population-based reference
table and sets the reference stature (male 1.76 m, female 1.62 m, custom
1.75 m) while preserving independent user edits. `character.applySkeletalProfilePreset`
in the controller applies a preset through the normal edit pipeline.

Centralized metric getters on `SkeletalMorphology` (metres/degrees at a given
stature): external head width/height/length, neurocranium dimensions, cranial
cavity dimensions, brain width/height/length and volume (litres), shoulder
joint width, thoracic width/depth, ribcage length, pelvic inlet AP/transverse,
pelvic outlet AP/transverse, sacrum width/length, ischial-tuberosity spacing,
acetabular spacing, femoral head diameter, humerus/forearm/femur/tibia/hand/
foot lengths. Preset targets (population-based, statistical rather than
universal rules) include: male broader shoulder/thoracic girdle, greater bone
robusticity, larger brow ridge/chin, narrower android pelvic inlet, closer
ischial tuberosities, steeper iliac wings, shorter subpubic angle, longer/
narrower sacrum; female broader gynecoid inlet/outlet, wider iliac flare,
wider subpubic arch, wider ischial/acetabular spacing, shorter/wider sacrum,
smaller average stature/robusticity and smaller average femoral head.

## Skeleton and morphing

`CharacterSkeleton` owns the neutral calibrated 1.75 m rest table and a
`CharacterSkeleton(SkeletalMorphology, statureMeters)` constructor that warps
all rest joints/axes deterministically from the same profile. Existing 133
bone identifier values/keys are preserved exactly; 104 appended stable
identifiers cover: `Coccyx`; `Cervical4..7`, `Thoracic4..12`, `Lumbar4..5`;
`Left/RightRib1..12`; 21 cranial/facial bones (`Frontal`, paired parietals,
`Occipital`, paired temporals, `Sphenoid`, `Ethmoid`, paired zygomatics,
maxillae, nasals, lacrimals, palatines, inferior nasal conchae, `Vomer`);
`Hyoid`; paired `Malleus`/`Incus`/`Stapes`; paired `Ilium`/`Ischium`/`Pubis`;
all 8 carpals per side (`Scaphoid`, `Lunate`, `Triquetrum`, `Pisiform`,
`Trapezium`, `Trapezoid`, `Capitate`, `Hamate`); and all 7 tarsals per side
(`Talus`, `Calcaneus`, `Navicular`, `Cuboid`, `Medial/Intermediate/Lateral
Cuneiform`). Total stable IDs: 237, representing the 206-bone adult count plus
legacy primary/grouping anchors. Anatomical variation (sesamoids, third
molars, sacrococcygeal fusion, costal cartilage counts, ossicle fusion) is
documented in the report.

The shared rest-space warp (`SkeletalMorphology::warpPoint`) uses piecewise
linear vertical scaling preserving stature at the vertex (foot/ankle, knee,
hip, chest/shoulder, neck, head/vertex) and region-specific horizontal
affines (craniofacial, neck, thoracic/clavicular-scapular girdle, abdomen,
pelvis, arm/forearm/hand and leg/foot chains, limb robusticity, left/right
asymmetry). Legacy soft-tissue, facial, hand/foot, nail and hair primitives
are warped before their bone delta; dynamic muscle/tendon/fascia rest paths and
attachments are warped in rest space and re-expressed through bone deltas;
detailed bone, dental and brain geometry is generated directly in the morphed
skeleton rest frame. `CharacterInstance::initialize` constructs the skeleton
from the profile and `setAnatomyProfile` rebuilds it (preserving joint
constraints) only when skeletal morphology/stature changes. Landmark
generation warps through the same skeleton profile so bony landmarks, muscle
origins/insertions and skin stay coherent for every profile and pose.
`BiomechanicalPoseSolver` distributes spinal follow-through across all 7
cervical, 12 thoracic and 5 lumbar segments and retains coupled
scapulothoracic, forearm pronation and patellar motion.

## Skeletal geometry

`CharacterSkeletalGeometry::build(skeleton, profile)` emits analytic SDF
primitives in the morphed rest frame (no meshes, no new primitive kinds);
every stable bone ID has bone-layer geometry:

- Skull (Task 02, `CharacterCraniofacialGeometry::build`): unified
  `kSkullBone` smooth-union craniofacial shell with curved-plate frontal,
  parietal, occipital and temporal vault plates, shallow sagittal/coronal/
  lambdoid sutural cuts, a genuine subtractive cranial cavity enclosing the
  brain envelope, a broad basicranial floor, brow/glabellar ridge, orbital
  roofs/rims/floor/lateral walls, subtractive quadrilateral orbital cavities
  with apex/optic-canal cuts, thin hard-min medial orbital wall plates and
  concave posterior sphenoid walls (`kSkullInternal`), curved nasal bone
  plates, piriform aperture, left/right nasal passages with midline septum/
  vomer, ethmoid cribriform and superior/middle/inferior conchae, continuous
  hard palate/palatine plates, curved maxilla/zygomatic plates with
  infraorbital foramina, flattened superelliptic zygomatic arches, sphenoid
  body/wings/pterygoid plates, temporal/mastoid/styloid/acoustic-meatus and
  mandibular-fossa region, occipital base with genuine foramen magnum and
  occipital condyles, and a broad-plate mandible with ramus/angle/condyle/
  coronoid/open mental notch and mental/mandibular foramina; hyoid body/horns
  and differentiated malleus/incus/stapes keep distinct bone identities.
  Per-bone IDs stay stable; CSG uses a controlled 32-cut-per-domain CPU/GPU
  capacity with explicit truncation reporting.
- Brain: bilateral hemisphere groups with recessed lobe cores and procedural
  gyral swept ribbons (4 superior + 5 lateral arcs per hemisphere), cerebellar
  hemispheres with transverse folia ribbons, three midline vermis folia, and
  midbrain/pons/medulla brainstem inside the cranial cavity.
- Skin/soft tissue: body epidermis has nested `kSkinDermis` shells inset by
  regional epidermal thickness; resting muscle contour adapts torso/limb skin
  cross-sections to the 230 belly stations, activation modulates epidermis and
  dermis (`applyMuscleSkinContours`, clamped), and explicit-normal deltoid cap
  and trapezius yoke sweeps bridge neck/chest/shoulder/upper-arm skin.
- Visualization: 41 modes including `skin-skeleton`, `skin-muscles`,
  `muscles-skeleton` (controller visualization-only cutaways; seven facial CSG
  cuts unchanged); 288 validation cameras including the 21 Task 05 vertebral inspection views, 15 Task 06 thoracic cage views, 15 Task 07 pelvic-girdle views, 15 Task 04 shoulder-girdle views, 15 Task 08 upper-limb views, 15 Task 09 lower-limb views and 29 Task 02 craniofacial views + 35 Task 03 deep-validation views, `brain-posterior`, shoulder
  front/back/side/three-quarter and skeleton shoulder back/three-quarter.
- Spine: 7 cervical, 12 thoracic and 5 lumbar geometrically distinct
  vertebrae (C1 arches/lateral masses, C2 dens, bifid C2–C6 and prominent C7
  spinous processes, thoracic costal demi-facets/transverse facets, lumbar
  large bodies/facets/hatchet spinous processes), 23 annulus fibrosus +
  nucleus pulposus discs from C2–C3 through L5–S1 (none at cranio-cervical
  joints), five fused sacral segments with promontory, alae, auricular
  surfaces, hiatus cornua and apex, four-segment coccyx, and anterior/posterior
  longitudinal and ligamentum flavum paths. Neutral rest positions form
  cervical lordosis, thoracic kyphosis and lumbar lordosis.
- Ribs/sternum: 24 individual swept ribs with head/neck/tubercle/angle/body/
  anterior end and level-dependent length, lateral reach, drop and flat
  cross-section; ribs 1–7 true with costal cartilages to sternum notches,
  ribs 8–10 false joining the costal margin, ribs 11–12 floating; separate
  cartilage-style costal cartilages; manubrium/body/xiphoid sternum with
  sternal angle and xiphisternal junction.
- Shoulder: double-curved clavicle, scapula body with supraspinous/
  infraspinous fossae, spine, acromion, coracoid, glenoid socket, borders and
  angles; humeral head fitted to glenoid.
- Pelvis: calibrated male/female ilium (flared wing/crest/ASIS/AIIS/PSIS/
  auricular surface/acetabulum), ischium (body/spine/tuberosity), pubis
  (superior/inferior rami/body) with subpubic angle and ischial spacing from
  the profile, obturator membrane and pubic symphysis fibrocartilage.
- Upper limbs: humerus (head/anatomical neck/tubercles/shaft/deltoid
  tuberosity/capitulum/trochlea/epicondyles), radius (head/neck/tuberosity/
  shaft/distal head/styloid), ulna (olecranon/shaft/head/styloid), all 8
  carpals per side, 5 metacarpals with bases/shafts/heads (thumb saddle joint),
  and two/three phalanges per digit with bases/shafts/heads.
- Lower limbs/feet: femur (head/neck/trochanters/bowed shaft/linea aspera/
  condyles/patellar surface), patella, tibia (plateau/eminence/tuberosity/
  shaft/plafond/medial malleolus), fibula (head/shaft/lateral malleolus), all
  7 tarsals per side, 5 metatarsals, hallux sesamoids, two/three toe phalanges
  and plantar ligament arch support.

## Dentition subsystem

`CharacterDentitionGeometry` exposes `layoutPermanent`, `layoutPrimary` and
`build`. Each permanent tooth uses a stable `DentalToothId` (FDI 11–18, 21–28,
31–38, 41–48; 32 total) and `CharacterToothPlacement` with crown centre,
occlusal edge, root apex, local tooth axes/rotation and width/height/root
metrics. Maxillary teeth are attached to `Skull`, mandibular teeth to
`Mandible`. Arches follow maxillary/mandibular curves with arch width and
`FacialParameters.faceWidth`, tooth/arch/spacing scaling, deterministic
rotation/inclination variation, overjet (maxillary labial advance) and overbite
(maxillary incisal overlap). Morphology is class-specific: chisel incisors,
pointed long-root canines, bicuspid premolars (maxillary first premolar two
roots), multi-cusp molars (maxillary three roots, mandibular two roots),
occlusal grooves represented by cusp gaps. Layers/styles: enamel crown
(`TeethGums`/`Teeth`, legacy compatible) plus enamel edge/cusp detail
(`DentalEnamel`/`DentalEnamel`), dentin core (`DentalDentin`), pulp chamber and
root canal (`DentalPulp`), cementum root shells (`DentalCementum`),
periodontal ligament shells (`DentalLigament`), gingiva sweeps
(`TeethGums`/`Gums`) and alveolar bone ridges (`Bone`/`AlveolarBone`).
`thirdMolarsPresent=false` suppresses all four third molars without breaking
the arch; `visibleTeethMask` hides individual teeth; `primaryDentition=true`
with `permanentDentition=false` builds 20 deciduous teeth as an explicit
option.

## Brain and cranial cavity

`CharacterBrainGeometry` emits `AnatomicalLayer::Brain` primitives (style
`Brain`) fitting inside the cranial cavity envelope: bilateral cerebral
hemispheres with frontal/parietal/temporal/occipital lobe volumes in distinct
left/right surface groups (preserving the interhemispheric boundary),
cerebellar hemispheres plus vermis in the posterior fossa, and midbrain/pons/
medulla brainstem descending toward the foramen magnum. Dimensions/volume come
from the centralized morphology getters (adult envelope ranges width 130–145
mm, length 156–181 mm, height 88–110 mm, ~1.2 L reference at the profile's
reference stature). `Complete` rendering excludes the Brain layer; `Brain`,
`Skull and Brain` and skull-only modes inspect it inside the unmodified
external silhouette.

## Visualization modes and Studio UI

Appended visualization modes after the preserved 0..24 baseline:
`dentition` (`Dentition`), `dental-enamel`, `dental-dentin`, `dental-pulp`,
`dental-cementum`, `dental-ligament`, `brain`, `skull`, `spine`, `rib-cage`,
`shoulder-girdle`, `pelvis`, `skull-brain`. `characterVisualizationBoneAllowed`
restricts regional skeletal modes to their bone subsets; dental modes select
`Mouth` region and dental layers; `Brain` selects the Brain layer; `Skull and
Brain` selects Bone|Brain. `appendCharacterFieldBody` applies the optional
single-bone inspection filter (`setInspectedBone`). The Studio section
**Skeletal Profile, Dentition & Brain** exposes the skeletal preset selector,
all morphology sliders with live measured readouts, dental profile controls
including per-tooth visibility checkboxes, and inspection mode/bone buttons.

Interactive/headless profile selection: `VULKAN_HUMAN_ANATOMY_PROFILE=male|female|custom`
applies the preset in `HumanCharacterStudioController::configure` while
preserving scene camera/lighting for identical-view comparisons.

## Validation views, tests and performance

34 skeletal/dental/brain camera views append after the preserved 87-view
baseline plus Task 05 vertebral, Task 06 thoracic, Task 07 pelvic, Task 08 upper-limb and Task 09 lower-limb views, and 29 appended Task 02 craniofacial views (`CharacterAnatomyValidation::cameraViews` → 288 views, mirrored in
`assets/scenes/human-anatomy-validation.vkscene` and
`assets/scenes/human-character.vkscene`). The dedicated CPU suite is
`tests/human_skeleton_cranial_anatomy_test.cpp` via
`scripts/test_human_skeleton_cranial_anatomy.sh` (569 checks, 0 failures);
it measures both profiles at the same and reference statures plus custom
morphology, checks all bone IDs, ribs, vertebrae/discs, spinal curvature,
shoulder/pelvis/cranial/dental/brain dimensions, containment, occlusion,
serialization/migration, determinism, 64-slot packed style/layer word
round-trip, CPU/GPU word parity and performance budgets. The CPU benchmark
`scripts/bench_human_skeleton_cranial_anatomy.sh` writes
`logs/human-skeleton-cranial-anatomy-upgrade/measurement/benchmark.json`.
Visual evidence for male/female/custom profiles and all new modes is captured
in Maximum graphics mode under
`logs/human-skeleton-cranial-anatomy-upgrade/validation/` (one directory per
profile/mode/pose group with clean PNG frames, manifest, project and render
log) using identical cameras/lighting per profile and mode.

Rendering integration keeps the frozen `OCTREE_WATER_SHADE_PASS` branch
byte-identical to the baseline water SPIR-V. The material style enum (0--34 in Task 13; extended to 0--53 by Task 14 and
0--63 by Task 15)
is packed as `style + 64 * layer` in combined-field primitive word 3 `.w`
(group style/layer remain unpacked floats). Task 14 CPU styles 35--53 are
mapped by `characterMaterialShaderStyle()` to the existing 0--34 GPU palette
and shading families at group packing time; group meta.x carries that
compact GPU style, while meta.y carries `layer + 64 * trueStyle` so the CPU
mirror decodes the true style back with exact attribution parity. The flat
solid-shade SPIR-V therefore stays byte-identical to the 1,591,668 B baseline
below the 1,594,524 B RADV cold-compile crash size and cold-compiles
successfully. Hard budgets remain:
combined-field packed words <= 65,536 vec4 (1 MiB) and total primitive
collection < 2,400.

The 62-layer `visibleLayerMask` is serialized as an exact decimal JSON string because float64 integer precision ends at 53 bits; `fromJson()` still accepts legacy numeric masks.

### Task 10 complete skeletal integration validation
Task 10 integrates all skeletal region builders on the shared 237-bone rest hierarchy and validates the complete system through `scripts/test_human_skeleton_complete_integration.sh` (`tests/human_skeleton_complete_integration_test.cpp`, 167 checks): deterministic region inventory (craniofacial 183 primitives, vertebral 702, thoracic 357, pelvic 99, shoulder 86, upper limbs 282, lower limbs 340, dentition 296, brain 45; combined skeletal 2,066; full character 5,474 / 113,358 words), craniovertebral and inter-region continuity probes, 12-profile morphology matrix, 32/33-cut truncation metadata, whole-skeleton BVH/CPU-packed parity, full-token side-suffixed isolation (`skeleton.ear.malleus.left`), upper/shoulder/lower-limb articulation, and deterministic build/pack. All 13 skeletal/anatomy suites pass (10,043 checks, 0 failures); genuine Maximum evidence (22 groups, 87 PNGs) is under `logs/human-skeleton-complete-integration/` and the report is `docs/human_skeleton_complete_integration.tex` (TASK 10 PASS).
