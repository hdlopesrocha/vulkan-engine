#include "src/world/civilizations/ArchitectureLabScene.hpp"

#include <iostream>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {
void translatePlan(ArchitecturalPlan& plan, const glm::vec3& offset) {
    for (auto& p : plan.primitives) p.center += offset;
    for (auto& r : plan.rooms) { r.min += offset; r.max += offset; }
    for (auto& o : plan.openings) o.center += offset;
}
ArchitecturalPlan mergePlans(const std::vector<ArchitecturalPlan>& parts,
                             const std::vector<glm::vec3>& offsets,
                             bool includeGround) {
    ArchitecturalPlan combined;
    combined.title = "Architecture Lab";
    combined.typologyId = "lab";
    combined.styleId = "multiple";
    combined.regionId = "europe";
    combined.periodId = "multiple";
    combined.seed = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
        ArchitecturalPlan copy = parts[i];
        translatePlan(copy, offsets[i]);
        combined.primitives.insert(combined.primitives.end(),
                                   copy.primitives.begin(), copy.primitives.end());
        combined.rooms.insert(combined.rooms.end(), copy.rooms.begin(), copy.rooms.end());
        combined.openings.insert(combined.openings.end(), copy.openings.begin(), copy.openings.end());
        combined.materialIds.insert(combined.materialIds.end(),
                                    copy.materialIds.begin(), copy.materialIds.end());
        combined.provenance.push_back("entry:" + std::to_string(i) + ":" + copy.title);
    }
    if (includeGround) {
        const glm::vec3 lo = combined.boundsMin(), hi = combined.boundsMax();
        const float cx = 0.5f * (lo.x + hi.x), cz = 0.5f * (lo.z + hi.z);
        const float sx = (hi.x - lo.x) + 16.0f, sz = (hi.z - lo.z) + 16.0f;
        ArchitecturalComponents::addBox(combined,
            ArchitecturalPrimitive::Operation::Add,
            ArchitecturalMaterialRole::Paving,
            {cx, -0.5f, cz}, {sx, 0.16f, sz}, "lab-ground", "ground-slab", 0.5f);
    }
    return combined;
}
}  // namespace

void ArchitectureLabScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    error_.clear();
    combined_ = {};
    const SceneDocument* doc = sceneDocument();
    if (!doc) { error_ = "ArchitectureLabScene has no SceneDocument"; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return; }
    const geojson::Value* cfg = doc->configObject("architectureLab");
    if (!cfg) { error_ = "sceneConfiguration.architectureLab missing"; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return; }
    ArchitectureLabRecipe recipe;
    if (!recipe.fromJson(*cfg)) { error_ = "invalid architectureLab recipe"; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return; }
    HistoricalDatabase db;
    std::string dbError;
    if (!HistoricalDatabase::loadBuiltin(db, &dbError)) {
        error_ = "failed to load historical database: " + dbError; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return;
    }
    std::vector<ArchitecturalPlan> parts;
    std::vector<glm::vec3> offsets;
    float cursorX = 0.0f;
    for (size_t i = 0; i < recipe.entries.size(); ++i) {
        std::string genError;
        ResidentialBuilding building =
            ResidentialBuildingGenerator::generate(db, recipe.entries[i], &genError);
        if (!building.valid()) {
            std::cerr << "[ArchitectureLab] entry " << i << " invalid: "
                      << genError << " (errors=" << building.validation.errorCount()
                      << ")\n";
        }
        parts.push_back(building.plan);
        const glm::vec3 lo = building.plan.boundsMin(), hi = building.plan.boundsMax();
        const float width = hi.x - lo.x;
        const float offsetX = cursorX - lo.x;
        offsets.push_back({offsetX, 0.0f, -0.5f * (lo.z + hi.z)});
        cursorX += width + recipe.spacingMeters;
    }
    combined_ = mergePlans(parts, offsets, recipe.includeGround);
    if (octrees.empty() || !octrees[0]) {
        error_ = "ArchitectureLabScene requires an opaque layer"; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return;
    }
    if (updateHandlers.empty() || deleteHandlers.empty()) {
        error_ = "ArchitectureLabScene missing octree handlers"; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return;
    }
    ModelDocument model;
    std::string parseError;
    const std::string modelJson = combined_.serializeModelDocument();
    if (!model.deserialize(modelJson, &parseError)) {
        error_ = "generated model rejected by ModelDocument: " + parseError; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return;
    }
    std::string stampError;
    if (!model.stamp(*octrees[0], updateHandlers[0], deleteHandlers[0],
                     glm::vec3(0.0f), 0.0f, &stampError)) {
        error_ = "ModelDocument stamp failed: " + stampError; std::cerr << "[ArchitectureLab] " << error_ << std::endl; return;
    }
    std::cout << "[ArchitectureLab] generated " << parts.size()
              << " building(s), " << combined_.primitiveCount()
              << " SDF operations" << std::endl;
}
