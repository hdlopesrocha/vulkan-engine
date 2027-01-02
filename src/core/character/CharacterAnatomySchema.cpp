#include "src/core/character/CharacterAnatomySchema.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/core/character/CharacterVariationMetadata.hpp"
#include "src/core/character/HairBiologyProfile.hpp"
#include "src/core/character/SkinPigmentation.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value numberValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value objectValue() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value boolValue(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

const geojson::Value* nodeMember(const geojson::Value& object,
                                 const char* key) {
    return documentJsonMember(object, key);
}

bool validateRegionsShape(const geojson::Value& node, bool legacyArrayAllowed,
                          std::string* error) {
    const geojson::Value* skin = nodeMember(node, "skin");
    if (!skin) return true;
    if (!skin->isObject())
        return fail(error, "anatomy profile skin must be a JSON object");
    const geojson::Value* regions = nodeMember(*skin, "regions");
    if (!regions) return true;
    if (regions->isObject()) return true;
    if (legacyArrayAllowed && regions->isArray()) return true;
    if (regions->isArray()) {
        return fail(error,
                    "anatomy profile schemaVersion 2+ skin.regions must be a "
                    "JSON object keyed by stable region id (positional arrays "
                    "are legacy schemaVersion 1 only)");
    }
    return fail(error, "anatomy profile skin.regions has an invalid JSON type");
}

bool validateGenerationShape(const geojson::Value& node, std::string* error) {
    if (const geojson::Value* generation = nodeMember(node, "generation")) {
        if (!generation->isObject())
            return fail(error,
                        "anatomy profile generation must be a JSON object");
    }
    return true;
}

bool validatePigmentationShape(const geojson::Value& node,
                               std::string* error) {
    const geojson::Value* skin = nodeMember(node, "skin");
    if (!skin || !skin->isObject()) return true;
    if (const geojson::Value* pig = nodeMember(*skin, "pigmentation")) {
        if (!pig->isObject())
            return fail(error,
                        "anatomy profile skin.pigmentation must be a JSON "
                        "object");
    }
    return true;
}

bool validateHairShape(const geojson::Value& node, std::string* error) {
    if (const geojson::Value* hair = nodeMember(node, "hair")) {
        if (!hair->isObject())
            return fail(error,
                        "anatomy profile hair must be a JSON object");
    }
    return true;
}

geojson::Value legacyPigmentationBlock() {
    SkinPigmentation defaults;
    geojson::Value pig = objectValue();
    documentJsonSetMember(pig, "useChromophoreModel", boolValue(false));
    documentJsonSetMember(pig, "eumelanin",
                          numberValue(defaults.eumelanin));
    documentJsonSetMember(pig, "pheomelanin",
                          numberValue(defaults.pheomelanin));
    documentJsonSetMember(pig, "oxyHaemoglobin",
                          numberValue(defaults.oxyHaemoglobin));
    documentJsonSetMember(pig, "deoxyHaemoglobin",
                          numberValue(defaults.deoxyHaemoglobin));
    documentJsonSetMember(pig, "carotenoid",
                          numberValue(defaults.carotenoid));
    return pig;
}

}  // namespace

bool CharacterAnatomySchema::isSupportedVersion(uint32_t version) {
    return version >= kMinSupportedVersion && version <= kCurrentVersion;
}

bool CharacterAnatomySchema::parseVersion(const geojson::Value& node,
                                          uint32_t& outVersion,
                                          std::string* error) {
    if (!node.isObject())
        return fail(error, "anatomy profile must be a JSON object");
    const geojson::Value* versionNode = nodeMember(node, "schemaVersion");
    if (!versionNode) {
        outVersion = 1u;
        return true;
    }
    if (versionNode->type != geojson::Value::Type::Number ||
        !std::isfinite(versionNode->number) ||
        std::floor(versionNode->number) != versionNode->number ||
        versionNode->number < 1.0 ||
        versionNode->number >
            static_cast<double>(std::numeric_limits<uint32_t>::max())) {
        return fail(error,
                    "anatomy profile schemaVersion must be a positive integer");
    }
    const uint32_t version =
        static_cast<uint32_t>(versionNode->number);
    if (version > kCurrentVersion) {
        return fail(error, "anatomy profile schemaVersion " +
                               std::to_string(version) +
                               " is newer than supported (max " +
                               std::to_string(kCurrentVersion) + ")");
    }
    if (version < kMinSupportedVersion) {
        return fail(error, "anatomy profile schemaVersion " +
                               std::to_string(version) +
                               " is older than supported (min " +
                               std::to_string(kMinSupportedVersion) + ")");
    }
    outVersion = version;
    return true;
}

bool CharacterAnatomySchema::migrateV1ToV2(const geojson::Value& source,
                                           geojson::Value& out,
                                           std::string* error) {
    if (!source.isObject())
        return fail(error, "anatomy profile must be a JSON object");
    if (!validateRegionsShape(source, true, error)) return false;
    geojson::Value migrated = source;
    documentJsonSetMember(migrated, "schemaVersion",
                          numberValue(static_cast<double>(2u)));
    if (const geojson::Value* skin = nodeMember(source, "skin");
        skin && skin->isObject()) {
        if (const geojson::Value* regions = nodeMember(*skin, "regions");
            regions && regions->isArray()) {
            geojson::Value keyed = objectValue();
            const size_t count =
                std::min(regions->array.size(), kCharacterRegionCount);
            for (size_t i = 0; i < count; ++i) {
                const geojson::Value& entry = regions->array[i];
                // Malformed positional entries are skipped; every other entry
                // and missing tail entries retain their defaults in the
                // current-schema parser.
                if (!entry.isObject()) continue;
                const CharacterRegion region = static_cast<CharacterRegion>(i);
                documentJsonSetMember(keyed, characterRegionId(region),
                                      entry);
            }
            geojson::Value* migratedSkin =
                documentJsonMutableMember(migrated, "skin");
            if (migratedSkin && migratedSkin->isObject()) {
                documentJsonSetMember(*migratedSkin, "regions",
                                      std::move(keyed));
            }
        }
    }
    out = std::move(migrated);
    return true;
}

bool CharacterAnatomySchema::migrateV2ToV3(const geojson::Value& source,
                                           geojson::Value& out,
                                           std::string* error) {
    if (!source.isObject())
        return fail(error, "anatomy profile must be a JSON object");
    uint32_t version = 0u;
    if (!parseVersion(source, version, error)) return false;
    if (version != 2u)
        return fail(error, "anatomy profile schemaVersion " +
                               std::to_string(version) +
                               " cannot use the v2 -> v3 migration step");
    if (!validateRegionsShape(source, false, error)) return false;
    geojson::Value migrated = source;
    documentJsonSetMember(
        migrated, "generation",
        CharacterVariationMetadata{}.toJson());
    documentJsonSetMember(migrated, "schemaVersion",
                          numberValue(static_cast<double>(3u)));
    out = std::move(migrated);
    return true;
}

bool CharacterAnatomySchema::migrateV3ToV4(const geojson::Value& source,
                                           geojson::Value& out,
                                           std::string* error) {
    if (!source.isObject())
        return fail(error, "anatomy profile must be a JSON object");
    uint32_t version = 0u;
    if (!parseVersion(source, version, error)) return false;
    if (version != 3u)
        return fail(error, "anatomy profile schemaVersion " +
                               std::to_string(version) +
                               " cannot use the v3 -> v4 migration step");
    if (!validateRegionsShape(source, false, error)) return false;
    if (!validateGenerationShape(source, error)) return false;
    geojson::Value migrated = source;
    geojson::Value* skin = documentJsonMutableMember(migrated, "skin");
    if (!skin) {
        documentJsonSetMember(migrated, "skin", objectValue());
        skin = documentJsonMutableMember(migrated, "skin");
    }
    if (!skin)
        return fail(error, "anatomy profile skin could not be migrated");
    documentJsonSetMember(*skin, "pigmentation", legacyPigmentationBlock());
    documentJsonSetMember(migrated, "schemaVersion",
                          numberValue(static_cast<double>(4u)));
    out = std::move(migrated);
    return true;
}

bool CharacterAnatomySchema::migrateV4ToV5(const geojson::Value& source,
                                           geojson::Value& out,
                                           std::string* error) {
    if (!source.isObject())
        return fail(error, "anatomy profile must be a JSON object");
    uint32_t version = 0u;
    if (!parseVersion(source, version, error)) return false;
    if (version != 4u)
        return fail(error, "anatomy profile schemaVersion " +
                               std::to_string(version) +
                               " cannot use the v4 -> v5 migration step");
    if (!validateRegionsShape(source, false, error)) return false;
    if (!validateGenerationShape(source, error)) return false;
    if (!validatePigmentationShape(source, error)) return false;
    geojson::Value migrated = source;
    documentJsonSetMember(migrated, "hair", HairBiologyProfile{}.toJson());
    documentJsonSetMember(migrated, "schemaVersion",
                          numberValue(static_cast<double>(5u)));
    out = std::move(migrated);
    return true;
}

bool CharacterAnatomySchema::migrateToCurrent(const geojson::Value& source,
                                              geojson::Value& out,
                                              std::string* error) {
    if (!source.isObject())
        return fail(error, "anatomy profile must be a JSON object");
    uint32_t version = 0u;
    if (!parseVersion(source, version, error)) return false;
    if (version == 1u) {
        geojson::Value v2;
        if (!migrateV1ToV2(source, v2, error)) return false;
        geojson::Value v3;
        if (!migrateV2ToV3(v2, v3, error)) return false;
        geojson::Value v4;
        if (!migrateV3ToV4(v3, v4, error)) return false;
        return migrateV4ToV5(v4, out, error);
    }
    if (version == 2u) {
        geojson::Value v3;
        if (!migrateV2ToV3(source, v3, error)) return false;
        geojson::Value v4;
        if (!migrateV3ToV4(v3, v4, error)) return false;
        return migrateV4ToV5(v4, out, error);
    }
    if (version == 3u) {
        geojson::Value v4;
        if (!migrateV3ToV4(source, v4, error)) return false;
        return migrateV4ToV5(v4, out, error);
    }
    if (version == 4u) return migrateV4ToV5(source, out, error);
    if (version == 5u) {
        if (!validateRegionsShape(source, false, error)) return false;
        if (!validateGenerationShape(source, error)) return false;
        if (!validatePigmentationShape(source, error)) return false;
        if (!validateHairShape(source, error)) return false;
        out = source;
        return true;
    }
    return fail(error, "no migration path from anatomy profile schemaVersion " +
                           std::to_string(version) + " to " +
                           std::to_string(kCurrentVersion));
}

std::vector<CharacterRegion> CharacterAnatomySchema::canonicalRegionOrder() {
    std::vector<CharacterRegion> regions;
    regions.reserve(kCharacterRegionCount);
    for (size_t i = 0; i < kCharacterRegionCount; ++i)
        regions.push_back(static_cast<CharacterRegion>(i));
    std::sort(regions.begin(), regions.end(),
              [](CharacterRegion a, CharacterRegion b) {
                  return std::string(characterRegionId(a)) <
                         std::string(characterRegionId(b));
              });
    return regions;
}
