#include "src/world/civilizations/AgricultureLabScene.hpp"

#include <iostream>

#include "src/world/civilizations/ArchitecturalComponents.hpp"
#include "src/world/civilizations/AgricultureGenerator.hpp"
#include "src/world/civilizations/AgricultureLabRecipe.hpp"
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

void AgricultureLabScene::loadScene(
    std::vector<Octree*>& octrees,
    std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
    std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) {
    error_.clear(); combined_ = {};
    const SceneDocument* doc = sceneDocument();
    if (!doc) { error_ = "AgricultureLabScene has no SceneDocument"; std::cerr << "[AgricultureLab] " << error_ << std::endl; return; }
    const geojson::Value* cfg = doc->configObject("agricultureLab");
    if (!cfg) { error_ = "sceneConfiguration.agricultureLab missing"; std::cerr << "[AgricultureLab] " << error_ << std::endl; return; }
    AgricultureLabRecipe recipe;
    if (!recipe.fromJson(*cfg)) { error_ = "invalid agricultureLab recipe"; std::cerr << "[AgricultureLab] " << error_ << std::endl; return; }
    HistoricalDatabase db;
    std::string dbError;
    if (!HistoricalDatabase::loadBuiltin(db, &dbError)) {
        error_ = "failed to load historical database: " + dbError; std::cerr << "[AgricultureLab] " << error_ << std::endl; return;
    }
    std::vector<ArchitecturalPlan> parts;
    float cursorX = 0.0f;
    for (size_t i = 0; i < recipe.entries.size(); ++i) {
        std::string genError;
        AgriculturalLandscapeDesign a = AgricultureGenerator::generate(db, recipe.entries[i], &genError);
        if (!a.valid())
            std::cerr << "[AgricultureLab] entry " << i << " invalid: " << genError
                      << " (errors=" << a.validation.errorCount() << ")\n";
        ArchitecturalPlan plan = a.plan;
        const glm::vec3 lo = plan.boundsMin(), hi = plan.boundsMax();
        const glm::vec3 offset(cursorX - lo.x, 0.0f, -0.5f * (lo.z + hi.z));
        translatePlan(plan, offset);
        parts.push_back(std::move(plan));
        cursorX += (hi.x - lo.x) + recipe.spacingMeters;
    }
    combined_.title = "Historical Agriculture Lab";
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
            ArchitecturalMaterialRole::Lawn,
            {0.5f * (lo.x + hi.x), -2.05f, 0.5f * (lo.z + hi.z)},
            {(hi.x - lo.x) + 30.0f, 1.5f, (hi.z - lo.z) + 30.0f},
            "lab-ground", "ground-slab", 0.6f);
    }
    if (octrees.empty() || !octrees[0] || updateHandlers.empty() || deleteHandlers.empty()) {
        error_ = "AgricultureLabScene requires opaque layer and handlers"; std::cerr << "[AgricultureLab] " << error_ << std::endl; return;
    }
    ModelDocument model;
    std::string parseError;
    if (!model.deserialize(combined_.serializeModelDocument(), &parseError)) {
        error_ = "generated model rejected: " + parseError; std::cerr << "[AgricultureLab] " << error_ << std::endl; return;
    }
    std::string stampError;
    if (!model.stamp(*octrees[0], updateHandlers[0], deleteHandlers[0],
                     glm::vec3(0.0f), 0.0f, &stampError)) {
        error_ = "ModelDocument stamp failed: " + stampError; std::cerr << "[AgricultureLab] " << error_ << std::endl; return;
    }
    std::cout << "[AgricultureLab] generated " << parts.size() << " landscape(s), "
              << combined_.primitiveCount() << " SDF operations" << std::endl;
}
