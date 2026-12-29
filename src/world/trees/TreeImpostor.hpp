#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "src/world/layers/LayerImpostor.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeImpostorFamilyForest.hpp"
#include "src/world/trees/TreeImpostorSolid.hpp"
#include "src/world/trees/TreeImpostorSpot.hpp"

class HeightMap;
class BoundingSphere;
class ForestMask;
class MaterialVegetationContext;
class VegetationDensityField;
class LinearFeatureNetwork;
class EcosystemField;
class EcologicalRenderSnapshot;

namespace tree {
class TreeHandler;
}

// CPU baking and biome placement for the procedural-tree impostors.
//
// Each (family, generation) pair owns one generated tree and one LayerImpostor
// atlas. The same generated skeleton/foliage is stamped at every instance of
// that layer and rasterized into its atlas, so the billboard shown past
// Settings::impostorDistance matches the SDF geometry shown up close without a
// GPU readback. The data types live next to this header: Spot in
// TreeImpostorSpot.hpp, Solid in TreeImpostorSolid.hpp, ForestPatch in
// TreeImpostorForestPatch.hpp and FamilyForest/ForestLayout in
// TreeImpostorFamilyForest.hpp.
namespace treeimpostor {

// Deterministic forest placement for all three families. Each family has its
// own grass-biome material gate and forest-potential offset, so cork, eucalyptus
// and pine groves stay grouped and separated. Within a grove, generation slots
// are cycled so all three variants are mixed. `treesPerFamily` is the instance
// budget for each family; returns empty family entries when the terrain has no
// matching material band (e.g. a test scene).
//
// `mapVolume` is the map's finite clip volume: placement is restricted to its
// XZ footprint and both the sampled cell and the final trunk position must be
// inside the sphere, so no tree is planted on terrain the map clip removed.
//
// `forestMask` may be null. When set, groves grow only inside the mask, the
// grass-biome material gate is replaced by a land/slope gate (real woodland
// covers steep and high ground the biome bands do not) and placement becomes a
// full-density 32 m woodland-cell scatter; the procedural potential only
// shapes clearings inside the mapped areas. `fullDensity` extends the same
// 32 m candidate lattice to the unmasked Main/Open World map, using the
// procedural material/forest-potential gates instead of an OSM mask.
// `vegetation` is optional. When provided, the material-driven distribution
// replaces the legacy hard-coded landbrush::treeDensity table and supplies the
// per-grove spacing/clustering/clearing parameters, so forest type follows the
// mixed terrain material.
ForestLayout findBiomeForests(const HeightMap& heightMap,
                              const BoundingSphere& mapVolume,
                              size_t treesPerFamily,
                              const ForestMask* forestMask = nullptr,
                              const MaterialVegetationContext* vegetation = nullptr,
                              bool fullDensity = false,
                              const VegetationDensityField* densityField =
                                  nullptr,
                              const LinearFeatureNetwork* linearFeatures =
                                  nullptr,
                              const EcosystemField* ecosystemField = nullptr,
                              const EcologicalRenderSnapshot* ecologicalSnapshot =
                                  nullptr);

// Rasterizes the generated tree into a view atlas. The atlas is independent
// of the world placements, so one baked model can be shared by Main, Lisbon
// and Madeira. `barkColor` is the family's sRGB bark average, `foliageTint`
// matches the near leaf cards' family/settings tint, and `family` selects the
// same leaf-atlas pair (Cork 0/1, Eucalyptus 2/3, Pine 4/5) as the cards.
// Returns null when the handler and solids produced no geometry.
std::shared_ptr<const LayerImpostorAtlas> bakeAtlas(
    const tree::TreeHandler& handler, uint32_t seed,
    const glm::vec3& barkColor = glm::vec3(0.30f, 0.21f, 0.13f),
    const glm::vec3& foliageTint = glm::vec3(1.0f),
    treebiome::Family family = treebiome::Family::Cork,
    const std::vector<Solid>& solids = {});

// Plant overload: same baker and atlas layout, with an explicit leaf-atlas
// cell pair base (0/2/4, clamped to 0..4) instead of a tree family. Used by
// the desert plant catalogue so cacti/succulents share the tree impostor
// renderer and instance technique.
std::shared_ptr<const LayerImpostorAtlas> bakeAtlas(
    const tree::TreeHandler& handler, uint32_t seed,
    const glm::vec3& barkColor, const glm::vec3& foliageTint,
    int leafCellBase, const std::vector<Solid>& solids = {});

// Builds one impostor instance per spot from a baked atlas. `worldHeight` is
// the nominal world height of a spot with scale 1.
std::vector<LayerImpostorInstance> makeInstances(
    const LayerImpostorAtlas& atlas, const std::vector<Spot>& spots,
    float worldHeight);

// Convenience wrapper: bake the atlas and create the per-placement asset.
// Scene forests share the atlas and call this with their own spots.
std::shared_ptr<LayerImpostor> bake(const tree::TreeHandler& handler,
                                    const std::vector<Spot>& spots,
                                    float worldHeight,
                                    uint32_t seed,
                                    const glm::vec3& barkColor =
                                        glm::vec3(0.30f, 0.21f, 0.13f),
                                    const glm::vec3& foliageTint =
                                        glm::vec3(1.0f),
                                    treebiome::Family family =
                                        treebiome::Family::Cork,
                                    const std::vector<Solid>& solids = {});

} // namespace treeimpostor
