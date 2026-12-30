# Football Stadium complex report figures

Committed report inputs generated from the 50 fixed-camera day/night Maximum
captures under `logs/football-stadium-complex/renders/{day,night}/` by
`make_figures.py` (requires Pillow).

Run from the repository root after
`scripts/render_football_stadium_complex.sh`:

```sh
python3 docs/reports/figures/football_stadium_complex/make_figures.py
```

Outputs are compact JPEGs:

- `day_exterior_site.jpg`, `day_interior_facilities.jpg`,
  `day_seating_rainbow.jpg` and the matching `night_*.jpg` contact sheets
  with numbered labels matching `scripts/capture_football_stadium_views.py`;
- `pair_<view>.jpg` day (left) / night (right) comparisons for key views;
- `single_<mode>_<view>.jpg` full-width representative frames.

Raw 1280x720 PNGs, server logs and per-view SHA-256 manifests are transient
evidence under `logs/football-stadium-complex/renders/` and are not committed.
