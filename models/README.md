# `models/`

CPU-side 3D model compositions, the procedural tree model, and the Lisbon
road-network source reader. Models are Vulkan-free: they stamp themselves into
a scene `Octree` through existing SDF primitives and expose a canonical solid
list for the far-distance impostor baker. Scene loaders, renderers, widgets and
runtime assets stay outside this folder.

**API reference:** [API.md](API.md)

## Layout

| Folder | Contents |
|---|---|
| `tree/` | Procedural tree model: parameters, presets, attractor field, generator, skeleton→octree stamping, biome catalogue hooks. |
| `tree/foliage/` | Tree leaf representation: foliage settings, deterministic leaf-card builder, atlas/family types and card instance format. |
| `statues/` | Statue/monument compositions: Cristo Rei, Padrão dos Descobrimentos. |
| `buildings/` | Building compositions: Castelo de São Jorge. |
| `infrastructure/` | Large structures and networks: Ponte 25 de Abril, Aqueduto das Águas Livres, the OSM `LisbonRoads` reader/stamper and its `HighwayClass`. |

SDF primitives stay in [`sdf/primitives/`](../sdf/primitives/README.md); GPU
renderers stay in `vulkan/renderer/{tree,foliage}` and shaders in
`shaders/renderer/{tree,foliage}`. Runtime mesh assets are staged from
[`assets/`](../assets/README.md), not from this source folder.

## Model contract

A composed model class provides:

```cpp
static void stamp(Octree& octree,
                  Octree::OctreeNodeDataHandler& updateHandler,
                  Octree::OctreeNodeDataHandler& deleteHandler,
                  const glm::vec3& placement, ...);
static std::vector<treeimpostor::Solid> impostorSolids();
```

`stamp` adds boxes/capsules/ellipsoids/CSG into the layer octree with the
material/painter constants from `scenes/SceneMaterialTable.hpp`; the loader
owns the layer root, placement, tile size and the `LayerImpostor` bake.
`impostorSolids` returns the canonical silhouette (base at y=0) used by
`utils/TreeImpostor`.

Allowed dependencies: `math/`, `space/`, `sdf/`, `painters/`,
`utils/TreeImpostorSolid.hpp` and the material constants. The Lisbon road
reader may additionally include `scenes/LisbonGeoreference.hpp` for the shared
UTM/scene projection; that is a constants header, not a loader. Models must not
include `Scene`, scene loaders, renderers, widgets or `MyApp`.

`infrastructure/LisbonRoads` is the one non-composition source here: it parses
the OSM GeoJSON extract and stamps its cut/fill/paint passes into the caller's
terrain octree. It keeps the same Vulkan-free boundary and adds no runtime
assets beyond the staged `roads/` data.

## See also

- [tree/README.md](tree/README.md), [tree/foliage/README.md](tree/foliage/README.md)
- [statues/README.md](statues/README.md), [buildings/README.md](buildings/README.md), [infrastructure/README.md](infrastructure/README.md)
- [docs/procedural_tree.md](../docs/procedural_tree.md), [docs/foliage.md](../docs/foliage.md)
- [docs/lisbon.md](../docs/lisbon.md)
