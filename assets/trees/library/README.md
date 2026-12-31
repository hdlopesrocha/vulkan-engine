# Tree Lab validation library

Generated 30-species × five-stage (Sapling, Young, Mature, Old, Ancient)
precomputed tree assets, produced by the headless pipeline:

```bash
scripts/generate_tree_assets.sh --validation-library . --stages all --write-models \
  --validation-manifest assets/trees/library/validation-catalogue.json
```

Layout:

- `assets/trees/library/<species-slug>/<tree-type>.vktree` — committed
  `vulkan-tree` v3 authored snapshot (parameters, skeleton/clusters, roots,
  flowers/fruits, cavities, trunk details, botanical metadata) migrated from
  its v2 snapshot with the authoritative six-slot `parameters.materials`
  binding from `BotanicalMaterialCatalog::defaultBinding(species)`. Known-but-
  unavailable bark identities in 22 species / 110 library assets are preserved
  verbatim; snapshots were not regenerated.
- `assets/trees/library/<species-slug>/foliage/<tree-type>.vkfoliage` —
  `vulkan-foliage` v2 parameter sidecar.
- `assets/models/trees/library/<species-slug>/<tree-type>.vkmodel` — generated
  `vulkan-model` v1 SDF export with procedural materials, branch/trunk/root
  capsules, foliage/feature proxies, cavity cuts, LOD metadata and impostor
  solids.
- `validation-catalogue.json` — deterministic catalogue manifest (entries,
  species, stages, seven validation cameras and paths).

Species slugs include the Madeira/tropical keywords used by the Madeira
cinematic foreground selection:
`banana-plant`, `canary-laurel`, `madeira-mahogany`, `madeira-til`,
`madeira-heather`, `madeira-juniper` (the grapevine keyword set also matches
`white-willow` / `fig`).

Validation scene descriptor: `assets/scenes/tree-lab-validation.vkscene`.
