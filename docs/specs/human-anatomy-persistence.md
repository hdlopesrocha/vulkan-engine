# Human anatomy persistence and migration foundation

This specification defines the backward-compatible persistence contract for
`CharacterAnatomyProfile` and its consumers. The implementation report with
evidence, results and limitations is
[`docs/human_anatomy_persistence_migration.tex`](../human_anatomy_persistence_migration.tex).

## Schema versions

`CharacterAnatomySchema` is the single owner of schema constants and pure JSON
migration:

- `kCurrentVersion = 2`
- `kMinSupportedVersion = 1`
- Supported reading range: versions `1..2`.
- A document with no `schemaVersion` member is treated as legacy version `1`.
- Non-numeric, non-integral, non-positive, older-than-minimum and future
  versions (`> 2`) are rejected with a descriptive error before any field is
  interpreted. Failed loads/migrations leave the destination untouched.
- Version `2` is written explicitly by every new save.

`CharacterAnatomyProfile::sanitize()` never rewrites `schemaVersion`.
`CharacterAnatomyProfile::validate()` requires the current version (`2`).
`fromJson()` runs the migration step before parsing current-schema fields;
migration is structural only and does not clamp or reject out-of-range values
(validation does that after parsing).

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

## Current schema 2 format

Version `2` persists `skin.regions` as a JSON object keyed by the stable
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
  `freckle`.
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
- `skin.regions` is an object in version 2; a positional array tagged
  `schemaVersion: 2` is rejected rather than reinterpreted.
- `CharacterRegion` enum values/order (`Head=0..RightFoot=16`, appended
  granular regions through `RightFootToes=35`), `CharacterSkinGpuSidecar`
  version 2/212-word layout, packing and shader ordering are unchanged.

## Migration step (v1 -> v2)

`CharacterAnatomySchema::migrateV1ToV2()`:

1. Validates `skin`/`skin.regions` container shapes (array or absent in v1).
2. Copies all top-level/block data without clamping.
3. Converts each positional `skin.regions[i]` object (for `i < 36`) into
   `skin.regions[characterRegionId(CharacterRegion(i))]`; skips non-object
   entries; ignores trailing entries past 35.
4. Stamps `schemaVersion: 2`.
5. Leaves missing regions/fields absent so current-schema parsing fills
   defaults.

`migrateToCurrent()` dispatches supported versions to explicit steps and calls
`migrateV1ToV2()` for version 1 (including missing `schemaVersion`); version 2
is validated structurally and passed through unchanged. Migration is pure,
deterministic and idempotent: migrating a migrated document produces the same
JSON. Loading a legacy document through migration then rewriting produces the
same canonical JSON and content hash as loading the equivalent current-schema
document directly.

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
- `schemaVersion` is emitted explicitly (`2`).
- Loading an older schema-1 document and saving writes the full current
  schema-2 canonical document (new fields/regions appear with defaults,
  positional regions become keyed regions). This is the documented old-to-new
  save behavior.

## Content hash semantics

`CharacterAnatomyProfile::contentHash()` is a versioned, domain-separated
FNV-1a 64-bit hash over the canonical JSON of the current schema, with a
`vulkan-engine.anatomy-profile.v2\n` prefix and a 64-bit final mix. It is an
identity/cache-invalidation digest, not a cryptographic hash.

Legacy schema-1 hashes are not preserved: the old digest covered positional
array JSON and version `1`, while canonical output now has a keyed map,
explicit version and defaulted historical fields; old documents acquire new
default fields on load/save, so their hash changes deterministically. This is
an explicit schema transition. Consumers were audited:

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
accidental canonical serialization changes within schema version 2.

## Compatibility and non-goals

- Existing `assets/scenes/*.vkscene` character blocks (including
  `human-character.vkscene`, validation scenes and social/voice/locomotion
  scenes) load, migrate to version 2, preserve authored semantics, validate
  and round-trip canonically.
- `CharacterDefinition` JSON, scene config loading/saving, validation, skin GPU
  sidecar generation and character initialization consume the same profile
  fields; no GPU sidecar layout/packing change is made and existing characters
  have identical visual parameters.
- Out of scope: population reference profiles, ethnicity presets, new skeletal
  or dermatological/chromophore parameters, geometry/shaders/presets changes,
  region-enum reordering, legacy-format removal, or Task 03 work.
- Current-schema unknown extra fields and unknown region ids are ignored on
  load and not retained on canonical rewrite; future schema versions are
  rejected before interpretation rather than partially preserved. Only schema
  versions 1 and 2 have migration support.
- Tests live in `tests/human_anatomy_persistence_test.cpp` with runner
  `scripts/test_human_anatomy_persistence.sh`; evidence logs are under
  `logs/human-anatomy-persistence/`.
