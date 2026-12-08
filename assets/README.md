# Runtime assets

Binary assets that are not compiled into the engine. The whole tree is staged
to `bin/assets/` by every build, so runtime paths are `assets/<kind>/...`
relative to the app's working directory (`bin/`).

```text
assets/
├── fonts/       # ImGui fonts (fa-solid-900.ttf, Rajdhani Medium/SemiBold)
├── models/      # optional meshes (bunny.obj is not committed)
├── osm/         # real-world geodata: heightmaps/, forest/, water/
├── svg/         # brush SVG sources (test_logo.svg)
├── textures/    # 113 material packs plus sky/, foliage/, grid/
└── videos/      # converted base/extra clips and ignored raw/ masters
```

The build stages `models/`, `fonts/`, `osm/`, `svg/` and `textures/` into
`bin/assets/`. Converted videos are staged by `videos-stage` into
`bin/assets/videos/{base,extra}`; the ignored `videos/raw/` masters are never
copied.

Each subdirectory has its own README with loading/staging details:
[`textures/`](textures/README.md), [`osm/`](osm/README.md),
[`svg/`](svg/README.md), [`fonts/`](fonts/README.md),
[`videos/`](videos/README.md).

`ObjDistanceFunction` loads meshes relative to the runtime working directory
(`bin/`), so the tracked path is `assets/models/<file>`. C++ 3D model
compositions live in the top-level `models/` source folder; do not stage that
folder as runtime data.
