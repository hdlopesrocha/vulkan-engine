#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/ArchitecturalPlan.hpp"
#include "src/world/scenes/SceneContentBuilder.hpp"

// Generic scene builder for the Architecture Lab. Reads
// sceneConfiguration.architectureLab from the active .vkscene document,
// generates one or more residential buildings side by side through the
// historical database + procedural generator, combines them into one
// .vkmodel-compatible plan and stamps it via the existing ModelDocument
// interpreter into the opaque layer.
class ArchitectureLabScene : public SceneContentBuilder {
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
