# `src/world/landmarks/document/`

Vulkan-free `.vkmodel` landmark model document model, library discovery and
generic SDF/impostor executor. Landmark geometry lives entirely in data under
`assets/models/*.vkmodel`; this folder contains no landmark-specific geometry.

**API reference:** [API.md](API.md) · **Format specification:**
[docs/specs/model-document.md](../../../../docs/specs/model-document.md)

| File | Role |
|---|---|
| `ModelDocument.hpp/.cpp` | Parses/validates `vulkan-model` v1 documents (`metadata`, `modelType`, `dimensions`, `bounds`, `materials`, ordered `operations`, `impostor`), deterministic serialization/hash, atomic save/load, generic primitive builder (`box`, `ellipsoid`, `capsule`, `taperedCapsule`, `cylinder`, `torus`, `pyramid`, `prism`, `robe`, `crenellatedWall`, `convexHull`, `intersection`), root rebasing and world base/yaw placement, and canonical impostor-solid parsing. |
| `ModelDocumentLibrary.hpp/.cpp` | Sorted `*.vkmodel` discovery from the `.vksettings` models directory (`VULKAN_MODEL_LIBRARY` override), duplicate type rejection and lookup by type/name. |
