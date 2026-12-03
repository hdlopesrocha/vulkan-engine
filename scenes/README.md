# `scenes/` — local scene bundles

This is the default directory for saved scene files. `*.scene` is ignored by
git, so this directory starts empty and only this README is tracked. Scene
bundles are local snapshots; they are not required to run the engine (procedural
scenes are generated in code).

## Save / load in the app

| Action | Menu |
|--------|------|
| Save the active local scene | **File → Save Scene…** |
| Load a bundle into the active tab | **File → Load Scene…** |
| Generate a procedural scene | **File → Generate Scene → Main / Open World / Test Shape / Music** |
| Create an additional scene tab | **File → Scene Tabs → New … Tab** |

The file pickers open at `scenes/default.scene`. Loads are performed by
`SceneManager` as a background content build, so the window stays responsive.
A loaded bundle replaces the active tab's layers; other tabs keep their own
`World` and `Camera`.

Saving is refused while rendering a remote scene. Loading a bundle also
replaces the active tab's layer list (names, renderer types, enabled flags),
so procedural scene tabs are not preserved as procedural types once a file is
loaded into them.

The `Open World` procedural scene (`OpenWorldLoader`) is a finite island built
from Inigo Quilez-style domain-warped fBm with ridged mountains
(`math/OpenWorldSurface`), sampled into the engine's heightmap SDF
(`HeightMapDistanceFunction`), plus a water layer built like `MainSceneLoader`'s
sea clip, the map volume minus the opaque terrain (Main itself clips a spherical
map, Open World a box).
It is generated at real-world scale: a 30.7 km square map with a 2048 m
summit, coastal lowlands and a 120 m tessellation frontier. Start it from the
menu or headless with `VULKAN_OPEN_WORLD=1`.

## Bundle format

`.scene` is a **gzip-compressed binary bundle**, not JSON. Current version is
`SCNBNDL1`/`v2` (the loader also accepts the legacy two-layer `v1`):

1. Header: 8-byte magic, version, `hasSettings`.
2. Layer count, then per layer:
   - layer name,
   - renderer type (`Solid`, `Water`, `Video`),
   - enabled flag,
   - an `OctreeFile` stream with the layer's SDF nodes.
3. Optional raw `Settings` block (POD) when the app saved it.

The camera and scene-tab metadata are **not** stored in the bundle. Cameras and
tabs are owned by `SceneManager`; a file load keeps the active tab's camera and
uses the loader's object placement.

## Headless server

`bin/server` resolves a scene in this order unless `--generate` is passed:

1. `--scene <path>` (or `--scene=<path>`),
2. `scenes/default.scene` from the current working directory,
3. `../scenes/default.scene` (running from `bin/`),
4. `bin/scenes/default.scene`,
5. procedural `MainSceneLoader` when no bundle exists.

The standalone server binds its `LocalScene` and serves chunks/edit events; it
does not need a GPU.

## Notes

- `*.scene` is gitignored. Commit a scene only intentionally (for example as a
  small test fixture) and adjust `.gitignore`/naming deliberately.
- Blender exports default to `scenes/octree.blend` in the picker, but the
  chosen output path is used. `.blend`/`.glb` files are not ignored by the
  current rules; keep large generated assets out of commits.
- A corrupted or version-mismatched bundle prints a `LocalScene::load()`
  diagnostic and does not modify the scene. Check `logs/run.log` for the exact
  reason.
- Large bundles grow with octree resolution. Prefer regenerating procedural
  scenes or saving after simplification when a fixture only needs a coarse
  result.
- When comparing two captures, use separate files such as
  `scenes/terrain_before.scene` and `scenes/terrain_after.scene`; the active tab
  can load either without restarting the app.
