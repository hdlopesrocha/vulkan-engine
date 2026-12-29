#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"

class AgricultureLabScene : public SceneContentBuilder {
public:
    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override;
    const std::string& error() const { return error_; }
    const ArchitecturalPlan& combinedPlan() const { return combined_; }
private:
    std::string error_;
    ArchitecturalPlan combined_;
};
