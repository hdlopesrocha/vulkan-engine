# Task 05 wildlife terrain-conforming locomotion evidence

Separate, genuine Maximum-quality Vulkan evidence for Task 05 (Task 01--04
evidence directories are untouched). See
`docs/reports/wildlife_anatomy_biomechanics_task05_terrain_contact.tex`.

- `terrain/`: 78 close contact JPEGs (13 species x flat/uphill/downhill/
  cross-slope/uneven/small-step analytic patches rendered through the existing
  `HeightMapDistanceFunction` SDF and sampled by `WildlifeTerrainPatchProvider`).
- `temporal/`: 80 deterministic temporal JPEGs (10 sequences x 8 phases).
- `comparison/`: 13 true-scale Task 04-before vs Task 05-after flat compares.
- `contact_sheets/`: contact sheets derived only by resizing/gridding
  committed frames.
- `terrain_camera_config.json`: deterministic camera/layout/sequence manifest.
- `metadata/capture_metadata.json`: per-shot cameras, poses, env, source PNG
  and committed JPEG SHA-256 and per-session server logs.
- `metadata/measurements.json`, `visual_analysis.json`,
  `sha256_verification.json`, `validation_scan.json`, `source_hashes.json`,
  `test_results.json`, `build_summary.json` and `test_logs/`: measurements,
  metrics, hashes, validation scan, source hashes, tests/build/shader logs.

Raw PNG captures and server logs live under
`logs/wildlife-anatomy-biomechanics-task05/`. No image is fabricated or
manually edited: each committed JPEG is a q92 resave of the genuine renderer
PNG recorded in the metadata.
