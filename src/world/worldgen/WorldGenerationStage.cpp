#include "src/world/worldgen/WorldGenerationStage.hpp"

#include <algorithm>
#include <cctype>
#include <string>

namespace {

std::string normalize(const char* text) {
    if (text == nullptr) return {};
    std::string out;
    for (const char* p = text; *p != '\0'; ++p) {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

} // namespace

const char* worldGenerationStageName(WorldGenerationStage stage) {
    switch (stage) {
        case WorldGenerationStage::Foundation: return "Foundation";
        case WorldGenerationStage::GeologicalStructure:
            return "Geological Structure";
        case WorldGenerationStage::Climate: return "Climate";
        case WorldGenerationStage::Hydrology: return "Hydrology";
        case WorldGenerationStage::LandscapeEvolution:
            return "Landscape Evolution";
        case WorldGenerationStage::SurfaceFormation:
            return "Surface Formation";
        case WorldGenerationStage::Ecosystems: return "Ecosystems";
        case WorldGenerationStage::LinearFeatures: return "Linear Features";
        case WorldGenerationStage::EnvironmentPreparation:
            return "Environment Preparation";
        default: return "?";
    }
}

const char* worldGenerationStageLetter(WorldGenerationStage stage) {
    switch (stage) {
        case WorldGenerationStage::Foundation: return "A";
        case WorldGenerationStage::GeologicalStructure: return "B";
        case WorldGenerationStage::Climate: return "C";
        case WorldGenerationStage::Hydrology: return "D";
        case WorldGenerationStage::LandscapeEvolution: return "E";
        case WorldGenerationStage::SurfaceFormation: return "F";
        case WorldGenerationStage::Ecosystems: return "G";
        case WorldGenerationStage::LinearFeatures: return "H";
        case WorldGenerationStage::EnvironmentPreparation: return "I";
        default: return "?";
    }
}

const char* worldGenerationStageAlgorithmVersion(WorldGenerationStage stage) {
    switch (stage) {
        case WorldGenerationStage::Foundation: return "foundation-v1";
        case WorldGenerationStage::GeologicalStructure: return "geology-v1";
        case WorldGenerationStage::Climate: return "climate-v1";
        case WorldGenerationStage::Hydrology: return "hydrology-v1";
        case WorldGenerationStage::LandscapeEvolution: return "erosion-v1";
        case WorldGenerationStage::SurfaceFormation: return "surface-v1";
        case WorldGenerationStage::Ecosystems: return "ecosystem-v1";
        case WorldGenerationStage::LinearFeatures: return "linear-v1";
        case WorldGenerationStage::EnvironmentPreparation: return "envprep-v1";
        default: return "unknown";
    }
}

WorldGenerationStage worldGenerationStageFromName(const char* name) {
    const std::string key = normalize(name);
    if (key == "a" || key == "foundation") return WorldGenerationStage::Foundation;
    if (key == "b" || key == "geologicalstructure" || key == "geology" ||
        key == "geological")
        return WorldGenerationStage::GeologicalStructure;
    if (key == "c" || key == "climate") return WorldGenerationStage::Climate;
    if (key == "d" || key == "hydrology")
        return WorldGenerationStage::Hydrology;
    if (key == "e" || key == "landscapeevolution" || key == "erosion")
        return WorldGenerationStage::LandscapeEvolution;
    if (key == "f" || key == "surfaceformation" || key == "surface")
        return WorldGenerationStage::SurfaceFormation;
    if (key == "g" || key == "ecosystems" || key == "ecosystem")
        return WorldGenerationStage::Ecosystems;
    if (key == "h" || key == "linearfeatures" || key == "linear")
        return WorldGenerationStage::LinearFeatures;
    if (key == "i" || key == "environmentpreparation" || key == "environment")
        return WorldGenerationStage::EnvironmentPreparation;
    return WorldGenerationStage::Foundation;
}

WorldGenerationStage worldGenerationStageFromValue(int value) {
    if (value < 0 || value >= static_cast<int>(kWorldGenerationStageCount))
        return WorldGenerationStage::Foundation;
    return static_cast<WorldGenerationStage>(value);
}
