#pragma once

#include <string>

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ReligiousArchitectureProfile.hpp"

// Reusable procedural religious architecture component builders (portal,
// buttresses, towers, domes, rose windows, vault ribs, altar/retable, cloister
// and monastic ranges). Built on the shared ArchitecturalComponents kit.
class ReligiousComponents {
public:
    static void addPortal(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                          float x, float y, float z, float width, float height,
                          float wallThickness, bool westFacing);
    static void addRoseWindow(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                              float x, float y, float z, float radius, float wallThickness);
    static void addStainedWindow(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                                 ResidentialOpening::WallSide side, float alongPos, int bay,
                                 float sill, float width, float height,
                                 float W, float D, float t, bool pointed);
    static void addButtress(ArchitecturalPlan& plan, ArchitecturalMaterialRole role,
                            const glm::vec3& center, float height, float width, float depth,
                            const std::string& id = "");
    static void addFlyingButtress(ArchitecturalPlan& plan, ArchitecturalMaterialRole role,
                                  const glm::vec3& wallTop, const glm::vec3& pierTop, float height,
                                  const std::string& id = "");
    static void addTower(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                         const glm::vec3& base, float width, float depth, float height,
                         bool belfryOpenings, const std::string& id = "");
    static void addBellGable(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                             const glm::vec3& base, float width, float height, float thickness,
                             const std::string& id = "tower/bell-gable");
    static void addDome(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                        const glm::vec3& center, float diameter, float drumHeight, float domeHeight,
                        const std::string& id = "dome/main");
    static void addVaultRibs(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                             float bayLength, int bays, float naveWidth, float eaveY,
                             float zStart, bool transverseOnly = false);
    static void addAltar(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                         const glm::vec3& center, float width, float depth, float dais);
    static void addChoirStalls(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                               float xCenter, float floorY, float z, float width, int rows);
    static void addPulpit(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                          const glm::vec3& base, float height);
    static void addPews(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                        float xCenter, float floorY, float zStart, float zEnd,
                        float aisleClearWidth);
    static void addCloister(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                            const glm::vec3& origin, float size, float wallHeight,
                            ArchitecturalMaterialRole roofRole);
    static void addMonasticRange(ArchitecturalPlan& plan, const ReligiousArchitectureProfile& profile,
                                 const glm::vec3& center, float width, float depth,
                                 float height, const std::string& label);
};
