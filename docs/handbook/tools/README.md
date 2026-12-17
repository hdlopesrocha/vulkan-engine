# `docs/handbook/tools/`

Reproducible helper scripts for the definitive handbook.

| File | Purpose |
|---|---|
| `generate_charts.py` | Deterministic figure generator: renders the quantitative charts (`pipeline-startup.png`, `forest-scaling.png`, `svso-work.png`, `source-inventory.png`) with matplotlib and the architecture/frame/folder-dependency diagrams (`architecture-map`, `frame-passes`, `folder-dependencies`) with Graphviz `dot`. Contains the documented measurement inputs inline with source references and writes only into `figures/charts/`. |
| `build.sh` | Local two-pass `pdflatex` build wrapper writing all outputs to `logs/handbook/`; equivalent to `make docs`. |

Requirements: `python3` with `matplotlib` and `numpy`, Graphviz `dot`, TeX
Live `pdflatex` with the packages loaded by `styles/preamble.tex` (standard
`texlive-latex-extra`/`pgf` set). No network access is used.

Run from the repository root:

```sh
python3 docs/handbook/tools/generate_charts.py
bash docs/handbook/tools/build.sh
```

`generate_charts.py` writes `.dot` sources next to the rendered PDF/PNG files
for traceability. Curated chart outputs are committed under
`docs/handbook/figures/charts/` so `make docs` can build without rasterizing
the source tree again.
