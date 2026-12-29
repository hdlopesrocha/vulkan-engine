#include "src/world/worldgen/WorldGenerationManifest.hpp"

#include <cstdint>
#include <iomanip>
#include <sstream>
#include <string>

#include "src/core/io/DocumentJson.hpp"

namespace {

std::string hex64(std::uint64_t value) {
    std::ostringstream out;
    out << "0x" << std::hex << std::setfill('0') << std::setw(16) << value;
    return out.str();
}

std::uint64_t parseHex64(const char* text) {
    if (text == nullptr) return 0u;
    std::string value(text);
    if (value.rfind("0x", 0) == 0 || value.rfind("0X", 0) == 0)
        value = value.substr(2);
    try {
        return static_cast<std::uint64_t>(std::stoull(value, nullptr, 16));
    } catch (...) {
        return 0u;
    }
}

void setNumber(geojson::Value& object, const char* key, double value) {
    geojson::Value number;
    number.type = geojson::Value::Type::Number;
    number.number = value;
    documentJsonSetMember(object, key, std::move(number));
}

void setString(geojson::Value& object, const char* key, const std::string& value) {
    geojson::Value text;
    text.type = geojson::Value::Type::String;
    text.string = value;
    documentJsonSetMember(object, key, std::move(text));
}

void setBool(geojson::Value& object, const char* key, bool value) {
    geojson::Value flag;
    flag.type = geojson::Value::Type::Bool;
    flag.boolean = value;
    documentJsonSetMember(object, key, std::move(flag));
}

void setMask(geojson::Value& object, const char* key,
             WorldGenerationStageMask mask) {
    setNumber(object, key, static_cast<double>(mask));
}

} // namespace

bool WorldGenerationManifest::complete() const {
    if (!valid) return false;
    const WorldGenerationStageMask enabled =
        enabledStages & kAllWorldGenerationStagesMask;
    return (completedStages & enabled) == enabled;
}

bool WorldGenerationManifest::compatible(const std::string& version) const {
    return formatVersion == kFormatVersion && algorithmVersion == version;
}

const WorldGenerationStageResult* WorldGenerationManifest::stageResult(
    WorldGenerationStage stage) const {
    const int index = static_cast<int>(stage);
    if (index < 0 || index >= static_cast<int>(kWorldGenerationStageCount))
        return nullptr;
    return &stages[static_cast<std::size_t>(index)];
}

std::uint64_t WorldGenerationManifest::outputId(
    WorldGenerationStage stage) const {
    const WorldGenerationStageResult* result = stageResult(stage);
    return result != nullptr ? result->outputId : 0u;
}

geojson::Value WorldGenerationManifest::toJson() const {
    geojson::Value root;
    root.type = geojson::Value::Type::Object;
    setNumber(root, "formatVersion", formatVersion);
    setBool(root, "valid", valid);
    setString(root, "worldId", worldId);
    setString(root, "algorithmVersion", algorithmVersion);
    setNumber(root, "seed", static_cast<double>(seed));
    setString(root, "configHash", hex64(configHash));
    setMask(root, "enabledStagesMask", enabledStages);
    setMask(root, "completedStagesMask", completedStages);
    setMask(root, "rebuiltStagesMask", rebuiltStages);
    setMask(root, "reusedStagesMask", reusedStages);
    setMask(root, "skippedStagesMask", skippedStages);
    setString(root, "lastRegion", lastRegion);

    geojson::Value deps;
    deps.type = geojson::Value::Type::Object;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        setMask(deps, worldGenerationStageName(
                          static_cast<WorldGenerationStage>(i)),
                prerequisiteMasks[static_cast<std::size_t>(i)]);
    }
    documentJsonSetMember(root, "dependencies", std::move(deps));

    geojson::Value stageArray;
    stageArray.type = geojson::Value::Type::Array;
    for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
        const WorldGenerationStageResult& stage =
            stages[static_cast<std::size_t>(i)];
        geojson::Value entry;
        entry.type = geojson::Value::Type::Object;
        setString(entry, "stage",
                  worldGenerationStageName(
                      static_cast<WorldGenerationStage>(i)));
        setString(entry, "letter",
                  worldGenerationStageLetter(
                      static_cast<WorldGenerationStage>(i)));
        setString(entry, "status", worldGenerationStageStatusName(stage.status));
        setString(entry, "algorithmVersion",
                  worldGenerationStageAlgorithmVersion(
                      static_cast<WorldGenerationStage>(i)));
        setString(entry, "configHash", hex64(stage.configHash));
        setString(entry, "outputId", hex64(stage.outputId));
        setBool(entry, "regional", stage.regional);
        setString(entry, "message", stage.message);
        stageArray.array.push_back(std::move(entry));
    }
    documentJsonSetMember(root, "stages", std::move(stageArray));

    geojson::Value metadata;
    metadata.type = geojson::Value::Type::Object;
    setNumber(metadata, "stageCount",
              static_cast<double>(kWorldGenerationStageCount));
    setNumber(metadata, "completedCount",
              static_cast<double>(__builtin_popcount(
                  static_cast<unsigned>(completedStages &
                                        kAllWorldGenerationStagesMask))));
    documentJsonSetMember(root, "metadata", std::move(metadata));
    return root;
}

void WorldGenerationManifest::fromJson(const geojson::Value& node) {
    *this = WorldGenerationManifest{};
    if (!node.isObject()) return;
    double number = 0.0;
    if (documentJsonReadNumber(node, "formatVersion", number))
        formatVersion = static_cast<int>(std::llround(number));
    bool flag = false;
    if (documentJsonReadBool(node, "valid", flag)) valid = flag;
    if (!documentJsonReadString(node, "worldId", worldId)) worldId.clear();
    if (!documentJsonReadString(node, "algorithmVersion", algorithmVersion))
        algorithmVersion.clear();
    if (documentJsonReadNumber(node, "seed", number) && number >= 0.0)
        seed = static_cast<std::uint32_t>(std::llround(number));
    std::string hash;
    if (documentJsonReadString(node, "configHash", hash))
        configHash = parseHex64(hash.c_str());
    if (documentJsonReadNumber(node, "enabledStagesMask", number))
        enabledStages = static_cast<WorldGenerationStageMask>(
            std::llround(number));
    if (documentJsonReadNumber(node, "completedStagesMask", number))
        completedStages = static_cast<WorldGenerationStageMask>(
            std::llround(number));
    if (documentJsonReadNumber(node, "rebuiltStagesMask", number))
        rebuiltStages = static_cast<WorldGenerationStageMask>(
            std::llround(number));
    if (documentJsonReadNumber(node, "reusedStagesMask", number))
        reusedStages = static_cast<WorldGenerationStageMask>(
            std::llround(number));
    if (documentJsonReadNumber(node, "skippedStagesMask", number))
        skippedStages = static_cast<WorldGenerationStageMask>(
            std::llround(number));
    if (!documentJsonReadString(node, "lastRegion", lastRegion))
        lastRegion.clear();
    if (const geojson::Value* deps = node.find("dependencies");
        deps && deps->isObject()) {
        for (int i = 0; i < static_cast<int>(kWorldGenerationStageCount); ++i) {
            double mask = 0.0;
            if (documentJsonReadNumber(
                    *deps,
                    worldGenerationStageName(
                        static_cast<WorldGenerationStage>(i)),
                    mask)) {
                prerequisiteMasks[static_cast<std::size_t>(i)] =
                    static_cast<WorldGenerationStageMask>(std::llround(mask));
            }
        }
    }
    if (const geojson::Value* array = node.find("stages");
        array && array->isArray()) {
        for (int i = 0;
             i < static_cast<int>(kWorldGenerationStageCount) &&
             static_cast<std::size_t>(i) < array->array.size();
             ++i) {
            const geojson::Value& entry =
                array->array[static_cast<std::size_t>(i)];
            WorldGenerationStageResult& result =
                stages[static_cast<std::size_t>(i)];
            result.stage = static_cast<WorldGenerationStage>(i);
            std::string statusName;
            if (documentJsonReadString(entry, "status", statusName)) {
                if (statusName == "Completed")
                    result.status = WorldGenerationStageStatus::Completed;
                else if (statusName == "Reused")
                    result.status = WorldGenerationStageStatus::Reused;
                else if (statusName == "Skipped")
                    result.status = WorldGenerationStageStatus::Skipped;
                else if (statusName == "Failed")
                    result.status = WorldGenerationStageStatus::Failed;
                else if (statusName == "Cancelled")
                    result.status = WorldGenerationStageStatus::Cancelled;
                else if (statusName == "Running")
                    result.status = WorldGenerationStageStatus::Running;
                else
                    result.status = WorldGenerationStageStatus::Pending;
            }
            std::string configText, outputText;
            if (documentJsonReadString(entry, "configHash", configText))
                result.configHash = parseHex64(configText.c_str());
            if (documentJsonReadString(entry, "outputId", outputText))
                result.outputId = parseHex64(outputText.c_str());
            bool regional = false;
            if (documentJsonReadBool(entry, "regional", regional))
                result.regional = regional;
            if (!documentJsonReadString(entry, "message", result.message))
                result.message.clear();
        }
    }
    if (formatVersion != kFormatVersion) valid = false;
}
