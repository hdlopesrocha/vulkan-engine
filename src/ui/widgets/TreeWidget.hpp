#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/ui/widgets/Widget.hpp"
#include "src/world/trees/AttractorField.hpp"
#include "src/world/trees/FoliageShape.hpp"
#include "src/world/trees/TreeGenerator.hpp"
#include "src/world/trees/TreeNoiseParameters.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreePreviewMode.hpp"
#include "src/world/trees/TreePresets.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/ui/widgets/botanical/BotanicalLabPanel.hpp"

// Editor and experimentation lab for procedural trees. Parameter edits are
// accumulated in the widget and published through the apply callback, which
// snapshots them into the scene tab and asks SceneManager for an in-place
// rebuild. The rebuild itself is deferred/coalesced by SceneManager, so rapid
// slider edits can never overlap a content build.
//
// The 2D preview regenerates locally (attractor cloud, crown, skeleton,
// foliage or comparison tiles), so the editor responds while the slower octree
// restamp and tessellation are still running. Light-emission edits remain
// geometry-neutral (see TreeParameters::sameGeometry).
class TreeWidget : public Widget {
public:
    using ApplyCallback = std::function<void(const tree::TreeParameters&)>;
    using ShapeCallback = std::function<void(TestShape)>;
    using PresetCallback = std::function<void(tree::TreePreset)>;

    TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape,
               PresetCallback onPresetSelected);

    void render() override;

    // Tab switch / content load finished: adopt that tab's snapshot.
    void setParams(const tree::TreeParameters& params);
    const tree::TreeParameters& params() const { return params_; }

    // Defaults used by the Reset button (the active TestShape's preset).
    void setDefaults(const tree::TreeParameters& defaults) { defaults_ = defaults; }
    void setPreset(tree::TreePreset preset) {
        preset_ = preset == tree::TreePreset::Count ? tree::TreePreset::Generic
                                                    : preset;
    }

    // Only drawn for Test tabs, and the preview controls are only meaningful
    // while a tree TestShape is active.
    void setSceneActive(bool active) { sceneActive_ = active; }
    void setTreeActive(bool active) { treeActive_ = active; }
    void setBusy(bool busy) { busy_ = busy; }

private:
    struct PreviewSegment {
        glm::vec2 a{0.0f};
        glm::vec2 b{0.0f};
        float r1 = 0.0f;
        int depth = 0;
        int branchOrder = 0;
        bool root = false;
        bool dead = false;
        bool broken = false;
    };
    struct PreviewLeaf {
        glm::vec2 center{0.0f};
        glm::vec2 axis{1.0f, 0.0f};
        float halfLong = 0.0f;
        float halfShort = 0.0f;
        glm::vec3 color{0.0f};
        tree::FoliageShape shape = tree::FoliageShape::Round;
    };
    struct PreviewPoint {
        glm::vec2 position{0.0f};
        float depth = 0.0f;
    };
    struct ComparisonEntry {
        std::string label;
        tree::TreeGenerator::Stats stats;
        std::vector<PreviewSegment> segments;
        std::vector<PreviewLeaf> foliage;
        std::vector<PreviewPoint> points;
    };

    void applyNow();
    void markDirty();
    void rebuildPreview();
    void rebuildPointCloud();
    void rebuildComparison();
    void renderPreview();
    static void appendPreviewTree(const tree::TreeGenerator& generator,
                                  std::vector<PreviewSegment>& segments,
                                  std::vector<PreviewLeaf>& foliage,
                                  const tree::TreeParameters& params);
    static void appendPreviewPoints(const tree::AttractorField& field,
                                    std::vector<PreviewPoint>& points);
    void drawPreviewScene(const glm::vec2& origin, const glm::vec2& size,
                          const std::vector<PreviewSegment>& segments,
                          const std::vector<PreviewLeaf>& foliage,
                          const std::vector<PreviewPoint>& points,
                          tree::TreePreviewMode mode,
                          const tree::TreeGenerator::Stats& stats,
                          const char* footer);
    void drawTaperControls(bool& changed);
    void drawFoliageControls(bool& changed);
    void drawSpeciesControls(bool& changed);
    void drawTrunkControls(bool& changed);
    void drawRootControls(bool& changed);
    void drawFlowerFruitControls(bool& changed);
    void drawVariationControls(bool& changed);
    void drawExportControls(bool& changed);
    void drawDistributionControls(bool& changed);
    void drawNoiseBlock(const char* id, tree::TreeNoiseParameters& noise,
                        bool& changed, bool densityStage);
    void drawNoiseControls(bool& changed);
    void drawGrowthControls(bool& changed);
    void drawBranchControls(bool& changed);
    void drawEnvironmentControls(bool& changed);
    void drawStatistics();
    void importTreeAsset();
    void exportTreeAsset();
    void exportTreeModel();
    void exportStageVariants();
    void exportSeasonalVariants();
    void exportSeededVariations();
    void exportSpeciesLibrary();
    bool writeTreeVariant(const std::string& treePath,
                          const std::string& modelPath,
                          const tree::TreeParameters& params,
                          const std::string& treeType,
                          const std::string& family,
                          float worldHeight,
                          bool writeModel,
                          std::string& error) const;

    ApplyCallback onApply_;
    ShapeCallback onSelectShape_;
    PresetCallback onPresetSelected_;
    tree::TreeParameters params_;
    BotanicalLabPanel botanicalLab_;
    tree::TreeParameters previewParams_;
    tree::TreeParameters defaults_;
    tree::TreeGenerator::Stats stats_;
    std::vector<PreviewSegment> preview_;
    std::vector<PreviewLeaf> previewFoliage_;
    std::vector<PreviewPoint> previewPoints_;
    tree::AttractorField::Stats previewAttractorStats_;
    tree::TreePreviewMode previewMode_ = tree::TreePreviewMode::FinalTree;
    int previewIterations_ = 0; // 0 = use maxIterations
    bool pointCloudValid_ = false;
    bool comparisonEnabled_ = false;
    bool comparisonSameSeed_ = true;
    bool comparisonValid_ = false;
    int comparisonAxis_ = 0; // 0 = distribution, 1 = growth, 2 = species
    std::vector<ComparisonEntry> comparison_;
    bool previewValid_ = false;

    tree::TreePreset preset_ = tree::TreePreset::Generic;
    bool sceneActive_ = false;
    bool treeActive_ = false;
    bool busy_ = false;
    bool live_ = true;
    bool dirty_ = false;
    double lastChangeTime_ = -1.0;

    // Authored tree asset import/export (.vktree / .vkmodel).
    std::array<char, 512> treeAssetPath_{};
    std::array<char, 512> modelAssetPath_{};
    float exportWorldHeight_ = 12.0f;
    int seededVariationCount_ = 4;
    int specimenCounter_ = 42;
    std::string assetStatus_;
};
