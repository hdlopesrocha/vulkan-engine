#include "src/ui/widgets/botanical/BotanicalLabPanel.hpp"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "src/world/botanical/BotanicalBarkCatalog.hpp"
#include "src/world/botanical/BotanicalBarkMaterial.hpp"
#include "src/world/botanical/BotanicalBranchCatalog.hpp"
#include "src/world/botanical/BotanicalBranchHierarchy.hpp"
#include "src/world/botanical/BotanicalCanopyLight.hpp"
#include "src/world/botanical/BotanicalCommunityGenerator.hpp"
#include "src/world/botanical/BotanicalEcologicalCatalog.hpp"
#include "src/world/botanical/BotanicalEnvironmentalField.hpp"
#include "src/world/botanical/BotanicalForestAtmosphere.hpp"
#include "src/world/botanical/BotanicalForestLitter.hpp"
#include "src/world/botanical/BotanicalGroundCatalog.hpp"
#include "src/world/botanical/BotanicalGroundCover.hpp"
#include "src/world/botanical/BotanicalGrowthCatalog.hpp"
#include "src/world/botanical/BotanicalLeafCatalog.hpp"
#include "src/world/botanical/BotanicalLeafOpticsCatalog.hpp"
#include "src/world/botanical/BotanicalLodSelector.hpp"
#include "src/world/botanical/BotanicalPlanetaryClimate.hpp"
#include "src/world/botanical/BotanicalPlanetaryCoordinate.hpp"
#include "src/world/botanical/BotanicalPlanetaryVegetation.hpp"
#include "src/world/botanical/BotanicalPlant.hpp"
#include "src/world/botanical/BotanicalReproductiveCatalog.hpp"
#include "src/world/botanical/BotanicalReproductiveSystem.hpp"
#include "src/world/botanical/BotanicalRootCatalog.hpp"
#include "src/world/botanical/BotanicalRootSystem.hpp"
#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/botanical/BotanicalSpeciesCatalog.hpp"
#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"
#include "src/world/botanical/BotanicalWindCatalog.hpp"
#include "src/world/botanical/BotanicalWindField.hpp"
#include "src/world/botanical/BotanicalWindSolver.hpp"
#include "src/world/trees/TreeParametersValidator.hpp"
#include "src/world/trees/species/TreeSpeciesPresets.hpp"

namespace {

template <typename Profile>
int findProfileIndex(const Profile* profile, std::size_t count,
                     const std::string& id) {
    (void)count;
    for (std::size_t i = 0; i < count; ++i) {
        if (profile[i].speciesId == id) return static_cast<int>(i);
    }
    return 0;
}

} // namespace

void BotanicalLabPanel::initializeFromSpecies(const tree::TreeParameters& params) {
    const BotanicalSpeciesDefinition* def =
        BotanicalSpeciesCatalog::findByLegacySpecies(params.species);
    const std::string id = def ? def->id : "quercus-suber";
    const auto barkCatalog = BotanicalBarkCatalog::profiles();
    barkSpeciesIndex_ = findProfileIndex(barkCatalog.data(), barkCatalog.size(), id);
    bark_ = BotanicalBarkCatalog::profileFor(id);
    wood_ = BotanicalBarkCatalog::woodFor(id);
    const auto leafCatalog = BotanicalLeafCatalog::profiles();
    leafSpeciesIndex_ = 0;
    for (std::size_t i = 0; i < leafCatalog.size(); ++i) {
        if (leafCatalog[i].id == id) {
            leafSpeciesIndex_ = static_cast<int>(i);
            break;
        }
    }
    leaf_ = BotanicalLeafCatalog::profileFor(id);
    const auto branchCatalog = BotanicalBranchCatalog::profiles();
    branchSpeciesIndex_ =
        findProfileIndex(branchCatalog.data(), branchCatalog.size(), id);
    branch_ = BotanicalBranchCatalog::profileFor(id);
    const auto rootCatalog = BotanicalRootCatalog::profiles();
    rootSpeciesIndex_ = findProfileIndex(rootCatalog.data(), rootCatalog.size(), id);
    root_ = BotanicalRootCatalog::profileFor(id);
    const auto reproCatalog = BotanicalReproductiveCatalog::profiles();
    reproductiveSpeciesIndex_ =
        findProfileIndex(reproCatalog.data(), reproCatalog.size(), id);
    reproductive_ = BotanicalReproductiveCatalog::profileFor(id);
    const auto growthCatalog = BotanicalGrowthCatalog::profiles();
    growthSpeciesIndex_ =
        findProfileIndex(growthCatalog.data(), growthCatalog.size(), id);
    growthProfile_ = BotanicalGrowthCatalog::profileFor(id);
    const auto windCatalog = BotanicalWindCatalog::profiles();
    windSpeciesIndex_ = findProfileIndex(windCatalog.data(), windCatalog.size(), id);
    const auto speciesCatalog = BotanicalSpeciesCatalog::species();
    for (std::size_t i = 0; i < speciesCatalog.size(); ++i) {
        if (speciesCatalog[i].id == id) {
            speciesIndex_ = static_cast<int>(i);
            break;
        }
    }
    opticsSpeciesIndex_ = leafSpeciesIndex_;
    const BotanicalSpeciesDefinition* speciesDef =
        BotanicalSpeciesCatalog::findById(id);
    if (!speciesDef)
        speciesDef = BotanicalSpeciesCatalog::findById("quercus-suber");
    if (speciesDef) {
    const auto plant = BotanicalPlant::create(*speciesDef,
                                              "tree-lab-preview", 42u);
    growthTimeline_.configure(growthProfile_, plant.seed, growthEnvironment_);
    }
    growthPlayer_.reset();
    growthTime_ = growthTimeline_.evaluateAtDevelopment(0.55f).previewSeconds;
    growthPlayer_.seek(growthTime_, growthProfile_.previewDurationSeconds);
    habitat_ = BotanicalHabitatSample{};
    environmentSettings_ = BotanicalEnvironmentalSettings{};
    initialized_ = true;
}

void BotanicalLabPanel::draw(tree::TreeParameters& params, bool& changed) {
    if (!initialized_) initializeFromSpecies(params);
    drawSpeciesAndLayers(params, changed);
    drawBarkAndWood(params, changed);
    drawLeafMorphology(params, changed);
    drawBranchArchitecture(params, changed);
    drawRoots(params, changed);
    drawReproductive(params, changed);
    drawGrowth(params, changed);
    drawWind(params);
    drawGroundCover();
    drawEcology(params);
    drawLodAndStreaming();
    drawLighting(params);
    drawAtmosphere();
    drawEnvironmentAndPlanet();
    if (!statusText_.empty())
        ImGui::TextDisabled("%s", statusText_.c_str());
}

void BotanicalLabPanel::drawSpeciesAndLayers(tree::TreeParameters& params,
                                             bool& changed) {
    ImGui::SeparatorText("Botanical species identity & layers");
    const auto species = BotanicalSpeciesCatalog::species();
    std::array<const char*, 16> names{};
    const int count = std::min<int>(static_cast<int>(species.size()), 16);
    for (int i = 0; i < count; ++i) names[i] = species[i].id.c_str();
    speciesIndex_ = std::clamp(speciesIndex_, 0, std::max(count - 1, 0));
    if (ImGui::Combo("Botanical species", &speciesIndex_, names.data(), count)) {
        if (speciesIndex_ >= 0 && speciesIndex_ < count) {
            const BotanicalSpeciesDefinition& def =
                species[static_cast<std::size_t>(speciesIndex_)];
            params.species = def.legacySpecies;
            params.seed = params.seed == 0 ? 42 : params.seed;
            ageStageIndex_ = static_cast<int>(params.ageStage);
            initializeFromSpecies(params);
            statusText_ = "Loaded species definition: " + def.id;
        }
    }
    std::array<const char*, static_cast<std::size_t>(tree::kTreeAgeStageCount)>
        stageNames{};
    for (std::size_t i = 0; i < stageNames.size(); ++i)
        stageNames[i] = tree::treeAgeStageName(static_cast<tree::TreeAgeStage>(i));
    if (ImGui::Combo("Growth stage", &ageStageIndex_, stageNames.data(),
                     static_cast<int>(stageNames.size()))) {
        changed = true;
        if (params.species == tree::TreeSpeciesId::GenericBroadleaf ||
            params.species == tree::TreeSpeciesId::GenericConifer ||
            params.species == tree::TreeSpeciesId::GenericShrub) {
            params.ageStage = static_cast<tree::TreeAgeStage>(ageStageIndex_);
        }
        growthTimeline_.configure(growthProfile_, params.seed, growthEnvironment_);
        const auto state = growthTimeline_.evaluateAtDevelopment(0.55f);
        growthPlayer_.seek(state.previewSeconds, growthProfile_.previewDurationSeconds);
    }
    if (ImGui::SliderInt("Individual seed", &params.seed, 0, 100000)) {
        changed = true;
        growthTimeline_.configure(growthProfile_, static_cast<std::uint64_t>(
                                                      std::max(params.seed, 0)),
                                  growthEnvironment_);
    }
    if (ImGui::Button("Apply species age snapshot")) {
        params = tree::treeSpeciesParameters(params.species,
                                             static_cast<tree::TreeAgeStage>(
                                                 std::clamp(ageStageIndex_, 0, 4)),
                                             std::max(params.seed, 0));
        changed = true;
        initializeFromSpecies(params);
        statusText_ = "Applied species age snapshot";
    }
    if (const BotanicalSpeciesDefinition* def =
            BotanicalSpeciesCatalog::findByLegacySpecies(params.species)) {
        ImGui::TextDisabled("%s (%s)", def->scientificName.c_str(),
                            def->profile().botanical.family.c_str());
        for (const auto& layer : def->layers) {
            ImGui::Text("  %s [v%u] %s", botanicalLayerTypeName(layer.type),
                        layer.version, layer.materialProfile.c_str());
        }
    }
    ImGui::Checkbox("Roots enabled", &params.rootsEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Foliage enabled", &params.foliage.enabled);
    ImGui::Checkbox("Flowers enabled", &params.flowersEnabled);
    ImGui::SameLine();
    ImGui::Checkbox("Fruits enabled", &params.fruitsEnabled);
}

void BotanicalLabPanel::drawBarkAndWood(tree::TreeParameters& params,
                                         bool& changed) {
    ImGui::SeparatorText("Bark & wood (species procedural models)");
    const auto profiles = BotanicalBarkCatalog::profiles();
    std::array<const char*, 16> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 16);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    if (ImGui::Combo("Bark species", &barkSpeciesIndex_, names.data(), count)) {
        const auto& p = profiles[static_cast<std::size_t>(
            std::clamp(barkSpeciesIndex_, 0, count - 1))];
        bark_ = p;
        wood_ = BotanicalBarkCatalog::woodFor(p.speciesId);
    }
    ImGui::TextDisabled("Model: %s | material base %d",
                        botanicalBarkModelName(bark_.model), bark_.materialBase);
    changed |= ImGui::SliderFloat("Bark roughness", &params.barkRoughness, 0.0f,
                                  1.0f, "%.2f");
    changed |= ImGui::SliderFloat("Fissure depth", &params.barkFissureDepth,
                                  0.0f, 1.0f, "%.2f");
    changed |= ImGui::SliderFloat("Fissure frequency",
                                  &params.barkFissureFrequency, 0.5f, 24.0f,
                                  "%.2f");
    changed |= ImGui::SliderFloat("Plate scale", &params.barkPlateScale, 0.2f,
                                  3.0f, "%.2f");
    changed |= ImGui::SliderFloat("Cork thickness", &params.barkCorkThickness,
                                  0.0f, 1.0f, "%.2f");
    changed |= ImGui::SliderFloat("Peeling / removal", &params.barkPeeling, 0.0f,
                                  1.0f, "%.2f");
    changed |= ImGui::SliderFloat("Trunk twist", &params.trunkTwist, 0.0f, 1.5f,
                                  "%.2f");
    changed |= ImGui::SliderFloat("Knot tendency", &params.trunkKnotTendency,
                                  0.0f, 1.0f, "%.2f");
    changed |= ImGui::ColorEdit3("Bark mature color",
                                 &params.barkPrimaryColor.x);
    changed |= ImGui::ColorEdit3("Bark young color",
                                 &params.barkSecondaryColor.x);
    if (ImGui::Button("Apply species bark/wood material")) {
        BotanicalBarkMaterial::applyAppearanceToTreeParameters(
            bark_, wood_, params);
        changed = true;
        statusText_ = "Applied bark/wood appearance (geometry unchanged)";
    }
    ImGui::TextDisabled("Wood grain %.2f rings %.2f knots %.2f decay %.2f",
                        wood_.grainStrength, wood_.ringContrast,
                        wood_.knotDensity, wood_.decayRate);
}

void BotanicalLabPanel::drawLeafMorphology(tree::TreeParameters& params,
                                            bool& changed) {
    ImGui::SeparatorText("Leaf morphology & procedural preview");
    const auto profiles = BotanicalLeafCatalog::profiles();
    std::array<const char*, 20> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 20);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].id.c_str();
    if (ImGui::Combo("Leaf species", &leafSpeciesIndex_, names.data(), count)) {
        leaf_ = profiles[static_cast<std::size_t>(
            std::clamp(leafSpeciesIndex_, 0, count - 1))];
        opticsSpeciesIndex_ = leafSpeciesIndex_;
    }
    ImGui::TextDisabled("%s | %s | %s | %s",
                        botanicalLeafShapeName(leaf_.shape),
                        botanicalLeafMarginName(leaf_.margin),
                        botanicalPhyllotaxisName(leaf_.phyllotaxis),
                        leaf_.evergreen ? "evergreen" : "deciduous");
    ImGui::SliderFloat("Leaf length", &leaf_.length, 0.01f, 0.25f, "%.3f");
    ImGui::SliderFloat("Leaf width", &leaf_.width, 0.003f, 0.12f, "%.3f");
    ImGui::SliderFloat("Margin depth", &leaf_.marginDepth, 0.0f, 0.9f, "%.2f");
    ImGui::SliderFloat("Vein visibility", &leaf_.veinVisibility, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Curvature", &leaf_.curvature, 0.0f, 0.8f, "%.2f");
    ImGui::SliderFloat("Petiole length", &leaf_.petioleLength, 0.0f, 0.08f,
                       "%.3f");
    ImGui::SliderFloat("Cluster density", &leaf_.clusterDensity, 0.1f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Season progress", &seasonalProgress_, 0.0f, 1.0f,
                       "%.2f");
    if (ImGui::Button("Apply leaf profile (foliage layer only)")) {
        leaf_.applyToFoliage(params.foliage);
        changed = true;
        statusText_ = "Applied leaf profile to foliage layer";
    }
    // Close-up 2D procedural leaf outline/veins preview using DrawList.
    const float width = std::min(ImGui::GetContentRegionAvail().x, 260.0f);
    const float height = 130.0f;
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##botanicalLeafPreview", ImVec2(width, height));
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                        IM_COL32(20, 24, 27, 255), 4.0f);
    const float cx = origin.x + width * 0.5f;
    const float baseY = origin.y + height - 14.0f;
    const float tipY = origin.y + 12.0f;
    const float halfSpan = (height - 26.0f) * 0.45f * leafPreviewZoom_;
    const float leafHalf = width * 0.34f;
    const auto leafColor = leaf_.colorAt(seasonalProgress_, tree::TreeSeason::Summer, 0.0f);
    const ImU32 fill = IM_COL32(static_cast<int>(leafColor.r * 255.0f),
                                static_cast<int>(leafColor.g * 255.0f),
                                static_cast<int>(leafColor.b * 255.0f), 235);
    ImVec2 prevL{}, prevR{};
    for (int i = 0; i <= 32; ++i) {
        const float t = static_cast<float>(i) / 32.0f;
        const float w = leaf_.halfWidthAt(t);
        const float margin = leaf_.marginOffsetAt(t);
        const float halfW = (w + margin * 0.2f) * leafHalf;
        const float y = baseY + (tipY - baseY) * t;
        const ImVec2 l(cx - halfW, y);
        const ImVec2 r(cx + halfW, y);
        if (i > 0) {
            draw->AddQuadFilled(prevL, prevR, r, l, fill);
            draw->AddLine(prevL, l, IM_COL32(25, 35, 20, 220));
            draw->AddLine(prevR, r, IM_COL32(25, 35, 20, 220));
        }
        if (i == 0 || i == 32) (void)halfSpan;
        prevL = l; prevR = r;
    }
    draw->AddLine(ImVec2(cx, baseY), ImVec2(cx, tipY),
                  IM_COL32(70, 85, 35, 255), 1.4f);
    for (int i = 1; i < std::max(1, leaf_.secondaryVeinCount); ++i) {
        const float t = 0.15f + 0.65f * static_cast<float>(i) /
                                    static_cast<float>(std::max(1, leaf_.secondaryVeinCount));
        const float y = baseY + (tipY - baseY) * t;
        const float halfW = leaf_.halfWidthAt(t) * leafHalf;
        draw->AddLine(ImVec2(cx, y), ImVec2(cx - halfW * 0.9f, y - 5.0f),
                      IM_COL32(90, 110, 50, 150));
        draw->AddLine(ImVec2(cx, y), ImVec2(cx + halfW * 0.9f, y - 5.0f),
                      IM_COL32(90, 110, 50, 150));
    }
    ImGui::SliderFloat("Leaf preview zoom", &leafPreviewZoom_, 0.6f, 1.5f, "%.2f");
}

void BotanicalLabPanel::drawBranchArchitecture(tree::TreeParameters& params,
                                                bool& changed) {
    ImGui::SeparatorText("Branch architecture & hierarchy");
    const auto profiles = BotanicalBranchCatalog::profiles();
    std::array<const char*, 12> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 12);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    if (ImGui::Combo("Branch architecture species", &branchSpeciesIndex_,
                     names.data(), count)) {
        branch_ = profiles[static_cast<std::size_t>(
            std::clamp(branchSpeciesIndex_, 0, count - 1))];
    }
    ImGui::TextDisabled("Model: %s", botanicalBranchModelName(branch_.model));
    ImGui::SliderInt("Primary branch count", &branch_.levels[1].children, 1, 12);
    ImGui::SliderFloat("Branch angle", &branch_.levels[1].angleDeg, 15.0f,
                       85.0f, "%.0f deg");
    ImGui::SliderFloat("Branch taper", &branch_.levels[1].taper, 0.4f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Crown width", &branch_.crownRadius, 0.2f, 1.8f, "%.2f");
    ImGui::SliderFloat("Crown height", &branch_.crownHeight, 0.2f, 1.5f, "%.2f");
    ImGui::SliderFloat("Apical dominance", &branch_.apicalDominance, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Branch density", &branch_.suppression, 0.0f, 1.0f,
                       "%.2f");
    if (ImGui::Button("Apply branch architecture (structural layer only)")) {
        branch_.applyToTreeParameters(params);
        changed = true;
        statusText_ = "Applied branch architecture profile";
    }
    if (ImGui::Button("Preview hierarchy")) {
        const auto h = BotanicalBranchHierarchy::generate(
            branch_, static_cast<std::uint64_t>(std::max(params.seed, 1)),
            static_cast<tree::TreeAgeStage>(std::clamp(ageStageIndex_, 0, 4)));
        std::array<int, 5> counts{};
        for (const auto& n : h.nodes) ++counts[static_cast<int>(n.level)];
        statusText_ = "Hierarchy nodes: trunk " + std::to_string(counts[0]) +
                      " primary " + std::to_string(counts[1]) + " secondary " +
                      std::to_string(counts[2]) + " tertiary " +
                      std::to_string(counts[3]) + " fine " +
                      std::to_string(counts[4]);
    }
    if (ImGui::Button("Branch hierarchy visualisation")) {
        const auto h = BotanicalBranchHierarchy::generate(
            branch_, static_cast<std::uint64_t>(std::max(params.seed, 1)),
            static_cast<tree::TreeAgeStage>(std::clamp(ageStageIndex_, 0, 4)));
        const float width = std::min(ImGui::GetContentRegionAvail().x, 280.0f);
        const float height = 140.0f;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##botanicalBranchPreview", ImVec2(width, height));
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(origin, ImVec2(origin.x + width, origin.y + height),
                            IM_COL32(20, 24, 27, 255), 4.0f);
        for (const auto& n : h.nodes) {
            const float x0 = origin.x + width * 0.5f + n.start.x * width * 0.35f;
            const float y0 = origin.y + height - 8.0f - n.start.y * height * 0.85f;
            const float x1 = origin.x + width * 0.5f + n.end.x * width * 0.35f;
            const float y1 = origin.y + height - 8.0f - n.end.y * height * 0.85f;
            const int lv = static_cast<int>(n.level);
            const ImU32 col = lv == 0 ? IM_COL32(170, 130, 90, 255)
                              : lv == 1 ? IM_COL32(120, 150, 90, 255)
                              : lv == 2 ? IM_COL32(90, 140, 70, 220)
                                        : IM_COL32(70, 120, 60, 170);
            draw->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), col,
                          std::max(1.0f, 3.0f / static_cast<float>(lv + 1)));
        }
    }
}

void BotanicalLabPanel::drawRoots(tree::TreeParameters& params, bool& changed) {
    ImGui::SeparatorText("Root systems & soil interaction");
    const auto profiles = BotanicalRootCatalog::profiles();
    std::array<const char*, 12> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 12);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    if (ImGui::Combo("Root species", &rootSpeciesIndex_, names.data(), count)) {
        root_ = profiles[static_cast<std::size_t>(
            std::clamp(rootSpeciesIndex_, 0, count - 1))];
    }
    ImGui::TextDisabled("Model: %s", botanicalRootModelName(root_.model));
    changed |= ImGui::SliderFloat("Root depth", &params.rootDepth, 0.05f, 1.5f,
                                  "%.2f");
    changed |= ImGui::SliderFloat("Lateral spread", &params.rootSpread, 0.1f,
                                  2.0f, "%.2f");
    changed |= ImGui::SliderInt("Structural root count",
                                &params.rootPrimaryCount, 1, 16);
    changed |= ImGui::SliderFloat("Root taper", &root_.taper, 0.3f, 1.0f,
                                  "%.2f");
    changed |= ImGui::SliderFloat("Root branching density",
                                  &root_.branchingAngleDeg, 20.0f, 75.0f,
                                  "%.0f deg");
    changed |= ImGui::SliderFloat("Surface-root exposure",
                                  &params.rootSurfaceExposure, 0.0f, 1.0f,
                                  "%.2f");
    ImGui::SliderFloat("Soil depth", &rootTerrain_.baseSoilDepth, 0.1f, 2.0f,
                       "%.2f m");
    ImGui::SliderFloat("Soil resistance", &rootTerrain_.baseResistance, 0.0f,
                       1.5f, "%.2f");
    ImGui::SliderFloat("Moisture influence", &root_.moistureSeek, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Root moisture", &rootMoisture_, 0.0f, 1.0f, "%.2f");
    ImGui::Checkbox("Show surface roots", &surfaceRootsVisible_);
    if (ImGui::Button("Apply root profile (root layer only)")) {
        root_.applyToTreeParameters(params);
        changed = true;
        statusText_ = "Applied root profile";
    }
    if (ImGui::Button("Inspect root layer")) {
        rootTerrain_.baseMoisture = rootMoisture_;
        auto roots = BotanicalRootSystem::generate(
            root_, static_cast<std::uint64_t>(std::max(params.seed, 1)),
            std::max(params.rootRadius, 0.01f),
            static_cast<tree::TreeAgeStage>(std::clamp(ageStageIndex_, 0, 4)),
            rootTerrain_);
        roots.setSurfaceVisible(surfaceRootsVisible_);
        statusText_ = "Roots: " + std::to_string(roots.underground.size()) +
                      " underground, " + std::to_string(roots.surface.size()) +
                      " surface, " + std::to_string(roots.fineRoots.size()) +
                      " fine clusters (surface hidden visibility does not rebuild underground)";
    }
}

void BotanicalLabPanel::drawReproductive(tree::TreeParameters& params,
                                          bool& changed) {
    ImGui::SeparatorText("Flowers, fruits & seeds");
    const auto profiles = BotanicalReproductiveCatalog::profiles();
    std::array<const char*, 12> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 12);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    if (ImGui::Combo("Reproductive species", &reproductiveSpeciesIndex_,
                     names.data(), count)) {
        reproductive_ = profiles[static_cast<std::size_t>(
            std::clamp(reproductiveSpeciesIndex_, 0, count - 1))];
    }
    ImGui::TextDisabled("Flower: %s | Fruit: %s | Seed: %s",
                        botanicalFlowerModelName(reproductive_.flowerModel),
                        botanicalFruitModelName(reproductive_.fruitModel),
                        botanicalSeedModelName(reproductive_.seedModel));
    changed |= ImGui::SliderFloat("Flower density",
                                  &params.flowerDensity, 0.0f, 1.0f, "%.2f");
    changed |= ImGui::SliderFloat("Fruit density",
                                  &params.fruitDensity, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Seasonal progress", &seasonalProgress_, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Reproductive maturity",
                       &growthEnvironment_.seasonProgress, 0.0f, 1.0f,
                       "%.2f");
    if (ImGui::Button("Apply reproductive profile (feature block only)")) {
        reproductive_.applyToTreeParameters(params);
        changed = true;
        statusText_ = "Applied reproductive profile";
    }
    if (ImGui::Button("Preview reproductive cycle")) {
        auto system = BotanicalReproductiveSystem::generate(
            reproductive_, static_cast<std::uint64_t>(std::max(params.seed, 1)),
            static_cast<tree::TreeAgeStage>(std::clamp(ageStageIndex_, 0, 4)));
        system.updateSeason(reproductive_,
                            static_cast<std::uint64_t>(std::max(params.seed, 1)),
                            seasonalProgress_, 1.0f);
        int flowers = 0, fruits = 0, seeds = 0;
        for (const auto& s : system.structures) {
            if (s.flowerVisible) ++flowers;
            if (s.fruitVisible) ++fruits;
            if (s.seedVisible) ++seeds;
        }
        const std::string stage = system.structures.empty()
                                      ? "none"
                                      : botanicalReproductiveStageName(
                                            system.structures.front().stage);
        statusText_ = "Reproductive preview: " +
                      std::to_string(system.structures.size()) +
                      " structures, stage " + stage + ", flowers " +
                      std::to_string(flowers) + ", fruits " +
                      std::to_string(fruits) + ", seeds " + std::to_string(seeds) +
                      "; feature proxies " +
                      std::to_string(system.toBotanicalFeatures(reproductive_,
                                                               params.seed)
                                         .size());
    }
}

void BotanicalLabPanel::drawGrowth(tree::TreeParameters& params,
                                   bool& changed) {
    ImGui::SeparatorText("Deterministic growth & life-cycle playback");
    const auto profiles = BotanicalGrowthCatalog::profiles();
    std::array<const char*, 12> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 12);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    if (ImGui::Combo("Growth species", &growthSpeciesIndex_, names.data(),
                     count)) {
        growthProfile_ = profiles[static_cast<std::size_t>(
            std::clamp(growthSpeciesIndex_, 0, count - 1))];
        growthTimeline_.configure(growthProfile_, static_cast<std::uint64_t>(
                                                      std::max(params.seed, 1)),
                                  growthEnvironment_);
        growthPlayer_.reset();
    }
    if (growthPlayer_.playing) {
        growthPlayer_.advance(ImGui::GetIO().DeltaTime,
                              growthProfile_.previewDurationSeconds);
    }
    if (ImGui::Button(growthPlayer_.playing ? "Pause" : "Play")) {
        growthPlayer_.toggle();
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset")) growthPlayer_.reset();
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &growthPlayer_.loop);
    ImGui::SliderFloat("Playback speed", &growthPlayer_.speed, 0.1f, 8.0f,
                       "%.1fx");
    float t = growthPlayer_.timeSeconds;
    if (ImGui::SliderFloat("Life-cycle time (preview)",
                           &t, 0.0f, growthProfile_.previewDurationSeconds,
                           "%.1f s")) {
        growthPlayer_.seek(t, growthProfile_.previewDurationSeconds);
    }
    ImGui::SliderFloat("Water", &growthEnvironment_.waterAvailability, 0.0f,
                       1.0f, "%.2f");
    ImGui::SliderFloat("Light", &growthEnvironment_.lightExposure, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Soil quality", &growthEnvironment_.soilQuality, 0.0f,
                       1.0f, "%.2f");
    ImGui::SliderFloat("Temperature suitability",
                       &growthEnvironment_.temperatureSuitability, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Season", &growthEnvironment_.seasonProgress, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Damage", &growthEnvironment_.damage, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Pruning", &growthEnvironment_.pruning, 0.0f, 1.0f,
                       "%.2f");
    growthTimeline_.setEnvironment(growthEnvironment_);
    const auto state = growthPlayer_.evaluate(growthTimeline_);
    ImGui::TextDisabled("Stage: %s | development %.2f | reference %.1f yrs",
                        botanicalLifeStageName(state.lifeStage),
                        state.development, state.referenceYears);
    ImGui::TextDisabled("height %.2f diameter %.2f foliage %.2f repro %.2f env %.2f",
                        state.heightScale, state.diameterScale,
                        state.foliageDensityScale, state.reproductiveMaturity,
                        state.environmentFactor);
    if (ImGui::Button("Apply growth state to tree snapshot")) {
        if (const BotanicalSpeciesDefinition* def =
                BotanicalSpeciesCatalog::findByLegacySpecies(params.species)) {
            const BotanicalPlant plant = BotanicalPlant::create(
                *def, "tree-lab-preview",
                static_cast<std::uint64_t>(std::max(params.seed, 1)));
            params = growthTimeline_.makeTreeParameters(
                state, plant, *def,
                static_cast<tree::TreeSeason>(std::clamp<int>(
                    static_cast<int>(params.season), 0, 3)));
            changed = true;
            statusText_ = "Applied growth state preserving individual seed";
        } else {
            statusText_ = "Growth snapshot applies to catalogued species";
        }
    }
}

void BotanicalLabPanel::drawWind(tree::TreeParameters& params) {
    ImGui::SeparatorText("Hierarchical wind preview");
    const auto profiles = BotanicalWindCatalog::profiles();
    std::array<const char*, 10> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 10);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    ImGui::Combo("Wind response species", &windSpeciesIndex_, names.data(),
                 count);
    ImGui::SliderFloat("Wind speed", &wind_.speed, 0.0f, 12.0f, "%.2f");
    float angle = std::atan2(wind_.direction.y, wind_.direction.x) * 57.2958f;
    if (ImGui::SliderFloat("Wind direction", &angle, -180.0f, 180.0f,
                           "%.0f deg")) {
        const float r = angle * 0.01745329252f;
        wind_.direction = {std::cos(r), std::sin(r)};
    }
    ImGui::SliderFloat("Gust strength", &wind_.gustStrength, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Turbulence", &wind_.turbulence, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Shelter", &wind_.shelter, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Canopy cover", &wind_.canopyCoverage, 0.0f, 1.0f,
                       "%.2f");
    windTime_ += ImGui::GetIO().DeltaTime;
    const auto sample = BotanicalWindField::sample(0.0f, 0.0f, windTime_, wind_);
    const auto& profile = profiles[static_cast<std::size_t>(
        std::clamp(windSpeciesIndex_, 0, std::max(count - 1, 0)))];
    const auto hierarchy = BotanicalBranchHierarchy::generate(
        BotanicalBranchCatalog::profileFor(profile.speciesId),
        static_cast<std::uint64_t>(std::max(params.seed, 1)),
        static_cast<tree::TreeAgeStage>(std::clamp(ageStageIndex_, 0, 4)));
    const auto deform = BotanicalWindSolver::evaluate(hierarchy, profile, sample,
                                                       windTime_);
    float maxOffset = 0.0f;
    for (const auto& n : deform.nodes)
        maxOffset = std::max(maxOffset, glm::length(n.offset));
    ImGui::TextDisabled("Wind %.2f m/s, gust %.2f, max branch offset %.3f",
                        sample.speed, sample.gust, maxOffset);
}

void BotanicalLabPanel::drawGroundCover() {
    ImGui::SeparatorText("Ground cover & forest floor");
    const auto profiles = BotanicalGroundCatalog::profiles();
    std::array<const char*, 20> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 20);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].id.c_str();
    ImGui::Combo("Ground species", &groundSpeciesIndex_, names.data(), count);
    ImGui::SliderFloat("Soil moisture",
                       &habitat_.soilMoisture, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Canopy shade", &habitat_.canopyCoverage, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Slope", &habitat_.slope, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Rock cover", &habitat_.rockCoverage, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Sun exposure", &habitat_.solarExposure, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderInt("Ground LOD", &groundLod_, 0, 2);
    if (ImGui::Button("Preview ground cover & litter")) {
        BotanicalGroundEnvironment env;
        env.soilMoisture = habitat_.soilMoisture;
        env.canopyShade = habitat_.canopyCoverage;
        env.slope = habitat_.slope;
        env.rockCoverage = habitat_.rockCoverage;
        env.sunExposure = habitat_.solarExposure;
        env.seasonProgress = seasonalProgress_;
        BotanicalRootTerrain terrain;
        const auto instances = BotanicalGroundCover::generateRegion(
            -6.0f, -6.0f, 6.0f, 6.0f, env, terrain, 1234u, 1.0f, 1.0f,
            groundLod_);
        const auto litter = BotanicalForestLitter::generateRegion(
            -6.0f, -6.0f, 6.0f, 6.0f, env, terrain, 1234u, 1.0f, 0.75f);
        groundInstanceCount_ = static_cast<int>(instances.size());
        const auto& p = profiles[static_cast<std::size_t>(
            std::clamp(groundSpeciesIndex_, 0, count - 1))];
        statusText_ = "Ground: " + std::to_string(instances.size()) +
                      " instances (LOD " + std::to_string(groundLod_) +
                      "), " + std::to_string(litter.size()) +
                      " litter pieces; selected " + p.id + " suitability " +
                      std::to_string(p.suitability(env)).substr(0, 4);
    }
    if (groundInstanceCount_ >= 0) {
        const auto& p = profiles[static_cast<std::size_t>(
            std::clamp(groundSpeciesIndex_, 0, count - 1))];
        ImGui::TextDisabled("%s | %s | h %.2f-%.2f m | wind %.2f",
                            p.id.c_str(),
                            botanicalGroundCategoryName(p.category),
                            p.heightMin, p.heightMax, p.windFlexibility);
    }
}

void BotanicalLabPanel::drawEcology(tree::TreeParameters&) {
    ImGui::SeparatorText("Ecological communities & succession");
    ImGui::SliderFloat("Temperature C", &habitat_.temperatureC, -10.0f, 40.0f,
                       "%.1f");
    ImGui::SliderFloat("Annual precipitation mm",
                       &habitat_.annualPrecipitationMm, 50.0f, 2500.0f,
                       "%.0f");
    ImGui::SliderFloat("Moisture", &habitat_.soilMoisture, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Soil depth", &habitat_.soilDepth, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Slope", &habitat_.slope, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Rock", &habitat_.rockCoverage, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Water proximity", &habitat_.waterProximity, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Canopy", &habitat_.canopyCoverage, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Succession years", &succession_.yearsSinceDisturbance,
                       0.0f, 120.0f, "%.0f");
    std::array<const char*, 8> disturbances{};
    for (int i = 0; i < 8; ++i)
        disturbances[i] = botanicalDisturbanceTypeName(
            static_cast<BotanicalDisturbanceType>(std::min(i, 5)));
    ImGui::Combo("Disturbance", &disturbanceIndex_, disturbances.data(), 6);
    if (ImGui::Button("Apply disturbance")) {
        succession_ = BotanicalCommunityGenerator::applyDisturbance(
            succession_, habitat_,
            static_cast<BotanicalDisturbanceType>(disturbanceIndex_), 0.7f);
    }
    ImGui::SameLine();
    if (ImGui::Button("Evaluate ecosystem")) {
        const auto weights =
            BotanicalCommunityGenerator::biomeWeights(habitat_);
        const BotanicalBiome dominant =
            BotanicalCommunityGenerator::dominantBiome(habitat_);
        float top = 0.0f;
        for (float w : weights) top = std::max(top, w);
        succession_ = BotanicalCommunityGenerator::evaluateSuccession(
            habitat_, succession_.yearsSinceDisturbance,
            succession_.lastDisturbance == BotanicalDisturbanceType::None
                ? nullptr
                : &succession_);
        const auto sample = BotanicalCommunityGenerator::sampleCommunity(
            habitat_, succession_, 0.0f, 0.0f, 7u);
        std::string composition;
        for (std::size_t i = 0; i < std::min<std::size_t>(sample.species.size(), 3);
             ++i) {
            if (!composition.empty()) composition += ", ";
            composition += sample.species[i].speciesId;
        }
        statusText_ = std::string("Biome ") + botanicalBiomeName(dominant) +
                      " (" + std::to_string(top).substr(0, 4) + "), stage " +
                      botanicalSuccessionStageName(succession_.stage) +
                      ", richness " + std::to_string(sample.speciesRichness) +
                      ", top: " + composition;
    }
}

void BotanicalLabPanel::drawLodAndStreaming() {
    ImGui::SeparatorText("LOD & vegetation streaming diagnostics");
    ImGui::SliderFloat("Near distance", &lodPolicy_.nearDistance, 10.0f, 150.0f,
                       "%.0f m");
    ImGui::SliderFloat("Intermediate distance",
                       &lodPolicy_.intermediateDistance, 30.0f, 400.0f,
                       "%.0f m");
    ImGui::SliderFloat("Far distance", &lodPolicy_.farDistance, 80.0f, 1200.0f,
                       "%.0f m");
    ImGui::SliderFloat("Hysteresis", &lodPolicy_.hysteresis, 0.0f, 0.35f,
                       "%.2f");
    ImGui::SliderFloat("Stream camera Z", &streamerCameraZ_, -400.0f, 400.0f,
                       "%.0f m");
    if (!lodPolicy_.validate()) statusText_ = "LOD policy thresholds invalid";
    BotanicalVegetationStreamer preview(lodPolicy_, 48.0f, 24, 77u);
    preview.update({0.0f, 2.0f, streamerCameraZ_}, {0.0f, 0.0f, -1.0f}, 60.0f,
                   1080.0f);
    ImGui::TextDisabled("Chunks %zu | detailed %llu | mid %llu | far %llu | aggregate %llu | %.1f KiB",
                        preview.residentCount(),
                        static_cast<unsigned long long>(
                            preview.detailedInstanceCount()),
                        static_cast<unsigned long long>(
                            preview.intermediateInstanceCount()),
                        static_cast<unsigned long long>(
                            preview.farInstanceCount()),
                        static_cast<unsigned long long>(
                            preview.aggregateInstanceCount()),
                        static_cast<double>(preview.totalMemoryBytes()) / 1024.0);
}

void BotanicalLabPanel::drawLighting(tree::TreeParameters& params) {
    ImGui::SeparatorText("Leaf optics & canopy lighting");
    const auto profiles = BotanicalLeafOpticsCatalog::profiles();
    std::array<const char*, 20> names{};
    const int count = std::min<int>(static_cast<int>(profiles.size()), 20);
    for (int i = 0; i < count; ++i) names[i] = profiles[i].speciesId.c_str();
    ImGui::Combo("Optics species", &opticsSpeciesIndex_, names.data(), count);
    const auto& optics = profiles[static_cast<std::size_t>(
        std::clamp(opticsSpeciesIndex_, 0, std::max(count - 1, 0)))];
    ImGui::SliderFloat("Sun elevation", &atmosphere_.sunElevationDeg, 1.0f,
                       85.0f, "%.0f deg");
    ImGui::SliderFloat("Cloud cover", &atmosphere_.cloudCover, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Leaf wetness", &atmosphere_.rain, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Season", &seasonalProgress_, 0.0f, 1.0f, "%.2f");
    const auto leafSample = BotanicalLeafOpticsCatalog::evaluate(
        optics, glm::vec3(0.0f, 0.6f, 0.8f), glm::vec3(0.0f, 0.25f, 0.97f),
        glm::vec3(1.0f), atmosphere_.sunElevationDeg / 90.0f, atmosphere_.rain,
        seasonalProgress_);
    const auto canopy = BotanicalCanopyLight::evaluate(
        habitat_.canopyCoverage, 0.82f, optics.thickness, 0.4f,
        atmosphere_.sunElevationDeg, atmosphere_.cloudCover,
        0.55f + 0.45f * std::sin(seasonalProgress_ * 6.2831853f), windTime_);
    ImGui::TextDisabled("Transmission %.2f backlight %.2f | interception %.2f understory %.2f ground %.2f",
                        leafSample.transmittance, leafSample.backlight,
                        canopy.interception, canopy.understoryLight,
                        canopy.groundLight);
    (void)params;
}

void BotanicalLabPanel::drawAtmosphere() {
    ImGui::SeparatorText("Forest atmosphere, fog & shafts");
    ImGui::SliderFloat("Fog density", &atmosphere_.density, 0.0f, 0.12f,
                       "%.3f");
    ImGui::SliderFloat("Fog height falloff", &atmosphere_.heightFalloff, 0.02f,
                       0.5f, "%.2f");
    ImGui::SliderFloat("Ground mist", &atmosphere_.groundMist, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Valley fog", &atmosphere_.valleyFog, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Humidity", &atmosphere_.humidity, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Rain", &atmosphere_.rain, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("Shaft strength", &atmosphere_.shaftStrength, 0.0f,
                       1.0f, "%.2f");
    ImGui::SliderFloat("Time of day (hours)", &atmosphere_.timeOfDay, 0.0f,
                       24.0f, "%.1f");
    if (ImGui::Button("Apply weather coupling")) {
        BotanicalForestAtmosphere::applyWeather(
            atmosphere_, atmosphere_.rain, atmosphere_.cloudCover,
            atmosphere_.humidity, wind_.speed, atmosphere_.timeOfDay,
            seasonalProgress_);
    }
    const auto sample = BotanicalForestAtmosphere::sample(
        atmosphere_, {16.0f, 2.0f, 8.0f}, {0.0f, 2.0f, 0.0f}, 0.0f,
        habitat_.canopyCoverage, 0.8f, habitat_.waterProximity,
        atmosphericTime_, 1.0f - atmosphere_.cloudCover * 0.8f);
    ImGui::TextDisabled("Fog %.4f/m | mist %.2f | opdepth %.3f | trans %.2f | shafts %.2f",
                        sample.density, sample.mist, sample.opticalDepth,
                        sample.transmittance, sample.shaftVisibility);
}

void BotanicalLabPanel::drawEnvironmentAndPlanet() {
    ImGui::SeparatorText("Environmental foundation & planetary preview");
    ImGui::SliderFloat("Weather intensity",
                       &environmentSettings_.weatherIntensity, 0.0f, 1.0f,
                       "%.2f");
    ImGui::SliderFloat("Water level", &environmentSettings_.waterLevelMeters,
                       0.0f, 250.0f, "%.0f m");
    ImGui::SliderFloat("Latitude", &environmentSettings_.latitudeDegrees, -75.0f,
                       75.0f, "%.1f deg");
    ImGui::SliderFloat("Base temperature", &environmentSettings_.baseTemperatureC,
                       -10.0f, 32.0f, "%.1f C");
    ImGui::SliderFloat("Mean precipitation",
                       &environmentSettings_.basePrecipitationMm, 60.0f, 2400.0f,
                       "%.0f mm");
    ImGui::SliderFloat("Base humidity", &environmentSettings_.baseHumidity, 0.1f,
                       0.95f, "%.2f");
    ImGui::SliderFloat("Wind speed", &environmentSettings_.windSpeedMps, 0.0f,
                       16.0f, "%.1f m/s");
    ImGui::SliderFloat("Environmental season", &environmentSeasonProgress_, 0.0f,
                       0.999f, "%.2f");
    ImGui::SliderFloat("Sample X", &environmentX_, -4000.0f, 4000.0f, "%.0f m");
    ImGui::SliderFloat("Sample Z", &environmentZ_, -4000.0f, 4000.0f, "%.0f m");
    std::array<const char*, 7> soilNames{};
    for (int i = 0; i < 7; ++i)
        soilNames[i] =
            botanicalSoilTypeName(static_cast<BotanicalSoilType>(i));
    environmentSoilIndex_ =
        std::clamp(environmentSoilIndex_, 0, 6);
    if (ImGui::Combo("Base soil type", &environmentSoilIndex_,
                     soilNames.data(), 7)) {
        environmentSettings_.baseSoilType =
            static_cast<BotanicalSoilType>(environmentSoilIndex_);
    }
    const BotanicalEnvironmentalField field(environmentSettings_);
    const auto env = field.sampleAtSeason(environmentX_, environmentZ_,
                                          environmentSeasonProgress_);
    environmentSample_ = env;
    const auto weights = BotanicalEnvironmentalField::climateWeights(env);
    ImGui::TextDisabled(
        "Env: T %.1f C (mean %.1f), precip %.0f mm x%.2f, humidity %.2f, cloud %.2f",
        env.temperatureC, env.meanTemperatureC, env.precipitationMmPerYear,
        env.seasonalPrecipitationFactor, env.humidity, env.cloudCover);
    ImGui::TextDisabled(
        "Water: prox %.2f, surface %.2f, flow %.2f, watershed %u, order %u, runoff %.2f",
        env.waterProximity, env.surfaceWaterFraction, env.flowAccumulation,
        env.watershedId, static_cast<unsigned>(env.streamOrder), env.runoff);
    ImGui::TextDisabled(
        "Soil: %s, moisture %.2f, retention %.2f, drainage %.2f, infiltration %.2f, rock %.2f",
        botanicalSoilTypeName(env.soilType), env.soilMoisture, env.soilRetention,
        env.soilDrainage, env.soilInfiltration, env.rockCoverage);
    ImGui::TextDisabled(
        "Climate: %s (entropy %.2f), aspect %.0f deg, slope %.2f, wind %.2f/%.2f, snow %.2f",
        botanicalClimateZoneName(weights.dominant()),
        weights.normalizedEntropy(), env.aspectDegrees, env.slope,
        env.windSpeedMps, env.windExposure, env.snowCoverage);
    ImGui::TextDisabled(
        "Stress: drought %.2f, flood %.2f, sat %.2f, scarcity %.2f, wind %.2f, disturbance %.2f, veg %.2f",
        env.droughtStress, env.floodStress, env.saturationStress,
        env.waterScarcityStress, env.windStress, env.disturbanceStress,
        env.vegetationSuitability);
    const auto winter =
        field.sampleAtSeason(environmentX_, environmentZ_, 0.0f);
    const auto summer =
        field.sampleAtSeason(environmentX_, environmentZ_, 0.5f);
    ImGui::TextDisabled(
        "Seasonal: winter T %.1f moisture %.2f veg %.2f | summer T %.1f moisture %.2f veg %.2f scarcity %.2f",
        winter.temperatureC, winter.soilMoisture,
        winter.vegetationSuitability, summer.temperatureC,
        summer.soilMoisture, summer.vegetationSuitability,
        summer.waterScarcityStress);
    if (ImGui::Button("Set environmental baseline")) {
        baselineEnvironmentSample_ = env;
        hasEnvironmentBaseline_ = true;
        statusText_ = "Environment baseline captured";
    }
    ImGui::SameLine();
    if (ImGui::Button("Compare environment change")) {
        if (hasEnvironmentBaseline_) {
            const BotanicalBiome beforeBiome =
                BotanicalCommunityGenerator::dominantBiome(
                    baselineEnvironmentSample_.toHabitatSample());
            const BotanicalBiome afterBiome =
                BotanicalCommunityGenerator::dominantBiome(
                    env.toHabitatSample());
            statusText_ =
                std::string("Environment delta: veg ") +
                std::to_string(env.vegetationSuitability -
                               baselineEnvironmentSample_.vegetationSuitability)
                    .substr(0, 6) +
                ", moisture " +
                std::to_string(env.soilMoisture -
                               baselineEnvironmentSample_.soilMoisture)
                    .substr(0, 6) +
                ", humidity " +
                std::to_string(env.humidity -
                               baselineEnvironmentSample_.humidity)
                    .substr(0, 6) +
                ", biome " + botanicalBiomeName(beforeBiome) + " -> " +
                botanicalBiomeName(afterBiome);
        } else {
            statusText_ = "Set a baseline first";
        }
    }
    ImGui::SliderFloat("Planet latitude", &planetaryLat_, -85.0f, 85.0f,
                       "%.1f");
    ImGui::SliderFloat("Planet longitude", &planetaryLon_, -180.0f, 180.0f,
                       "%.1f");
    ImGui::SliderFloat("Planet elevation", &planetaryElevation_, 0.0f, 3000.0f,
                       "%.0f m");
    if (ImGui::Button("Describe planetary vegetation tile")) {
        BotanicalPlanetaryClimate climate;
        const auto coord = BotanicalPlanetaryCoordinate(
            planetaryLat_, planetaryLon_, planetaryElevation_);
        const auto habitat = climate.habitatAt(coord);
        const auto tile = BotanicalPlanetaryVegetation::describeTile(
            static_cast<int>((planetaryLon_ + 180.0f) / 11.25f),
            static_cast<int>((90.0f - planetaryLat_) / 11.25f), 5, 42u,
            climate, seasonalProgress_);
        statusText_ = std::string("Planet tile biome ") +
                      botanicalBiomeName(tile.biome) + ", dominant " +
                      tile.dominantSpecies + ", canopy " +
                      std::to_string(tile.canopyCoverage).substr(0, 4) +
                      ", T " +
                      std::to_string(habitat.temperatureC).substr(0, 4) +
                      " C";
    }
}
