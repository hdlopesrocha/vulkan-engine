#include "src/world/civilizations/ReligiousLabScene.hpp"

#include <iostream>

#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"
#include "src/world/civilizations/ReligiousLabRecipe.hpp"
#include "src/world/history/HistoricalDatabase.hpp"
#include "src/world/landmarks/document/ModelDocument.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"

namespace {
void translatePlan(ArchitecturalPlan& plan, const glm::vec3& offset) {
    for (auto& p : plan.primitives) p.center += offset;
    for (auto& r : plan.rooms) { r.min += offset; r.max += offset; }
    for (auto& o : plan.openings) o.center += offset;
}
}  // namespace

void ReligiousLabScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    error_.clear(); combined_ = {};
    const SceneDocument* doc = sceneDocument();
    if (!doc) { error_ = "ReligiousLabScene has no SceneDocument"; std::cerr << "[ReligiousLab] " << error_ << std::endl; return; }
    const geojson::Value* cfg = doc->configObject("religiousLab");
    if (!cfg) { error_ = "sceneConfiguration.religiousLab missing"; std::cerr << "[ReligiousLab] " << error_ << std::endl; return; }
    ReligiousLabRecipe recipe;
    if (!recipe.fromJson(*cfg)) { error_ = "invalid religiousLab recipe"; std::cerr << "[ReligiousLab] " << error_ << std::endl; return; }
    HistoricalDatabase db;
    std::string dbError;
    if (!HistoricalDatabase::loadBuiltin(db, &dbError)) {
        error_ = "failed to load historical database: " + dbError; std::cerr << "[ReligiousLab] " << error_ << std::endl; return;
    }
    std::vector<ArchitecturalPlan> parts;
    float cursorX = 0.0f;
    std::vector<glm::vec3> offsets;
    for (size_t i = 0; i < recipe.entries.size(); ++i) {
        std::string genError;
        ReligiousBuilding b = ReligiousBuildingGenerator::generate(db, recipe.entries[i], &genError);
        if (!b.valid())
            std::cerr << "[ReligiousLab] entry " << i << " invalid: " << genError
                      << " (errors=" << b.validation.errorCount() << ")\n";
        ArchitecturalPlan plan = b.plan;
        const glm::vec3 lo = plan.boundsMin(), hi = plan.boundsMax();
        const float offsetX = cursorX - lo.x;
        offsets.push_back({offsetX, 0.0f, -0.5f * (lo.z + hi.z)});
        translatePlan(plan, offsets.back());
        parts.push_back(std::move(plan));
        cursorX += (hi.x - lo.x) + recipe.spacingMeters;
    }
    combined_.title = "Religious Architecture Lab";
    combined_.typologyId = "lab"; combined_.styleId = "multiple";
    combined_.regionId = "europe"; combined_.periodId = "multiple"; combined_.seed = 0;
    for (size_t i = 0; i < parts.size(); ++i) {
        combined_.primitives.insert(combined_.primitives.end(),
                                    parts[i].primitives.begin(), parts[i].primitives.end());
        combined_.rooms.insert(combined_.rooms.end(), parts[i].rooms.begin(), parts[i].rooms.end());
        combined_.openings.insert(combined_.openings.end(), parts[i].openings.begin(), parts[i].openings.end());
        combined_.materialIds.insert(combined_.materialIds.end(),
                                     parts[i].materialIds.begin(), parts[i].materialIds.end());
        combined_.provenance.push_back("entry:" + std::to_string(i) + ":" + parts[i].title);
    }
    if (recipe.includeGround && !combined_.primitives.empty()) {
        const glm::vec3 lo = combined_.boundsMin(), hi = combined_.boundsMax();
        ArchitecturalComponents::addBox(combined_, ArchitecturalPrimitive::Operation::Add,
            ArchitecturalMaterialRole::Paving,
            {0.5f * (lo.x + hi.x), -0.5f, 0.5f * (lo.z + hi.z)},
            {(hi.x - lo.x) + 20.0f, 0.16f, (hi.z - lo.z) + 20.0f},
            "lab-ground", "ground-slab", 0.5f);
    }
    if (octrees.empty() || !octrees[0] || updateHandlers.empty() || deleteHandlers.empty()) {
        error_ = "ReligiousLabScene requires opaque layer and handlers"; std::cerr << "[ReligiousLab] " << error_ << std::endl; return;
    }
    ModelDocument model;
    std::string parseError;
    if (!model.deserialize(combined_.serializeModelDocument(), &parseError)) {
        error_ = "generated model rejected: " + parseError; std::cerr << "[ReligiousLab] " << error_ << std::endl; return;
    }
    std::string stampError;
    if (!model.stamp(*octrees[0], updateHandlers[0], deleteHandlers[0],
                     glm::vec3(0.0f), 0.0f, &stampError)) {
        error_ = "ModelDocument stamp failed: " + stampError; std::cerr << "[ReligiousLab] " << error_ << std::endl; return;
    }
    std::cout << "[ReligiousLab] generated " << parts.size() << " building(s), "
              << combined_.primitiveCount() << " SDF operations" << std::endl;
}
