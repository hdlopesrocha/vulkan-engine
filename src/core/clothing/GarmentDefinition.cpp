#include "src/core/clothing/GarmentDefinition.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value jsonNumber(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value jsonString(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value jsonBool(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value jsonArray() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

geojson::Value jsonObject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value vec3Json(const glm::vec3& v) {
    return documentJsonVec3(v);
}

bool readVec3(const geojson::Value* node, glm::vec3& out) {
    return documentJsonReadVec3(node, out);
}

void setMember(geojson::Value& object, const char* key, geojson::Value value) {
    documentJsonSetMember(object, key, std::move(value));
}

bool readStringArray(const geojson::Value& object, const char* key,
                     std::vector<std::string>& out) {
    const geojson::Value* node = documentJsonMember(object, key);
    if (!node) return true;
    if (!node->isArray()) return false;
    out.clear();
    for (const geojson::Value& item : node->array) {
        if (item.type != geojson::Value::Type::String) return false;
        out.push_back(item.string);
    }
    return true;
}

geojson::Value stringArrayJson(const std::vector<std::string>& values) {
    geojson::Value array = jsonArray();
    for (const std::string& value : values)
        array.array.push_back(jsonString(value));
    return array;
}

bool knownDefinitionKey(const std::string& key) {
    static const std::set<std::string> keys = {"id", "name", "description",
        "designId", "category", "subcategory", "schemaVersion",
        "attachmentRegions", "layer", "fit", "materialSlots", "components",
        "variations", "tags", "compatibility", "supportedBodies"};
    return keys.find(key) != keys.end();
}

bool knownComponentKey(const std::string& key) {
    static const std::set<std::string> keys = {"id", "type", "materialSlot",
        "attachmentRegion", "parentComponent", "mirrored", "enabled",
        "localOffset", "localRotationDeg", "parameters", "boneBindings"};
    return keys.find(key) != keys.end();
}

bool knownMaterialKey(const std::string& key) {
    static const std::set<std::string> keys = {"slot", "profile",
        "materialReference", "baseColor", "pattern", "colorVariation",
        "surfaceDetail", "wearEnabled"};
    return keys.find(key) != keys.end();
}

bool knownBindingKey(const std::string& key) {
    static const std::set<std::string> keys = {"bone", "weight",
        "localTranslation", "localRotation"};
    return keys.find(key) != keys.end();
}

void collectExtras(const geojson::Value& node, bool (*known)(const std::string&),
                   geojson::Value& extras) {
    if (!node.isObject()) return;
    for (const auto& [key, value] : node.object) {
        if (!known(key)) documentJsonSetMember(extras, key, value);
    }
}

void mergeExtras(geojson::Value& object, const geojson::Value& extras) {
    if (!extras.isObject()) return;
    for (const auto& [key, value] : extras.object) {
        if (!documentJsonMember(object, key.c_str()))
            documentJsonSetMember(object, key, value);
    }
}

}  // namespace

const GarmentMaterialSlot* GarmentDefinition::findMaterialSlot(
    const std::string& slot) const {
    for (const GarmentMaterialSlot& entry : materialSlots)
        if (entry.slot == slot) return &entry;
    return nullptr;
}

GarmentMaterialSlot* GarmentDefinition::findMaterialSlot(
    const std::string& slot) {
    for (GarmentMaterialSlot& entry : materialSlots)
        if (entry.slot == slot) return &entry;
    return nullptr;
}

const GarmentComponent* GarmentDefinition::findComponent(
    const std::string& componentId) const {
    for (const GarmentComponent& component : components)
        if (component.id == componentId) return &component;
    return nullptr;
}

GarmentComponent* GarmentDefinition::findComponent(
    const std::string& componentId) {
    for (GarmentComponent& component : components)
        if (component.id == componentId) return &component;
    return nullptr;
}

bool GarmentDefinition::supportsFit(GarmentFitProfile profile) const {
    for (GarmentFitProfile supported : supportedFitProfiles)
        if (supported == profile) return true;
    return false;
}

std::vector<std::string> GarmentDefinition::availableMaterialProfiles() const {
    std::vector<std::string> profiles;
    for (const GarmentMaterialSlot& slot : materialSlots) {
        if (slot.profile.empty()) continue;
        if (std::find(profiles.begin(), profiles.end(), slot.profile) ==
            profiles.end())
            profiles.push_back(slot.profile);
    }
    return profiles;
}

void GarmentDefinition::sanitize() {
    if (id.empty()) id = "garment.unnamed";
    if (name.empty()) name = id;
    if (designId.empty()) designId = id;
    if (description.empty()) description = name;
    if (schemaVersion == 0 || schemaVersion > 16) schemaVersion = kSchemaVersion;
    const int subcat = static_cast<int>(subcategory);
    if (subcat < 0 ||
        subcat >= static_cast<int>(GarmentSubcategory::Count))
        subcategory = GarmentSubcategory::TShirt;
    category = garmentCategoryForSubcategory(subcategory);
    const int layer = static_cast<int>(layerClass);
    if (layer < 0 || layer >= static_cast<int>(GarmentLayerClass::Count))
        layerClass = GarmentLayerClass::InnerUpper;
    layerPriority = std::clamp(layerPriority, 0, 1000);
    if (coverageMask == 0u) coverageMask = kGarmentCoverSlotUpperTorso;
    if (compatibleLayers.empty()) compatibleLayers = {layerClass};
    defaultFit.sanitize();
    if (defaultFitProfile >= GarmentFitProfile::Count)
        defaultFitProfile = GarmentFitProfile::Regular;
    if (supportedFitProfiles.empty())
        supportedFitProfiles = {defaultFitProfile};
    if (!supportsFit(defaultFitProfile)) supportedFitProfiles.push_back(defaultFitProfile);
    for (GarmentMaterialSlot& slot : materialSlots) slot.sanitize();
    for (GarmentComponent& component : components) component.sanitize();
}

bool GarmentDefinition::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("garment id is empty");
    if (name.empty()) return fail("garment name is empty");
    if (schemaVersion == 0 || schemaVersion > 16)
        return fail("garment schemaVersion out of range");
    if (static_cast<uint32_t>(category) >=
        static_cast<uint32_t>(GarmentCategory::Count))
        return fail("invalid garment category");
    if (static_cast<uint32_t>(subcategory) >=
        static_cast<uint32_t>(GarmentSubcategory::Count))
        return fail("invalid garment subcategory");
    if (garmentCategoryForSubcategory(subcategory) != category)
        return fail("category does not match subcategory");
    if (static_cast<uint32_t>(layerClass) >=
        static_cast<uint32_t>(GarmentLayerClass::Count))
        return fail("invalid garment layer class");
    if (layerPriority < 0 || layerPriority > 1000)
        return fail("layerPriority out of range");
    if (coverageMask == 0u || (coverageMask & ~kGarmentCoverSlotAll) != 0u)
        return fail("coverageMask has no or unknown slots");
    if (attachmentRegions.empty())
        return fail("garment has no attachment regions");
    if (static_cast<uint32_t>(defaultFitProfile) >=
        static_cast<uint32_t>(GarmentFitProfile::Count))
        return fail("invalid default fit profile");
    if (supportedFitProfiles.empty())
        return fail("supportedFitProfiles is empty");
    for (GarmentFitProfile profile : supportedFitProfiles) {
        if (static_cast<uint32_t>(profile) >=
            static_cast<uint32_t>(GarmentFitProfile::Count))
            return fail("invalid supported fit profile");
    }
    if (!supportsFit(defaultFitProfile))
        return fail("default fit profile is not in supportedFitProfiles");
    if (!defaultFit.validate(error)) return false;
    if (materialSlots.empty()) return fail("garment has no material slots");
    std::set<std::string> slotNames;
    for (const GarmentMaterialSlot& slot : materialSlots) {
        if (!slot.validate(error)) return false;
        if (!slotNames.insert(slot.slot).second)
            return fail("duplicate material slot: " + slot.slot);
    }
    if (components.empty()) return fail("garment has no components");
    std::set<std::string> componentIds;
    bool hasAdditiveComponent = false;
    for (const GarmentComponent& component : components) {
        if (!component.validate(error)) return false;
        if (!componentIds.insert(component.id).second)
            return fail("duplicate component id: " + component.id);
        if (!slotNames.count(component.materialSlot))
            return fail("component '" + component.id +
                        "' references missing material slot '" +
                        component.materialSlot + "'");
        if (!garmentComponentIsCutOnly(component.type) && component.enabled)
            hasAdditiveComponent = true;
    }
    for (const GarmentComponent& component : components) {
        if (!component.parentComponent.empty() &&
            !componentIds.count(component.parentComponent))
            return fail("component '" + component.id +
                        "' references missing parent component '" +
                        component.parentComponent + "'");
        if (component.parentComponent == component.id)
            return fail("component '" + component.id +
                        "' cannot be its own parent");
    }
    if (!hasAdditiveComponent)
        return fail("garment has no enabled additive geometry component");
    if (!requiresTags.empty() && !conflictsTags.empty())
        return fail("garment compatibility has both requires and conflicts");
    return true;
}

geojson::Value GarmentDefinition::toJson() const {
    geojson::Value out = jsonObject();
    setMember(out, "id", jsonString(id));
    setMember(out, "name", jsonString(name));
    setMember(out, "description", jsonString(description));
    setMember(out, "designId", jsonString(designId));
    setMember(out, "category", jsonString(garmentCategoryKey(category)));
    setMember(out, "subcategory", jsonString(garmentSubcategoryKey(subcategory)));
    setMember(out, "schemaVersion", jsonNumber(schemaVersion));
    setMember(out, "attachmentRegions", stringArrayJson(attachmentRegions));

    geojson::Value layer = jsonObject();
    setMember(layer, "class", jsonString(garmentLayerClassKey(layerClass)));
    setMember(layer, "priority", jsonNumber(layerPriority));
    geojson::Value slots = jsonArray();
    for (uint32_t bit = 1u; bit <= kGarmentCoverSlotHands; bit <<= 1u) {
        if (coverageMask & bit)
            slots.array.push_back(jsonString(garmentCoverageSlotKey(bit)));
    }
    setMember(layer, "coverageSlots", std::move(slots));
    geojson::Value compatible = jsonArray();
    for (GarmentLayerClass entry : compatibleLayers)
        compatible.array.push_back(
            jsonString(garmentLayerClassKey(entry)));
    setMember(layer, "compatibleLayers", std::move(compatible));
    setMember(out, "layer", std::move(layer));

    geojson::Value fit = jsonObject();
    setMember(fit, "defaultProfile",
              jsonString(garmentFitProfileKey(defaultFitProfile)));
    geojson::Value defaults = jsonObject();
    for (int i = 0; i < garmentFitParameterCount(); ++i) {
        const char* key = garmentFitParameterKey(i);
        if (!key[0]) continue;
        setMember(defaults, key,
                  jsonNumber(garmentFitParameterValue(defaultFit, i)));
    }
    setMember(fit, "defaults", std::move(defaults));
    geojson::Value supported = jsonArray();
    for (GarmentFitProfile profile : supportedFitProfiles)
        supported.array.push_back(jsonString(garmentFitProfileKey(profile)));
    setMember(fit, "supportedProfiles", std::move(supported));
    setMember(out, "fit", std::move(fit));

    geojson::Value materials = jsonArray();
    for (const GarmentMaterialSlot& slot : materialSlots) {
        geojson::Value node = jsonObject();
        setMember(node, "slot", jsonString(slot.slot));
        setMember(node, "profile", jsonString(slot.profile));
        setMember(node, "materialReference", jsonString(slot.materialReference));
        setMember(node, "baseColor", vec3Json(slot.baseColor));
        setMember(node, "pattern", jsonString(slot.pattern));
        setMember(node, "colorVariation", jsonNumber(slot.colorVariation));
        setMember(node, "surfaceDetail", jsonNumber(slot.surfaceDetail));
        setMember(node, "wearEnabled", jsonBool(slot.wearEnabled));
        mergeExtras(node, slot.extraFields);
        materials.array.push_back(std::move(node));
    }
    setMember(out, "materialSlots", std::move(materials));

    geojson::Value componentArray = jsonArray();
    for (const GarmentComponent& component : components) {
        geojson::Value node = jsonObject();
        setMember(node, "id", jsonString(component.id));
        setMember(node, "type",
                  jsonString(garmentComponentTypeKey(component.type)));
        setMember(node, "materialSlot", jsonString(component.materialSlot));
        setMember(node, "attachmentRegion",
                  jsonString(component.attachmentRegion));
        setMember(node, "parentComponent",
                  jsonString(component.parentComponent));
        setMember(node, "mirrored", jsonBool(component.mirrored));
        setMember(node, "enabled", jsonBool(component.enabled));
        setMember(node, "localOffset", vec3Json(component.localOffset));
        setMember(node, "localRotationDeg",
                  vec3Json(component.localRotationDeg));
        geojson::Value params = jsonObject();
        for (const auto& [key, value] : component.parameters)
            setMember(params, key.c_str(), jsonNumber(value));
        setMember(node, "parameters", std::move(params));
        geojson::Value bindings = jsonArray();
        for (const GarmentBoneBinding& binding : component.boneBindings) {
            geojson::Value b = jsonObject();
            setMember(b, "bone", jsonString(binding.boneKey));
            setMember(b, "weight", jsonNumber(binding.weight));
            setMember(b, "localTranslation",
                      vec3Json(binding.localTranslation));
            geojson::Value rot = jsonArray();
            rot.array.push_back(jsonNumber(binding.localRotation.x));
            rot.array.push_back(jsonNumber(binding.localRotation.y));
            rot.array.push_back(jsonNumber(binding.localRotation.z));
            rot.array.push_back(jsonNumber(binding.localRotation.w));
            setMember(b, "localRotation", std::move(rot));
            mergeExtras(b, binding.extraFields);
            bindings.array.push_back(std::move(b));
        }
        setMember(node, "boneBindings", std::move(bindings));
        mergeExtras(node, component.extraFields);
        componentArray.array.push_back(std::move(node));
    }
    setMember(out, "components", std::move(componentArray));

    geojson::Value variationsJson = jsonObject();
    for (const auto& [name, values] : variations) {
        setMember(variationsJson, name.c_str(), stringArrayJson(values));
    }
    setMember(out, "variations", std::move(variationsJson));
    setMember(out, "tags", stringArrayJson(tags));
    geojson::Value compatibility = jsonObject();
    setMember(compatibility, "requires", stringArrayJson(requiresTags));
    setMember(compatibility, "conflicts", stringArrayJson(conflictsTags));
    setMember(compatibility, "supportedBodies",
              stringArrayJson(supportedBodies));
    setMember(out, "compatibility", std::move(compatibility));
    setMember(out, "supportedBodies", stringArrayJson(supportedBodies));
    mergeExtras(out, extraFields);
    return out;
}

bool GarmentDefinition::fromJson(const geojson::Value& node,
                                 std::string* error) {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (!node.isObject()) return fail("garment definition must be an object");
    GarmentDefinition loaded;
    documentJsonReadString(node, "id", loaded.id);
    documentJsonReadString(node, "name", loaded.name);
    documentJsonReadString(node, "description", loaded.description);
    documentJsonReadString(node, "designId", loaded.designId);
    std::string categoryKey;
    if (documentJsonReadString(node, "category", categoryKey)) {
        if (!garmentCategoryFromKey(categoryKey.c_str(), loaded.category))
            return fail("unknown garment category: " + categoryKey);
    }
    std::string subcategoryKey;
    if (documentJsonReadString(node, "subcategory", subcategoryKey)) {
        if (!garmentSubcategoryFromKey(subcategoryKey.c_str(),
                                       loaded.subcategory))
            return fail("unknown garment subcategory: " + subcategoryKey);
    }
    double number = 0.0;
    if (documentJsonReadNumber(node, "schemaVersion", number))
        loaded.schemaVersion = static_cast<uint32_t>(std::llround(number));
    if (!readStringArray(node, "attachmentRegions",
                         loaded.attachmentRegions))
        return fail("attachmentRegions must be an array of strings");

    if (const geojson::Value* layer = documentJsonMember(node, "layer")) {
        if (!layer->isObject()) return fail("layer must be an object");
        std::string cls;
        if (documentJsonReadString(*layer, "class", cls)) {
            if (!garmentLayerClassFromKey(cls.c_str(), loaded.layerClass))
                return fail("unknown garment layer class: " + cls);
        }
        if (documentJsonReadNumber(*layer, "priority", number))
            loaded.layerPriority = static_cast<int>(std::llround(number));
        if (const geojson::Value* slots = documentJsonMember(*layer,
                                                             "coverageSlots")) {
            if (!slots->isArray())
                return fail("layer.coverageSlots must be an array");
            loaded.coverageMask = 0u;
            for (const geojson::Value& item : slots->array) {
                if (item.type != geojson::Value::Type::String ||
                    !garmentCoverageSlotFromKey(item.string.c_str(),
                                                loaded.coverageMask))
                    return fail("unknown coverage slot: " + item.string);
            }
        }
        if (const geojson::Value* compat = documentJsonMember(
                *layer, "compatibleLayers")) {
            if (!compat->isArray())
                return fail("layer.compatibleLayers must be an array");
            loaded.compatibleLayers.clear();
            for (const geojson::Value& item : compat->array) {
                GarmentLayerClass entry;
                if (item.type != geojson::Value::Type::String ||
                    !garmentLayerClassFromKey(item.string.c_str(), entry))
                    return fail("unknown compatible layer");
                loaded.compatibleLayers.push_back(entry);
            }
        }
    }
    if (const geojson::Value* fitNode = documentJsonMember(node, "fit")) {
        if (!fitNode->isObject()) return fail("fit must be an object");
        std::string profileKey;
        if (documentJsonReadString(*fitNode, "defaultProfile", profileKey)) {
            if (!garmentFitProfileFromKey(profileKey.c_str(),
                                          loaded.defaultFitProfile))
                return fail("unknown fit profile: " + profileKey);
        }
        if (const geojson::Value* defaults = documentJsonMember(
                *fitNode, "defaults")) {
            if (!defaults->isObject())
                return fail("fit.defaults must be an object");
            loaded.defaultFit = GarmentFitParameters::forProfile(
                loaded.defaultFitProfile);
            for (const auto& [key, value] : defaults->object) {
                const int index = garmentFitParameterIndex(key.c_str());
                if (index < 0) continue;  // forward-compatible extension field
                if (!documentJsonIsFiniteNumber(value))
                    return fail("fit parameter '" + key + "' is not a number");
                setGarmentFitParameter(loaded.defaultFit, index,
                                       static_cast<float>(value.number));
            }
        }
        if (const geojson::Value* supported = documentJsonMember(
                *fitNode, "supportedProfiles")) {
            if (!supported->isArray())
                return fail("fit.supportedProfiles must be an array");
            loaded.supportedFitProfiles.clear();
            for (const geojson::Value& item : supported->array) {
                GarmentFitProfile profile;
                if (item.type != geojson::Value::Type::String ||
                    !garmentFitProfileFromKey(item.string.c_str(), profile))
                    return fail("unknown supported fit profile");
                loaded.supportedFitProfiles.push_back(profile);
            }
        }
    }
    if (const geojson::Value* materials = documentJsonMember(
            node, "materialSlots")) {
        if (!materials->isArray())
            return fail("materialSlots must be an array");
        for (const geojson::Value& item : materials->array) {
            if (!item.isObject()) return fail("material slot must be an object");
            GarmentMaterialSlot slot;
            documentJsonReadString(item, "slot", slot.slot);
            documentJsonReadString(item, "profile", slot.profile);
            documentJsonReadString(item, "materialReference",
                                   slot.materialReference);
            readVec3(documentJsonMember(item, "baseColor"), slot.baseColor);
            documentJsonReadString(item, "pattern", slot.pattern);
            if (documentJsonReadNumber(item, "colorVariation", number))
                slot.colorVariation = static_cast<float>(number);
            if (documentJsonReadNumber(item, "surfaceDetail", number))
                slot.surfaceDetail = static_cast<float>(number);
            documentJsonReadBool(item, "wearEnabled", slot.wearEnabled);
            collectExtras(item, &knownMaterialKey, slot.extraFields);
            loaded.materialSlots.push_back(std::move(slot));
        }
    }
    if (const geojson::Value* components = documentJsonMember(
            node, "components")) {
        if (!components->isArray())
            return fail("components must be an array");
        for (const geojson::Value& item : components->array) {
            if (!item.isObject()) return fail("component must be an object");
            GarmentComponent component;
            documentJsonReadString(item, "id", component.id);
            std::string typeKey;
            if (documentJsonReadString(item, "type", typeKey)) {
                if (!garmentComponentTypeFromKey(typeKey.c_str(),
                                                component.type))
                    return fail("unknown component type: " + typeKey);
            }
            documentJsonReadString(item, "materialSlot",
                                   component.materialSlot);
            documentJsonReadString(item, "attachmentRegion",
                                   component.attachmentRegion);
            documentJsonReadString(item, "parentComponent",
                                   component.parentComponent);
            documentJsonReadBool(item, "mirrored", component.mirrored);
            documentJsonReadBool(item, "enabled", component.enabled);
            readVec3(documentJsonMember(item, "localOffset"),
                     component.localOffset);
            readVec3(documentJsonMember(item, "localRotationDeg"),
                     component.localRotationDeg);
            if (const geojson::Value* params = documentJsonMember(
                    item, "parameters")) {
                if (!params->isObject())
                    return fail("component parameters must be an object");
                for (const auto& [key, value] : params->object) {
                    if (!documentJsonIsFiniteNumber(value))
                        return fail("component parameter '" + key +
                                    "' is not finite");
                    component.parameters[key] = static_cast<float>(
                        value.number);
                }
            }
            if (const geojson::Value* bindings = documentJsonMember(
                    item, "boneBindings")) {
                if (!bindings->isArray())
                    return fail("boneBindings must be an array");
                for (const geojson::Value& b : bindings->array) {
                    if (!b.isObject())
                        return fail("bone binding must be an object");
                    GarmentBoneBinding binding;
                    documentJsonReadString(b, "bone", binding.boneKey);
                    if (documentJsonReadNumber(b, "weight", number))
                        binding.weight = static_cast<float>(number);
                    readVec3(documentJsonMember(b, "localTranslation"),
                             binding.localTranslation);
                    if (const geojson::Value* rot = documentJsonMember(
                            b, "localRotation")) {
                        if (rot->isArray() && rot->array.size() == 4) {
                            bool ok = true;
                            float q[4] = {};
                            for (int i = 0; i < 4; ++i) {
                                if (!documentJsonIsFiniteNumber(rot->array[i])) {
                                    ok = false;
                                    break;
                                }
                                q[i] = static_cast<float>(
                                    rot->array[i].number);
                            }
                            if (ok)
                                binding.localRotation =
                                    glm::quat(q[3], q[0], q[1], q[2]);
                        }
                    }
                    collectExtras(b, &knownBindingKey, binding.extraFields);
                    component.boneBindings.push_back(std::move(binding));
                }
            }
            collectExtras(item, &knownComponentKey, component.extraFields);
            loaded.components.push_back(std::move(component));
        }
    }
    if (const geojson::Value* vars = documentJsonMember(node, "variations")) {
        if (!vars->isObject()) return fail("variations must be an object");
        for (const auto& [key, value] : vars->object) {
            if (!value.isArray()) return fail("variation values must be arrays");
            std::vector<std::string> values;
            for (const geojson::Value& entry : value.array) {
                if (entry.type != geojson::Value::Type::String)
                    return fail("variation values must be strings");
                values.push_back(entry.string);
            }
            loaded.variations[key] = std::move(values);
        }
    }
    if (!readStringArray(node, "tags", loaded.tags))
        return fail("tags must be an array of strings");
    if (const geojson::Value* compat = documentJsonMember(node,
                                                          "compatibility")) {
        if (!compat->isObject())
            return fail("compatibility must be an object");
        if (!readStringArray(*compat, "requires", loaded.requiresTags) ||
            !readStringArray(*compat, "conflicts", loaded.conflictsTags) ||
            !readStringArray(*compat, "supportedBodies",
                             loaded.supportedBodies))
            return fail("compatibility contains invalid arrays");
    }
    readStringArray(node, "supportedBodies", loaded.supportedBodies);
    collectExtras(node, &knownDefinitionKey, loaded.extraFields);
    if (loaded.designId.empty()) loaded.designId = loaded.id;
    loaded.sanitize();
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

uint64_t GarmentDefinition::contentHash() const {
    return documentJsonHash(toJson());
}
