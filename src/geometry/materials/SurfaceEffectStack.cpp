#include "src/geometry/materials/SurfaceEffectStack.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

#include "src/core/io/JsonWriter.hpp"

namespace {

void mixHash(uint64_t& h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
}

} // namespace

SurfaceEffectLayer& SurfaceEffectStack::addLayer(SurfaceEffectType type,
                                                  const std::string& name) {
    SurfaceEffectLayer layer;
    layer.id = nextId++;
    layer.type = type;
    layer.name = name.empty()
        ? std::string(surfaceEffectTypeName(type)) + " " + std::to_string(layer.id)
        : name;
    layer.setTypeDefaults();
    if (!name.empty()) layer.name = name;
    layers.push_back(layer);
    previewOnlyLayer = -1;
    return layers.back();
}

bool SurfaceEffectStack::removeLayer(size_t index) {
    if (index >= layers.size()) return false;
    layers.erase(layers.begin() + static_cast<std::ptrdiff_t>(index));
    if (previewOnlyLayer == static_cast<int>(index)) previewOnlyLayer = -1;
    else if (previewOnlyLayer > static_cast<int>(index)) --previewOnlyLayer;
    return true;
}

bool SurfaceEffectStack::duplicateLayer(size_t index) {
    if (index >= layers.size()) return false;
    SurfaceEffectLayer copy = layers[index];
    copy.id = nextId++;
    copy.name += " Copy";
    if (copy.name.size() > 96) copy.name.resize(96);
    layers.insert(layers.begin() + static_cast<std::ptrdiff_t>(index) + 1, copy);
    previewOnlyLayer = -1;
    return true;
}

bool SurfaceEffectStack::moveLayer(size_t from, size_t to) {
    if (from >= layers.size() || to >= layers.size()) return false;
    if (from == to) return true;
    SurfaceEffectLayer layer = layers[from];
    layers.erase(layers.begin() + static_cast<std::ptrdiff_t>(from));
    layers.insert(layers.begin() + static_cast<std::ptrdiff_t>(to), layer);
    previewOnlyLayer = -1;
    return true;
}

bool SurfaceEffectStack::moveLayerUp(size_t index) {
    if (index == 0 || index >= layers.size()) return false;
    return moveLayer(index, index - 1);
}

bool SurfaceEffectStack::moveLayerDown(size_t index) {
    if (index + 1 >= layers.size()) return false;
    return moveLayer(index, index + 1);
}

bool SurfaceEffectStack::reorder(const std::vector<size_t>& newOrder) {
    if (newOrder.size() != layers.size()) return false;
    std::vector<bool> seen(layers.size(), false);
    std::vector<SurfaceEffectLayer> out;
    out.reserve(layers.size());
    for (size_t index : newOrder) {
        if (index >= layers.size() || seen[index]) return false;
        seen[index] = true;
        out.push_back(layers[index]);
    }
    layers = std::move(out);
    previewOnlyLayer = -1;
    return true;
}

bool SurfaceEffectStack::setEnabled(uint32_t layerId, bool enabled) {
    SurfaceEffectLayer* layer = findLayer(layerId);
    if (!layer) return false;
    layer->enabled = enabled;
    return true;
}

void SurfaceEffectStack::setAllEnabled(bool enabled) {
    for (auto& layer : layers) layer.enabled = enabled;
}

void SurfaceEffectStack::clear() {
    layers.clear();
    nextId = 1;
    clearPreview();
}

void SurfaceEffectStack::reset() {
    clear();
}

SurfaceEffectLayer* SurfaceEffectStack::findLayer(uint32_t id) {
    for (auto& layer : layers) if (layer.id == id) return &layer;
    return nullptr;
}

const SurfaceEffectLayer* SurfaceEffectStack::findLayer(uint32_t id) const {
    for (const auto& layer : layers) if (layer.id == id) return &layer;
    return nullptr;
}

size_t SurfaceEffectStack::indexOfLayer(uint32_t id) const {
    for (size_t i = 0; i < layers.size(); ++i)
        if (layers[i].id == id) return i;
    return layers.size();
}

void SurfaceEffectStack::clearPreview() {
    previewBypass = false;
    previewDisableGeometry = false;
    previewOnlyLayer = -1;
    previewMaskOnly = false;
}

bool SurfaceEffectStack::hasGeometry() const {
    for (const auto& layer : layers)
        if (layer.enabled && layer.isGeometric()) return true;
    return false;
}

bool SurfaceEffectStack::hasGraphLayer() const {
    for (const auto& layer : layers) {
        if (!layer.enabled) continue;
        if (layer.type == SurfaceEffectType::Graph && layer.graphIndex >= 0) return true;
        if (layer.maskType == SurfaceEffectMaskType::Graph && layer.maskGraphIndex >= 0)
            return true;
    }
    return false;
}

bool SurfaceEffectStack::hasProceduralMaterialSource(
        const std::vector<bool>& proceduralMaterialMask) const {
    for (const auto& layer : layers) {
        if (!layer.enabled) continue;
        auto isProc = [&](int material) {
            return material >= 0 &&
                   material < static_cast<int>(proceduralMaterialMask.size()) &&
                   proceduralMaterialMask[static_cast<size_t>(material)];
        };
        if (isProc(layer.materialIndex)) return true;
        for (int i = 0; i < 8; ++i)
            if (isProc(layer.channels.at(i).materialIndex)) return true;
    }
    return false;
}

uint32_t SurfaceEffectStack::enabledLayerCount() const {
    uint32_t count = 0;
    for (const auto& layer : layers) if (layer.enabled) ++count;
    return count;
}

uint32_t SurfaceEffectStack::enabledGeometryLayerCount() const {
    uint32_t count = 0;
    for (const auto& layer : layers)
        if (layer.enabled && layer.isGeometric() && layer.intensity > 0.0f) ++count;
    return count;
}

float SurfaceEffectStack::maxGeometryBound() const {
    float bound = 0.0f;
    for (const auto& layer : layers) {
        if (!layer.enabled || !layer.isGeometric() || layer.intensity <= 0.0f) continue;
        bound += std::max(layer.maxBound, std::fabs(layer.depth) * std::min(layer.intensity, 2.0f));
    }
    return bound;
}

float SurfaceEffectStack::minGeometryWavelength() const {
    float wavelength = 1.0e30f;
    for (const auto& layer : layers) {
        if (!layer.enabled || !layer.isGeometric() || layer.intensity <= 0.0f) continue;
        wavelength = std::min(wavelength, layer.wavelength);
    }
    return wavelength < 1.0e29f ? wavelength : 0.0f;
}

float SurfaceEffectStack::maxGeometryLipschitz() const {
    float lip = 0.0f;
    for (const auto& layer : layers) {
        if (!layer.enabled || !layer.isGeometric() || layer.intensity <= 0.0f) continue;
        const float amp = std::max(std::fabs(layer.depth),
                                   layer.maxBound * 0.5f) * layer.intensity;
        // Conservative derivative allowance for the procedural mask/pattern:
        // amplitude * (mask/pattern frequency) plus the declared Lipschitz.
        const float scaleMin = std::max(
            std::min({layer.spatialScale.x, layer.spatialScale.y, layer.spatialScale.z}),
            0.001f);
        const float derived = 1.0f + 8.0f * amp * layer.frequency / scaleMin;
        lip += std::max(layer.lipschitz, derived);
    }
    return lip;
}

bool SurfaceEffectStack::effectiveGeometryActive() const {
    if (previewBypass || previewDisableGeometry || previewMaskOnly) return false;
    if (previewOnlyLayer >= 0) {
        if (previewOnlyLayer >= static_cast<int>(layers.size())) return false;
        const auto& layer = layers[static_cast<size_t>(previewOnlyLayer)];
        return layer.isGeometric() && layer.intensity > 0.0f &&
               (layer.maxBound > 0.0f || std::fabs(layer.depth) > 0.0f);
    }
    return enabledGeometryLayerCount() > 0;
}

float SurfaceEffectStack::effectiveGeometryBound() const {
    if (!effectiveGeometryActive()) return 0.0f;
    if (previewOnlyLayer >= 0) {
        const auto& layer = layers[static_cast<size_t>(previewOnlyLayer)];
        return std::max(layer.maxBound,
                        std::fabs(layer.depth) * std::min(layer.intensity, 2.0f));
    }
    return maxGeometryBound();
}

bool SurfaceEffectStack::validate(size_t materialCount,
                                  size_t definitionGraphCount,
                                  size_t entryGraphCount,
                                  std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    std::vector<uint32_t> ids;
    ids.reserve(layers.size());
    for (size_t i = 0; i < layers.size(); ++i) {
        const auto& layer = layers[i];
        std::string layerError;
        if (!layer.validate(&layerError))
            return fail("layer " + std::to_string(i) + " '" + layer.name +
                        "': " + layerError);
        if (layer.id != 0 && std::find(ids.begin(), ids.end(), layer.id) != ids.end())
            return fail("duplicate layer id " + std::to_string(layer.id));
        if (layer.id != 0) ids.push_back(layer.id);
        auto checkMaterial = [&](int material, const char* what) {
            if (material < 0) return true;
            if (materialCount > 0 && static_cast<size_t>(material) >= materialCount)
                return fail("layer '" + layer.name + "' " + what +
                            " materialIndex out of range");
            return true;
        };
        if (!checkMaterial(layer.materialIndex, "source")) return false;
        for (int c = 0; c < 8; ++c)
            if (!checkMaterial(layer.channels.at(c).materialIndex, "channel")) return false;
        if (layer.type == SurfaceEffectType::Graph) {
            if (layer.graphEntryTable) {
                if (layer.graphIndex < 0 ||
                    static_cast<size_t>(layer.graphIndex) >= entryGraphCount)
                    return fail("layer '" + layer.name + "' entry graphIndex out of range");
            } else if (layer.graphIndex < 0 ||
                       static_cast<size_t>(layer.graphIndex) >= definitionGraphCount) {
                return fail("layer '" + layer.name + "' definition graphIndex out of range");
            }
        }
        if (layer.maskType == SurfaceEffectMaskType::Graph) {
            if (layer.maskGraphIndex < 0 ||
                static_cast<size_t>(layer.maskGraphIndex) >=
                    (layer.graphEntryTable ? entryGraphCount : definitionGraphCount))
                return fail("layer '" + layer.name + "' mask graphIndex out of range");
        }
        if (layer.materialIndex >= 0 && layer.materialIndex == 0 &&
            layer.requiresMaterial()) {
            // Self reference is checked by the store across material indices;
            // a material layer with index 0 in stack 0 will be rejected there.
        }
    }
    if (error) error->clear();
    return true;
}

uint64_t SurfaceEffectStack::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    mixHash(h, layers.size());
    for (const auto& layer : layers) mixHash(h, layer.contentHash());
    return h;
}

void SurfaceEffectStack::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("schemaVersion"); w.integer(1);
    w.key("nextId"); w.integer(static_cast<long long>(nextId));
    w.key("layers");
    w.beginArray();
    for (const auto& layer : layers) layer.writeJson(w);
    w.endArray();
    w.endObject();
}

bool SurfaceEffectStack::readJson(const geojson::Value& node, SurfaceEffectStack& out,
                                  std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "surface effect stack must be an object";
        return false;
    }
    int version = 1;
    if (const auto* v = node.find("schemaVersion"); v &&
        v->type == geojson::Value::Type::Number && std::isfinite(v->number)) {
        version = static_cast<int>(std::lround(v->number));
    }
    if (version < 1 || version > 1) {
        if (error) *error = "unsupported surface effect stack schemaVersion";
        return false;
    }
    SurfaceEffectStack stack;
    if (const auto* arr = node.find("layers"); arr && arr->isArray()) {
        for (const auto& ln : arr->array) {
            SurfaceEffectLayer layer;
            if (!SurfaceEffectLayer::readJson(ln, layer, error)) return false;
            stack.layers.push_back(std::move(layer));
        }
    }
    uint32_t maxId = 0;
    for (size_t i = 0; i < stack.layers.size(); ++i) {
        auto& layer = stack.layers[i];
        if (layer.id == 0) layer.id = static_cast<uint32_t>(i + 1);
        maxId = std::max(maxId, layer.id);
    }
    if (const auto* v = node.find("nextId"); v &&
        v->type == geojson::Value::Type::Number && std::isfinite(v->number)) {
        stack.nextId = static_cast<uint32_t>(std::max<long long>(
            1, std::llround(v->number)));
    }
    stack.nextId = std::max(stack.nextId, maxId + 1u);
    stack.clearPreview();
    std::string validationError;
    // Structural validation only here; material/graph range validation happens
    // when a store or the GPU packer checks references against the live scene.
    if (!stack.validate(0, 4096, 4096, &validationError)) {
        if (error) *error = validationError;
        return false;
    }
    out = std::move(stack);
    if (error) error->clear();
    return true;
}
