#include "src/world/trees/TreeValidationCatalog.hpp"

#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace tree {
namespace {

const char* ageStageSlug(TreeAgeStage stage) {
    switch (stage) {
        case TreeAgeStage::Sapling: return "sapling";
        case TreeAgeStage::Young: return "young";
        case TreeAgeStage::Mature: return "mature";
        case TreeAgeStage::Old: return "old";
        case TreeAgeStage::Ancient: return "ancient";
        default: return "mature";
    }
}

float stageHeightFactor(TreeAgeStage stage) {
    switch (stage) {
        case TreeAgeStage::Sapling: return 0.34f;
        case TreeAgeStage::Young: return 0.58f;
        case TreeAgeStage::Mature: return 1.0f;
        case TreeAgeStage::Old: return 1.08f;
        case TreeAgeStage::Ancient: return 1.16f;
        default: return 1.0f;
    }
}

std::vector<TreeValidationEntry> buildEntries() {
    std::vector<TreeValidationEntry> out;
    out.reserve(kTreeSpeciesCount * kTreeAgeStageCount);
    for (std::size_t i = 0; i < kTreeSpeciesCount; ++i) {
        const TreeSpeciesId species = static_cast<TreeSpeciesId>(i);
        const TreeSpeciesProfile& profile = TreeSpeciesRegistry::profile(species);
        const std::string slug = treeSpeciesSlug(species);
        for (std::size_t a = 0; a < kTreeAgeStageCount; ++a) {
            const TreeAgeStage stage = static_cast<TreeAgeStage>(a);
            const std::string type = TreeValidationCatalog::validationTreeType(
                species, stage);
            const std::string dir = "assets/trees/library/" + slug;
            const std::string modelDir = "assets/models/trees/library/" + slug;
            TreeValidationEntry e;
            e.species = species;
            e.ageStage = stage;
            e.season = TreeSeason::Summer;
            e.speciesSlug = slug;
            e.treeType = type;
            e.layerName = std::string("Tree Lab - ") +
                          treeSpeciesName(species) + " - " +
                          treeAgeStageName(stage);
            e.treePath = dir + "/" + type + ".vktree";
            e.foliagePath = dir + "/foliage/" + type + ".vkfoliage";
            e.modelPath = modelDir + "/" + type + ".vkmodel";
            e.worldHeight = TreeValidationCatalog::validationWorldHeight(
                species, stage);
            e.seed = 2026 + static_cast<int>(i) * 101 +
                     static_cast<int>(a) * 13;
            (void)profile;
            out.push_back(std::move(e));
        }
    }
    return out;
}

std::string escapeJson(const std::string& text) {
    std::string out;
    out.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

} // namespace

float TreeValidationCatalog::validationWorldHeight(TreeSpeciesId species,
                                                   TreeAgeStage stage) {
    const TreeSpeciesProfile& profile = TreeSpeciesRegistry::profile(species);
    const float mature = 0.5f * (profile.botanical.matureHeightMin +
                                 profile.botanical.matureHeightMax);
    const float base = mature > 0.1f ? mature : 10.0f;
    return std::max(1.0f, base * stageHeightFactor(stage));
}

std::string TreeValidationCatalog::validationTreeType(TreeSpeciesId species,
                                                      TreeAgeStage stage) {
    return std::string("tree-lab-") + treeSpeciesSlug(species) + "-" +
           ageStageSlug(stage);
}

std::string TreeValidationCatalog::validationDirectory(TreeSpeciesId species) {
    return std::string("assets/trees/library/") + treeSpeciesSlug(species);
}

std::span<const TreeValidationEntry> TreeValidationCatalog::entries() {
    static const std::vector<TreeValidationEntry> built = buildEntries();
    return std::span<const TreeValidationEntry>(built.data(), built.size());
}

std::span<const TreeValidationCamera> TreeValidationCatalog::cameras() {
    static const std::array<TreeValidationCamera, kTreeAgeStageCount + 2> list{{
        {TreeValidationCameraKind::Front, "front", 0.0f, -8.0f, 2.4f, 0.55f, 45.0f, false},
        {TreeValidationCameraKind::Side, "side", 90.0f, -8.0f, 2.4f, 0.55f, 45.0f, false},
        {TreeValidationCameraKind::ThreeQuarter, "three-quarter", 45.0f, -14.0f, 2.2f, 0.52f, 45.0f, false},
        {TreeValidationCameraKind::TrunkCloseup, "closeup-trunk", 25.0f, -4.0f, 0.85f, 0.24f, 38.0f, false},
        {TreeValidationCameraKind::FoliageCloseup, "closeup-foliage", 35.0f, -16.0f, 1.15f, 0.74f, 38.0f, false},
        {TreeValidationCameraKind::RootCloseup, "closeup-root", 30.0f, -2.0f, 0.80f, 0.06f, 38.0f, true},
        {TreeValidationCameraKind::CrownSilhouette, "crown-silhouette", 0.0f, 0.0f, 3.0f, 0.55f, 32.0f, false},
    }};
    return std::span<const TreeValidationCamera>(list.data(), list.size());
}

bool TreeValidationCatalog::validate(std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    const auto allEntries = entries();
    const auto allCameras = cameras();
    if (allEntries.size() != kTreeSpeciesCount * kTreeAgeStageCount)
        return fail("validation catalogue entry count mismatch");
    if (allCameras.size() != static_cast<std::size_t>(
            TreeValidationCameraKind::Count))
        return fail("validation catalogue camera count mismatch");
    std::set<std::string> types;
    std::set<std::string> paths;
    std::set<std::string> speciesSeen;
    for (const TreeValidationEntry& e : allEntries) {
        if (e.treeType.empty() || e.treePath.empty() || e.foliagePath.empty() ||
            e.modelPath.empty() || e.layerName.empty())
            return fail("validation catalogue entry has empty metadata");
        if (!types.insert(e.treeType).second)
            return fail("duplicate validation tree type: " + e.treeType);
        if (!paths.insert(e.treePath).second)
            return fail("duplicate validation tree path: " + e.treePath);
        if (e.treePath.find(e.speciesSlug) == std::string::npos)
            return fail("validation path missing species keyword: " + e.treePath);
        if (!(e.worldHeight > 0.0f) || !std::isfinite(e.worldHeight))
            return fail("validation entry has invalid world height");
        if (static_cast<int>(e.season) < 0 ||
            static_cast<int>(e.season) >= static_cast<int>(TreeSeason::Count))
            return fail("validation entry has invalid season");
        speciesSeen.insert(e.speciesSlug);
    }
    if (speciesSeen.size() != kTreeSpeciesCount)
        return fail("validation catalogue does not cover every species");
    for (const TreeValidationCamera& c : allCameras) {
        if (!c.name || !*c.name)
            return fail("validation camera has empty name");
        if (!(c.distanceScale > 0.0f) || !(c.fovDeg > 1.0f) ||
            !(c.targetHeightFraction >= 0.0f && c.targetHeightFraction <= 1.5f))
            return fail("validation camera has invalid parameters");
    }
    return true;
}

std::string TreeValidationCatalog::describeJson() {
    std::ostringstream out;
    out << "{\n";
    out << "  \"format\": \"vulkan-tree-validation-catalogue\",\n";
    out << "  \"version\": 1,\n";
    out << "  \"speciesCount\": " << kTreeSpeciesCount << ",\n";
    out << "  \"ageStageCount\": " << kTreeAgeStageCount << ",\n";
    out << "  \"entryCount\": " << entries().size() << ",\n";
    out << "  \"cameras\": [\n";
    const auto allCameras = cameras();
    for (std::size_t i = 0; i < allCameras.size(); ++i) {
        const TreeValidationCamera& c = allCameras[i];
        out << "    {\"kind\": \"" << treeValidationCameraKindName(c.kind)
            << "\", \"name\": \"" << escapeJson(c.name)
            << "\", \"yawDeg\": " << c.yawDeg
            << ", \"pitchDeg\": " << c.pitchDeg
            << ", \"distanceScale\": " << c.distanceScale
            << ", \"targetHeightFraction\": " << c.targetHeightFraction
            << ", \"fovDeg\": " << c.fovDeg
            << ", \"showRoots\": " << (c.showRoots ? "true" : "false")
            << "}" << (i + 1 < allCameras.size() ? "," : "") << "\n";
    }
    out << "  ],\n";
    out << "  \"entries\": [\n";
    const auto allEntries = entries();
    for (std::size_t i = 0; i < allEntries.size(); ++i) {
        const TreeValidationEntry& e = allEntries[i];
        out << "    {\"species\": " << static_cast<int>(e.species)
            << ", \"speciesName\": \"" << escapeJson(treeSpeciesName(e.species))
            << "\", \"latinName\": \"" << escapeJson(treeSpeciesLatinName(e.species))
            << "\", \"ageStage\": " << static_cast<int>(e.ageStage)
            << ", \"ageStageName\": \"" << escapeJson(treeAgeStageName(e.ageStage))
            << "\", \"season\": " << static_cast<int>(e.season)
            << ", \"treeType\": \"" << escapeJson(e.treeType)
            << "\", \"layerName\": \"" << escapeJson(e.layerName)
            << "\", \"tree\": \"" << escapeJson(e.treePath)
            << "\", \"foliage\": \"" << escapeJson(e.foliagePath)
            << "\", \"model\": \"" << escapeJson(e.modelPath)
            << "\", \"worldHeight\": " << e.worldHeight
            << ", \"seed\": " << e.seed
            << "}" << (i + 1 < allEntries.size() ? "," : "") << "\n";
    }
    out << "  ]\n}\n";
    return out.str();
}

bool TreeValidationCatalog::writeManifest(const std::string& path,
                                          std::string* error) {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path())
            std::filesystem::create_directories(p.parent_path());
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "cannot open validation manifest: " + path;
            return false;
        }
        const std::string json = describeJson();
        out.write(json.data(), static_cast<std::streamsize>(json.size()));
        if (!out) {
            if (error) *error = "failed writing validation manifest: " + path;
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

} // namespace tree
