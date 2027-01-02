# `src/world/landmarks/document/`

Vulkan-free `.vkmodel` landmark model document model, library discovery and
generic SDF/impostor executor. Landmark geometry lives entirely in data under
`assets/models/*.vkmodel`; this folder contains no landmark-specific geometry.

**API reference:** [API.md](API.md) · **Format specification:**
[docs/specs/model-document.md](../../../../docs/specs/model-document.md)

| File | Role |
|---|---|
| `ModelDocument.hpp/.cpp` | Parses/validates `vulkan-model` v1 documents (`metadata`, required `comments`, `modelType`, `dimensions`, `bounds`, procedural-only `materials`, ordered `operations`, optional embedded `program`, `impostor`), deterministic serialization/hash, atomic save/load, generic primitive builder (`box`, `roundedBox`, `ellipsoid`, `capsule`, `taperedCapsule`, `cylinder`, `torus`, `pyramid`, `prism`, `robe`, `crenellatedWall`, `convexHull`, `intersection`) stamping with procedural brush MSBs, root rebasing and world base/yaw placement, and canonical impostor-solid parsing. `defaultPainterScale` defaults to `1.0` (real-world one triplanar texture cycle per metre); built-in models normalize bounds/operation/program painter scales to `1.0`. `stamp()` retains legacy configure/reset semantics; `stampInto()` is the non-resetting, root-preserving execution path used by multi-model batches. |
| `ModelDocumentLibrary.hpp/.cpp` | Recursive `*.vkmodel` discovery across category folders in the `.vksettings` models directory (`VULKAN_MODEL_LIBRARY` override), duplicate type rejection and lookup by type/name with recursive path resolution for bare/type names. |
