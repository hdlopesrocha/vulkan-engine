# Georeference documents (`.vkgeo`)

Versioned `vulkan-georeference` v1 documents describing one satellite-DEM
site's coordinate system, crop bounds, DEM extent, vertical range, ocean slab
and staged OSM data paths. Parsed by `GeoReferenceDocument`
(`src/world/scenes/document/GeoReferenceDocument.{hpp,cpp}`).

| File | Site | Summary |
|---|---|---|
| `lisbon.vkgeo` | Lisbon | UTM 29N (`EPSG:32629`), 125 m EU-DEM crop (40 × 50 km), map root 65,536 m, OSM forest/water paths. |
| `madeira.vkgeo` | Madeira | UTM 28N (`EPSG:32628`), 200 m Copernicus GLO-30 crop (112 × 88 km), map root 262,144 m plus Atlantic ocean slab, OSM forest/water paths. |

`lisbon.vkscene` and `madeira.vkscene` only reference these files through
`sceneConfiguration.georeference`; georeference fields no longer live in the
scene documents or terrain loaders. `GeoReferenceDocument::resolvePath()`
accepts absolute, CWD-relative, scene-relative or staged `assets/geo/` paths.
