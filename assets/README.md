# Runtime assets

Binary assets that are not compiled into the engine and are staged to
`bin/assets/` by every build.

```text
assets/
└── models/
    └── bunny.obj     (optional test mesh; not committed)
```

`ObjDistanceFunction` loads meshes relative to the runtime working directory
(`bin/`), so the tracked path is `assets/models/<file>`. C++ 3D model
compositions live in the top-level `models/` source folder; do not stage that
folder as runtime data.
