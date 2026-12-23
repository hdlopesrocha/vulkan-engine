#include "src/core/character/CharacterDefinition.hpp"

#include <cmath>
#include <utility>

#include "src/core/character/CharacterRegion.hpp"
#include "src/core/io/DocumentJson.hpp"

CharacterDefinition::CharacterDefinition() {
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        regionTemplates[i] = GeometryTemplateKey{};
        regionVisible[i] = true;
    }
}

CharacterDefinition CharacterDefinition::defaultHuman() {
    CharacterDefinition def;
    def.id = "character.human.base";
    def.name = "Human Walker";
    def.ageProfile = "adult";
    def.heightScale = 1.0f;
    auto key = [](const char* name) {
        GeometryTemplateKey k;
        k.nameSpace = "human.base";
        k.name = name;
        k.schemaVersion = 1;
        k.contentHash = 0;
        return k;
    };
    def.regionTemplates[static_cast<size_t>(CharacterRegion::Head)] = key("head");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::Neck)] = key("neck");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::Thorax)] = key("thorax");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::Abdomen)] = key("abdomen");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::Pelvis)] = key("pelvis");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::LeftUpperArm)] = key("upper-arm");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::RightUpperArm)] = key("upper-arm");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::LeftForearm)] = key("forearm");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::RightForearm)] = key("forearm");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::LeftHand)] = key("hand");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::RightHand)] = key("hand");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::LeftThigh)] = key("thigh");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::RightThigh)] = key("thigh");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::LeftLowerLeg)] = key("lower-leg");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::RightLowerLeg)] = key("lower-leg");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::LeftFoot)] = key("foot");
    def.regionTemplates[static_cast<size_t>(CharacterRegion::RightFoot)] = key("foot");
    // Granular regions share the existing legacy templates so older shared
    // template counts and evaluation stay compatible; detailed anatomy is
    // built by CharacterAnatomyBuilder independently of these fallback keys.
    for (size_t i = kCharacterLegacyRegionCount; i < kCharacterRegionCount; ++i) {
        const auto region = static_cast<CharacterRegion>(i);
        if (characterRegionIsHandDigit(region))
            def.regionTemplates[i] = key("hand");
        else if (characterRegionIsFootToes(region))
            def.regionTemplates[i] = key("foot");
        else
            def.regionTemplates[i] = key("head");
        def.regionVisible[i] = true;
    }
    def.anatomy = CharacterAnatomyProfile::defaultHuman();
    return def;
}

bool CharacterDefinition::validate(std::string* error) const {
    if (id.empty() || name.empty()) {
        if (error) *error = "character id and name must not be empty";
        return false;
    }
    if (!std::isfinite(heightScale) || heightScale < 0.5f || heightScale > 2.5f) {
        if (error) *error = "character heightScale out of range [0.5, 2.5]";
        return false;
    }
    if (!anatomy.validate(error)) return false;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        if (!regionTemplates[i].valid()) {
            if (error) *error = std::string("missing region template for ") +
                                characterRegionId(static_cast<CharacterRegion>(i));
            return false;
        }
    }
    return true;
}

geojson::Value CharacterDefinition::toJson() const {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    auto str = [](const std::string& value) {
        geojson::Value v;
        v.type = geojson::Value::Type::String;
        v.string = value;
        return v;
    };
    auto num = [](double value) {
        geojson::Value v;
        v.type = geojson::Value::Type::Number;
        v.number = value;
        return v;
    };
    auto boolean = [](bool value) {
        geojson::Value v;
        v.type = geojson::Value::Type::Bool;
        v.boolean = value;
        return v;
    };
    documentJsonSetMember(out, "id", str(id));
    documentJsonSetMember(out, "name", str(name));
    documentJsonSetMember(out, "ageProfile", str(ageProfile));
    documentJsonSetMember(out, "heightScale", num(heightScale));
    geojson::Value regions;
    regions.type = geojson::Value::Type::Object;
    for (size_t i = 0; i < kCharacterRegionCount; ++i) {
        const auto region = static_cast<CharacterRegion>(i);
        geojson::Value entry;
        entry.type = geojson::Value::Type::Object;
        const GeometryTemplateKey& k = regionTemplates[i];
        documentJsonSetMember(entry, "nameSpace", str(k.nameSpace));
        documentJsonSetMember(entry, "template", str(k.name));
        documentJsonSetMember(entry, "schemaVersion",
                              num(static_cast<double>(k.schemaVersion)));
        documentJsonSetMember(entry, "contentHash",
                              num(static_cast<double>(k.contentHash)));
        documentJsonSetMember(entry, "visible", boolean(regionVisible[i]));
        documentJsonSetMember(regions, characterRegionId(region),
                              std::move(entry));
    }
    documentJsonSetMember(out, "regions", std::move(regions));
    documentJsonSetMember(out, "anatomy", anatomy.toJson());
    return out;
}

bool CharacterDefinition::fromJson(const geojson::Value& node,
                                   std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "character definition must be a JSON object";
        return false;
    }
    CharacterDefinition loaded = CharacterDefinition::defaultHuman();
    documentJsonReadString(node, "id", loaded.id);
    documentJsonReadString(node, "name", loaded.name);
    documentJsonReadString(node, "ageProfile", loaded.ageProfile);
    double height = 1.0;
    if (documentJsonReadNumber(node, "heightScale", height))
        loaded.heightScale = static_cast<float>(height);
    if (const geojson::Value* regions = documentJsonMember(node, "regions");
        regions && regions->isObject()) {
        for (size_t i = 0; i < kCharacterRegionCount; ++i) {
            const auto region = static_cast<CharacterRegion>(i);
            const geojson::Value* entry =
                documentJsonMember(*regions, characterRegionId(region));
            if (!entry || !entry->isObject()) continue;
            GeometryTemplateKey& key = loaded.regionTemplates[i];
            documentJsonReadString(*entry, "nameSpace", key.nameSpace);
            documentJsonReadString(*entry, "template", key.name);
            double number = 0.0;
            if (documentJsonReadNumber(*entry, "schemaVersion", number) &&
                number >= 1.0)
                key.schemaVersion = static_cast<uint32_t>(number);
            if (documentJsonReadNumber(*entry, "contentHash", number) &&
                number >= 0.0)
                key.contentHash = static_cast<uint64_t>(number);
            bool visible = true;
            if (documentJsonReadBool(*entry, "visible", visible))
                loaded.regionVisible[i] = visible;
            // A content hash of 0 in authored scenes means "latest matching
            // name"; the geometry library resolves it to the registered key.
        }
    }
    if (const geojson::Value* anatomyNode = documentJsonMember(node, "anatomy");
        anatomyNode && anatomyNode->isObject()) {
        std::string anatomyError;
        if (!loaded.anatomy.fromJson(*anatomyNode, &anatomyError)) {
            if (error) *error = "invalid anatomy block: " + anatomyError;
            return false;
        }
    }
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

uint64_t CharacterDefinition::contentHash() const {
    const geojson::Value json = toJson();
    return documentJsonHash(json) ^
           (static_cast<uint64_t>(documentJsonHash(json) >> 32u) * 0x9e3779b97f4a7c15ull);
}
