# Football Stadium architectural material fidelity audit figures

Committed report inputs generated from fresh Maximum-quality live-procedural
captures under `logs/stadium-material-fidelity-audit/` by `make_figures.py`
(requires Pillow):

- `live_renders/day/` and `live_renders/night/`: 28 fixed cameras each from
  `scripts/render_stadium_live_validation.sh` (genuine compact-stadium live
  procedural path, no flat fallback);
- `extra/live_day/` and `extra/live_night/`: facility/material macro/grass
  LOD/debug-channel sessions from `audit_extra_capture.py`;
- `grass_pattern_plot.png`: measured root-distribution/FFT/LOD analysis.

Run from the repository root after those captures:

```sh
python3 docs/reports/figures/football_stadium_architectural_material_fidelity_audit/make_figures.py
```

Outputs are compact JPEG contact sheets/pairs (labels match capture camera
names):

- `day_all_views.jpg`, `night_all_views.jpg` --- complete 28-camera strips;
- `day_architectural_surfaces.jpg`, `day_composites_pitch.jpg` --- key
  architectural/composite closeups;
- `day_night_pairs.jpg` --- identical-camera day/night pairs;
- `material_macros.jpg`, `facilities.jpg` --- extra live-day closeups and
  facility/bathroom/BOH/VIP interiors;
- `grass_closeups.jpg`, `grass_lod_sweep.jpg`, `grass_stadium_views.jpg` ---
  pitch grass closeups, 1.5--70 m LOD sweep and seating/aerial views;
- `grass_pattern_analysis.png` --- measured placement, histogram, 2D FFT and
  LOD fade;
- `debug_surfaces.jpg`, `debug_grass.jpg`, `night_debug_surfaces.jpg` ---
  live material debug channels (albedo, roughness, normal, height bump, AO,
  reflection, Fresnel, wetness, brush index);
- `night_extra_grass.jpg` --- night entrance/pitch/wet-room evidence.

Raw 1280x720 PNGs, server logs, rebuildable cache files and per-view SHA-256
manifests are transient evidence under `logs/stadium-material-fidelity-audit/`
and stay git-ignored.
