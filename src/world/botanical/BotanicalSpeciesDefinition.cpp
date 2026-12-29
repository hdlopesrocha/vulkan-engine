#include "src/world/botanical/BotanicalSpeciesDefinition.hpp"

#include <algorithm>
#include <cmath>
#include <set>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value jarray() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}

geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}

const char* stageKey(tree::TreeAgeStage stage) {
    switch (stage) {
        case tree::TreeAgeStage::Sapling: return "sapling";
        case tree::TreeAgeStage::Young:   return "young";
        case tree::TreeAgeStage::Mature:  return "mature";
        case tree::TreeAgeStage::Old:     return "old";
        case tree::TreeAgeStage::Ancient: return "ancient";
        default:                          return "mature";
    }
}

bool stageFromKey(const std::string& key, tree::TreeAgeStage& out) {
    if (key == "sapling") { out = tree::TreeAgeStage::Sapling; return true; }
    if (key == "young") { out = tree::TreeAgeStage::Young; return true; }
    if (key == "mature") { out = tree::TreeAgeStage::Mature; return true; }
    if (key == "old") { out = tree::TreeAgeStage::Old; return true; }
    if (key == "ancient") { out = tree::TreeAgeStage::Ancient; return true; }
    return false;
}

} // namespace

const tree::TreeSpeciesProfile& BotanicalSpeciesDefinition::profile() const {
    return tree::TreeSpeciesRegistry::profile(legacySpecies);
}

bool BotanicalSpeciesDefinition::supportsLayer(BotanicalLayerType type) const {
    return layer(type) != nullptr;
}

const BotanicalLayerConfig* BotanicalSpeciesDefinition::layer(
    BotanicalLayerType type) const {
    for (const BotanicalLayerConfig& config : layers) {
        if (config.type == type) return &config;
    }
    return nullptr;
}

BotanicalLayerConfig* BotanicalSpeciesDefinition::layer(
    BotanicalLayerType type) {
    for (BotanicalLayerConfig& config : layers) {
        if (config.type == type) return &config;
    }
    return nullptr;
}

bool BotanicalSpeciesDefinition::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (version == 0u) return fail("species definition version must be >= 1");
    if (id.empty()) return fail("species stable id is empty");
    if (scientificName.empty()) return fail("species scientific name is empty");
    if (commonNames.empty()) return fail("species must have at least one common name");
    for (const std::string& name : commonNames) {
        if (name.empty()) return fail("species common name is empty");
    }
    if (!tree::TreeSpeciesRegistry::contains(legacySpecies))
        return fail("species legacy profile id is out of range");
    if (growthStages.empty())
        return fail("species must define at least one growth stage");
    std::set<int> seenStages;
    for (const tree::TreeAgeStage stage : growthStages) {
        const int index = static_cast<int>(stage);
        if (index < 0 || index >= static_cast<int>(tree::kTreeAgeStageCount))
            return fail("species growth stage is out of range");
        if (!seenStages.insert(index).second)
            return fail("species growth stage is duplicated");
    }
    if (layers.empty())
        return fail("species must support at least one botanical layer");
    std::set<int> seenLayers;
    for (const BotanicalLayerConfig& config : layers) {
        std::string layerError;
        if (!config.validate(&layerError))
            return fail("species layer invalid: " + layerError);
        const int index = static_cast<int>(config.type);
        if (!seenLayers.insert(index).second)
            return fail("species layer type is duplicated");
        for (const BotanicalLayerType dep : config.dependencies) {
            if (dep == config.type)
                return fail("species layer cannot depend on itself");
            if (std::find_if(layers.begin(), layers.end(),
                             [&](const BotanicalLayerConfig& other) {
                                 return other.type == dep;
                             }) == layers.end())
                return fail("species layer dependency is not supported by species");
        }
    }
    if (!supportsLayer(BotanicalLayerType::StructuralSystem))
        return fail("species must support the structural system layer");
    return true;
}

geojson::Value BotanicalSpeciesDefinition::toJson() const {
    geojson::Value root = jobject();
    documentJsonSetMember(root, "format", jstr(kFormatIdentifier));
    documentJsonSetMember(root, "version", jnum(kFormatVersion));
    documentJsonSetMember(root, "id", jstr(id));
    documentJsonSetMember(root, "scientificName", jstr(scientificName));
    geojson::Value names = jarray();
    for (const std::string& name : commonNames) names.array.push_back(jstr(name));
    documentJsonSetMember(root, "commonNames", std::move(names));
    documentJsonSetMember(root, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    documentJsonSetMember(root, "legacySpeciesSlug",
                          jstr(tree::treeSpeciesSlug(legacySpecies)));
    geojson::Value stages = jarray();
    for (const tree::TreeAgeStage stage : growthStages) {
        stages.array.push_back(jstr(stageKey(stage)));
    }
    documentJsonSetMember(root, "growthStages", std::move(stages));
    geojson::Value layerArray = jarray();
    for (const BotanicalLayerConfig& config : layers) {
        layerArray.array.push_back(config.toJson());
    }
    documentJsonSetMember(root, "layers", std::move(layerArray));
    return root;
}

bool BotanicalSpeciesDefinition::fromJson(const geojson::Value& node,
                                          std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "species definition must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(node, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "species definition format mismatch";
        return false;
    }
    double versionNumber = 0.0;
    if (!documentJsonReadNumber(node, "version", versionNumber) ||
        !std::isfinite(versionNumber) ||
        std::floor(versionNumber) != versionNumber || versionNumber < 1.0) {
        if (error) *error = "species definition version missing/invalid";
        return false;
    }
    if (versionNumber > static_cast<double>(kFormatVersion)) {
        if (error) *error = "species definition version is newer than supported";
        return false;
    }
    version = static_cast<std::uint32_t>(versionNumber);
    if (!documentJsonReadString(node, "id", id) || id.empty()) {
        if (error) *error = "species definition id missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "species definition scientificName missing";
        return false;
    }
    commonNames.clear();
    if (const geojson::Value* names = documentJsonMember(node, "commonNames")) {
        if (names->type != geojson::Value::Type::Array) {
            if (error) *error = "species commonNames must be an array";
            return false;
        }
        for (const geojson::Value& name : names->array) {
            if (name.type != geojson::Value::Type::String) {
                if (error) *error = "species common name must be a string";
                return false;
            }
            commonNames.push_back(name.string);
        }
    }
    double legacy = 0.0;
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy) && std::floor(legacy) == legacy) {
        legacySpecies = static_cast<tree::TreeSpeciesId>(
            static_cast<int>(legacy));
    } else {
        // Backward compatibility: resolve by stable slug when the numeric id
        // is absent or changed in a future build.
        std::string slug;
        bool found = false;
        if (documentJsonReadString(node, "legacySpeciesSlug", slug)) {
            for (std::size_t i = 0; i < tree::kTreeSpeciesCount; ++i) {
                const auto id = static_cast<tree::TreeSpeciesId>(i);
                if (slug == tree::treeSpeciesSlug(id)) {
                    legacySpecies = id;
                    found = true;
                    break;
                }
            }
        }
        if (!found) {
            if (error) *error = "species legacySpeciesId missing/invalid";
            return false;
        }
    }
    if (!tree::TreeSpeciesRegistry::contains(legacySpecies)) {
        if (error) *error = "species legacySpeciesId out of range";
        return false;
    }
    growthStages.clear();
    if (const geojson::Value* stages = documentJsonMember(node, "growthStages")) {
        if (stages->type != geojson::Value::Type::Array) {
            if (error) *error = "species growthStages must be an array";
            return false;
        }
        for (const geojson::Value& stage : stages->array) {
            tree::TreeAgeStage parsed;
            if (stage.type != geojson::Value::Type::String ||
                !stageFromKey(stage.string, parsed)) {
                if (error) *error = "species growth stage invalid";
                return false;
            }
            growthStages.push_back(parsed);
        }
    }
    if (growthStages.empty()) {
        for (std::size_t i = 0; i < tree::kTreeAgeStageCount; ++i) {
            growthStages.push_back(static_cast<tree::TreeAgeStage>(i));
        }
    }
    if (commonNames.empty()) commonNames.push_back(tree::treeSpeciesName(legacySpecies));
    layers.clear();
    if (const geojson::Value* layerArray = documentJsonMember(node, "layers")) {
        if (layerArray->type != geojson::Value::Type::Array) {
            if (error) *error = "species layers must be an array";
            return false;
        }
        for (const geojson::Value& layerNode : layerArray->array) {
            BotanicalLayerConfig config;
            if (!config.fromJson(layerNode, error)) return false;
            layers.push_back(std::move(config));
        }
    }
    if (!validate(error)) return false;
    return true;
}

std::string BotanicalSpeciesDefinition::serialize() const {
    JsonWriter writer;
    documentJsonWrite(writer, toJson());
    return writer.str();
}

bool BotanicalSpeciesDefinition::deserialize(const std::string& json,
                                             std::string* error) {
    const geojson::Value node = documentJsonParseOrNull(json);
    if (node.type == geojson::Value::Type::Null) {
        if (error) *error = "species definition JSON parse error";
        return false;
    }
    return fromJson(node, error);
}
