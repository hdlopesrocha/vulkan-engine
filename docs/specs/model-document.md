# Landmark Model Document (`.vkmodel` v1)

A `.vkmodel` file is a standalone, versioned, deterministic, Vulkan-free JSON
recipe for one procedural landmark model (`format: "vulkan-model"`,
`version: 1`). The built-in documents live in `assets/models/` and are
discovered through the active `.vksettings` `directories.models`; Lisbon's
`.vkscene` references them from `sceneConfiguration.models`. There are no C++
landmark model classes and no per-scene scene loaders.

## Top-level fields

- `metadata`: name, description, engineVersion, createdUtc.
- `modelType`: stable type key (`cristo-rei`, `ponte-25-abril`,
  `castelo-sao-jorge`, `aqueduto-aguas-livres`, `padrao-descobrimentos`).
- `dimensions`: documented numeric values (`totalHeight`, spans, footprints).
- `bounds`: `rootOffset`, `rootLength`, `simplifier`, `defaultPainterScale`,
  `defaultTile`.
- `materials`: map name → `{base: int, hsv: [h,s,v], procedural?: bool}`.
- `operations`: ordered array of
  `{op: "add"|"cut", shape, material, tile, painterScale?, simplifier?}`.
  `tile` is the octree apply minSize; each primitive carries an optional
  `bias` and Euler `rotationDeg` `[yaw,pitch,roll]`.
- `impostor`: `{seed, height, fallbackTint, handoffDistance, solids}` where
  each solid is `box` (`center`,`half`,`color`), `ellipsoid`
  (`center`,`radii`,`color`) or `capsule` (`a`,`b`,`r1`,`r2`,`color`).

## Shape primitives

`box` (`center`, `half`), `ellipsoid`/`sphere` (`center`, `radii` or
`radius`), `capsule` (`a`,`b`,`radius`), `taperedCapsule` (`a`,`b`,`r1`,`r2`),
`cylinder` (`center`, `scale` or `radius`/`height`), `torus` (`center`,
`radii`, `scale`), `pyramid` (`center` base, `halfX`, `halfZ`, `height`),
`prism` (gable prism `center`, `size`), `robe` (`center`, `scale`,
`bottomRadius`, `waistRadius`, `topRadius`, `waistHeight`, `foldAmount`,
`foldCount`, `foldTwist`), `crenellatedWall` (`base`, `yawDeg`, `length`,
`height`, `thickness`, merlon parameters, `parapetPositiveZ`, `innerParapet`),
`convexHull` (`points`) and `intersection` (`shapes: [a,b]`).

Operations are expressed in the model's local frame. `ModelDocument::stamp()`
rebases/resets the target octree to `base + rootOffset` with `rootLength` and
maps every operation by the placement `base` translation and yaw about Y.

## Library and validation

`ModelDocumentLibrary` loads `*.vkmodel` in sorted filename order, rejects
duplicate `modelType` values and resolves paths from the configured models
directory (`VULKAN_MODEL_LIBRARY` overrides). Validation checks metadata,
bounds/defaults, materials, static material references, shape schemas,
primitive bindings, impostor solids and finite numbers. Serialization is
canonical deterministic JSON with an FNV-1a content hash and atomic temp-file
save. Unknown top-level fields are preserved; future versions and malformed
documents are rejected. Generic execution and impostor baking are covered by
`scripts/test_model_documents.sh` (68 checks).
