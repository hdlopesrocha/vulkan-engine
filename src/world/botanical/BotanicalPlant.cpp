#include "src/world/botanical/BotanicalPlant.hpp"

#include <cmath>
#include <set>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/world/botanical/BotanicalSeed.hpp"
#include "src/world/botanical/BotanicalSpeciesCatalog.hpp"
#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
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

std::uint64_t seedFor(const BotanicalLayerConfig& config,
                      std::uint64_t plantSeed) {
    return config.seed != 0u
               ? config.seed
               : BotanicalSeed::forLayer(plantSeed, config.type);
}

} // namespace

BotanicalPlant BotanicalPlant::create(const BotanicalSpeciesDefinition& species,
                                      std::string instanceId,
                                      std::uint64_t seed) {
    BotanicalPlant plant;
    plant.id = std::move(instanceId);
    plant.speciesId = species.id;
    plant.seed = seed != 0u
                     ? seed
                     : BotanicalSeed::fromIdentity(species.id, plant.id);
    plant.growthStage = tree::TreeAgeStage::Mature;
    plant.variation = species.profile().variation;
    plant.variation.seed = BotanicalSeed::toTreeSeed(plant.seed);
    plant.variationIntensity = 1.0f;
    plant.layers = species.layers;
    for (BotanicalLayerConfig& layer : plant.layers) {
        layer.seed = BotanicalSeed::forLayer(plant.seed, layer.type);
    }
    return plant;
}

bool BotanicalPlant::supportsLayer(BotanicalLayerType type) const {
    return layer(type) != nullptr;
}

const BotanicalLayerConfig* BotanicalPlant::layer(BotanicalLayerType type) const {
    for (const BotanicalLayerConfig& config : layers) {
        if (config.type == type) return &config;
    }
    return nullptr;
}

BotanicalLayerConfig* BotanicalPlant::layer(BotanicalLayerType type) {
    for (BotanicalLayerConfig& config : layers) {
        if (config.type == type) return &config;
    }
    return nullptr;
}

std::uint64_t BotanicalPlant::layerSeed(BotanicalLayerType type) const {
    if (const BotanicalLayerConfig* config = layer(type))
        return seedFor(*config, seed);
    return BotanicalSeed::forLayer(seed, type);
}

void BotanicalPlant::setSeed(std::uint64_t newSeed) {
    seed = newSeed != 0u ? newSeed
                         : BotanicalSeed::fromIdentity(speciesId, id);
    variation.seed = BotanicalSeed::toTreeSeed(seed);
    for (BotanicalLayerConfig& config : layers) {
        config.seed = BotanicalSeed::forLayer(seed, config.type);
    }
}

bool BotanicalPlant::validate(const BotanicalSpeciesDefinition& species,
                              std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (version == 0u) return fail("plant version must be >= 1");
    if (id.empty()) return fail("plant stable id is empty");
    if (speciesId.empty()) return fail("plant species id is empty");
    if (speciesId != species.id)
        return fail("plant species id does not match definition");
    if (seed == 0u) return fail("plant deterministic seed must be non-zero");
    const int stageIndex = static_cast<int>(growthStage);
    if (stageIndex < 0 || stageIndex >= static_cast<int>(tree::kTreeAgeStageCount))
        return fail("plant growth stage is out of range");
    if (!std::isfinite(variationIntensity) || variationIntensity < 0.0f ||
        variationIntensity > 2.0f)
        return fail("plant variation intensity must be in [0,2]");
    if (!std::isfinite(variation.individualVariation) ||
        variation.individualVariation < 0.0f ||
        !std::isfinite(variation.crownVariation) || variation.crownVariation < 0.0f ||
        !std::isfinite(variation.branchVariation) || variation.branchVariation < 0.0f ||
        !std::isfinite(variation.foliageVariation) || variation.foliageVariation < 0.0f ||
        !std::isfinite(variation.rootVariation) || variation.rootVariation < 0.0f ||
        !std::isfinite(variation.barkVariation) || variation.barkVariation < 0.0f ||
        !std::isfinite(variation.damageVariation) || variation.damageVariation < 0.0f ||
        !std::isfinite(variation.featureVariation) || variation.featureVariation < 0.0f)
        return fail("plant variation parameters must be finite and non-negative");
    std::set<int> seen;
    for (const BotanicalLayerConfig& config : layers) {
        std::string layerError;
        if (!config.validate(&layerError))
            return fail("plant layer invalid: " + layerError);
        if (!species.supportsLayer(config.type))
            return fail("plant enables a layer unsupported by its species");
        const int type = static_cast<int>(config.type);
        if (!seen.insert(type).second)
            return fail("plant layer type is duplicated");
        for (const BotanicalLayerType dep : config.dependencies) {
            if (!species.supportsLayer(dep) || !supportsLayer(dep))
                return fail("plant layer dependency is not configured");
        }
    }
    if (!supportsLayer(BotanicalLayerType::StructuralSystem))
        return fail("plant must configure the structural system layer");
    return true;
}

geojson::Value BotanicalPlant::toJson() const {
    geojson::Value root = jobject();
    documentJsonSetMember(root, "format", jstr(kFormatIdentifier));
    documentJsonSetMember(root, "version", jnum(kFormatVersion));
    documentJsonSetMember(root, "id", jstr(id));
    documentJsonSetMember(root, "speciesId", jstr(speciesId));
    documentJsonSetMember(root, "seed", jstr(std::to_string(seed)));
    documentJsonSetMember(root, "growthStage", jstr(stageKey(growthStage)));
    documentJsonSetMember(root, "variationIntensity",
                          jnum(static_cast<double>(variationIntensity)));
    geojson::Value variationNode = jobject();
    documentJsonSetMember(variationNode, "seed", jnum(variation.seed));
    documentJsonSetMember(variationNode, "individualVariation",
                          jnum(variation.individualVariation));
    documentJsonSetMember(variationNode, "crownVariation",
                          jnum(variation.crownVariation));
    documentJsonSetMember(variationNode, "branchVariation",
                          jnum(variation.branchVariation));
    documentJsonSetMember(variationNode, "foliageVariation",
                          jnum(variation.foliageVariation));
    documentJsonSetMember(variationNode, "rootVariation",
                          jnum(variation.rootVariation));
    documentJsonSetMember(variationNode, "barkVariation",
                          jnum(variation.barkVariation));
    documentJsonSetMember(variationNode, "damageVariation",
                          jnum(variation.damageVariation));
    documentJsonSetMember(variationNode, "featureVariation",
                          jnum(variation.featureVariation));
    documentJsonSetMember(root, "variation", std::move(variationNode));
    geojson::Value layerArray;
    layerArray.type = geojson::Value::Type::Array;
    for (const BotanicalLayerConfig& config : layers) {
        layerArray.array.push_back(config.toJson());
    }
    documentJsonSetMember(root, "layers", std::move(layerArray));
    return root;
}

bool BotanicalPlant::fromJson(const geojson::Value& node,
                              const BotanicalSpeciesDefinition* species,
                              std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "plant must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(node, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "plant format mismatch";
        return false;
    }
    // Version is optional for early unversioned v1 prototypes; treat missing
    // as v1 and reject future versions.
    double versionNumber = kFormatVersion;
    if (const geojson::Value* v = documentJsonMember(node, "version")) {
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number ||
            v->number < 1.0) {
            if (error) *error = "plant version invalid";
            return false;
        }
        versionNumber = v->number;
    }
    if (versionNumber > static_cast<double>(kFormatVersion)) {
        if (error) *error = "plant version is newer than supported";
        return false;
    }
    version = static_cast<std::uint32_t>(versionNumber);
    if (!documentJsonReadString(node, "id", id) || id.empty()) {
        if (error) *error = "plant id missing";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "plant speciesId missing";
        return false;
    }
    if (const geojson::Value* seedNode = documentJsonMember(node, "seed")) {
        if (seedNode->type == geojson::Value::Type::String) {
            try {
                std::size_t consumed = 0;
                const unsigned long long parsed =
                    std::stoull(seedNode->string, &consumed, 10);
                if (consumed != seedNode->string.size()) {
                    if (error) *error = "plant seed invalid";
                    return false;
                }
                seed = static_cast<std::uint64_t>(parsed);
            } catch (...) {
                if (error) *error = "plant seed invalid";
                return false;
            }
        } else if (documentJsonIsFiniteNumber(*seedNode) &&
                   seedNode->number >= 0.0) {
            seed = static_cast<std::uint64_t>(seedNode->number);
        } else {
            if (error) *error = "plant seed invalid";
            return false;
        }
    } else {
        seed = BotanicalSeed::fromIdentity(speciesId, id);
    }
    if (seed == 0u) seed = BotanicalSeed::fromIdentity(speciesId, id);
    std::string stageText;
    if (documentJsonReadString(node, "growthStage", stageText)) {
        if (!stageFromKey(stageText, growthStage)) {
            if (error) *error = "plant growthStage invalid";
            return false;
        }
    } else if (const geojson::Value* stageNode =
                   documentJsonMember(node, "ageStage")) {
        if (!documentJsonIsFiniteNumber(*stageNode) ||
            std::floor(stageNode->number) != stageNode->number) {
            if (error) *error = "plant ageStage invalid";
            return false;
        }
        const int index = static_cast<int>(stageNode->number);
        if (index < 0 || index >= static_cast<int>(tree::kTreeAgeStageCount)) {
            if (error) *error = "plant ageStage out of range";
            return false;
        }
        growthStage = static_cast<tree::TreeAgeStage>(index);
    } else {
        growthStage = tree::TreeAgeStage::Mature;
    }
    double number = 1.0;
    if (const geojson::Value* variationNode =
            documentJsonMember(node, "variation")) {
        if (variationNode->type != geojson::Value::Type::Object) {
            if (error) *error = "plant variation must be an object";
            return false;
        }
        auto readFloat = [&](const char* key, float& out) -> bool {
            const geojson::Value* value = documentJsonMember(*variationNode, key);
            if (!value) return true;
            if (!documentJsonIsFiniteNumber(*value)) {
                if (error) *error = std::string("plant variation.") + key +
                                    " must be finite";
                return false;
            }
            out = static_cast<float>(value->number);
            return true;
        };
        if (const geojson::Value* seedNode =
                documentJsonMember(*variationNode, "seed")) {
            if (!documentJsonIsFiniteNumber(*seedNode) ||
                std::floor(seedNode->number) != seedNode->number) {
                if (error) *error = "plant variation.seed invalid";
                return false;
            }
            variation.seed = static_cast<int>(seedNode->number);
        }
        if (!readFloat("individualVariation", variation.individualVariation) ||
            !readFloat("crownVariation", variation.crownVariation) ||
            !readFloat("branchVariation", variation.branchVariation) ||
            !readFloat("foliageVariation", variation.foliageVariation) ||
            !readFloat("rootVariation", variation.rootVariation) ||
            !readFloat("barkVariation", variation.barkVariation) ||
            !readFloat("damageVariation", variation.damageVariation) ||
            !readFloat("featureVariation", variation.featureVariation))
            return false;
    } else if (species) {
        variation = species->profile().variation;
        variation.seed = BotanicalSeed::toTreeSeed(seed);
    }
    if (documentJsonReadNumber(node, "variationIntensity", number) &&
        std::isfinite(number)) {
        variationIntensity = static_cast<float>(number);
    } else {
        variationIntensity = 1.0f;
    }
    layers.clear();
    if (const geojson::Value* layerArray = documentJsonMember(node, "layers")) {
        if (layerArray->type != geojson::Value::Type::Array) {
            if (error) *error = "plant layers must be an array";
            return false;
        }
        for (const geojson::Value& layerNode : layerArray->array) {
            BotanicalLayerConfig config;
            if (!config.fromJson(layerNode, error)) return false;
            layers.push_back(std::move(config));
        }
    }
    if (layers.empty()) {
        // Backward compatibility for minimal v1 plant documents / migrated
        // scene entries: fill from the species definition (explicit argument
        // or built-in catalogue) and derive hierarchical layer seeds.
        const BotanicalSpeciesDefinition* source = species;
        if (!source) source = BotanicalSpeciesCatalog::findById(speciesId);
        if (source) {
            layers = source->layers;
        }
    }
    for (BotanicalLayerConfig& config : layers) {
        if (config.seed == 0u)
            config.seed = BotanicalSeed::forLayer(seed, config.type);
    }
    if (species && !validate(*species, error)) return false;
    return true;
}

std::string BotanicalPlant::serialize() const {
    JsonWriter writer;
    documentJsonWrite(writer, toJson());
    return writer.str();
}

bool BotanicalPlant::deserialize(const std::string& json,
                                 const BotanicalSpeciesDefinition* species,
                                 std::string* error) {
    const geojson::Value node = documentJsonParseOrNull(json);
    if (node.type == geojson::Value::Type::Null) {
        if (error) *error = "plant JSON parse error";
        return false;
    }
    return fromJson(node, species, error);
}
