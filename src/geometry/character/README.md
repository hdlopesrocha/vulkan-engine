# `src/geometry/character/` — Shared character SDF geometry library

Vulkan-free, content-hashed library of immutable organic SDF primitives shared
by all character regions and instances. Part of the Human Character Studio
foundation ([`docs/human_character_studio.tex`](../../../docs/human_character_studio.tex)).

| File | Role |
|---|---|
| `CharacterMaterialStyle.hpp` | Shading family enum matching GLSL `RM_CHAR_STYLE_*` (skin, shirt, pants, shoes, hair, eye). |
| `CharacterPrimitiveKind.hpp`, `CharacterPrimitive.hpp` | Tapered capsule / ellipsoid / sphere primitive in template-local (bone-local) metres. |
| `CharacterGeometryTemplate.hpp/.cpp` | Immutable template: content hash, conservative local bounds, SDF evaluate/normal, conservative distance. |
| `CharacterGeometryLibrary.hpp/.cpp` | Global library: 11 default human templates for 17 regions, duplicate detection, stable keys, reference counts, Copy-on-Write `cloneForEdit`, transformed SDF/normal evaluation and conservative step helper. |

The default human uses shared templates for symmetric left/right limbs
(`upper-arm`, `forearm`, `hand`, `thigh`, `lower-leg`, `foot`) and unique
templates for head/neck/thorax/abdomen/pelvis. Runtime placement and pose live
in [`src/world/characters/`](../../world/characters/README.md).
