# RenderDoc report tools

Reproducible helpers for the phase-4 scene-forest report. They are plain Python
scripts with no third-party dependencies beyond the report environment
(`matplotlib` for charts; the RenderDoc capture parser uses only the XML export).

| Script | Purpose |
|---|---|
| `parse_phase4.py` | Parses `logs/perf/phase4/*.log` into `data/phase4/{summary,load_phases,forest_units,frame_stats}.csv` and `measurements.txt`. |
| `parse_renderdoc_phase4.py` | Converts the RenderDoc capture XML export into `data/phase4/capture_stats.json` (draw/dispatch/barrier/resource counts). |
| `make_phase4_charts.py` | Generates the report charts under `figures/phase4/`, including the tree-model cache and root/card-culling follow-ups. |

## RenderDoc export path

qrenderdoc replay of the 1.51 GB Main capture was killed by the host, but
`renderdoccmd` conversion and thumbnail extraction work:

```sh
renderdoccmd thumb --out=main_thumb.png main_capture_frame4356.rdc
renderdoccmd convert -f main_capture_frame4356.rdc -i rdc -c xml -o main.xml
python3 docs/renderdoc/tools/parse_renderdoc_phase4.py \
  main.xml main_capture_frame4356.rdc
```

The `.rdc` and full `.xml` intentionally stay outside the repository; only the
small `capture_stats.json` and the thumbnail are committed.

## Report build

```sh
python3 docs/renderdoc/tools/parse_phase4.py
python3 docs/renderdoc/tools/make_phase4_charts.py
cd docs/renderdoc
pdflatex -interaction=nonstopmode -halt-on-error scene_forest_performance.tex
pdflatex -interaction=nonstopmode -halt-on-error scene_forest_performance.tex
```
