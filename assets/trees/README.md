# Authored tree assets (`.vktree` / `.vkfoliage`)

`*.vktree` documents (`vulkan-tree` v1) are authored tree assets exported from
the Tree Lab editor or generated once by
`scripts/test_tree_documents.sh --generate-assets`. Each document stores:

- catalogue identity (`treeType`, `layerName`, `family`), `worldHeight`,
  procedural `trunkMaterial` base, placement material bases and impostor
  metadata;
- a relative `foliage` reference to a `.vkfoliage` document in `foliage/`
  holding the complete `FoliageParameters` set;
- every `TreeParameters` growth/crown/branch/light field;
- the authored skeleton node chain and foliage-cluster snapshot, so scenes load
  trees directly instead of re-running space colonization at runtime;
- an optional `model` reference to the generated procedural `.vkmodel`
  (`../models/trees/<treeType>.vkmodel`) that scenes also list in their
  `dynamicLayers` metadata.

The nine canonical biome assets cover Cork Oak, Eucalyptus and Pine in young,
middle-aged/mature and old generations. Scene documents reference each
`assets/trees/<treeType>.vktree` and `assets/models/trees/<treeType>.vkmodel`
from their tree `dynamicLayers` entries.

`foliage/` contains the `.vkfoliage` (`vulkan-foliage` v1) parameter documents
referenced by the trees.
