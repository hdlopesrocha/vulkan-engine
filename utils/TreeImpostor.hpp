#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

#include <glm/glm.hpp>

#include "LayerImpostor.hpp"
#include "TreeBiomeCatalog.hpp"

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
// GPU readback.
namespace treeimpostor {

struct Spot {
    glm::vec3 position{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    float yaw = 0.0f;     // radians
    float scale = 1.0f;   // relative size variation (0.8..1.2)
    int material = -1;    // classified ground material at the spot
    int generation = 0;   // treebiome generation index (0..2)
};

// One non-tree solid rendered into a static-object impostor atlas. The
// statue and bridge use this path: their near representation is the stamped
// SDF, and their far billboard is baked from the same boxes/capsules/
// ellipsoids so the hand-off keeps the silhouette. Coordinates are canonical
// (the object's base at y=0, centred on X/Z); the instance position/yaw places
// the billboard in the world.
struct Solid {
    enum class Shape { Box, Capsule, Ellipsoid };

    Shape shape = Shape::Box;
    glm::vec3 center{0.0f};       // Box/Ellipsoid centre
    glm::vec3 halfExtents{0.5f};  // Box half extents / Ellipsoid radii
    glm::vec3 a{0.0f};            // Capsule start
    glm::vec3 b{0.0f};            // Capsule end
    float r1 = 0.0f;              // Capsule start radius
    float r2 = 0.0f;              // Capsule end radius
    glm::vec3 color{0.5f};        // sRGB albedo
};

// One cohesive forest patch: a cluster of spots inside a grass-biome region.
struct ForestPatch {
    glm::vec2 center{0.0f};   // world XZ centroid
    float centerHeight = 0.0f; // terrain height at the centroid
    float radius = 0.0f;      // world-space radius of the patch
    int material = -1;        // dominant grass material of the patch
    size_t cells = 0;         // coarse placement cells in the compact core
    size_t trees = 0;         // stamped instances assigned to the patch
    float meanScore = 0.0f;   // mean placement potential (diagnostics)
};

// Spots and patches for one tree family. Each spot carries its generation so
// the three generation layers can share one family placement pass and mix
// their variants inside each grove.
struct FamilyForest {
    treebiome::Family family = treebiome::Family::Cork;
    std::vector<Spot> spots;
    std::vector<ForestPatch> patches;
};

using ForestLayout = std::array<FamilyForest, treebiome::kFamilyCount>;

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
