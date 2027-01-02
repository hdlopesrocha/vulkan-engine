# Human anatomy persistence and migration foundation

This specification defines the backward-compatible persistence contract for
`CharacterAnatomyProfile` and its consumers. The schema-2 foundation report is
[`docs/human_anatomy_persistence_migration.tex`](../human_anatomy_persistence_migration.tex);
Task 03 schema-3 generation metadata and migrations are reported in
[`docs/human_population_reference_and_variation.tex`](../human_population_reference_and_variation.tex)
and specified in [`human-population-reference-variation.md`](human-population-reference-variation.md).

## Schema versions

`CharacterAnatomySchema` is the single owner of schema constants and pure JSON
migration:

- `kCurrentVersion = 4`
- `kMinSupportedVersion = 1`
- Supported reading range: versions `1..4`.
- A document with no `schemaVersion` member is treated as legacy version `1`.
- Non-numeric, non-integral, non-positive, older-than-minimum and future
  versions (`> 4`) are rejected with a descriptive error before any field is
  interpreted. Failed loads/migrations leave the destination untouched.
- Version `4` is written explicitly by every new save.
- Schema 2 semantics are unchanged: `migrateV1ToV2()` keeps its exact
  positional-array-to-stable-id-keyed-object behavior, and `v2 -> v3` only adds
  the default `generation` metadata block and version marker. `v3 -> v4` only
  adds the explicit legacy-pinned `skin.pigmentation` block and stamps 4.
- Schema 4 adds the dedicated dermatological pigmentation model: global
  `skin.pigmentation` (`useChromophoreModel` boolean plus `eumelanin`,
  `pheomelanin`, `oxyHaemoglobin`, `deoxyHaemoglobin`, `carotenoid` in [0,1])
  and five appended per-region chromophore modifiers (`eumelanin`,
  `pheomelanin`, `oxyHaemoglobin`, `deoxyHaemoglobin`, `carotenoid` in
  [0.2,2.5]) in each of the 36 `skin.regions` entries. The original 16 region
  modifiers, 36 stable region ids and legacy scalar `skin.melanin` field are
  unchanged. `defaultHuman()` enables the new chromophore model; migrated
  schema-1..3 documents pin `useChromophoreModel: false` so their legacy
  scalar-melanin appearance is preserved. The reduced-basis optical model,
  parameter ranges/provenance and artistic normalisations are documented in
  [`docs/human_dermatological_pigmentation_model.tex`](../human_dermatological_pigmentation_model.tex).

`CharacterAnatomyProfile::sanitize()` never rewrites `schemaVersion`.
`CharacterAnatomyProfile::validate()` requires the current version (`3`) and
valid generation metadata.
`fromJson()` runs the migration step before parsing current-schema fields;
migration is structural only and does not clamp or reject out-of-range values
(validation does that after parsing). Failed migration/validation leaves the
target profile unchanged.

## Legacy schema 1 format

Version `1` persists `skin.regions` as a positional JSON array of region object
entries:

```json
{
  "schemaVersion": 1,
  "skin": {
    "regions": [
      {"elasticity": 1.0, "tension": 1.0, "roughness": 0.95},
      {"elasticity": 1.0}
    ]
  }
}
```

Array index `i` maps to the `CharacterRegion` enum ordinal `i` (`0..35`).
Missing or shorter arrays default the missing tail; malformed non-object entries
are skipped; extra entries beyond index `35` are ignored. All other profile
blocks are unchanged from the existing defaulted-field reader (missing blocks
or fields take current defaults). Legacy documents in the repository, including
`assets/scenes/human-character.vkscene`, use this version and omit
`skin.regions`, `skeletal`, `dental`, etc.

## Schema 3 format (preserved and migrated)

Schema 3 keeps the complete schema-2 representation (identifier-keyed
`skin.regions`, all original profile blocks) and adds a top-level `generation`
object carrying persistent `CharacterVariationMetadata` (generation algorithm
id/version, reference dataset id/version/content hash, exact 64-bit seed as a
decimal string, variation intensity, explicit age/stature/BMI override flags
and values, and a lexicographically sorted `fieldOverrides` map):

```json
{
  "schemaVersion": 3,
  "generation": {
    "generated": true,
    "algorithm": "gaussian-copula-bounded-profile-mapping",
    "algorithmVersion": 1,
    "referenceDatasetId": "ansur2-male",
    "referenceDatasetVersion": "1.0.0",
    "referenceDatasetHash": "0123456789abcdef",
    "seed": "18446744073709551615",
    "variationIntensity": 1.0,
    "hasAgeOverride": false,
    "ageYears": 30.0,
    "hasStatureOverride": false,
    "statureMeters": 1.75,
    "hasBodyCompositionOverride": false,
    "bodyMassIndex": 22.0,
    "fieldOverrides": {}
  },
  "skin": { "regions": { "...": {} } }
}
```

Neutral/non-generated profiles persist `generated: false`, empty algorithm and
dataset strings, seed `"0"` and default options. Reference datasets themselves
are versioned separately under `assets/anatomy/reference/` and are never
serialized into character/scene documents; metadata only identifies the
dataset/version/hash needed for deterministic regeneration and provenance.
Grouped generation metadata participates in canonical JSON and the content
hash. `CharacterRegion` enum ordering and the original 16 region modifier
semantics are unchanged. Schema 3 documents lack `skin.pigmentation` and load
through `migrateV3ToV4()` with the legacy chromophore flag pinned false.

## Current schema 4 format

Schema 4 keeps all schema-3 blocks/fields unchanged and adds:

```json
{
  "schemaVersion": 4,
  "skin": {
    "melanin": 0.35,
    "pigmentation": {
      "useChromophoreModel": true,
      "eumelanin": 0.12,
      "pheomelanin": 0.07,
      "oxyHaemoglobin": 0.45,
      "deoxyHaemoglobin": 0.25,
      "carotenoid": 0.22
    },
    "regions": {
      "face": {
        "eumelanin": 1.0,
        "pheomelanin": 0.96,
        "oxyHaemoglobin": 1.14,
        "deoxyHaemoglobin": 1.04,
        "carotenoid": 0.95
      }
    }
  }
}
```

Missing global pigmentation fields take the documented current defaults for
schema-4 documents; missing regional chromophore fields take the anatomical
`SkinParameters` defaults. Out-of-range or non-finite values are rejected by
validation (sanitization clamps as for every other skin control). All new
values participate in canonical JSON and the versioned content hash domain
`vulkan-engine.anatomy-profile.v4`; schema-4 default-profile hash is pinned in
the persistence test. `CharacterRegion` ids/order, the 36-region map, all
original modifiers, `generation` metadata and scene character blocks are
preserved.

## Schema 2 format (preserved and migrated)

Version `2` persisted `skin.regions` as a JSON object keyed by the stable
`characterRegionId()` string (`head`, `neck`, `thorax`, ..., `face`,
`left-eye`, ..., `right-little-finger`, `left-foot-toes`, `right-foot-toes`):

```json
{
  "schemaVersion": 2,
  "skin": {
    "regions": {
      "head": {
        "elasticity": 1.0,
        "tension": 1.0,
        "roughness": 0.95,
        "pore": 0.95,
        "wrinkle": 0.90,
        "sss": 1.05,
        "oiliness": 1.0,
        "melanin": 1.0,
        "thickness": 1.15,
        "poreFrequency": 1.00,
        "poreIntensity": 0.95,
        "microNormal": 1.05,
        "fineDetail": 1.05,
        "macroColour": 1.00,
        "follicle": 1.15,
        "freckle": 0.90
      }
    }
  }
}
```

The format guarantees:

- All 36 regions and all 16 existing modifier fields/meanings/defaults are
  preserved. Field names are `elasticity`, `tension`, `roughness`, `pore`,
  `wrinkle`, `sss`, `oiliness`, `melanin`, `thickness`, `poreFrequency`,
  `poreIntensity`, `microNormal`, `fineDetail`, `macroColour`, `follicle`,
  `freckle`; schema 4 appends the five chromophore modifiers documented above.
- Current writes emit all 36 regions as an object sorted lexicographically by
  stable region id (`CharacterAnatomySchema::canonicalRegionOrder()`), never by
  enum ordinal.
- Missing regions and missing fields use the existing `defaultHuman()` /
  `SkinRegionModifiers` defaults.
- Unknown region ids are ignored on load and omitted on canonical rewrite.
- Malformed entries (non-object values) are skipped; malformed field values
  are ignored per field without corrupting other fields or regions; duplicate
  known ids resolve deterministically in document order (last value/field
  wins).
- `skin.regions` is an object in versions 2+; a positional array tagged
  `schemaVersion: 2` is rejected rather than reinterpreted.
- `CharacterRegion` enum values/order (`Head=0..RightFoot=16`, appended
  granular regions through `RightFootToes=35`) are unchanged. The GPU sidecar
  is now version 3 / 286 vec4 words (4,576 B): the 212-word legacy prefix and
  nail-frame offset 152 are unchanged, with a 2-word global pigmentation
  header at word 212 and 36×2 regional chromophore words at word 214. Legacy
  sidecar versions 1.5..2.5 decode only the 212-word prefix; see
  [`src/geometry/character/API.md`](../../src/geometry/character/API.md).

## Migration steps

### v3 -> v4

`CharacterAnatomySchema::migrateV3ToV4()` validates schema-3 object/region/
generation shape, copies every schema-3 field/value unchanged, stamps
`schemaVersion: 4` and inserts `skin.pigmentation` with
`useChromophoreModel: false` and deterministic default chromophore values
(creating the `skin` object if absent). This pins the legacy scalar-melanin
path so old profiles/scenes retain their appearance. The migration is pure,
deterministic, idempotent through `migrateToCurrent()` and leaves the
destination untouched on failure.

### v2 -> v3

`CharacterAnatomySchema::migrateV2ToV3()` validates the schema-2 region shape
(rejecting legacy arrays), copies every schema-2 field/value unchanged, stamps
`schemaVersion: 3` and installs the neutral default `generation` object. The
migration is pure and deterministic; a malformed v2 document leaves the
destination untouched. V1/missing-version documents chain `1 -> 2 -> 3`.

### v1 -> v2 (unchanged schema-2 semantics)

`CharacterAnatomySchema::migrateV1ToV2()`:

1. Validates `skin`/`skin.regions` container shapes (array or absent in v1).
2. Copies all top-level/block data without clamping.
3. Converts each positional `skin.regions[i]` object (for `i < 36`) into
   `skin.regions[characterRegionId(CharacterRegion(i))]`; skips non-object
   entries; ignores trailing entries past 35.
4. Stamps `schemaVersion: 2`.
5. Leaves missing regions/fields absent so current-schema parsing fills
   defaults.

`migrateToCurrent()` dispatches supported versions to explicit steps:
missing/version 1 runs `migrateV1ToV2()` -> `migrateV2ToV3()` ->
`migrateV3ToV4()`; version 2 runs `migrateV2ToV3()` -> `migrateV3ToV4()`;
version 3 runs `migrateV3ToV4()`; version 4 is structurally validated and
copied unchanged (rejecting non-object `generation` or `skin.pigmentation`).
Migration is pure, deterministic and idempotent: migrating a migrated current
document produces the same JSON. Loading a legacy document through migration
then rewriting produces the same canonical JSON and content hash as loading
the equivalent current-schema legacy-pinned document directly.

## Canonical serialization

`CharacterAnatomyProfile::canonicalJson()` returns the canonical UTF-8 JSON
text (`documentJsonString(toJson())`):

- Explicit fixed field/member insertion order matching `toJson()`.
- `std::map` overrides iterate in key order; no unordered containers are
  iterated.
- Region object members are ordered lexicographically by stable region id.
- Numeric values are the stored `float` widened to IEEE-754 double and emitted
  with `std::to_chars` shortest round-trip formatting; negative zero is
  normalized to zero.
- `schemaVersion` is emitted explicitly (`4`).
- `generation` metadata is emitted with fixed member order, exact decimal seed
  string and sorted `fieldOverrides`.
- `skin.pigmentation` and the five appended per-region chromophore fields are
  emitted deterministically; missing/old documents receive defaults.
- Loading an older schema-1/2/3 document and saving writes the full current
  schema-4 canonical document (new fields/regions/metadata appear with
  defaults, positional regions become keyed regions, legacy pigmentation is
  pinned false). This is the documented old-to-new save behavior.

## Content hash semantics

`CharacterAnatomyProfile::contentHash()` is a versioned, domain-separated
FNV-1a 64-bit hash over the canonical JSON of the current schema, with a
`vulkan-engine.anatomy-profile.v4\n` prefix and a 64-bit final mix. It is an
identity/cache-invalidation digest, not a cryptographic hash. Persistent
generation metadata (algorithm, dataset id/version/hash, seed, intensity,
options, overrides) and all new global/regional pigmentation values are part
of canonical JSON and therefore part of the hash.
Reference dataset files carry their own domain-separated
`vulkan-engine.reference-dataset.v1` canonical content hash (hex form used in
generation metadata).

Legacy schema-1/2 hashes are not preserved: the old digest covered different
schema markers/representations (and schema 2 lacked generation metadata);
canonical output now has explicit version 3 and defaulted fields; old documents
acquire new defaults on load/save, so their hash changes deterministically.
This is an explicit schema transition. Consumers were audited:

- `CharacterDefinition::contentHash()` hashes its full deterministic JSON
  (including canonical anatomy JSON).
- `CharacterGeometryLibrary` / `CharacterGeometryTemplate` content hashes are
  computed from built geometry primitives and are unaffected; profile edits
  continue to produce new geometry content as before.
- `CharacterAnatomyDeformer` caches are rebuilt from the live profile/bone
  state, not from a persisted anatomy hash.
- No separate saved-character library file format exists; characters persist
  inside `.vkscene` `sceneConfiguration.character` (and social participant
  configs), so scene content hashes naturally update with canonical anatomy.
- `GarmentBodyMeasurements::contentHash()` uses measured body fields, not the
  anatomy profile hash.

Stable hash pins in `tests/human_anatomy_persistence_test.cpp` detect
accidental canonical serialization changes within schema version 4.

## Compatibility and non-goals

- Existing `assets/scenes/*.vkscene` character blocks (including
  `human-character.vkscene`, validation scenes and social/voice/locomotion
  scenes) load, migrate to version 4, preserve authored semantics with legacy
  scalar-melanin appearance, validate and round-trip canonically.
- `CharacterDefinition` JSON, scene config loading/saving, validation, skin GPU
  sidecar generation and character initialization consume the same profile
  fields; the sidecar grew from 212 to 286 vec4 words without changing the
  192 B body record, the combined-field packing or the nail-frame offset (152).
- Out of scope for this persistence contract: ethnicity/race presets or
  identity classification, population skin-colour distributions, geometry
  changes, region-enum reordering, legacy-format removal.
- Current-schema unknown extra fields and unknown region ids are ignored on
  load and not retained on canonical rewrite; future schema versions are
  rejected before interpretation rather than partially preserved. Versions 1, 2 and 3 have explicit migration paths to current schema 4; version 4 is current.
- Tests live in `tests/human_anatomy_persistence_test.cpp` (runner
  `scripts/test_human_anatomy_persistence.sh`, logs under
  `logs/human-anatomy-persistence/`) and
  `tests/human_population_variation_test.cpp` (runner
  `scripts/test_human_population_variation.sh`, logs under
  `logs/human-population-variation/`) and
  `tests/human_skin_pigmentation_test.cpp` (runner
  `scripts/test_human_dermatological_pigmentation.sh`, logs under
  `logs/human-dermatological-pigmentation/`).


## Schema 5 — Hair biology profile (Task 05)
Current `CharacterAnatomySchema::kCurrentVersion = 5` (supported versions 1..5).
`migrateV4ToV5()` is an explicit pure JSON step: it validates the schema-4
region/generation/pigmentation shapes, copies every schema-4 member unchanged,
stamps `schemaVersion: 5` and installs the neutral deterministic
`HairBiologyProfile` JSON under `hair` (algorithmVersion 1, default seed
string, neutral pigmentation/scalp/fibre/grooming and all 20 regional domain
objects). `migrateToCurrent()` chains missing/1 -> 2 -> 3 -> 4 -> 5, 2 -> 3 -> 4
-> 5, 3 -> 4 -> 5 and 4 -> 5; versions > 5 are rejected before interpretation
with the input/output untouched on failure. Task 04 skin migration semantics
(`migrateV3ToV4()` pinning `useChromophoreModel=false`, legacy scalar fields,
286-word v3 sidecar decoding) are unchanged; schema-4 saved characters load
with neutral hair defaults and their skin appearance/fields preserved verbatim.
The `hair` block is canonical fixed-order JSON (every persistent field, all 20
region arrays in stable HairDomain order, exact decimal string seed) and
participates in `CharacterAnatomyProfile::contentHash()` under domain
`vulkan-engine.anatomy-profile.v5`. Missing `hair` in a schema-5 document loads
the same neutral defaults; malformed/non-finite/out-of-range hair data is
rejected atomically. No hair population statistics or identity fields exist.
