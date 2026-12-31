#include "src/ui/widgets/TreeWidget.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <utility>

#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/world/trees/AttractorDistribution.hpp"
#include "src/world/trees/BotanicalFeatureType.hpp"
#include "src/world/trees/CrownShape.hpp"
#include "src/world/trees/FoliageArchitecture.hpp"
#include "src/world/trees/FoliageBump.hpp"
#include "src/world/trees/FoliageCluster.hpp"
#include "src/world/trees/FoliageDistributionMode.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/FoliageShape.hpp"
#include "src/world/trees/TaperFunction.hpp"
#include "src/world/trees/TreeGrowthStrategy.hpp"
#include "src/world/trees/TreeNoiseType.hpp"
#include "src/world/trees/TreeParameters.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/TreeNode.hpp"
#include "src/world/trees/TreeHandler.hpp"
#include "src/world/trees/TreeBiomeFamily.hpp"
#include "src/world/trees/TreeExportStats.hpp"
#include "src/world/trees/document/FoliageDocument.hpp"
#include "src/world/trees/document/TreeDocument.hpp"
#include "src/world/trees/foliage/FoliageTreeFamily.hpp"
#include "src/world/trees/species/BarkType.hpp"
#include "src/world/trees/species/RootArchitecture.hpp"
#include "src/world/trees/species/RootMode.hpp"
#include "src/world/trees/species/TreeAgeStage.hpp"
#include "src/world/trees/species/TreeSpeciesId.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

constexpr double kLiveDebounceSeconds = 0.18;

float previewShapeAspect(tree::FoliageShape shape) {
    switch (shape) {
        case tree::FoliageShape::Round:      return 0.90f;
        case tree::FoliageShape::Elliptic:   return 0.58f;
        case tree::FoliageShape::Lanceolate: return 0.32f;
        case tree::FoliageShape::Lobed:      return 0.70f;
        case tree::FoliageShape::Needle:     return 0.14f;
        case tree::FoliageShape::Compound:   return 0.54f;
        case tree::FoliageShape::Serrated:   return 0.50f;
        case tree::FoliageShape::Palmate:    return 0.86f;
        case tree::FoliageShape::Cordate:    return 0.88f;
        case tree::FoliageShape::Paddle:     return 0.62f;
        default:                             return 0.60f;
    }
}

std::string familyForSpecies(tree::TreeSpeciesId species) {
    switch (species) {
        case tree::TreeSpeciesId::MaritimePine:
        case tree::TreeSpeciesId::StonePine:
        case tree::TreeSpeciesId::Cypress:
        case tree::TreeSpeciesId::GenericConifer:
        case tree::TreeSpeciesId::MadeiraJuniper:
            return "pine";
        case tree::TreeSpeciesId::Willow:
        case tree::TreeSpeciesId::Olive:
        case tree::TreeSpeciesId::Eucalyptus:
        case tree::TreeSpeciesId::MadeiraHeather:
            return "eucalyptus";
        case tree::TreeSpeciesId::CorkOak:
        case tree::TreeSpeciesId::HolmOak:
        case tree::TreeSpeciesId::PedunculateOak:
        case tree::TreeSpeciesId::PortugueseOak:
            return "cork-oak";
        default:
            return "cork-oak";
    }
}

std::string stageNameLower(tree::TreeAgeStage stage) {
    switch (stage) {
        case tree::TreeAgeStage::Sapling: return "sapling";
        case tree::TreeAgeStage::Young:   return "young";
        case tree::TreeAgeStage::Mature:  return "mature";
        case tree::TreeAgeStage::Old:     return "old";
        case tree::TreeAgeStage::Ancient: return "ancient";
        default:                          return "mature";
    }
}

std::string seasonNameLower(tree::TreeSeason season) {
    switch (season) {
        case tree::TreeSeason::Spring: return "spring";
        case tree::TreeSeason::Summer: return "summer";
        case tree::TreeSeason::Autumn: return "autumn";
        case tree::TreeSeason::Winter: return "winter";
        default:                       return "summer";
    }
}

} // namespace

void TreeWidget::appendPreviewTree(const tree::TreeGenerator& generator,
                                   std::vector<PreviewSegment>& segments,
                                   std::vector<PreviewLeaf>& foliage,
                                   const tree::TreeParameters& params) {
    segments.clear();
    segments.reserve(generator.nodes.size() + generator.roots.size() +
                     generator.detailSegments.size());
    for (size_t i = 1; i < generator.nodes.size(); ++i) {
        const tree::TreeNode& child = generator.nodes[i];
        if (child.parent < 0) continue;
        const tree::TreeNode& parent = generator.nodes[static_cast<size_t>(child.parent)];
        PreviewSegment s;
        s.a = glm::vec2(parent.position.x, parent.position.y);
        s.b = glm::vec2(child.position.x, child.position.y);
        s.r1 = parent.radius;
        s.depth = child.depth;
        s.branchOrder = child.branchOrder;
        s.dead = child.dead;
        s.broken = child.broken;
        segments.push_back(s);
    }
    for (const tree::TreeSegment& d : generator.detailSegments) {
        PreviewSegment s;
        s.a = glm::vec2(d.start.x, d.start.y);
        s.b = glm::vec2(d.end.x, d.end.y);
        s.r1 = d.r1;
        s.depth = 0;
        s.branchOrder = 0;
        segments.push_back(s);
    }
    for (size_t i = 1; i < generator.roots.size(); ++i) {
        const tree::RootNode& child = generator.roots[i];
        if (child.parent < 0 ||
            static_cast<size_t>(child.parent) >= generator.roots.size()) continue;
        const tree::RootNode& parent = generator.roots[static_cast<size_t>(child.parent)];
        PreviewSegment s;
        s.a = glm::vec2(parent.position.x, parent.position.y);
        s.b = glm::vec2(child.position.x, child.position.y);
        s.r1 = parent.radius;
        s.depth = child.depth;
        s.branchOrder = child.branchOrder;
        s.root = true;
        segments.push_back(s);
    }
    foliage.clear();
    foliage.reserve(generator.foliage.size());
    const tree::FoliageParameters& f = params.foliage;
    for (const tree::FoliageCluster& c : generator.foliage) {
        const float ex = std::abs(c.axisX.x) * c.halfX +
                         std::abs(c.axisY.x) * c.halfY +
                         std::abs(c.axisZ.x) * c.halfZ;
        const float ey = std::abs(c.axisX.y) * c.halfX +
                         std::abs(c.axisY.y) * c.halfY +
                         std::abs(c.axisZ.y) * c.halfZ;
        const float halfLong = std::max(ex, ey);
        glm::vec2 axis(1.0f, 0.0f);
        const glm::vec2 projected(c.axisX.x, c.axisX.y);
        if (glm::dot(projected, projected) > 0.04f)
            axis = glm::normalize(projected);
        const bool evaluated = c.leafShape >= 0 || c.season >= 0;
        glm::vec3 color = evaluated
            ? evaluatedPreviewColor(params, c.tint, c.ageTint, c.sunTint)
            : legacyPreviewColor(f, c.tint);
        if (!evaluated && c.color != glm::vec3(0.0f)) color = c.color;
        const tree::FoliageShape shape = c.leafShape >= 0
            ? static_cast<tree::FoliageShape>(c.leafShape) : f.shape;
        PreviewLeaf leaf;
        leaf.center = glm::vec2(c.center.x, c.center.y);
        leaf.axis = axis;
        leaf.halfLong = halfLong;
        leaf.halfShort = halfLong * previewShapeAspect(shape);
        leaf.color = color;
        leaf.shape = shape;
        leaf.tint = c.tint;
        leaf.ageTint = c.ageTint;
        leaf.sunTint = c.sunTint;
        leaf.evaluatedColor = evaluated;
        foliage.push_back(leaf);
    }
}

void TreeWidget::appendPreviewPoints(const tree::AttractorField& field,
                                     std::vector<PreviewPoint>& points) {
    points.clear();
    points.reserve(field.points.size());
    for (const tree::Attractor& a : field.points) {
        points.push_back({glm::vec2(a.position.x, a.position.y), a.position.z});
    }
}

TreeWidget::TreeWidget(ApplyCallback onApply, ShapeCallback onSelectShape,
                       PresetCallback onPresetSelected,
                       TreeAssetWrittenCallback onTreeAssetWritten)
    : Widget("Tree Generator", WidgetCategory::World, u8"\uf1bb"),
      onApply_(std::move(onApply)),
      onSelectShape_(std::move(onSelectShape)),
      onPresetSelected_(std::move(onPresetSelected)),
      onTreeAssetWritten_(std::move(onTreeAssetWritten)) {
    open_ = false;
    std::snprintf(treeAssetPath_.data(), treeAssetPath_.size(), "%s",
                  "assets/trees/custom-tree.vktree");
    std::snprintf(modelAssetPath_.data(), modelAssetPath_.size(), "%s",
                  "assets/models/trees/custom-tree.vkmodel");
}

void TreeWidget::setParams(const tree::TreeParameters& params) {
    const bool sameGeometry =
        previewValid_ && params.sameGeometry(previewParams_);
    const bool sameMaterial =
        previewValid_ && params.sameMaterial(previewParams_);
    params_ = params;
    dirty_ = false;
    lastChangeTime_ = -1.0;
    if (sameGeometry) {
        if (!sameMaterial) refreshPreviewMaterial(previewFoliage_, params_);
        previewParams_ = params_;
    } else {
        previewValid_ = false;
        comparisonValid_ = false;
    }
}

void TreeWidget::markDirty() {
    dirty_ = true;
    lastChangeTime_ = ImGui::GetTime();
    pointCloudValid_ = false;
}

void TreeWidget::applyNow() {
    dirty_ = false;
    rebuildPreview();
    if (onApply_) onApply_(params_);
}

void TreeWidget::rebuildPointCloud() {
    tree::AttractorField field;
    field.populate(params_, static_cast<unsigned>(params_.seed));
    previewAttractorStats_ = field.lastStats;
    appendPreviewPoints(field, previewPoints_);
    pointCloudValid_ = true;
}

void TreeWidget::rebuildPreview() {
    if (previewValid_ && params_.sameGeometry(previewParams_)) {
        if (!params_.sameMaterial(previewParams_))
            refreshPreviewMaterial(previewFoliage_, params_);
        previewParams_ = params_;
        return;
    }
    rebuildPointCloud();
    if (comparisonEnabled_) {
        if (!comparisonValid_) rebuildComparison();
        previewParams_ = params_;
        previewValid_ = true;
        return;
    }
    const bool needsSkeleton =
        previewMode_ != tree::TreePreviewMode::AttractorPointCloud &&
        previewMode_ != tree::TreePreviewMode::CrownEnvelope;
    preview_.clear();
    previewFoliage_.clear();
    stats_ = tree::TreeGenerator::Stats{};
    if (needsSkeleton) {
        tree::TreeGenerator generator;
        generator.params = params_;
        if (previewMode_ == tree::TreePreviewMode::GrowthIteration &&
            previewIterations_ > 0) {
            generator.params.maxIterations =
                std::clamp(previewIterations_, 1, params_.maxIterations);
        }
        stats_ = generator.generate();
        appendPreviewTree(generator, preview_, previewFoliage_, generator.params);
    }
    previewParams_ = params_;
    previewValid_ = true;
}

void TreeWidget::rebuildComparison() {
    comparison_.clear();
    std::array<tree::TreeParameters, 6> variants;
    std::array<std::string, 6> labels;
    const tree::TreeParameters& base = params_;
    if (comparisonAxis_ == 0) {
        const std::array<tree::AttractorDistribution, 6> distributions{
            tree::AttractorDistribution::BlueNoise,
            tree::AttractorDistribution::Perlin,
            tree::AttractorDistribution::Fbm,
            tree::AttractorDistribution::UniformRandom,
            tree::AttractorDistribution::Stratified,
            tree::AttractorDistribution::Clustered};
        for (size_t i = 0; i < variants.size(); ++i) {
            variants[i] = base;
            variants[i].crownDistribution = distributions[i];
            variants[i].distributionParams.targetAcceptedCount = true;
            variants[i].distributionParams.targetAccepted = std::max(1, base.attractorCount);
            if (distributions[i] == tree::AttractorDistribution::Perlin)
                variants[i].distributionParams.densityNoise.type = tree::TreeNoiseType::Perlin;
            if (distributions[i] == tree::AttractorDistribution::Fbm)
                variants[i].distributionParams.densityNoise.type = tree::TreeNoiseType::Fbm;
            if (!comparisonSameSeed_) variants[i].seed = base.seed + static_cast<int>(i) * 17;
            labels[i] = tree::attractorDistributionName(distributions[i]);
        }
    } else if (comparisonAxis_ == 1) {
        const std::array<tree::TreeGrowthStrategy, 6> strategies{
            tree::TreeGrowthStrategy::SpaceColonization,
            tree::TreeGrowthStrategy::Directional,
            tree::TreeGrowthStrategy::Gravitropic,
            tree::TreeGrowthStrategy::Phototropic,
            tree::TreeGrowthStrategy::Competition,
            tree::TreeGrowthStrategy::Hybrid};
        for (size_t i = 0; i < variants.size(); ++i) {
            variants[i] = base;
            variants[i].growth.strategy = strategies[i];
            variants[i].environment.enabled = true;
            variants[i].growth.attractorWeight = 1.0f;
            if (strategies[i] == tree::TreeGrowthStrategy::Directional)
                variants[i].growth.directionalWeight = 1.0f;
            if (strategies[i] == tree::TreeGrowthStrategy::Gravitropic)
                variants[i].growth.gravity = 0.25f;
            if (strategies[i] == tree::TreeGrowthStrategy::Phototropic)
                variants[i].growth.phototropism = 0.65f;
            if (strategies[i] == tree::TreeGrowthStrategy::Competition)
                variants[i].growth.competitionWeight = 0.65f;
            if (strategies[i] == tree::TreeGrowthStrategy::Hybrid) {
                variants[i].growth.directionalWeight = 0.35f;
                variants[i].growth.speciesDirectionWeight = 0.20f;
                variants[i].growth.gravity = 0.05f;
                variants[i].growth.phototropism = 0.35f;
                variants[i].growth.competitionWeight = 0.25f;
            }
            if (!comparisonSameSeed_) variants[i].seed = base.seed + static_cast<int>(i) * 17;
            labels[i] = tree::treeGrowthStrategyName(strategies[i]);
        }
    } else {
        const std::array<tree::TreeSpeciesId, 6> species{
            tree::TreeSpeciesId::CorkOak, tree::TreeSpeciesId::HolmOak,
            tree::TreeSpeciesId::PedunculateOak,
            tree::TreeSpeciesId::MaritimePine, tree::TreeSpeciesId::StonePine,
            tree::TreeSpeciesId::Willow};
        for (size_t i = 0; i < variants.size(); ++i) {
            const int seed = comparisonSameSeed_ ? base.seed
                                                 : base.seed + static_cast<int>(i) * 17;
            variants[i] = tree::treeSpeciesParameters(species[i], base.ageStage, seed);
            variants[i].crownDistribution = base.crownDistribution;
            variants[i].distributionParams = base.distributionParams;
            variants[i].growth = base.growth;
            variants[i].growth.strategy = base.growth.strategy;
            variants[i].environment = base.environment;
            variants[i].maxIterations = base.maxIterations;
            variants[i].maxNodes = base.maxNodes;
            labels[i] = tree::treeSpeciesName(species[i]);
        }
    }

    comparison_.reserve(variants.size());
    for (size_t i = 0; i < variants.size(); ++i) {
        ComparisonEntry entry;
        entry.label = labels[i];
        tree::TreeGenerator generator;
        generator.params = variants[i];
        entry.stats = generator.generate();
        appendPreviewTree(generator, entry.segments, entry.foliage, generator.params);
        appendPreviewPoints(generator.field, entry.points);
        comparison_.push_back(std::move(entry));
    }
    comparisonValid_ = true;
}

void TreeWidget::drawPreviewScene(
        const glm::vec2& origin, const glm::vec2& size,
        const std::vector<PreviewSegment>& segments,
        const std::vector<PreviewLeaf>& foliage,
        const std::vector<PreviewPoint>& points,
        tree::TreePreviewMode mode,
        const tree::TreeGenerator::Stats& stats,
        const char* footer) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 lo(origin.x, origin.y);
    const ImVec2 hi(origin.x + size.x, origin.y + size.y);
    draw->AddRectFilled(lo, hi, IM_COL32(16, 18, 22, 255), 4.0f);
    draw->AddRect(lo, hi, IM_COL32(70, 74, 82, 255), 4.0f);

    float minX = 0.0f, maxX = 0.0f, maxY = 0.0f;
    float minY = 0.0f;
    for (const PreviewSegment& seg : segments) {
        minX = std::min({minX, seg.a.x, seg.b.x});
        maxX = std::max({maxX, seg.a.x, seg.b.x});
        maxY = std::max({maxY, seg.a.y, seg.b.y});
        minY = std::min({minY, seg.a.y, seg.b.y});
    }
    for (const PreviewLeaf& leaf : foliage) {
        minX = std::min(minX, leaf.center.x - leaf.halfLong);
        maxX = std::max(maxX, leaf.center.x + leaf.halfLong);
        maxY = std::max(maxY, leaf.center.y + leaf.halfLong);
        minY = std::min(minY, leaf.center.y - leaf.halfLong);
    }
    for (const PreviewPoint& point : points) {
        minX = std::min(minX, point.position.x);
        maxX = std::max(maxX, point.position.x);
        maxY = std::max(maxY, point.position.y);
        minY = std::min(minY, point.position.y);
    }
    if (mode == tree::TreePreviewMode::CrownEnvelope) {
        const float rxz = std::max(params_.crownRadiusXZ, 0.05f);
        const float ry = std::max(params_.crownRadiusY, 0.05f);
        const float cx = params_.crownAsymmetry.x * params_.crownRadiusXZ;
        minX = std::min(minX, cx - rxz);
        maxX = std::max(maxX, cx + rxz);
        maxY = std::max(maxY, params_.crownCenterY + ry);
        minY = std::min(minY, params_.crownCenterY - ry);
    }
    constexpr float pad = 12.0f;
    const float spanX = std::max(maxX - minX, 1e-3f);
    const float spanY = std::max(maxY - minY, 1e-3f);
    const float scale = std::min((size.x - 2.0f * pad) / spanX,
                                 (size.y - 2.0f * pad) / spanY);
    const float offsetX = lo.x + size.x * 0.5f -
                          (minX + maxX) * 0.5f * scale;
    const float offsetY = hi.y - pad + minY * scale;
    auto toScreen = [&](const glm::vec2& p) {
        return ImVec2(offsetX + p.x * scale, offsetY - p.y * scale);
    };

    const bool showFoliage =
        mode == tree::TreePreviewMode::FinalTree ||
        mode == tree::TreePreviewMode::FoliageClusters;
    const bool showBranches =
        mode == tree::TreePreviewMode::GrowingSkeleton ||
        mode == tree::TreePreviewMode::BranchOrderColors ||
        mode == tree::TreePreviewMode::BranchRadius ||
        mode == tree::TreePreviewMode::GrowthIteration ||
        mode == tree::TreePreviewMode::FinalTree;
    const bool showPoints = mode == tree::TreePreviewMode::AttractorPointCloud;

    if (mode == tree::TreePreviewMode::CrownEnvelope) {
        const float rxz = std::max(params_.crownRadiusXZ, 0.05f);
        const float ry = std::max(params_.crownRadiusY, 0.05f);
        const glm::vec2 center(params_.crownAsymmetry.x * params_.crownRadiusXZ,
                               params_.crownCenterY);
        const ImVec2 c = toScreen(center);
        const float rx = rxz * scale;
        const float ryy = ry * scale;
        draw->AddEllipse(c, ImVec2(rx, ryy), IM_COL32(90, 190, 140, 220), 0.0f, 40, 1.5f);
        draw->AddLine(toScreen(glm::vec2(center.x - rxz, center.y)),
                      toScreen(glm::vec2(center.x + rxz, center.y)),
                      IM_COL32(90, 120, 150, 180), 1.0f);
        draw->AddLine(toScreen(glm::vec2(center.x, center.y - ry)),
                      toScreen(glm::vec2(center.x, center.y + ry)),
                      IM_COL32(90, 120, 150, 180), 1.0f);
    }

    if (showPoints) {
        for (const PreviewPoint& point : points) {
            const ImVec2 p = toScreen(point.position);
            const int alpha = static_cast<int>(glm::clamp(0.45f + point.depth * 0.25f,
                                                          0.25f, 0.95f) * 255.0f);
            const float radius = point.depth > 0.0f ? 2.2f : 1.6f;
            const ImU32 color = point.depth > 0.0f
                ? IM_COL32(120, 220, 150, alpha)
                : IM_COL32(230, 180, 90, alpha);
            draw->AddCircleFilled(p, radius, color, 8);
        }
    }

    if (showFoliage) {
        for (const PreviewLeaf& leaf : foliage) {
            const ImVec2 c = toScreen(leaf.center);
            const ImU32 color = ImGui::GetColorU32(
                ImVec4(leaf.color.r, leaf.color.g, leaf.color.b, 0.42f));
            const float longR = std::max(leaf.halfLong * scale, 1.2f);
            const float shortR = std::max(leaf.halfShort * scale, 0.8f);
            const float rot = std::atan2(leaf.axis.y, leaf.axis.x);
            if (leaf.shape == tree::FoliageShape::Lobed) {
                constexpr int kPoints = 20;
                ImVec2 poly[kPoints];
                for (int k = 0; k < kPoints; ++k) {
                    const float t = 6.28318530718f * static_cast<float>(k) /
                                    static_cast<float>(kPoints);
                    const float radial = 0.78f + 0.22f * std::cos(5.0f * t);
                    const float px = std::cos(t) * longR * radial;
                    const float py = std::sin(t) * shortR * radial;
                    poly[k] = ImVec2(c.x + px * std::cos(rot) - py * std::sin(rot),
                                     c.y + px * std::sin(rot) + py * std::cos(rot));
                }
                draw->AddConcavePolyFilled(poly, kPoints, color);
            } else {
                draw->AddEllipseFilled(c, ImVec2(longR, shortR), color, rot, 16);
            }
        }
    }

    if (showBranches) {
        const ImVec2 groundL = toScreen(glm::vec2(minX, 0.0f));
        const ImVec2 groundR = toScreen(glm::vec2(maxX, 0.0f));
        draw->AddLine(groundL, groundR, IM_COL32(60, 64, 72, 160), 1.0f);
        const int maxDepth = std::max(stats.maxDepth, 1);
        const int maxOrder = std::max(stats.maxBranchOrder, 1);
        uint32_t radiusHash = 0x9e3779b9u;
        for (const PreviewSegment& seg : segments) {
            ImU32 color;
            float thickness;
            if (mode == tree::TreePreviewMode::BranchOrderColors) {
                const float t = static_cast<float>(seg.branchOrder) /
                                static_cast<float>(maxOrder);
                color = ImGui::GetColorU32(ImVec4(
                    0.35f + 0.65f * t, 0.65f * (1.0f - 0.6f * t),
                    0.30f + 0.45f * (1.0f - t), 1.0f));
                thickness = 1.5f + 0.8f * t;
            } else if (mode == tree::TreePreviewMode::BranchRadius) {
                const float t = glm::clamp(seg.r1 * 12.0f, 0.0f, 1.0f);
                color = ImGui::GetColorU32(ImVec4(0.85f - 0.55f * t,
                                                  0.45f + 0.30f * t,
                                                  0.25f, 1.0f));
                thickness = std::clamp(0.8f + seg.r1 * 95.0f, 1.0f, 7.0f);
            } else {
                const float t = static_cast<float>(seg.depth) /
                                static_cast<float>(maxDepth);
                radiusHash = radiusHash * 1664525u + 1013904223u;
                const float wobble = mode == tree::TreePreviewMode::GrowthIteration
                    ? (static_cast<float>(radiusHash & 0xffu) / 255.0f - 0.5f) * 0.08f
                    : 0.0f;
                color = ImGui::GetColorU32(ImVec4(
                    0.42f + 0.28f * t, 0.28f + 0.22f * t,
                    0.14f + 0.12f * t + wobble, 1.0f));
                if (seg.root) {
                    color = ImGui::GetColorU32(ImVec4(0.45f, 0.31f, 0.18f, 0.85f));
                } else if (seg.dead || seg.broken) {
                    color = ImGui::GetColorU32(ImVec4(0.36f, 0.34f, 0.31f, 1.0f));
                }
                thickness = std::clamp(1.0f + seg.r1 * 45.0f, 1.0f, 4.5f);
            }
            draw->AddLine(toScreen(seg.a), toScreen(seg.b), color, thickness);
        }
    }

    if (params_.emitLight) {
        const glm::vec3 light = glm::clamp(params_.lightColor,
                                           glm::vec3(0.0f),
                                           glm::vec3(1.0f));
        const float glow = std::clamp(params_.lightGlow, 0.0f, 5.0f);
        const ImVec2 lightPos(hi.x - 16.0f, lo.y + 16.0f);
        draw->AddCircleFilled(
            lightPos, 6.0f + 2.5f * glow,
            ImGui::GetColorU32(ImVec4(light.r, light.g, light.b, 0.28f)), 24);
        draw->AddCircleFilled(
            lightPos, 4.0f,
            ImGui::GetColorU32(ImVec4(light.r, light.g, light.b, 0.95f)), 16);
    }
    if (footer && *footer) {
        draw->AddText(ImVec2(lo.x + 6.0f, lo.y + 4.0f),
                      IM_COL32(200, 204, 210, 220), footer);
    }
    if (stats.capped) {
        draw->AddText(ImVec2(lo.x + 6.0f, lo.y + 20.0f),
                      IM_COL32(240, 160, 80, 230), "node cap reached");
    }
}

void TreeWidget::renderPreview() {
    if (!pointCloudValid_) rebuildPointCloud();
    if (!previewValid_) rebuildPreview();
    const float width = std::clamp(ImGui::GetContentRegionAvail().x, 180.0f, 430.0f);
    const float height = comparisonEnabled_ ? 300.0f : 240.0f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##treeSkeleton", ImVec2(width, height));

    if (comparisonEnabled_) {
        if (!comparisonValid_ || comparison_.empty()) {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRectFilled(origin,
                ImVec2(origin.x + width, origin.y + height),
                IM_COL32(16, 18, 22, 255), 4.0f);
            draw->AddText(ImVec2(origin.x + 12.0f, origin.y + 12.0f),
                          IM_COL32(200, 204, 210, 230),
                          "Run comparison to generate six synchronized trees.");
        } else {
            const int columns = 3;
            const int rows = 2;
            const glm::vec2 tileSize(width / static_cast<float>(columns),
                                     height / static_cast<float>(rows));
            for (int i = 0; i < 6 && i < static_cast<int>(comparison_.size()); ++i) {
                const int cx = i % columns;
                const int cy = i / columns;
                const ComparisonEntry& entry = comparison_[static_cast<size_t>(i)];
                char footer[220];
                if (previewMode_ == tree::TreePreviewMode::AttractorPointCloud) {
                    std::snprintf(footer, sizeof(footer), "%s  att=%d",
                                  entry.label.c_str(), entry.stats.acceptedAttractors);
                } else {
                    std::snprintf(footer, sizeof(footer), "%s  n=%d f=%d %.1fms",
                                  entry.label.c_str(), entry.stats.nodes,
                                  entry.stats.foliageClusters,
                                  entry.stats.generationMs);
                }
                const tree::TreePreviewMode mode =
                    previewMode_ == tree::TreePreviewMode::AttractorPointCloud
                        ? tree::TreePreviewMode::AttractorPointCloud
                        : tree::TreePreviewMode::FinalTree;
                drawPreviewScene(
                    glm::vec2(origin.x + tileSize.x * static_cast<float>(cx),
                              origin.y + tileSize.y * static_cast<float>(cy)),
                    tileSize, entry.segments, entry.foliage,
                    entry.points, mode, entry.stats, footer);
            }
        }
    } else {
        char footer[220];
        if (previewMode_ == tree::TreePreviewMode::AttractorPointCloud ||
            previewMode_ == tree::TreePreviewMode::CrownEnvelope) {
            std::snprintf(footer, sizeof(footer),
                          "req %d | cand %d | acc %d | seed %d",
                          previewAttractorStats_.requested,
                          previewAttractorStats_.candidates,
                          previewAttractorStats_.accepted, params_.seed);
        } else {
            std::snprintf(footer, sizeof(footer),
                          "%d branches | %d foliage | seed %d",
                          stats_.segments, stats_.foliageClusters, params_.seed);
        }
        drawPreviewScene(glm::vec2(origin.x, origin.y), glm::vec2(width, height),
                         preview_, previewFoliage_,
                         previewMode_ == tree::TreePreviewMode::AttractorPointCloud
                             ? previewPoints_ : std::vector<PreviewPoint>{},
                         previewMode_, stats_, footer);
    }
    ImGui::Dummy(ImVec2(0.0f, 4.0f));
}

void TreeWidget::drawTaperControls(bool& changed) {
    using tree::TaperFunction;
    std::array<const char*, static_cast<size_t>(TaperFunction::Count)> items;
    for (size_t i = 0; i < items.size(); ++i)
        items[i] = tree::taperFunctionName(static_cast<TaperFunction>(i));
    int function = static_cast<int>(params_.taperFunction);
    ImGuiComponents::FieldLabel("Taper function",
        "Continuous functions depend on segment depth; discrete ones snap at branch orders; pipe models derive radii from child subtrees.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeTaper", &function, items.data(),
                     static_cast<int>(items.size()))) {
        params_.taperFunction = static_cast<TaperFunction>(function);
        changed = true;
    }
    switch (params_.taperFunction) {
        case TaperFunction::Exponential:
        case TaperFunction::DiscretePerOrder:
            changed |= ImGuiComponents::SliderFloatField(
                "Taper ratio", &params_.taper, 0.80f, 0.998f, "%.3f");
            break;
        case TaperFunction::Linear:
        case TaperFunction::Inverse:
        case TaperFunction::Sigmoid:
            changed |= ImGuiComponents::SliderFloatField(
                "Taper rate", &params_.taperRate, 0.005f, 0.30f, "%.3f");
            break;
        case TaperFunction::PipeModel:
            changed |= ImGuiComponents::SliderFloatField(
                "Pipe exponent", &params_.pipeExponent, 1.3f, 4.0f, "%.2f");
            break;
        case TaperFunction::DaVinci:
            ImGui::TextDisabled("Da Vinci model: fixed exponent 2.5.");
            break;
        default:
            break;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Root radius", &params_.rootRadius, 0.01f, 0.22f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField(
        "Minimum radius", &params_.minRadius, 0.004f, 0.08f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField(
        "Radius variation", &params_.radiusVariation, 0.0f, 0.8f, "%.2f");
    if (ImGui::CollapsingHeader("Branch-order radius multipliers")) {
        for (int i = 0; i < 8; ++i) {
            char label[48];
            std::snprintf(label, sizeof(label), "Order %d radius x", i);
            changed |= ImGuiComponents::SliderFloatField(
                label, &params_.branchOrderRadiusScale[static_cast<size_t>(i)],
                0.25f, 1.75f, "%.2f");
        }
    }
}

void TreeWidget::drawFoliageControls(bool& changed) {
    using tree::FoliageShape;
    using tree::FoliageBump;
    using tree::FoliageArchitecture;
    using tree::FoliageDistributionMode;
    using tree::TreeSeason;
    tree::FoliageParameters& f = params_.foliage;

    {
        std::array<const char*, tree::kTreeSeasonCount> seasons;
        for (size_t i = 0; i < seasons.size(); ++i)
            seasons[i] = tree::treeSeasonName(static_cast<TreeSeason>(i));
        int season = static_cast<int>(params_.season);
        ImGuiComponents::FieldLabel("Season",
            "Spring flush, summer canopy, autumn colour/drop and winter leaf loss (evergreens retain foliage) are evaluated at generation/export time.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeSeason", &season, seasons.data(),
                         static_cast<int>(seasons.size()))) {
            params_.season = static_cast<TreeSeason>(season);
            changed = true;
        }
    }
    changed |= ImGuiComponents::CheckboxField(
        "Enable foliage", &f.enabled,
        "Generate instanced leaf cards from the placed foliage clusters. The tree SDF carries branches only.");
    if (!f.enabled) return;

    ImGui::SeparatorText("Architecture and distribution");
    {
        std::array<const char*, static_cast<size_t>(FoliageArchitecture::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::foliageArchitectureName(static_cast<FoliageArchitecture>(i));
        int value = static_cast<int>(f.architecture);
        ImGuiComponents::FieldLabel("Foliage architecture",
            "Broadleaf, needle bundles, compact scale foliage, narrow leaves or compound clusters.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeFoliageArch", &value, items.data(),
                         static_cast<int>(items.size()))) {
            f.architecture = static_cast<FoliageArchitecture>(value);
            changed = true;
        }
    }
    {
        std::array<const char*, static_cast<size_t>(FoliageDistributionMode::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::foliageDistributionName(
                static_cast<FoliageDistributionMode>(i));
        int value = static_cast<int>(f.distribution);
        ImGuiComponents::FieldLabel("Foliage distribution",
            "Terminal branch placement, branch-order selection, whorls, along branches, clusters or crown surface.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeFoliageDist", &value, items.data(),
                         static_cast<int>(items.size()))) {
            f.distribution = static_cast<FoliageDistributionMode>(value);
            changed = true;
        }
    }
    changed |= ImGuiComponents::CheckboxField(
        "Evergreen", &f.evergreen,
        "Evergreens keep foliage in winter; deciduous species drop their leaves in the winter seasonal state.");
    changed |= ImGuiComponents::SliderIntField("Whorl count", &f.whorlCount, 1, 16, "%d");
    changed |= ImGuiComponents::SliderFloatField("Whorl spacing", &f.whorlSpacing, 0.01f, 0.5f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField("Along-branch spacing", &f.alongBranchSpacing, 0.01f, 0.5f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField("Cluster radius", &f.clusterRadius, 0.01f, 0.6f, "%.3f");
    changed |= ImGuiComponents::SliderIntField("Cluster group count", &f.clusterGroupCount, 1, 8, "%d");
    changed |= ImGuiComponents::SliderFloatField("Orientation variation", &f.orientationVariation, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Orientation tilt", &f.orientationTilt, -1.2f, 1.2f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Leaf attach angle", &f.leafAttachAngleDeg, 0.0f, 85.0f, "%.1f deg");
    changed |= ImGuiComponents::SliderFloatField("Cluster overlap", &f.clusterOverlap, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Droop", &f.droop, 0.0f, 1.2f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Wind response", &f.windResponse, 0.1f, 3.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Seasonal drop", &f.seasonalDrop, 0.0f, 0.95f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Spring density", &f.springDensityScale, 0.05f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Autumn density", &f.autumnDensityScale, 0.05f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Winter density", &f.winterDensityScale, 0.0f, 1.0f, "%.2f");

    ImGui::SeparatorText("Leaf morphology");
    std::array<const char*, static_cast<size_t>(FoliageShape::Count)> shapes;
    for (size_t i = 0; i < shapes.size(); ++i)
        shapes[i] = tree::foliageShapeName(static_cast<FoliageShape>(i));
    int shape = static_cast<int>(f.shape);
    ImGuiComponents::FieldLabel("Leaf / cluster shape",
        "Round, elliptic, lanceolate, lobed, needle, compound, serrated, palmate, cordate or paddle leaf silhouette.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeLeafShape", &shape, shapes.data(),
                     static_cast<int>(shapes.size()))) {
        f.shape = static_cast<FoliageShape>(shape);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField("Margin serration", &f.marginSerration, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Tip pointedness", &f.tipPointedness, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Leaf curvature", &f.leafCurvature, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Midrib depth", &f.midribDepth, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Vein density", &f.veinDensity, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderIntField("Compound leaflets", &f.compoundLeaflets, 1, 24, "%d");

    ImGui::SeparatorText("Placement and dimensions");
    changed |= ImGuiComponents::SliderFloatField("Density", &f.density, 0.05f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Min depth fraction", &f.minDepthFraction, 0.0f, 0.9f, "%.2f");
    changed |= ImGuiComponents::SliderIntField("Min branch order", &f.minBranchOrder, 0, 8, "%d");
    changed |= ImGuiComponents::SliderFloatField("Base size", &f.size, 0.012f, 0.18f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField("Size variation", &f.sizeJitter, 0.0f, 0.8f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Length scale", &f.lengthScale, 0.3f, 3.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Width scale", &f.widthScale, 0.3f, 2.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Thickness", &f.thickness, 0.15f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Outward offset", &f.outwardOffset, 0.0f, 0.5f, "%.2f");
    changed |= ImGuiComponents::SliderIntField("Max clusters", &f.maxClusters, 1, 1200, "%d");
    changed |= ImGuiComponents::CheckboxField("Surface-only placement", &f.surfaceOnly, nullptr);
    if (f.surfaceOnly) {
        changed |= ImGuiComponents::SliderFloatField("Surface threshold", &f.surfaceThreshold, 0.2f, 0.95f, "%.2f");
    }
    changed |= ImGuiComponents::SliderIntField(
        "Foliage seed", &f.seed, 0, 99999, "%d",
        "Changing this reshuffles foliage clusters without changing branch topology.");

    ImGui::SeparatorText("Sun / shadow and age tones");
    changed |= ImGuiComponents::SliderFloatField("Inner density", &f.innerDensity, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Outer density", &f.outerDensity, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Sun density", &f.sunDensity, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Shadow density", &f.shadowDensity, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::ColorEdit3Field("Young leaf color", &f.youngColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Old leaf color", &f.oldColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Sun leaf color", &f.sunColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Shadow leaf color", &f.shadowColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Spring color", &f.springColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Autumn color", &f.autumnColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Winter color", &f.winterColor.x);
    changed |= ImGuiComponents::SliderFloatField("Autumn mix", &f.autumnMix, 0.0f, 1.0f, "%.2f");

    ImGui::SeparatorText("Surface deformation");
    std::array<const char*, static_cast<size_t>(FoliageBump::Count)> bumps;
    for (size_t i = 0; i < bumps.size(); ++i)
        bumps[i] = tree::foliageBumpName(static_cast<FoliageBump>(i));
    int bump = static_cast<int>(f.bump);
    ImGuiComponents::FieldLabel("Deformation mode", nullptr);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeFoliageBump", &bump, bumps.data(),
                     static_cast<int>(bumps.size()))) {
        f.bump = static_cast<FoliageBump>(bump);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField("Bump frequency", &f.bumpFrequency, 0.5f, 20.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Bump amplitude", &f.bumpAmplitude, 0.0f, 0.8f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Bump rotation", &f.bumpRotationDeg, 0.0f, 360.0f, "%.0f deg");

    ImGui::SeparatorText("Base palette");
    changed |= ImGuiComponents::ColorEdit3Field("Primary color", &f.primaryColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Secondary color", &f.secondaryColor.x);
    changed |= ImGuiComponents::SliderFloatField("Color noise frequency", &f.colorNoiseFrequency, 0.2f, 20.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Color variation", &f.colorVariation, 0.0f, 1.0f, "%.2f");
}

void TreeWidget::drawTrunkControls(bool& changed) {
    using tree::BarkType;
    changed |= ImGuiComponents::SliderFloatField("Trunk initial height", &params_.trunkInitialHeight, 0.0f, 1.8f, "%.2f", "0 derives the trunk height from the crown dimensions.");
    float baseDiameter = params_.rootRadius * 2.0f;
    if (ImGuiComponents::SliderFloatField("Base diameter (normalized)", &baseDiameter, 0.02f, 0.40f, "%.3f")) {
        params_.rootRadius = std::max(0.005f, baseDiameter * 0.5f);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField("Trunk curvature", &params_.trunkCurvature, 0.0f, 0.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Trunk asymmetry", &params_.trunkAsymmetry, -0.3f, 0.3f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Trunk branching height", &params_.trunkBranchingHeight, 0.0f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Trunk irregularity", &params_.trunkIrregularity, 0.2f, 3.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Base flare / buttress", &params_.trunkBaseFlare, 0.0f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Flare height fraction", &params_.trunkFlareHeight, 0.02f, 0.75f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Trunk twist", &params_.trunkTwist, 0.0f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Cross-section irregularity", &params_.trunkCrossSectionIrregularity, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderIntField("Buttress ribs", &params_.trunkButtressCount, 0, 12, "%d");
    changed |= ImGuiComponents::SliderIntField("Clustered stems / pseudostems", &params_.trunkClusteredStems, 1, 6, "%d");
    changed |= ImGuiComponents::SliderFloatField("Knot tendency", &params_.trunkKnotTendency, 0.0f, 1.0f, "%.2f");

    ImGui::SeparatorText("Bark");
    {
        std::array<const char*, static_cast<size_t>(BarkType::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::barkTypeName(static_cast<BarkType>(i));
        int type = static_cast<int>(params_.barkType);
        ImGuiComponents::FieldLabel("Bark type",
            "Species bark structure influencing SDF detail, export materials and surface metadata.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeBarkType", &type, items.data(), static_cast<int>(items.size()))) {
            params_.barkType = static_cast<BarkType>(type);
            changed = true;
        }
    }
    changed |= ImGuiComponents::SliderFloatField("Bark roughness", &params_.barkRoughness, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Bark fissure depth", &params_.barkFissureDepth, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Bark fissure frequency", &params_.barkFissureFrequency, 0.5f, 16.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Bark plate scale", &params_.barkPlateScale, 0.2f, 3.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Cork thickness", &params_.barkCorkThickness, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Peeling patches", &params_.barkPeeling, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::ColorEdit3Field("Bark primary color", &params_.barkPrimaryColor.x);
    changed |= ImGuiComponents::ColorEdit3Field("Bark secondary color", &params_.barkSecondaryColor.x);
    changed |= ImGuiComponents::SliderIntField("Bark material base", &params_.barkMaterialBase, 0, 112, "%d");

    ImGui::SeparatorText("Damage, cavities and deadwood");
    changed |= ImGuiComponents::SliderFloatField("Dead branch fraction", &params_.deadBranchFraction, 0.0f, 0.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Broken branch fraction", &params_.brokenBranchFraction, 0.0f, 0.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Trunk hollow fraction", &params_.trunkHollowFraction, 0.0f, 0.85f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Trunk cavity fraction", &params_.trunkCavityFraction, 0.0f, 0.75f, "%.2f");

    ImGui::SeparatorText("Taper");
    drawTaperControls(changed);
    std::string validationError;
    if (!tree::TreeParametersValidator::validate(params_, &validationError)) {
        ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.35f, 1.0f), "Invalid parameters: %s",
                           validationError.c_str());
    }
}

void TreeWidget::drawRootControls(bool& changed) {
    using tree::RootArchitecture;
    using tree::RootMode;
    changed |= ImGuiComponents::CheckboxField("Enable roots", &params_.rootsEnabled,
        "Generate connected primary, secondary and fine roots; included in the tree SDF geometry, .vktree snapshot and .vkmodel export.");
    if (!params_.rootsEnabled) return;
    {
        std::array<const char*, static_cast<size_t>(RootArchitecture::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::rootArchitectureName(static_cast<RootArchitecture>(i));
        int arch = static_cast<int>(params_.rootArchitecture);
        ImGuiComponents::FieldLabel("Root architecture", "Taproot, heart, lateral, surface/exposed, buttress or fibrous root system.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeRootArch", &arch, items.data(), static_cast<int>(items.size()))) {
            params_.rootArchitecture = static_cast<RootArchitecture>(arch);
            changed = true;
        }
    }
    {
        std::array<const char*, static_cast<size_t>(RootMode::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::rootModeName(static_cast<RootMode>(i));
        int mode = static_cast<int>(params_.rootMode);
        ImGuiComponents::FieldLabel("Root visibility mode", "Underground only, visible/exposed surface roots only, or both.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeRootMode", &mode, items.data(), static_cast<int>(items.size()))) {
            params_.rootMode = static_cast<RootMode>(mode);
            changed = true;
        }
    }
    changed |= ImGuiComponents::SliderFloatField("Root depth", &params_.rootDepth, 0.05f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root lateral spread", &params_.rootSpread, 0.10f, 2.50f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root density", &params_.rootDensity, 0.05f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderIntField("Primary root count", &params_.rootPrimaryCount, 1, 16, "%d");
    changed |= ImGuiComponents::SliderFloatField("Secondary root density", &params_.rootSecondaryDensity, 0.0f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Fine root density", &params_.rootFineDensity, 0.0f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Exposed root fraction", &params_.rootSurfaceExposure, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root buttress flare", &params_.rootButtressFlare, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root buttress height", &params_.rootButtressHeight, 0.0f, 0.8f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root radius scale", &params_.rootRadiusScale, 0.1f, 1.2f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root twist", &params_.rootTwist, 0.0f, 1.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Root downward bias", &params_.rootDownwardBias, 0.0f, 1.0f, "%.2f");
}

void TreeWidget::drawFlowerFruitControls(bool& changed) {
    using tree::BotanicalFeatureType;
    using tree::TreeSeason;
    changed |= ImGuiComponents::CheckboxField("Enable flowers", &params_.flowersEnabled,
        "Species-appropriate blossoms, catkins or flower clusters placed on mature branches in the flowering season.");
    if (params_.flowersEnabled) {
        std::array<const char*, static_cast<size_t>(BotanicalFeatureType::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::botanicalFeatureTypeName(static_cast<BotanicalFeatureType>(i));
        int type = static_cast<int>(params_.flowerType);
        ImGuiComponents::FieldLabel("Flower type", nullptr);
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeFlowerType", &type, items.data(), static_cast<int>(items.size()))) {
            params_.flowerType = static_cast<BotanicalFeatureType>(type);
            changed = true;
        }
        changed |= ImGuiComponents::ColorEdit3Field("Flower color", &params_.flowerColor.x);
        changed |= ImGuiComponents::SliderFloatField("Flower size", &params_.flowerSize, 0.1f, 3.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Flower density", &params_.flowerDensity, 0.0f, 1.0f, "%.2f");
    }
    changed |= ImGuiComponents::CheckboxField("Enable fruits / cones", &params_.fruitsEnabled,
        "Acorns, chestnut husks, almonds, figs, olives, cones, pods, berries or capsules; immature in summer and mature in their fruit season.");
    if (params_.fruitsEnabled) {
        std::array<const char*, static_cast<size_t>(BotanicalFeatureType::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::botanicalFeatureTypeName(static_cast<BotanicalFeatureType>(i));
        int type = static_cast<int>(params_.fruitType);
        ImGuiComponents::FieldLabel("Fruit / cone type", nullptr);
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeFruitType", &type, items.data(), static_cast<int>(items.size()))) {
            params_.fruitType = static_cast<BotanicalFeatureType>(type);
            changed = true;
        }
        changed |= ImGuiComponents::ColorEdit3Field("Fruit color", &params_.fruitColor.x);
        changed |= ImGuiComponents::SliderFloatField("Fruit size", &params_.fruitSize, 0.1f, 3.5f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField("Fruit density", &params_.fruitDensity, 0.0f, 1.0f, "%.2f");
    }
    if (params_.flowersEnabled || params_.fruitsEnabled) {
        changed |= ImGuiComponents::SliderIntField("Max features", &params_.maxFeatures, 1, 128, "%d");
        changed |= ImGuiComponents::SliderFloatField("Feature cluster radius", &params_.featureClusterRadius, 0.01f, 0.5f, "%.3f");
        changed |= ImGuiComponents::SliderFloatField("Feature height fraction", &params_.featureHeightFraction, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderIntField("Mature from age stage", &params_.featureMatureStage, 0, 4, "%d",
            "0 sapling .. 4 ancient; young stages do not flower/fruit.");
        {
            std::array<const char*, tree::kTreeSeasonCount> seasons;
            for (size_t i = 0; i < seasons.size(); ++i)
                seasons[i] = tree::treeSeasonName(static_cast<TreeSeason>(i));
            int flowerSeason = static_cast<int>(params_.flowerSeason);
            int fruitSeason = static_cast<int>(params_.fruitSeason);
            ImGuiComponents::FieldLabel("Flower season", nullptr);
            ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
            if (ImGui::Combo("##treeFlowerSeason", &flowerSeason, seasons.data(), static_cast<int>(seasons.size()))) {
                params_.flowerSeason = static_cast<TreeSeason>(flowerSeason);
                changed = true;
            }
            ImGuiComponents::FieldLabel("Fruit season", nullptr);
            ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
            if (ImGui::Combo("##treeFruitSeason", &fruitSeason, seasons.data(), static_cast<int>(seasons.size()))) {
                params_.fruitSeason = static_cast<TreeSeason>(fruitSeason);
                changed = true;
            }
        }
        changed |= ImGuiComponents::CheckboxField("Fruit persists into winter", &params_.fruitPersists, nullptr);
    }
}

void TreeWidget::drawVariationControls(bool& changed) {
    int seed = params_.seed;
    ImGuiComponents::FieldLabel("Specimen seed",
        "Deterministic stream selecting individual variation in trunk curvature/thickness, branches, crown, foliage, bark, roots and damage.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth - 90.0f);
    if (ImGui::InputInt("##treeSeed", &seed)) {
        params_.seed = seed;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Random")) {
        std::random_device rd;
        params_.seed = static_cast<int>(rd() % 100000u);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField("Variation intensity", &params_.variationIntensity, 0.0f, 2.0f, "%.2f",
        "Scales the species variation ranges; 0 is an idealised specimen, 1 the default natural range.");
    changed |= ImGuiComponents::SliderFloatField("Individual variation", &params_.individualVariation, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Crown variation", &params_.crownVariation, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Branch variation", &params_.branchVariation, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField("Foliage variation", &params_.foliageVariation, 0.0f, 1.0f, "%.2f");
    if (ImGui::Button("Generate specimen from profile")) {
        params_ = tree::treeSpecimenParameters(params_.species, params_.ageStage,
                                               params_.seed, params_.season,
                                               params_.variationIntensity);
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Next specimen")) {
        ++specimenCounter_;
        params_ = tree::treeSpecimenParameters(params_.species, params_.ageStage,
                                               specimenCounter_, params_.season,
                                               params_.variationIntensity);
        changed = true;
    }
    ImGui::TextDisabled("Current seed: %d  |  variation intensity %.2f", params_.seed,
                        static_cast<double>(params_.variationIntensity));
}

void TreeWidget::drawSpeciesControls(bool& changed) {
    {
        std::array<const char*, tree::kTreeSpeciesCount> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::treeSpeciesName(static_cast<tree::TreeSpeciesId>(i));
        int species = static_cast<int>(params_.species);
        ImGuiComponents::FieldLabel("Species",
            "Botanical species library with 27 species profiles plus generic archetypes; selecting a species resets the snapshot.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeSpecies", &species, items.data(),
                         static_cast<int>(items.size()))) {
            params_ = tree::treeSpeciesParameters(
                static_cast<tree::TreeSpeciesId>(species), params_.ageStage,
                params_.seed);
            changed = true;
        }
    }
    {
        std::array<const char*, tree::kTreeAgeStageCount> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::treeAgeStageName(static_cast<tree::TreeAgeStage>(i));
        int age = static_cast<int>(params_.ageStage);
        ImGuiComponents::FieldLabel("Development stage",
            "Applying an age stage resets this snapshot to the species profile at that stage (trunk, bark, roots, damage, foliage and features change morphologically).");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeAgeStage", &age, items.data(),
                         static_cast<int>(items.size()))) {
            params_ = tree::treeSpeciesParameters(
                params_.species, static_cast<tree::TreeAgeStage>(age),
                params_.seed);
            changed = true;
        }
    }
    ImGui::TextDisabled("%s  |  %s", tree::treeSpeciesLatinName(params_.species),
                        tree::treeSpeciesName(params_.species));
    const tree::TreeSpeciesProfile& profile =
        tree::TreeSpeciesRegistry::profile(params_.species);
    ImGui::TextWrapped("%s / %s  |  %s  |  %.1f-%.1f m  |  %d yr lifespan",
                       profile.botanical.family.c_str(),
                       profile.botanical.genus.c_str(),
                       profile.botanical.habit.c_str(),
                       static_cast<double>(profile.botanical.matureHeightMin),
                       static_cast<double>(profile.botanical.matureHeightMax),
                       profile.botanical.lifespanYears);
    ImGui::TextWrapped("Bark: %s. Roots: %s (%s).",
                       tree::barkTypeName(profile.bark.type),
                       tree::rootArchitectureName(profile.roots.architecture),
                       tree::rootModeName(profile.roots.mode));
    if (!profile.botanical.notes.empty())
        ImGui::TextWrapped("%s", profile.botanical.notes.c_str());
    if (ImGui::Button("Reset to species defaults")) {
        params_ = tree::treeSpeciesParameters(params_.species, params_.ageStage,
                                              params_.seed);
        changed = true;
    }
}

void TreeWidget::drawNoiseBlock(const char* id,
                                tree::TreeNoiseParameters& noise,
                                bool& changed, bool densityStage) {
    ImGui::PushID(id);
    std::array<const char*, static_cast<size_t>(tree::TreeNoiseType::Count)> types;
    for (size_t i = 0; i < types.size(); ++i)
        types[i] = tree::treeNoiseTypeName(static_cast<tree::TreeNoiseType>(i));
    int type = static_cast<int>(noise.type);
    ImGuiComponents::FieldLabel("Noise type",
        densityStage ? "Perlin, fBm or directional density modulation."
                     : "Perlin, fBm or directional position displacement.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##noiseType", &type, types.data(),
                     static_cast<int>(types.size()))) {
        noise.type = static_cast<tree::TreeNoiseType>(type);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Frequency", &noise.frequency, 0.1f, 16.0f, "%.2f");
    if (!densityStage)
        changed |= ImGuiComponents::SliderFloatField(
            "Amplitude", &noise.amplitude, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderIntField(
        "Octaves", &noise.octaves, 1, 8, "%d");
    changed |= ImGuiComponents::SliderFloatField(
        "Lacunarity", &noise.lacunarity, 1.1f, 4.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Persistence", &noise.persistence, 0.0f, 0.95f, "%.2f");
    if (densityStage) {
        changed |= ImGuiComponents::SliderFloatField(
            "Bias", &noise.bias, -0.5f, 0.5f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Strength", &noise.strength, 0.0f, 2.0f, "%.2f");
    } else {
        int seed = static_cast<int>(noise.seed);
        changed |= ImGuiComponents::SliderIntField(
            "Noise seed", &seed, 0, 9999, "%d");
        noise.seed = static_cast<unsigned>(std::max(seed, 0));
    }
    changed |= ImGuiComponents::SliderFloat3Field(
        "Direction", &noise.direction.x, -1.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::CheckboxField(
        "Normalize", &noise.normalize, nullptr);
    ImGui::PopID();
}

void TreeWidget::drawDistributionControls(bool& changed) {
    using tree::AttractorDistribution;
    using tree::AttractorMask;
    auto& d = params_.distributionParams;

    std::array<const char*, static_cast<size_t>(AttractorDistribution::Count)> items;
    for (size_t i = 0; i < items.size(); ++i)
        items[i] = tree::attractorDistributionName(
            static_cast<AttractorDistribution>(i));
    int distribution = static_cast<int>(params_.crownDistribution);
    ImGuiComponents::FieldLabel("Attractor distribution",
        "Base sampling strategy: volume, shell, blue noise, uniform random, stratified, Perlin/fBm density, clustered or hybrid.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeDistribution", &distribution, items.data(),
                     static_cast<int>(items.size()))) {
        params_.crownDistribution = static_cast<AttractorDistribution>(distribution);
        if (params_.crownDistribution == AttractorDistribution::Perlin)
            d.densityNoise.type = tree::TreeNoiseType::Perlin;
        if (params_.crownDistribution == AttractorDistribution::Fbm)
            d.densityNoise.type = tree::TreeNoiseType::Fbm;
        changed = true;
    }

    if (ImGui::CollapsingHeader("Strategy parameters",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::CheckboxField(
            "Derive blue-noise separation", &d.deriveMinimumSeparation,
            "Derive separation from crown volume and target count.");
        if (!d.deriveMinimumSeparation)
            changed |= ImGuiComponents::SliderFloatField(
                "Minimum separation", &d.minimumSeparation, 0.005f, 0.5f, "%.3f");
        changed |= ImGuiComponents::SliderIntField(
            "Blue-noise attempts", &d.blueNoiseAttempts, 1, 64, "%d");
        changed |= ImGuiComponents::SliderIntField(
            "Stratified cells", &d.stratifiedCells, 1, 16, "%d");
        changed |= ImGuiComponents::SliderFloatField(
            "Stratified jitter", &d.stratifiedJitter, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderIntField(
            "Cluster count", &d.clusterCount, 1, 256, "%d");
        changed |= ImGuiComponents::SliderFloatField(
            "Cluster radius", &d.clusterRadius, 0.01f, 0.8f, "%.3f");
        changed |= ImGuiComponents::SliderFloatField(
            "Cluster density", &d.clusterDensity, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Cluster variation", &d.clusterVariation, 0.0f, 1.0f, "%.2f");
        if (params_.crownDistribution == AttractorDistribution::Hybrid) {
            changed |= ImGuiComponents::SliderFloatField(
                "Volume weight", &d.hybridVolume, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Shell weight", &d.hybridShell, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Uniform weight", &d.hybridUniformRandom, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Blue-noise weight", &d.hybridBlueNoise, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Stratified weight", &d.hybridStratified, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Perlin weight", &d.hybridPerlin, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "fBm weight", &d.hybridFbm, 0.0f, 4.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Clustered weight", &d.hybridClustered, 0.0f, 4.0f, "%.2f");
        }
    }
    if (ImGui::CollapsingHeader("Budget and normalization",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        changed |= ImGuiComponents::CheckboxField(
            "Target accepted count", &d.targetAcceptedCount,
            "When off, attractorCount is the fixed candidate budget; when on it is the target accepted count.");
        if (d.targetAcceptedCount)
            changed |= ImGuiComponents::SliderIntField(
                "Target accepted", &d.targetAccepted, 1, 8000, "%d",
                "0 uses the global attractor count.");
        changed |= ImGuiComponents::SliderIntField(
            "Candidate budget", &d.candidateBudget, 0, 12000, "%d",
            "0 lets the generator choose an automatic budget.");
    }
    if (ImGui::CollapsingHeader("Spatial masks")) {
        AttractorMask& m = d.mask;
        changed |= ImGuiComponents::CheckboxField("Crown envelope", &m.useCrownEnvelope);
        changed |= ImGuiComponents::CheckboxField("Surface proximity", &m.surfaceOnly);
        if (m.surfaceOnly)
            changed |= ImGuiComponents::SliderFloatField(
                "Surface threshold", &m.surfaceThreshold, 0.1f, 1.0f, "%.2f");
        changed |= ImGuiComponents::CheckboxField("Height range", &m.useHeight);
        if (m.useHeight) {
            changed |= ImGuiComponents::SliderFloatField(
                "Min height", &m.minHeight, -1.0f, 3.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Max height", &m.maxHeight, -1.0f, 3.0f, "%.2f");
        }
        changed |= ImGuiComponents::CheckboxField("Horizontal radius", &m.useHorizontal);
        if (m.useHorizontal) {
            changed |= ImGuiComponents::SliderFloatField(
                "Min radius", &m.minRadius, 0.0f, 2.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Max radius", &m.maxRadius, 0.0f, 2.0f, "%.2f");
        }
        changed |= ImGuiComponents::CheckboxField("Direction cone", &m.useDirection);
        if (m.useDirection) {
            changed |= ImGuiComponents::SliderFloat3Field(
                "Mask direction", &m.direction.x, -1.0f, 1.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Min direction cos", &m.minDirectionCos, -1.0f, 1.0f, "%.2f");
        }
        changed |= ImGuiComponents::CheckboxField("Light availability", &m.useLight);
        if (m.useLight)
            changed |= ImGuiComponents::SliderFloatField(
                "Min light", &m.minLight, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::CheckboxField("Environment thresholds", &m.useEnvironment);
        if (m.useEnvironment) {
            changed |= ImGuiComponents::SliderFloatField(
                "Min moisture", &m.minMoisture, 0.0f, 1.0f, "%.2f");
            changed |= ImGuiComponents::SliderFloatField(
                "Min soil", &m.minSoil, 0.0f, 1.0f, "%.2f");
        }
        changed |= ImGuiComponents::CheckboxField("Procedural mask", &m.useProcedural);
        if (m.useProcedural) {
            drawNoiseBlock("##maskNoise", m.proceduralNoise, changed, true);
            changed |= ImGuiComponents::SliderFloatField(
                "Mask threshold", &m.proceduralThreshold, 0.0f, 1.0f, "%.2f");
            changed |= ImGuiComponents::CheckboxField(
                "Invert procedural mask", &m.invertProcedural);
        }
    }
}

void TreeWidget::drawNoiseControls(bool& changed) {
    auto& d = params_.distributionParams;
    ImGui::SeparatorText("Position displacement");
    changed |= ImGuiComponents::SliderFloatField(
        "Displacement amplitude", &d.displacementAmplitude, 0.0f, 0.6f, "%.3f");
    changed |= ImGuiComponents::CheckboxField(
        "Independent displacement channels", &d.independentDisplacementChannels);
    changed |= ImGuiComponents::SliderFloatField(
        "Secondary displacement frequency", &d.secondaryDisplacementFrequency,
        0.0f, 8.0f, "%.2f");
    drawNoiseBlock("##displacementNoise", d.displacementNoise, changed, false);

    ImGui::SeparatorText("Density modulation");
    changed |= ImGuiComponents::CheckboxField(
        "Enable density modulation", &d.densityModulationEnabled,
        "Accepts candidates probabilistically from the density field without moving positions.");
    changed |= ImGuiComponents::SliderFloatField(
        "Density normalization strength", &d.densityNormalizationStrength,
        0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::CheckboxField(
        "Normalize average density", &d.normalizeDensity,
        "Rescale the density field over the candidate batch so average accepted counts remain comparable.");
    drawNoiseBlock("##densityNoise", d.densityNoise, changed, true);
}

void TreeWidget::drawGrowthControls(bool& changed) {
    using tree::TreeGrowthStrategy;
    std::array<const char*, static_cast<size_t>(TreeGrowthStrategy::Count)> items;
    for (size_t i = 0; i < items.size(); ++i)
        items[i] = tree::treeGrowthStrategyName(static_cast<TreeGrowthStrategy>(i));
    int strategy = static_cast<int>(params_.growth.strategy);
    ImGuiComponents::FieldLabel("Growth strategy",
        "Space colonization baseline, directional, gravitropic, phototropic, competition or hybrid weighted influences.");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    if (ImGui::Combo("##treeGrowthStrategy", &strategy, items.data(),
                     static_cast<int>(items.size()))) {
        params_.growth.strategy = static_cast<TreeGrowthStrategy>(strategy);
        changed = true;
    }
    changed |= ImGuiComponents::SliderFloatField(
        "Influence radius", &params_.influenceRadius, 0.05f, 12.0f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField(
        "Kill radius", &params_.killRadius, 0.02f, 0.8f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField(
        "Segment length", &params_.segmentLength, 0.015f, 0.4f, "%.3f");
    changed |= ImGuiComponents::SliderFloatField(
        "Upward bias", &params_.upwardBias, -0.35f, 0.35f, "%.3f");
    changed |= ImGuiComponents::SliderFloat3Field(
        "Growth direction", &params_.growth.direction.x, -1.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloat3Field(
        "Species direction", &params_.growth.speciesDirection.x, -1.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Attractor weight", &params_.growth.attractorWeight, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Directional weight", &params_.growth.directionalWeight, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Species-direction weight", &params_.growth.speciesDirectionWeight, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Gravity", &params_.growth.gravity, -1.0f, 1.0f, "%.2f",
        "Positive pulls branches down; negative pulls them up.");
    changed |= ImGuiComponents::SliderFloatField(
        "Phototropism", &params_.growth.phototropism, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Competition weight", &params_.growth.competitionWeight, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Environmental sensitivity", &params_.growth.environmentalSensitivity,
        0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderIntField(
        "Max iterations", &params_.maxIterations, 20, 1600, "%d");
    changed |= ImGuiComponents::SliderIntField(
        "Max nodes", &params_.maxNodes, 50, 4000, "%d");
    {
        using tree::TreeGenerationLod;
        std::array<const char*, static_cast<size_t>(TreeGenerationLod::Count)> lods;
        for (size_t i = 0; i < lods.size(); ++i)
            lods[i] = tree::treeGenerationLodName(static_cast<TreeGenerationLod>(i));
        int lod = static_cast<int>(params_.generationLod);
        ImGuiComponents::FieldLabel("Generation LOD",
            "Reduces attractors, iterations, branch order and foliage clusters while preserving the species silhouette.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeGenLod", &lod, lods.data(),
                         static_cast<int>(lods.size()))) {
            params_.generationLod = static_cast<TreeGenerationLod>(lod);
            changed = true;
        }
    }
}

void TreeWidget::drawBranchControls(bool& changed) {
    auto& b = params_.branching;
    changed |= ImGuiComponents::SliderIntField(
        "Max branch order", &b.maxBranchOrder, 0, 12, "%d",
        "0 = unlimited legacy behaviour.");
    changed |= ImGuiComponents::SliderFloatField(
        "Branching frequency", &b.branchingFrequency, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Branch angle", &b.branchAngleDeg, 5.0f, 88.0f, "%.1f deg");
    changed |= ImGuiComponents::SliderFloatField(
        "Angle variation", &b.branchAngleVariationDeg, 0.0f, 35.0f, "%.1f deg");
    changed |= ImGuiComponents::SliderFloatField(
        "Branch curvature", &b.branchCurvature, 0.0f, 0.8f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Branch length scale", &b.branchLengthScale, 0.3f, 2.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Branch length variation", &b.branchLengthVariation, 0.0f, 0.6f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Apical dominance", &b.apicalDominance, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Lateral branching", &b.lateralBranching, 0.2f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Order distribution bias", &b.orderDistributionBias, -0.5f, 0.5f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Split probability", &b.splitProbability, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Dead branch fraction", &params_.deadBranchFraction, 0.0f, 0.5f, "%.2f",
        "Fraction of outer terminal branches marked dead/lealess.");
    changed |= ImGuiComponents::SliderFloatField(
        "Broken branch fraction", &params_.brokenBranchFraction, 0.0f, 0.5f, "%.2f",
        "Fraction of outer terminal branches shortened to broken stubs.");
    ImGui::TextDisabled("Thickness/taper controls are in the Trunk and bark section.");
}

void TreeWidget::drawEnvironmentControls(bool& changed) {
    auto& e = params_.environment;
    changed |= ImGuiComponents::CheckboxField(
        "Enable environment", &e.enabled,
        "Disabled or zero fields reproduce the deterministic space-colonization baseline.");
    changed |= ImGuiComponents::SliderFloat3Field(
        "Light direction", &e.lightDirection.x, -1.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Light intensity", &e.lightIntensity, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Light variation", &e.lightVariation, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Light seed", &e.lightSeed, -10.0f, 50.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloat3Field(
        "Wind direction", &e.windDirection.x, -1.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Wind intensity", &e.windIntensity, 0.0f, 2.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Wind variation", &e.windVariation, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Moisture", &e.moisture, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Soil quality", &e.soilQuality, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Available space", &e.availableSpace, 0.0f, 1.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloatField(
        "Neighbour density", &e.neighbourDensity, 0.0f, 4.0f, "%.2f");
    changed |= ImGuiComponents::SliderFloat3Field(
        "Terrain normal", &e.terrainNormal.x, -1.0f, 1.0f, "%.2f");
}

void TreeWidget::drawStatistics() {
    if (previewMode_ == tree::TreePreviewMode::AttractorPointCloud ||
        previewMode_ == tree::TreePreviewMode::CrownEnvelope) {
        ImGui::Text("Requested attractors: %d", previewAttractorStats_.requested);
        ImGui::Text("Candidates sampled: %d", previewAttractorStats_.candidates);
        ImGui::Text("Accepted attractors: %d", previewAttractorStats_.accepted);
        ImGui::Text("Rejected by mask: %d", previewAttractorStats_.rejectedByMask);
        ImGui::Text("Rejected by density: %d", previewAttractorStats_.rejectedByDensity);
        ImGui::Text("Rejected by separation: %d", previewAttractorStats_.rejectedBySeparation);
    } else {
        ImGui::Text("Attractors: %d accepted / %d total", stats_.acceptedAttractors,
                    stats_.attractors);
        ImGui::Text("Consumed: %d   Remaining: %d", stats_.consumedAttractors,
                    stats_.aliveAttractors);
        ImGui::Text("Nodes: %d   Branches: %d", stats_.nodes, stats_.segments);
        ImGui::Text("Max depth: %d   Max branch order: %d", stats_.maxDepth,
                    stats_.maxBranchOrder);
        ImGui::Text("Foliage clusters: %d", stats_.foliageClusters);
        ImGui::Text("Roots: %d nodes / %d segments   Features: %d   Cavities: %d",
                    stats_.rootNodes, stats_.rootSegments, stats_.features,
                    stats_.cavities);
        ImGui::Text("Dead branches: %d   Broken stubs: %d   Trunk detail: %d",
                    stats_.deadBranches, stats_.brokenBranches,
                    stats_.trunkDetailSegments);
        ImGui::Text("Iterations: %d", stats_.iterations);
        ImGui::Text("Generation time: %.2f ms", stats_.generationMs);
        ImGui::Text("Geometry memory estimate: %.1f KiB",
                    static_cast<double>(stats_.geometryMemoryBytes) / 1024.0);
    }
    if (!previewAttractorStats_.accepted && pointCloudValid_) {
        ImGui::TextDisabled("Point cloud candidate budget is controlled in Noise / Distribution.");
    }
}

void TreeWidget::importTreeAsset() {
    const std::string path(treeAssetPath_.data());
    TreeDocument document;
    std::string error;
    if (!document.loadFromFile(path, &error)) {
        assetStatus_ = "Import failed: " + error;
        return;
    }
    params_ = document.parameters;
    params_.foliage = document.foliage.parameters;
    previewValid_ = false;
    comparisonValid_ = false;
    dirty_ = false;
    lastChangeTime_ = -1.0;
    assetStatus_ = "Imported " + document.treeType + " (" +
                   std::to_string(document.nodes.size()) + " nodes, " +
                   std::to_string(document.roots.size()) + " roots, " +
                   std::to_string(document.clusters.size()) + " clusters, " +
                   std::to_string(document.features.size()) + " features)";
    if (onApply_) onApply_(params_);
}

bool TreeWidget::writeTreeVariant(const std::string& treePath,
                                  const std::string& modelPath,
                                  const tree::TreeParameters& exportParams,
                                  const std::string& treeType,
                                  const std::string& family,
                                  float worldHeight,
                                  bool writeModel,
                                  std::string& error) const {
    namespace fs = std::filesystem;
    if (treePath.empty()) {
        error = "empty .vktree path";
        return false;
    }
    const fs::path tp(treePath);
    const fs::path treeDir = tp.has_parent_path() ? tp.parent_path() : fs::path(".");
    const std::string stem = tp.stem().string();
    const std::string type = treeType.empty() ? stem : treeType;
    const fs::path foliageRelative = fs::path("foliage") / (stem + ".vkfoliage");
    const fs::path foliageFile = treeDir / foliageRelative;

    tree::TreeHandler handler;
    handler.params = exportParams;
    handler.generate();
    TreeDocument document = TreeDocument::fromHandler(
        handler, type, type, family, std::max(worldHeight, 0.5f), 30, {3, 22},
        foliageRelative.generic_string());
    document.foliage.name = type + " Foliage";
    document.foliage.description = "Foliage parameter set for " + type + ".";
    document.foliage.parameters = exportParams.foliage;
    document.hasFoliage = true;
    if (writeModel && !modelPath.empty()) {
        document.modelPath = modelPath;
        std::error_code ec;
        const fs::path mp(modelPath);
        const fs::path modelDir = mp.has_parent_path() ? mp.parent_path() : treeDir;
        const fs::path relModel = fs::relative(mp, treeDir, ec);
        if (!ec && !relModel.empty())
            document.modelPath = relModel.generic_string();
    }
    if (!document.foliage.saveToFile(foliageFile.generic_string(), &error))
        return false;
    if (!document.saveToFile(treePath, &error))
        return false;
    if (writeModel) {
        ModelDocument model = document.toModel();
        if (!model.saveToFile(modelPath, &error)) return false;
    }
    if (onTreeAssetWritten_) onTreeAssetWritten_(treePath);
    return true;
}

void TreeWidget::exportTreeAsset() {
    namespace fs = std::filesystem;
    const std::string path(treeAssetPath_.data());
    if (path.empty()) {
        assetStatus_ = "Export failed: empty .vktree path";
        return;
    }
    const fs::path treePath(path);
    const std::string type = treePath.stem().empty()
        ? "custom-tree" : treePath.stem().string();
    std::string error;
    if (!writeTreeVariant(path, "", params_, type,
                          familyForSpecies(params_.species), exportWorldHeight_,
                          false, error)) {
        assetStatus_ = "Export failed: " + error;
        return;
    }
    assetStatus_ = "Exported " + path + " + foliage/" + type +
                   ".vkfoliage (.vktree v3 / .vkfoliage v2 documents)";
}

void TreeWidget::exportTreeModel() {
    const std::string path(modelAssetPath_.data());
    if (path.empty()) {
        assetStatus_ = "Export failed: empty .vkmodel path";
        return;
    }
    tree::TreeHandler handler;
    handler.params = params_;
    handler.generate();
    TreeDocument document = TreeDocument::fromHandler(
        handler, std::filesystem::path(path).stem().string(),
        std::filesystem::path(path).stem().string(),
        familyForSpecies(params_.species), exportWorldHeight_, 30, {3, 22},
        "foliage/custom-tree.vkfoliage");
    document.foliage.parameters = params_.foliage;
    document.hasFoliage = true;
    ModelDocument model = document.toModel();
    std::string error;
    if (!model.saveToFile(path, &error)) {
        assetStatus_ = "Model export failed: " + error;
        return;
    }
    const tree::TreeExportStats stats = tree::TreeExportStats::compute(document, model);
    assetStatus_ = "Exported procedural model " + path + " (" +
                   std::to_string(model.operations.size()) + " operations, " +
                   std::to_string(stats.sdfPrimitives) + " SDF primitives, " +
                   std::to_string(stats.roots) + " root segments)";
}

void TreeWidget::exportStageVariants() {
    namespace fs = std::filesystem;
    const fs::path treePath(treeAssetPath_.data());
    const fs::path treeDir = treePath.has_parent_path() ? treePath.parent_path() : fs::path(".");
    const fs::path modelAssetPath(modelAssetPath_.data());
    const fs::path modelDir = modelAssetPath.has_parent_path()
        ? modelAssetPath.parent_path() : treeDir;
    const std::string baseStem = treePath.stem().empty()
        ? "custom-tree" : treePath.stem().string();
    int written = 0;
    for (size_t i = 0; i < tree::kTreeAgeStageCount; ++i) {
        const auto stage = static_cast<tree::TreeAgeStage>(i);
        tree::TreeParameters variant = tree::treeSpecimenParameters(
            params_.species, stage, params_.seed, params_.season,
            params_.variationIntensity);
        const std::string type = baseStem + "-" + stageNameLower(stage);
        const std::string treeFile = (treeDir / (type + ".vktree")).generic_string();
        const std::string modelFile = (modelDir / (type + ".vkmodel")).generic_string();
        std::string error;
        if (!writeTreeVariant(treeFile, modelFile, variant, type,
                              familyForSpecies(params_.species),
                              exportWorldHeight_, true, error)) {
            assetStatus_ = "Stage export failed (" + type + "): " + error;
            return;
        }
        ++written;
    }
    assetStatus_ = "Exported all " + std::to_string(written) +
                   " development stages (vktree/vkfoliage/vkmodel) beside " +
                   treeAssetPath_.data();
}

void TreeWidget::exportSeasonalVariants() {
    namespace fs = std::filesystem;
    const fs::path treePath(treeAssetPath_.data());
    const fs::path treeDir = treePath.has_parent_path() ? treePath.parent_path() : fs::path(".");
    const fs::path modelAssetPath(modelAssetPath_.data());
    const fs::path modelDir = modelAssetPath.has_parent_path()
        ? modelAssetPath.parent_path() : treeDir;
    const std::string baseStem = treePath.stem().empty()
        ? "custom-tree" : treePath.stem().string();
    int written = 0;
    for (size_t i = 0; i < tree::kTreeSeasonCount; ++i) {
        const auto season = static_cast<tree::TreeSeason>(i);
        tree::TreeParameters variant = tree::treeSpecimenParameters(
            params_.species, params_.ageStage, params_.seed, season,
            params_.variationIntensity);
        const std::string type = baseStem + "-" + seasonNameLower(season);
        const std::string treeFile = (treeDir / (type + ".vktree")).generic_string();
        const std::string modelFile = (modelDir / (type + ".vkmodel")).generic_string();
        std::string error;
        if (!writeTreeVariant(treeFile, modelFile, variant, type,
                              familyForSpecies(params_.species),
                              exportWorldHeight_, true, error)) {
            assetStatus_ = "Season export failed (" + type + "): " + error;
            return;
        }
        ++written;
    }
    assetStatus_ = "Exported " + std::to_string(written) +
                   " seasonal variants (spring/summer/autumn/winter)";
}

void TreeWidget::exportSeededVariations() {
    namespace fs = std::filesystem;
    const fs::path treePath(treeAssetPath_.data());
    const fs::path treeDir = treePath.has_parent_path() ? treePath.parent_path() : fs::path(".");
    const fs::path modelAssetPath(modelAssetPath_.data());
    const fs::path modelDir = modelAssetPath.has_parent_path()
        ? modelAssetPath.parent_path() : treeDir;
    const std::string baseStem = treePath.stem().empty()
        ? "custom-tree" : treePath.stem().string();
    const int count = std::clamp(seededVariationCount_, 1, 12);
    for (int i = 0; i < count; ++i) {
        const int seed = params_.seed + i * 101;
        tree::TreeParameters variant = tree::treeSpecimenParameters(
            params_.species, params_.ageStage, seed, params_.season,
            params_.variationIntensity);
        const std::string type = baseStem + "-seed" + std::to_string(seed);
        const std::string treeFile = (treeDir / (type + ".vktree")).generic_string();
        const std::string modelFile = (modelDir / (type + ".vkmodel")).generic_string();
        std::string error;
        if (!writeTreeVariant(treeFile, modelFile, variant, type,
                              familyForSpecies(params_.species),
                              exportWorldHeight_, true, error)) {
            assetStatus_ = "Seeded export failed (" + type + "): " + error;
            return;
        }
    }
    assetStatus_ = "Exported " + std::to_string(count) +
                   " seeded specimen variations from seed " +
                   std::to_string(params_.seed);
}

void TreeWidget::exportSpeciesLibrary() {
    namespace fs = std::filesystem;
    const fs::path treePath(treeAssetPath_.data());
    const fs::path treeDir = (treePath.has_parent_path() ? treePath.parent_path() : fs::path(".")) / "species";
    const fs::path modelAssetPath(modelAssetPath_.data());
    const fs::path modelDir = modelAssetPath.has_parent_path()
        ? modelAssetPath.parent_path() / "species" : treeDir;
    int written = 0;
    for (size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
        const auto id = static_cast<tree::TreeSpeciesId>(i);
        if (id == tree::TreeSpeciesId::Count) continue;
        if (id == tree::TreeSpeciesId::GenericBroadleaf ||
            id == tree::TreeSpeciesId::GenericConifer ||
            id == tree::TreeSpeciesId::GenericShrub)
            continue;
        tree::TreeParameters variant = tree::treeSpecimenParameters(
            id, tree::TreeAgeStage::Mature, 42, tree::TreeSeason::Summer, 1.0f);
        const std::string type = std::string(tree::treeSpeciesSlug(id)) + "-mature";
        const std::string treeFile = (treeDir / (type + ".vktree")).generic_string();
        const std::string modelFile = (modelDir / (type + ".vkmodel")).generic_string();
        std::string error;
        if (!writeTreeVariant(treeFile, modelFile, variant, type,
                              familyForSpecies(id), exportWorldHeight_, true,
                              error)) {
            assetStatus_ = "Species library export failed (" + type + "): " + error;
            return;
        }
        ++written;
    }
    assetStatus_ = "Exported " + std::to_string(written) +
                   " botanical species assets to " + treeDir.generic_string();
}

void TreeWidget::drawExportControls(bool& changed) {
    (void)changed;
    namespace fs = std::filesystem;
    ImGui::TextDisabled(".vktree v2 stores skeleton, roots, features, cavities, botanical metadata and LOD summaries; .vkmodel is the precomputed SDF export (stamping remains runtime preparation).");
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::InputText("##treeAssetPath", treeAssetPath_.data(),
                     treeAssetPath_.size());
    if (ImGui::Button("Import .vktree")) importTreeAsset();
    ImGui::SameLine();
    if (ImGui::Button("Export .vktree")) exportTreeAsset();
    ImGui::SameLine();
    if (ImGui::Button("Export .vkmodel")) exportTreeModel();
    ImGui::Spacing();
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    ImGui::InputText("##modelAssetPath", modelAssetPath_.data(),
                     modelAssetPath_.size());
    ImGuiComponents::SliderFloatField(
        "Export world height", &exportWorldHeight_, 1.0f, 80.0f, "%.1f m");
    ImGuiComponents::SliderIntField(
        "Seeded variations count", &seededVariationCount_, 1, 12, "%d");
    if (ImGui::Button("Export all 5 stages")) exportStageVariants();
    ImGui::SameLine();
    if (ImGui::Button("Export seasons")) exportSeasonalVariants();
    if (ImGui::Button("Export seeded variations")) exportSeededVariations();
    ImGui::SameLine();
    if (ImGui::Button("Export species library")) exportSpeciesLibrary();
    if (!assetStatus_.empty())
        ImGui::TextWrapped("%s", assetStatus_.c_str());
}

void TreeWidget::render() {
    if (!sceneActive_) return;
    ImGui::SetNextWindowPos(ImVec2(348.0f, 48.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(460.0f, 820.0f), ImGuiCond_FirstUseEver);
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    ImGui::TextWrapped(
        "Species-driven procedural tree lab. Space colonization remains the reference; distribution, noise, growth, branching, foliage, age and environment are independently editable.");
    ImGui::Spacing();
    if (!treeActive_) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.28f, 1.0f),
                           "Current Test Shape is not a generated tree.");
        if (ImGui::Button("Show Generated Tree")) {
            if (onPresetSelected_) onPresetSelected_(preset_);
            else if (onSelectShape_) onSelectShape_(TestShape::GeneratedTree);
        }
        ImGui::Spacing();
    }
    if (busy_) {
        ImGui::TextColored(ImVec4(0.45f, 0.8f, 1.0f, 1.0f), "Rebuilding scene...");
    } else if (dirty_ && live_) {
        ImGui::TextDisabled("Waiting for the current edit to settle...");
    } else if (!dirty_) {
        ImGui::TextDisabled(live_ ? "Live preview: edits rebuild after release."
                                  : "Manual preview: press Regenerate.");
    }
    ImGui::Spacing();

    ImGui::BeginDisabled(busy_);
    bool changed = false;

    if (ImGui::CollapsingHeader("Preview and comparison",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        std::array<const char*, static_cast<size_t>(tree::TreePreviewMode::Count)> modes;
        for (size_t i = 0; i < modes.size(); ++i)
            modes[i] = tree::treePreviewModeName(static_cast<tree::TreePreviewMode>(i));
        int mode = static_cast<int>(previewMode_);
        ImGuiComponents::FieldLabel("Preview mode",
            "Attractor cloud, envelope, skeleton, branch orders/radii, foliage clusters, final tree or growth-iteration preview.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treePreviewMode", &mode, modes.data(),
                         static_cast<int>(modes.size()))) {
            previewMode_ = static_cast<tree::TreePreviewMode>(mode);
            previewValid_ = false;
            comparisonValid_ = false;
        }
        if (previewMode_ == tree::TreePreviewMode::GrowthIteration) {
            int maxIter = std::max(1, params_.maxIterations);
            if (previewIterations_ <= 0 || previewIterations_ > maxIter)
                previewIterations_ = maxIter;
            if (ImGuiComponents::SliderIntField(
                    "Growth iteration", &previewIterations_, 1, maxIter, "%d")) {
                previewValid_ = false;
            }
        }
        if (ImGui::Button("Regenerate point cloud only")) {
            rebuildPointCloud();
            previewValid_ = false;
        }
        ImGui::SameLine();
        ImGui::TextDisabled("(uses current noise/distribution)");
        changed |= ImGuiComponents::CheckboxField(
            "Comparison laboratory", &comparisonEnabled_,
            "Generate six synchronized previews varying only the selected axis.");
        if (comparisonEnabled_) {
            const char* axes[] = {"Attractor distribution", "Growth strategy", "Species"};
            ImGuiComponents::FieldLabel("Comparison axis", nullptr);
            ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
            if (ImGui::Combo("##treeCompareAxis", &comparisonAxis_, axes, 3)) {
                comparisonValid_ = false;
            }
            changed |= ImGuiComponents::CheckboxField(
                "Same seed across variants", &comparisonSameSeed_,
                "Disable to test independent seed variation.");
            if (ImGui::Button("Run comparison")) {
                rebuildComparison();
                previewValid_ = true;
            }
            if (ImGui::Button("Regenerate preview")) {
                comparisonValid_ = false;
                rebuildPreview();
            }
        }
        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Skeleton + foliage preview",
                                    ImGuiTreeNodeFlags_DefaultOpen)) {
            renderPreview();
        }
    }

    {
        std::array<const char*, static_cast<size_t>(tree::TreePreset::Count)> items;
        for (size_t i = 0; i < items.size(); ++i)
            items[i] = tree::treePresetName(static_cast<tree::TreePreset>(i));
        int preset = static_cast<int>(preset_);
        ImGuiComponents::FieldLabel("Tree preset",
            "Runions et al. paper archetypes and the Cork Oak age series.");
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treePreset", &preset, items.data(),
                         static_cast<int>(items.size()))) {
            preset_ = static_cast<tree::TreePreset>(preset);
            if (onPresetSelected_) onPresetSelected_(preset_);
        }
        ImGui::TextDisabled("%s", tree::treePresetSourceParams(preset_));
    }

    changed |= ImGuiComponents::CheckboxField(
        "Live preview", &live_,
        "Rebuild automatically a moment after a slider is released; off keeps edits local until Regenerate.");
    ImGui::SameLine();
    if (ImGui::Button("Regenerate")) applyNow();
    ImGui::SameLine();
    if (ImGui::Button("Reset preset")) {
        params_ = defaults_;
        changed = true;
    }
    if (!(params_ == defaults_)) {
        ImGui::TextColored(ImVec4(1.0f, 0.72f, 0.28f, 1.0f),
                           "Tree modified from preset defaults.");
    }

    if (ImGui::CollapsingHeader("Species and lifecycle",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        drawSpeciesControls(changed);
    }
    if (ImGui::CollapsingHeader("Trunk and bark", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawTrunkControls(changed);
    }
    if (ImGui::CollapsingHeader("Roots")) {
        drawRootControls(changed);
    }
    if (ImGui::CollapsingHeader("Branches and hierarchy")) {
        drawBranchControls(changed);
    }
    if (ImGui::CollapsingHeader("Crown", ImGuiTreeNodeFlags_DefaultOpen)) {
        using tree::CrownShape;
        std::array<const char*, static_cast<size_t>(CrownShape::Count)> shapes;
        for (size_t i = 0; i < shapes.size(); ++i)
            shapes[i] = tree::crownShapeName(static_cast<CrownShape>(i));
        int shape = static_cast<int>(params_.crownShape);
        ImGuiComponents::FieldLabel("Crown shape", nullptr);
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::Combo("##treeCrown", &shape, shapes.data(),
                         static_cast<int>(shapes.size()))) {
            params_.crownShape = static_cast<CrownShape>(shape);
            changed = true;
        }
        changed |= ImGuiComponents::SliderIntField(
            "Attractor count", &params_.attractorCount, 50, 8000, "%d");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown centre Y", &params_.crownCenterY, 0.2f, 2.8f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown width (XZ)", &params_.crownRadiusXZ, 0.10f, 1.8f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown height", &params_.crownRadiusY, 0.08f, 1.6f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown depth (flatten Z)", &params_.crownFlattenZ, 0.02f, 1.5f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown asymmetry X", &params_.crownAsymmetry.x, -0.6f, 0.6f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Crown asymmetry Z", &params_.crownAsymmetry.y, -0.6f, 0.6f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Envelope variation", &params_.crownEnvelopeVariation, 0.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Density distribution", &params_.crownDensityDistribution, -1.0f, 1.0f, "%.2f");
        changed |= ImGuiComponents::SliderFloatField(
            "Shell thickness", &params_.crownShellThickness, 0.05f, 0.8f, "%.2f");
        changed |= ImGuiComponents::ColorEdit3Field(
            "Foliage auto color", &params_.foliage.autumnColor.x);
    }
    if (ImGui::CollapsingHeader("Attractor distribution",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        drawDistributionControls(changed);
    }
    if (ImGui::CollapsingHeader("Noise and density")) {
        drawNoiseControls(changed);
    }
    if (ImGui::CollapsingHeader("Growth", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawGrowthControls(changed);
    }
    if (ImGui::CollapsingHeader("Foliage", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawFoliageControls(changed);
    }
    if (ImGui::CollapsingHeader("Flowers and fruits")) {
        drawFlowerFruitControls(changed);
    }
    if (ImGui::CollapsingHeader("Variation and specimens")) {
        drawVariationControls(changed);
    }
    if (ImGui::CollapsingHeader("Environment")) {
        drawEnvironmentControls(changed);
    }
    if (ImGui::CollapsingHeader("Light emission")) {
        changed |= ImGuiComponents::CheckboxField(
            "Emit light from center", &params_.emitLight, nullptr);
        if (params_.emitLight) {
            changed |= ImGuiComponents::ColorEdit3Field(
                "Light color", &params_.lightColor.x);
            changed |= ImGuiComponents::SliderFloatField(
                "Light intensity", &params_.lightIntensity, 0.0f, 2000.0f, "%.1f");
            changed |= ImGuiComponents::SliderFloatField(
                "Light range", &params_.lightRange, 0.0f, 3000.0f, "%.0f m");
            changed |= ImGuiComponents::SliderFloatField(
                "Light glow", &params_.lightGlow, 0.0f, 5.0f, "%.2f");
        }
    }
    if (ImGui::CollapsingHeader("Botanical engine labs")) {
        bool botanicalChanged = false;
        botanicalLab_.draw(params_, botanicalChanged);
        if (botanicalChanged) {
            changed = true;
            markDirty();
        }
    }
    if (ImGui::CollapsingHeader("Export and assets",
                                ImGuiTreeNodeFlags_DefaultOpen)) {
        drawExportControls(changed);
    }
    if (ImGui::CollapsingHeader("Statistics", ImGuiTreeNodeFlags_DefaultOpen)) {
        drawStatistics();
    }

    params_.lightIntensity = std::max(params_.lightIntensity, 0.0f);
    params_.lightRange = std::max(params_.lightRange, 0.0f);
    params_.lightGlow = std::clamp(params_.lightGlow, 0.0f, 5.0f);
    params_.lightColor = glm::max(params_.lightColor, glm::vec3(0.0f));
    ImGui::EndDisabled();

    if (changed) markDirty();
    if (live_ && dirty_ && !busy_ &&
        ImGui::GetTime() - lastChangeTime_ >= kLiveDebounceSeconds) {
        applyNow();
    }
}
