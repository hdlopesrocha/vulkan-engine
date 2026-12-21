# Runtime assets

Binary assets that are not compiled into the engine. Runtime subdirectories
are staged to `bin/assets/`, so runtime paths are `assets/<kind>/...` relative
to the app's working directory (`bin/`). Branding artwork is staged too because
Animation Studio's default 2D overlay layer composites `assets/branding/logo.png`
over exported animation frames.

```text
assets/
├── branding/    # project logo artwork (README/social + Animation Studio overlay)
├── fonts/       # ImGui fonts (fa-solid-900.ttf, Rajdhani Medium/SemiBold)
├── models/      # optional meshes (bunny.obj is not committed)
├── osm/         # real-world geodata: heightmaps/, forest/, water/
├── scenes/      # built-in `.vkscene` scene documents (authoritative library)
├── svg/         # brush SVG sources (test_logo.svg)
├── textures/    # 113 material packs plus sky/, foliage/, grid/
└── videos/      # converted base/extra clips and ignored raw/ masters
```

The build stages `models/`, `fonts/`, `osm/`, `svg/`, `textures/`, `scenes/`
and `branding/` into `bin/assets/`. Converted videos are staged by `videos-stage` into
`bin/assets/videos/{base,extra}`; the ignored `videos/raw/` masters are never
copied. `branding/logo.png` is referenced at runtime by the Animation Studio
default overlay layer.

Each subdirectory has its own README with loading/staging details:
[`branding/`](branding/README.md), [`textures/`](textures/README.md),
[`osm/`](osm/README.md), [`scenes/`](scenes/README.md),
[`svg/`](svg/README.md), [`fonts/`](fonts/README.md),
[`videos/`](videos/README.md).

`ObjDistanceFunction` loads meshes relative to the runtime working directory
(`bin/`), so the tracked path is `assets/models/<file>`. C++ 3D model
compositions live in the top-level `models/` source folder; do not stage that
folder as runtime data.
