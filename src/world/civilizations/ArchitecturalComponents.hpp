#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/civilizations/ArchitecturalStyleProfile.hpp"
#include "src/world/civilizations/ResidentialOpening.hpp"

// Reusable procedural architectural component builders shared by residential,
// religious, garden and agricultural generators. Every helper emits ordered
// SDF primitives and metadata into an ArchitecturalPlan.
class ArchitecturalComponents {
public:
    static void addBox(ArchitecturalPlan& plan,
                       ArchitecturalPrimitive::Operation op,
                       ArchitecturalMaterialRole role,
                       const glm::vec3& center, const glm::vec3& size,
                       const std::string& group, const std::string& label,
                       float tile = 0.25f, float simplifier = 0.05f,
                       const glm::vec3& rotationDeg = glm::vec3(0.0f));
    static void addPrism(ArchitecturalPlan& plan,
                         ArchitecturalPrimitive::Operation op,
                         ArchitecturalMaterialRole role,
                         const glm::vec3& center, const glm::vec3& size,
                         const std::string& group, const std::string& label,
                         float tile = 0.25f, const glm::vec3& rotationDeg = glm::vec3(0.0f));
    static void addPyramid(ArchitecturalPlan& plan,
                           ArchitecturalPrimitive::Operation op,
                           ArchitecturalMaterialRole role,
                           const glm::vec3& baseCenter, const glm::vec3& size,
                           const std::string& group, const std::string& label,
                           float tile = 0.25f, const glm::vec3& rotationDeg = glm::vec3(0.0f));
    static void addCylinder(ArchitecturalPlan& plan,
                            ArchitecturalPrimitive::Operation op,
                            ArchitecturalMaterialRole role,
                            const glm::vec3& center, float diameter, float height,
                            const std::string& group, const std::string& label,
                            float tile = 0.25f);

    // Opening cuts/details. Call cutOpening() for every opening after walls
    // are emitted and before frames; call addOpeningDetails() afterwards.
    static glm::vec3 openingCutSize(const ResidentialOpening& opening,
                                    const glm::vec3& wallSize);
    static void cutOpening(ArchitecturalPlan& plan, const ResidentialOpening& opening);
    static void addOpeningDetails(ArchitecturalPlan& plan,
                                  const ResidentialOpening& opening,
                                  const ArchitecturalStyleProfile& profile);

    // Roof: gable prism, hip pyramid, flat terrace with parapet, or steep
    // thatched prism. Returns roof rise above wallTop.
    static float addRoof(ArchitecturalPlan& plan,
                         const ArchitecturalStyleProfile& profile,
                         float width, float depth, float wallTop,
                         float roofPitchDeg, float eaveOverhang);

    static void addChimney(ArchitecturalPlan& plan,
                           const ArchitecturalStyleProfile& profile,
                           const glm::vec3& base, float height);
    static void addExternalStoneStair(ArchitecturalPlan& plan,
                                      const ArchitecturalStyleProfile& profile,
                                      float wallX, float floorBase, float storeyHeight,
                                      float depth, float zCenter, bool doorOnSouth);
    static void addBalcony(ArchitecturalPlan& plan,
                           const ArchitecturalStyleProfile& profile,
                           float width, float floorY, float zFront, float depth,
                           float offsetX = 0.0f);
    static void addVeranda(ArchitecturalPlan& plan,
                           const ArchitecturalStyleProfile& profile,
                           float width, float floorBase, float storeyHeight,
                           float zFront, float depth, float offsetX = 0.0f);
    static void addHearth(ArchitecturalPlan& plan,
                          const ArchitecturalStyleProfile& profile,
                          const glm::vec3& center, float width);
    static void addInteriorStair(ArchitecturalPlan& plan,
                                 ArchitecturalMaterialRole role,
                                 const glm::vec3& start, float floorRise,
                                 float run, float width, bool alongX);
    static void addColumnRow(ArchitecturalPlan& plan,
                             ArchitecturalMaterialRole role,
                             const glm::vec3& start, const glm::vec3& end,
                             int count, float height, float diameter);
    static void addEspigueiro(ArchitecturalPlan& plan,
                              ArchitecturalMaterialRole stoneRole,
                              ArchitecturalMaterialRole roofRole,
                              const glm::vec3& center, float size);
    static void addOutbuildingWing(ArchitecturalPlan& plan,
                                   const ArchitecturalStyleProfile& profile,
                                   const glm::vec3& center, float width, float depth,
                                   float height, float roofPitchDeg);
    static void addEira(ArchitecturalPlan& plan, const glm::vec3& center,
                        float width, float depth, ArchitecturalMaterialRole role);
    static void addCistern(ArchitecturalPlan& plan, const glm::vec3& center,
                           float radius, float height, ArchitecturalMaterialRole role);
    static void addAzulejoBench(ArchitecturalPlan& plan, const glm::vec3& center,
                                float width, float height, float depth);
    static void addFountainBasin(ArchitecturalPlan& plan, const glm::vec3& center,
                                 float radius, float height,
                                 ArchitecturalMaterialRole stoneRole);
    // Emits a timber-framed upper storey skin on a rectangular wall box.
    static void addHalfTimbering(ArchitecturalPlan& plan,
                                 float width, float depth, float floorY,
                                 float storeyHeight, float wallThickness,
                                 ArchitecturalMaterialRole timberRole);
};
