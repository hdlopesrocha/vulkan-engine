# Runtime assets

Binary assets that are not compiled into the engine. Runtime subdirectories
are staged to `bin/assets/`, so runtime paths are `assets/<kind>/...` relative
to the app's working directory (`bin/`). Branding media is staged too because
Animation Studio's default 2D overlay layer composites the green-keyed animated
video banner `assets/branding/developed-by-banner.mp4` over exported animation
frames (`logo.png` remains available for image overlay layers).

```text
assets/
├── animations/  # tracked `.vkanim` Animation Studio projects (reference assets/scenes)
├── branding/    # logo, README art and animated green-screen overlay banner
├── fonts/       # ImGui fonts (fa-solid-900.ttf, Rajdhani Medium/SemiBold)
├── geo/         # `.vkgeo` georeference documents (lisbon, madeira)
├── materials/   # `.vktextures`, `.vkmixers` and `.vkprocedural` material group documents
├── models/      # categorized `.vkmodel` documents: landmarks/, stadium/, trees/
├── osm/         # real-world geodata: heightmaps/, forest/, water/
├── scenes/      # built-in `.vkscene` scene documents (authoritative library)
├── svg/         # brush SVG sources (test_logo.svg)
├── textures/    # 113 material packs plus sky/, foliage/, grid/
├── trees/       # authored `.vktree` tree assets + `foliage/*.vkfoliage`
├── videos/      # converted base/extra clips and ignored raw/ masters
└── weather/     # 19 built-in `.vkweather` climate documents (authoritative library)
```

The build stages `geo/`, `materials/`, `models/`, `trees/`, `fonts/`, `osm/`,
`svg/`, `textures/`, `scenes/`, `branding/`, `animations/` and `weather/` into
`bin/assets/`. Converted videos are staged by `videos-stage` into
`bin/assets/videos/{base,extra}`; the ignored `videos/raw/` masters are never
copied. `branding/developed-by-banner.mp4` is referenced at runtime by the
Animation Studio default video overlay layer; `branding/logo.png` stays
available for image layers and static branding.

Each subdirectory has its own README with loading/staging details:
[`animations/`](animations/README.md), [`branding/`](branding/README.md),
[`geo/`](geo/README.md), [`materials/`](materials/README.md),
[`models/`](models/README.md), [`trees/`](trees/README.md),
[`textures/`](textures/README.md), [`osm/`](osm/README.md),
[`scenes/`](scenes/README.md), [`svg/`](svg/README.md),
[`fonts/`](fonts/README.md), [`videos/`](videos/README.md),
[`weather/`](weather/README.md).

`ObjDistanceFunction` loads meshes relative to the runtime working directory
(`bin/`), so the tracked path is `assets/models/<file>`. C++ 3D model
compositions live in the top-level `models/` source folder; do not stage that
folder as runtime data.
