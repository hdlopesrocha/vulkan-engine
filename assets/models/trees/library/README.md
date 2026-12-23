# Tree Lab validation models

Precomputed `vulkan-model` v1 exports for the Tree Lab validation library
(30 species × five stages = 150 models), matching the `.vktree`/`.vkfoliage`
documents under `assets/trees/library/`.

Each model is produced through `TreeDocument::toModel()` (no hand-authored
geometry): procedural materials (`bark`, `bark_deep`, `deadwood`, `roots`,
`exposedRoots`, `leaves`, `leaves_autumn`, `flowers`, `fruits`), tapered-capsule
trunk/branch/root/trunk-detail operations, foliage/flower/fruit ellipsoid
proxies, cavity `cut` operations, impostor solids (crown, trunk, root), complete
bounds/stats in dimensions, and compact LOD representations in
`extraFields.tree.lods` (`full`, `medium`, `coarse`, `impostor`).

Regenerate with:

```bash
scripts/generate_tree_assets.sh --validation-library . --stages all --write-models \
  --validation-manifest assets/trees/library/validation-catalogue.json
```
