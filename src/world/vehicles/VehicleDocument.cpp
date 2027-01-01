#include "src/world/vehicles/VehicleDocument.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

void writeVec3(JsonWriter& writer, const glm::vec3& v) {
    writer.beginArray();
    writer.number(static_cast<double>(v.x));
    writer.number(static_cast<double>(v.y));
    writer.number(static_cast<double>(v.z));
    writer.endArray();
}

bool readFiniteNumber(const geojson::Value& object, const char* key, float& out) {
    const geojson::Value* node = documentJsonMember(object, key);
    if (!node) return false;
    if (!documentJsonIsFiniteNumber(*node)) return false;
    out = static_cast<float>(node->number);
    return true;
}

bool finiteVec3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool cycleCheck(const std::vector<VehicleComponent>& components,
                const std::map<std::string, size_t>& indexById,
                const std::string& id, std::string& error) {
    std::set<std::string> seen;
    std::string current = id;
    while (!current.empty()) {
        if (!seen.insert(current).second) {
            error = "component parent cycle involving '" + id + "'";
            return false;
        }
        auto it = indexById.find(current);
        if (it == indexById.end()) break;
        current = components[it->second].parent;
    }
    return true;
}

uint64_t fnv1a(const std::string& text) {
    uint64_t hash = 1469598103934665603ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    return hash;
}

} // namespace

VehicleDocument::VehicleDocument() {
    configuration.type = geojson::Value::Type::Object;
}

const VehicleMaterial* VehicleDocument::findMaterial(
    const std::string& materialName) const {
    for (const VehicleMaterial& material : materials)
        if (material.name == materialName) return &material;
    return nullptr;
}

VehicleMaterial* VehicleDocument::findMaterial(const std::string& materialName) {
    for (VehicleMaterial& material : materials)
        if (material.name == materialName) return &material;
    return nullptr;
}

const VehicleComponent* VehicleDocument::findComponent(
    const std::string& componentId) const {
    for (const VehicleComponent& component : components)
        if (component.id == componentId) return &component;
    return nullptr;
}

VehicleComponent* VehicleDocument::findComponent(const std::string& componentId) {
    for (VehicleComponent& component : components)
        if (component.id == componentId) return &component;
    return nullptr;
}

bool VehicleDocument::validate(std::string* error,
                               std::vector<std::string>* warnings) const {
    (void)warnings;
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("vehicle id is missing");
    if (name.empty()) return fail("vehicle name is missing");
    if (category.empty()) return fail("vehicle category is missing");
    if (formatVersion > kFormatVersion)
        return fail("vehicle version newer than supported");
    if (!finiteVec3(boundsMin) || !std::isfinite(boundsLength) ||
        boundsLength <= 0.0f)
        return fail("vehicle bounds are invalid");
    if (materials.empty()) return fail("vehicle has no materials");
    std::set<std::string> materialNames;
    for (const VehicleMaterial& material : materials) {
        if (material.name.empty()) return fail("material name is empty");
        if (!materialNames.insert(material.name).second)
            return fail("duplicate material '" + material.name + "'");
        if (!finiteVec3(material.hsv) || !std::isfinite(material.painterScale) ||
            material.painterScale <= 0.0f)
            return fail("material '" + material.name + "' has invalid values");
        if (!finiteVec3(material.albedo) || material.albedo.x < 0.0f ||
            material.albedo.x > 1.0f || material.albedo.y < 0.0f ||
            material.albedo.y > 1.0f || material.albedo.z < 0.0f ||
            material.albedo.z > 1.0f)
            return fail("material '" + material.name + "' albedo out of range");
        auto inRange = [](float v, float lo, float hi) {
            return std::isfinite(v) && v >= lo && v <= hi;
        };
        if (!inRange(material.roughness, 0.0f, 1.0f) ||
            !inRange(material.metallic, 0.0f, 1.0f) ||
            !inRange(material.clearcoat, 0.0f, 1.0f) ||
            !inRange(material.clearcoatRoughness, 0.0f, 1.0f) ||
            !inRange(material.ior, 1.0f, 2.5f) ||
            !inRange(material.transmission, 0.0f, 1.0f) ||
            !inRange(material.thickness, 0.0f, 0.2f) ||
            !inRange(material.microVariation, 0.0f, 1.0f) ||
            !finiteVec3(material.emission) || material.emission.x < 0.0f ||
            material.emission.y < 0.0f || material.emission.z < 0.0f ||
            !std::isfinite(material.emissionIntensity) ||
            material.emissionIntensity < 0.0f)
            return fail("material '" + material.name +
                        "' PBR parameters out of range");
    }
    if (materials.empty() || findMaterial(paintMaterial) == nullptr)
        return fail("paint material '" + paintMaterial + "' is not defined");
    if (components.empty()) return fail("vehicle has no components");
    std::map<std::string, size_t> indexById;
    for (size_t i = 0; i < components.size(); ++i) {
        const VehicleComponent& component = components[i];
        if (component.id.empty())
            return fail("component at index " + std::to_string(i) +
                        " has an empty id");
        if (!indexById.emplace(component.id, i).second)
            return fail("duplicate component id '" + component.id + "'");
        if (component.name.empty())
            return fail("component '" + component.id + "' has no name");
        if (!finiteVec3(component.position) ||
            !finiteVec3(component.rotationDeg) ||
            !finiteVec3(component.scale))
            return fail("component '" + component.id + "' transform is invalid");
        if (component.scale.x <= 0.0f || component.scale.y <= 0.0f ||
            component.scale.z <= 0.0f)
            return fail("component '" + component.id + "' scale must be positive");
        if (!std::isfinite(component.tile) || component.tile < 0.005f ||
            component.tile > 2.0f)
            return fail("component '" + component.id + "' tile is out of range");
        if (!component.isGroup()) {
            if (component.material.empty())
                return fail("component '" + component.id + "' has no material");
            if (findMaterial(component.material) == nullptr)
                return fail("component '" + component.id +
                            "' references missing material '" +
                            component.material + "'");
            std::string geometryError;
            if (!component.geometry.validate(&geometryError))
                return fail("component '" + component.id + "': " + geometryError);
        }
        if (!finiteVec3(component.pivot) || !finiteVec3(component.pivotAxis))
            return fail("component '" + component.id + "' pivot is invalid");
        for (const auto& [anchorName, anchor] : component.anchors) {
            if (anchorName.empty() || !finiteVec3(anchor))
                return fail("component '" + component.id +
                            "' has an invalid anchor");
        }
    }
    for (const VehicleComponent& component : components) {
        if (component.parent.empty()) continue;
        if (component.parent == component.id)
            return fail("component '" + component.id + "' is its own parent");
        if (indexById.find(component.parent) == indexById.end())
            return fail("component '" + component.id +
                        "' references missing parent '" + component.parent + "'");
        std::string cycleError;
        if (!cycleCheck(components, indexById, component.id, cycleError))
            return fail(cycleError);
    }
    if (!configuration.isObject())
        return fail("vehicle configuration must be an object");
    return true;
}

bool VehicleDocument::parseComponentJson(const geojson::Value& node,
                                         VehicleComponent& out,
                                         std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "component entry must be an object";
        return false;
    }
    out = VehicleComponent{};
    std::string text;
    if (documentJsonReadString(node, "id", text)) out.id = text;
    if (documentJsonReadString(node, "name", text)) out.name = text;
    else out.name = out.id;
    if (documentJsonReadString(node, "category", text))
        out.category = vehicleComponentCategoryFromName(text);
    if (documentJsonReadString(node, "parent", text))
        out.parent = text;
    if (const geojson::Value* v = documentJsonMember(node, "position")) {
        if (!documentJsonReadVec3(v, out.position)) {
            if (error) *error = "component position must be a vec3";
            return false;
        }
    }
    if (const geojson::Value* v =
            documentJsonMember(node, "rotationDeg")) {
        if (!documentJsonReadVec3(v, out.rotationDeg)) {
            if (error) *error = "component rotationDeg must be a vec3";
            return false;
        }
    }
    if (const geojson::Value* v = documentJsonMember(node, "scale")) {
        if (documentJsonIsFiniteNumber(*v)) {
            out.scale = glm::vec3(
                static_cast<float>(v->number));
        } else if (!documentJsonReadVec3(v, out.scale)) {
            if (error) *error = "component scale must be a vec3 or number";
            return false;
        }
    }
    documentJsonReadBool(node, "visible", out.visible);
    documentJsonReadBool(node, "enabled", out.enabled);
    float tile = out.tile;
    if (readFiniteNumber(node, "tile", tile)) out.tile = tile;
    if (documentJsonReadString(node, "material", text))
        out.material = text;
    if (const geojson::Value* geometry =
            documentJsonMember(node, "geometry")) {
        if (geometry->type != geojson::Value::Type::Null) {
            std::string geometryError;
            if (!VehicleGeometry::parse(*geometry, out.geometry,
                                        &geometryError)) {
                if (error) *error = "component '" + out.id +
                                   "': " + geometryError;
                return false;
            }
        }
    }
    if (const geojson::Value* pivot = documentJsonMember(node, "pivot")) {
        if (!documentJsonReadVec3(pivot, out.pivot)) {
            if (error) *error = "component pivot must be a vec3";
            return false;
        }
        out.hasPivot = true;
    }
    if (const geojson::Value* axis =
            documentJsonMember(node, "pivotAxis")) {
        if (!documentJsonReadVec3(axis, out.pivotAxis)) {
            if (error) *error = "component pivotAxis must be a vec3";
            return false;
        }
    }
    if (const geojson::Value* anchors = documentJsonMember(node, "anchors");
        anchors && anchors->isObject()) {
        for (const auto& [anchorName, anchorNode] : anchors->object) {
            glm::vec3 anchor;
            if (!documentJsonReadVec3(&anchorNode, anchor)) {
                if (error) *error = "component anchor must be a vec3";
                return false;
            }
            out.anchors[anchorName] = anchor;
        }
    }
    if (const geojson::Value* tags = documentJsonMember(node, "tags");
        tags && tags->isArray()) {
        for (const geojson::Value& tag : tags->array)
            if (tag.type == geojson::Value::Type::String)
                out.tags.push_back(tag.string);
    }
    if (documentJsonReadString(node, "slot", text)) out.slot = text;
    if (documentJsonReadString(node, "part", text)) out.part = text;
    return true;
}

void VehicleDocument::writeComponentJson(JsonWriter& w,
                                         const VehicleComponent& component) {
    w.beginObject();
    w.key("id");
    w.string(component.id);
    w.key("name");
    w.string(component.name);
    w.key("category");
    w.string(vehicleComponentCategoryName(component.category));
    if (!component.parent.empty()) {
        w.key("parent");
        w.string(component.parent);
    }
    w.key("position");
    writeVec3(w, component.position);
    w.key("rotationDeg");
    writeVec3(w, component.rotationDeg);
    w.key("scale");
    writeVec3(w, component.scale);
    w.key("visible");
    w.boolean(component.visible);
    w.key("enabled");
    w.boolean(component.enabled);
    w.key("tile");
    w.number(static_cast<double>(component.tile));
    if (!component.material.empty()) {
        w.key("material");
        w.string(component.material);
    }
    if (!component.geometry.isGroup()) {
        w.key("geometry");
        documentJsonWrite(w, component.geometry.source);
    }
    if (component.hasPivot) {
        w.key("pivot");
        writeVec3(w, component.pivot);
        w.key("pivotAxis");
        writeVec3(w, component.pivotAxis);
    }
    if (!component.anchors.empty()) {
        w.key("anchors");
        w.beginObject();
        for (const auto& [anchorName, anchor] : component.anchors) {
            w.key(anchorName);
            writeVec3(w, anchor);
        }
        w.endObject();
    }
    if (!component.tags.empty()) {
        w.key("tags");
        w.beginArray();
        for (const std::string& tag : component.tags) w.string(tag);
        w.endArray();
    }
    if (!component.slot.empty()) {
        w.key("slot");
        w.string(component.slot);
    }
    if (!component.part.empty()) {
        w.key("part");
        w.string(component.part);
    }
    w.endObject();
}

std::string VehicleDocument::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format");
    w.string(kFormatIdentifier);
    w.key("version");
    w.integer(formatVersion);
    w.key("metadata");
    w.beginObject();
    w.key("name");
    w.string(name);
    w.key("description");
    w.string(description);
    w.key("engineVersion");
    w.string(engineVersion);
    w.key("createdUtc");
    w.string(createdUtc);
    w.endObject();
    w.key("id");
    w.string(id);
    w.key("category");
    w.string(category);
    w.key("variant");
    w.string(variant);
    if (!baseTemplate.empty()) {
        w.key("baseTemplate");
        w.string(baseTemplate);
    }
    w.key("bounds");
    w.beginObject();
    w.key("min");
    writeVec3(w, boundsMin);
    w.key("length");
    w.number(static_cast<double>(boundsLength));
    w.endObject();
    w.key("paintMaterial");
    w.string(paintMaterial);
    w.key("configuration");
    documentJsonWrite(w, configuration);
    w.key("materials");
    w.beginObject();
    for (const VehicleMaterial& material : materials) {
        w.key(material.name);
        material.writeJson(w);
    }
    w.endObject();
    w.key("components");
    w.beginArray();
    for (const VehicleComponent& component : components)
        writeComponentJson(w, component);
    w.endArray();
    w.endObject();
    return w.str();
}

bool VehicleDocument::deserialize(const std::string& json, std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "vehicle root must be a JSON object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized vehicle format identifier";
        return false;
    }
    double version = 1.0;
    if (documentJsonReadNumber(root, "version", version)) {
        if (!std::isfinite(version) || version < 1.0) {
            if (error) *error = "vehicle version is invalid";
            return false;
        }
        if (static_cast<int>(std::lround(version)) > kFormatVersion) {
            if (error) *error = "vehicle version newer than supported";
            return false;
        }
    }
    VehicleDocument loaded;
    if (const geojson::Value* metadata = documentJsonMember(root, "metadata");
        metadata && metadata->isObject()) {
        documentJsonReadString(*metadata, "name", loaded.name);
        documentJsonReadString(*metadata, "description", loaded.description);
        documentJsonReadString(*metadata, "engineVersion", loaded.engineVersion);
        documentJsonReadString(*metadata, "createdUtc", loaded.createdUtc);
    }
    documentJsonReadString(root, "id", loaded.id);
    documentJsonReadString(root, "category", loaded.category);
    documentJsonReadString(root, "variant", loaded.variant);
    documentJsonReadString(root, "baseTemplate", loaded.baseTemplate);
    documentJsonReadString(root, "paintMaterial", loaded.paintMaterial);
    if (const geojson::Value* bounds = documentJsonMember(root, "bounds");
        bounds && bounds->isObject()) {
        if (const geojson::Value* minNode = documentJsonMember(*bounds, "min")) {
            if (!documentJsonReadVec3(minNode, loaded.boundsMin)) {
                if (error) *error = "vehicle bounds.min must be a vec3";
                return false;
            }
        }
        if (const geojson::Value* lengthNode =
                documentJsonMember(*bounds, "length")) {
            if (!documentJsonIsFiniteNumber(*lengthNode) ||
                lengthNode->number <= 0.0) {
                if (error) *error = "vehicle bounds.length must be positive";
                return false;
            }
            loaded.boundsLength = static_cast<float>(lengthNode->number);
        }
    }
    if (const geojson::Value* config = documentJsonMember(root, "configuration")) {
        if (!config->isObject()) {
            if (error) *error = "vehicle configuration must be an object";
            return false;
        }
        loaded.configuration = *config;
    }
    if (const geojson::Value* materialsNode = documentJsonMember(root, "materials");
        materialsNode && materialsNode->isObject()) {
        for (const auto& [materialName, node] : materialsNode->object) {
            VehicleMaterial material;
            std::string materialError;
            if (!VehicleMaterial::readJson(materialName, node, material, &materialError)) {
                if (error) *error = materialError;
                return false;
            }
            loaded.materials.push_back(std::move(material));
        }
    }
    const geojson::Value* componentsNode = documentJsonMember(root, "components");
    if (componentsNode && componentsNode->isArray()) {
        for (size_t i = 0; i < componentsNode->array.size(); ++i) {
            const geojson::Value& node = componentsNode->array[i];
            if (!node.isObject()) {
                if (error) *error = "component entry must be an object";
                return false;
            }
            VehicleComponent component;
            std::string componentError;
            if (!parseComponentJson(node, component, &componentError)) {
                if (error) *error = componentError;
                return false;
            }
            loaded.components.push_back(std::move(component));
        }
    }
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool VehicleDocument::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open vehicle document: " + path;
        return false;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    if (!deserialize(buffer.str(), error)) return false;
    sourcePath = path;
    return true;
}

bool VehicleDocument::saveToFile(const std::string& path,
                                 std::string* error) const {
    std::string validationError;
    if (!validate(&validationError)) {
        if (error) *error = validationError;
        return false;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path target(path);
    if (!target.parent_path().empty())
        fs::create_directories(target.parent_path(), ec);
    if (ec) {
        if (error) *error = "cannot create directory: " + ec.message();
        return false;
    }
    const std::string temp = path + ".tmp";
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "cannot write vehicle document: " + path;
            return false;
        }
        out << serialize() << '\n';
        if (!out.good()) {
            if (error) *error = "failed writing vehicle document: " + path;
            return false;
        }
    }
    fs::rename(temp, target, ec);
    if (ec) {
        fs::remove(target, ec);
        ec.clear();
        fs::rename(temp, target, ec);
    }
    if (ec) {
        if (error) *error = "failed replacing vehicle document: " + ec.message();
        return false;
    }
    return true;
}

uint64_t VehicleDocument::contentHash() const {
    return fnv1a(serialize());
}

VehicleDocument VehicleDocument::cloneAsUserCopy(
    const std::string& newId, const std::string& newName) const {
    VehicleDocument copy = *this;
    copy.id = newId;
    copy.name = newName;
    copy.builtIn = false;
    copy.sourcePath.clear();
    copy.baseTemplate = baseTemplate.empty() ? id : baseTemplate;
    return copy;
}
