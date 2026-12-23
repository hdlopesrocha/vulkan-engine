# `src/geometry/character/` — Multilayer character SDF geometry and deformation

Vulkan-free, content-hashed library of immutable organic SDF primitives shared
by character regions/instances, extended into a multilayer anatomical
geometry system. Part of the Human Character Studio foundation
([`docs/human_character_studio.tex`](../../../docs/human_character_studio.tex),
[`docs/human_anatomy_multilayer.tex`](../../../docs/human_anatomy_multilayer.tex)).

| File | Role |
|---|---|
| `CharacterMaterialStyle.hpp/.cpp` | Shading-family enum preserving legacy skin/shirt/pants/shoes/hair/eye 0–5 and appending bone, muscle, tendon, fascia, fat, visceral fat, teeth, gums, nail, cartilage, eye sclera/iris/pupil, skin epidermis/dermis, mucosa, tongue, ligament (6–23); key/display/layer mapping helpers. |
| `CharacterPrimitiveKind.hpp`, `CharacterPrimitive.hpp` | Tapered capsule / ellipsoid / sphere / rounded-box primitive with tissue layer, owning bone/region, per-primitive smooth blend radius and rounded-box bevel. |
| `CharacterGeometryTemplate.hpp/.cpp` | Immutable template: content hash (including new fields), conservative bounds padded for blend expansion, grouped SDF evaluation (polynomial smooth union within a layer, hard min across layers), layer-local evaluation, rounded-box support, exact/soft normals and conservative distance. |
| `CharacterGeometryLibrary.hpp/.cpp` | Global library: 11 legacy default human templates, `createAnatomyTemplate()` (content-hashed full multilayer rest template), duplicate detection, stable keys, reference counts, COW `cloneForEdit`, world/layer SDF/normal evaluation and conservative step helper. |
| `CharacterAnatomyBuilder.hpp/.cpp` | Procedural builder for anatomically shaped layered primitives: skeleton (cranium/mandible/vertebrae/rib arcs/sternum/pelvis/girdle/long bones/carpals-metacarpals-phalanges/tarsals-metatarsals-toes), individual muscles with multi-profile belly chains and volume-preserving activation scaling, joint-wrapping tendons (finger tendons follow phalanges), fascia/aponeuroses/septa/retinaculae/capsules/ligaments, regional subcutaneous/visceral/facial fat pads, epidermis/dermis skin, detailed face (eyes sclera/iris/pupil, eyelids with blink contact, brows, nose cartilage/skin, lips/mouth, ears, teeth/gums/tongue), hands (palm/thenar/hypothenar/digits/nails/creases), feet (arch/heel/toes/nails), hair; applies posture, proportion/finger/toe length offsets, finger curl/spread/thumb opposition, jaw opening, breathing/heartbeat and subtle postural sway. Supports `buildRegion(region)` for incremental updates. |
| `CharacterAnatomyDeformerDiagnostics.hpp` | Per-update rebuild counts, rebuilt region list, per-region version counters, primitive/layer counts. |
| `CharacterAnatomyDeformer.hpp/.cpp` | Incremental multilayer evaluator/deformer caching deformed primitives per granular region; `setProfile(profile, dirtyRegionMask)`, `invalidateRegion/All`, pose/activation/time/breathing-aware `update()`, layered SDF evaluation/normal/conservative step and diagnostics. Smooth unions stay inside layers; hard boundary between layers. |

The default 1.75 m profile produces ~1500 layered primitives
(bone ~236, muscle ~532, tendon ~200, fascia/ligament ~220, fat ~30,
skin/face/teeth/nails/eye/hair ~270) and handles the complete scene in
~1 ms CPU build; the GPU upload publishes only the active visualization
mode's primitives through the existing dynamic SDF path.
