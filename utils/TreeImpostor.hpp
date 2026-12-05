#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "LayerImpostor.hpp"
#include "TreeBiomeFamily.hpp"
#include "TreeImpostorFamilyForest.hpp"
#include "TreeImpostorSolid.hpp"
#include "TreeImpostorSpot.hpp"

class HeightMap;
class BoundingSphere;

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
ForestLayout findBiomeForests(const HeightMap& heightMap,
                              const BoundingSphere& mapVolume,
                              size_t treesPerFamily);

// Rasterizes the generated tree into a view atlas and records one impostor
// instance per spot. `worldHeight` is the nominal world height of a spot with
// scale 1. The atlas stores unlit linear albedo, a tree-space canopy normal,
// foliage coverage and AO so the runtime can re-light the billboard with the
// live sun. `barkColor` is the family's sRGB bark average, `foliageTint`
// matches the near leaf cards' family/settings tint, and `family` selects the
// same leaf-atlas pair (Cork 0/1, Eucalyptus 2/3, Pine 4/5) as the cards.
// Returns null when the handler produced no geometry.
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
