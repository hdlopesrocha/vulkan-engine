# Population reference profiles and deterministic individual variation

This specification defines the Task 03 statistical foundation of the Human
Biological Diversity System: optional, data-driven population reference
datasets, deterministic correlated sampling and individual variation generation
into the existing `CharacterAnatomyProfile`. The implementation report with
provenance, algorithms, mapping tables, measured verification and limitations
is [`docs/human_population_reference_and_variation.tex`](../human_population_reference_and_variation.tex).

## Principles and scope

- Reference datasets are versioned statistical samples, never identities,
  categories or ethnicity presets. No race/ethnicity field or inference is
  added to `CharacterDefinition` or `CharacterAnatomyProfile`.
- Only real, traceable public data publications with recorded
  source URL, SHA-256, citation, licence, cohort, units and limitations are
  bundled. Missing measurements are absent/fallback/unsupported; no means,
  SDs, correlations or missing values are fabricated.
- The generator produces the existing profile systems: `SkeletalMorphology`,
  `BodyProportions`, `FatDistribution`, plus metadata; `SkinParameters`,
  `SkinRegionModifiers`, `FacialParameters`, `CharacterMorphologyProfile` and
  other unsupported/fallback systems remain distinct with explicit coverage
  statuses. No new skin chromophores/undertones, skin shader or GPU sidecar
  changes are introduced.
- Existing `Male`/`Female` skeletal presets and neutral/custom defaults are
  preserved unchanged. A neutral/custom generator path requires no cohort.
- Sampling is authoring-time CPU only, Vulkan-free, deterministic across
  runs/platforms (no global/time/frame/thread state) and thread-safe per
  sampler instance.

## Statistical data model (`src/core/character/`)

- `ReferenceDistributionType`: `Normal`, `Bounded` (Gaussian truncated to
  observed support), `EmpiricalQuantile` (piecewise-linear inverse CDF over a
  stored probability/value table requiring p=0..1 and non-decreasing values).
- `ReferenceTraitDistribution`: `id`, `unit`, `definition`, `type`, `mean`,
  `standardDeviation`, `minObserved`, `maxObserved`, `sampleSize`, optional
  `quantiles`; `validate()`, `quantile(u)`, `cdf(value)`,
  `valueFromLatent(z)`, `latentFromValue(value,outLatent)` and deterministic
  Acklam normal quantile / erfc normal CDF helpers. Non-finite, zero-SD,
  out-of-range mean/range, non-monotone quantiles and invalid probability
  grids are rejected.
- `ReferenceCorrelationMatrix`: row-major `values`, `parameterIds`,
  `dimension()`, `at()`, `validate()` (dimensions, unique ids, finite values,
  unit diagonal, symmetry, values in [-1,1], positive-semidefiniteness via
  deterministic cyclic Jacobi eigenvalues `>= -1e-8`); invalid matrices are
  rejected and never silently replaced. Exposes deterministic symmetric
  eigendecomposition and partial-pivot inversion helpers.
- `ReferenceDatasetMetadata`: stable id, display name, version, description,
  citation, institution, year, URL/DOI, licence/licence URL, retrieval date,
  units, provenance, conversions, cohort description/sex/sample size/age
  range+mean/geography/representativeness, source files (name/URL/SHA-256) and
  limitations; `validate()` requires complete traceable metadata.
- `ReferenceDataset`: schema version 1, metadata, validated traits and
  correlation matrix (correlation parameter ids must match trait ids exactly);
  deterministic `toJson()/fromJson()`, `canonicalJson()`,
  `contentHash()/contentHashHex()` (domain
  `vulkan-engine.reference-dataset.v1`). Future/unknown schema versions and
  malformed inputs are rejected before replacing an existing object.
- `ReferenceDatasetLibrary`: explicit owner of an immutable `std::map` of
  datasets; `loadDirectory()` reads sorted `*.json` deterministically and
  swaps all-or-nothing on success; `loadBuiltIn()` reads
  `assets/anatomy/reference/` (staged to `bin/assets/anatomy/reference/`).
  No mutable global cache.

### Initial datasets

`assets/anatomy/reference/ansur2-male.json` and
`ansur2-female.json` (`schemaVersion: 1`, version `1.0.0`) contain 20 SI traits
(19 measured/converted or derived dimensions plus BMI) and a 20x20 Pearson
correlation matrix computed by `scripts/generate_ansur_reference.py` from the
public ANSUR II 2012 U.S. Army male/female working-database CSVs (Gordon et
al., NATICK/TR-15/007, public domain / unlimited public release; SHA-256 in
metadata). No race/ethnicity columns are used. Raw CSVs are not committed;
only compact summary statistics are bundled.

## Deterministic correlated sampling

- `DeterministicPrng`: SplitMix64-seeded xoshiro256** (`nextUInt64()`,
  `nextUniform()` = `((nextUInt64()>>11)+0.5)/2^53` in (0,1), static
  `mixSeed(base,salt)`); algorithm name/version pinned by constants and tests.
  No mutable globals; every sampler call owns a local PRNG.
- `CorrelatedReferenceSampler(dataset)`: validates dataset, sorts trait ids
  lexicographically (input order independent), caches the correlation matrix in
  sorted order and its lower-triangular Cholesky factor (deterministic eigen
  fallback for semidefinite matrices) once in the constructor. Referenced
  dataset must outlive the sampler; `sample()`/`sampleConditioned()` are const
  and thread-safe.
- Gaussian copula: draw `z = L x` from independent standard normals
  (inverse normal CDF of PRNG uniforms), transform each trait through its
  marginal inverse CDF (`Normal` direct linear, `Bounded` truncated Gaussian,
  `EmpiricalQuantile` piecewise-linear quantile table). The latent correlation
  matrix is the stored source Pearson correlation; for non-normal marginals
  rank correlation follows `6/pi * asin(rho/2)`.
- `variationIntensity` in [0,2] scales latent deviations around the mean (0
  collapses every marginal to mean/median). Optional fixed traits
  (`stature`, `bmiKgM2`) are conditioned through the Gaussian conditional
  distribution (Moore-Penrose eigen inverse for the fixed submatrix,
  conditional covariance factor cached per call); out-of-support fixed values
  are rejected with an error.

## Individual variation generator

- `IndividualVariationRequest`: optional `referenceDatasetId` (a dataset-bound
  generator uses its bound dataset when empty; a null-dataset generator takes
  the neutral/custom path), explicit `seed`, `variationIntensity`, optional
  `ageYears`, `statureMeters`, `bodyMassIndex`, explicit `overrides` map using
  stable `"block.field"` targets (`proportions.*`, `fat.*`, `morphology.*`,
  `skeletal.*`, global `skin.*`).
- `IndividualVariationGenerator(dataset=nullptr)`: validates/caches sampler for
  the bound dataset; `generate()` validates request ranges, constructs metadata
  (`CharacterVariationMetadata`), samples and maps traits, applies request
  options/overrides, validates anatomical hard constraints and stores the
  result; deterministic rejection resampling up to 32 attempts with attempt
  substreams (`mixSeed(seed, attempt)`) for anatomical/hard-bound violations.
  Out-of-range overrides/fixed values fail with meaningful errors rather than
  being silently clamped. `regenerate(generatedProfile, library, out, error)`
  reconstructs the request from persisted metadata, verifies dataset
  id/version/content hash and generator algorithm/version, and reproduces a
  byte-identical canonical profile (ignoring later manual edits).
- Neutral/custom path (`referenceDatasetId` empty, generator with `nullptr`
  dataset): valid neutral `defaultHuman()` defaults plus explicit stature/age/
  BMI constraints/overrides and seed-derived existing `variationSeed` fields;
  metadata has empty dataset fields.

### Trait mapping and single-source anatomy

- Measured direct fields: `proportions.height` <- stature; `shoulderWidth` <-
  biacromial breadth; `chestWidth` <- chest breadth; `chestDepth` <- chest
  depth; `waistWidth` <- waist breadth; `waistDepth` <- waist depth;
  `hipWidth` <- hip breadth.
- Derived bounded `SkeletalMorphology` scales (formula
  `1 + gain * (ratio - 1)`, `ratio = trait / (anchor * stature / 1.75)`):
  shoulder breadth (anchor 0.3864, gain 0.60), thoracic width (0.300, 0.50),
  thoracic depth (0.2529, 0.28), ribcage length (0.3204, 0.38), humerus
  (0.3624, 0.94), forearm (0.255, 0.50), hand (0.185, 0.42), femur/thigh-link
  (0.4241, 0.44), tibia/tibial height (0.4712, 0.80), foot (0.260, 0.55),
  pelvic width/bi-cristal (0.2745, 0.36), cranial width/head breadth (0.155,
  0.44), cranial length/head length (0.190, 0.42), facial width/bi-zygomatic
  (0.1421, 0.48), facial height/menton-sellion (0.1222, 0.38).
- `FatDistribution` fields derive from measured BMI via a smooth bounded
  engine adiposity proxy (logistic mapping, regional factors scaled from the
  Average baseline); this is a documented soft-tissue mapping, not a measured
  body-fat percentage. Regional fields remain bounded.
- Single source of truth: limb lengths reach geometry only through
  `SkeletalMorphology`; `BodyProportions` limb scales (`armLengthScale`,
  `legLengthScale`, `upperArmScale`, `forearmScale`, `thighScale`,
  `calfScale`) stay 1.0 (no double limb scaling). Muscle volume and
  `CharacterMorphologyProfile` remain neutral fallbacks (not inferred from
  BMI). Skin/face/dental parameters are explicitly unsupported by ANSUR II
  and remain existing defaults unless overridden.
- Anatomical hard constraints checked before accepting a sample or override:
  `CharacterAnatomyProfile::validate()` (ranges, metadata, skin regions),
  positive/finite limb/cranial metrics, stature-normalized arm/leg segment
  sums and humerus/forearm/tibia ratios, shoulder/cranial envelope consistency
  (external head encloses neurocranium; brain fits cavity; cranial dimensions
  plausible relative to stature), `CharacterSkeleton` constructibility (237
  bones, finite rest transforms, head height consistent with stature).
- `parameterCoverage()` returns `Measured`/`Derived`/`Fallback`/`Unsupported`
  records per target parameter.

## Persistence schema 3 (current schema 4 in Task 04)

Detailed contract lives in
[`human-anatomy-persistence.md`](human-anatomy-persistence.md):
Task 03 introduced schema 3 (`generation` metadata, explicit 1 -> 2 -> 3 and
2 -> 3 chains, canonical content hash domain
`vulkan-engine.anatomy-profile.v3`, unchanged 212-word GPU sidecar). Task 04
extends the current schema to 4 with the explicit pigmentation block and
per-region chromophore modifiers, explicit 3 -> 4 migration pinning legacy
scalar-melanin appearance, content hash domain
`vulkan-engine.anatomy-profile.v4`, and version-3 286-word GPU sidecar; all
Task 03 `generation` metadata and deterministic regeneration semantics are
preserved unchanged. See
[`human-anatomy-persistence.md`](human-anatomy-persistence.md).

## Tests and verification

- `tests/human_population_variation_test.cpp` +
  `scripts/test_human_population_variation.sh` (CPU-only, logs under
  `logs/human-population-variation/`): dataset integrity/citations/missing
  data/invalid distribution+correlation rejection, deterministic PRNG and
  sampling/order/thread/global-RNG independence, conditioning/intensity,
  empirical quantiles/bounds, large-sample fixed-seed marginal/quantile/
  correlation tests with documented tolerances, generator mapping/coverage/
  no-double-scaling/anatomical rejection/geometry/skeleton integration/presets,
  schema-3 migration/round-trip/regeneration and failure atomicity.
- `tests/human_anatomy_persistence_test.cpp` +
  `scripts/test_human_anatomy_persistence.sh` (current schema 4 and preserved schema-3 migration,
  canonical pinned hash, metadata round-trip, repository scenes and unchanged
  GPU skin sidecar).


## Hair variation substream (Task 05)
The generator writes `profile.hair.seed = DeterministicPrng::mixSeed(request.seed, 0x484149523035ull)`
using its own salt/substream. It is independent of skeletal/dental variation
seeds, skin/facial values and reference-dataset trait values; no ANSUR II hair
morphology/colour statistics exist and `hair.profile` is explicitly
`ReferenceCoverageStatus::Unsupported` (neutral authoring defaults + independent
hair seed preserved). Full profile regeneration from metadata reproduces the
same hair seed/profile deterministically.
