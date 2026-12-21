#include "src/geometry/materials/SurfaceEffectStore.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>

#include "src/core/io/JsonWriter.hpp"

namespace {

void mixHash(uint64_t& h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
}

void collectMaterialRefs(const SurfaceEffectLayer& layer,
                         std::vector<int>& refs) {
    auto add = [&](int material) {
        if (material >= 0) refs.push_back(material);
    };
    add(layer.materialIndex);
    for (int c = 0; c < 8; ++c) add(layer.channels.at(c).materialIndex);
}

} // namespace

void SurfaceEffectStore::resize(size_t materialCount) {
    if (stacks.size() != materialCount) stacks.resize(materialCount);
}

SurfaceEffectStack& SurfaceEffectStore::stack(size_t index) {
    if (index >= stacks.size()) stacks.resize(index + 1);
    return stacks[index];
}

const SurfaceEffectStack& SurfaceEffectStore::stack(size_t index) const {
    static const SurfaceEffectStack empty;
    return index < stacks.size() ? stacks[index] : empty;
}

bool SurfaceEffectStore::hasEffects(size_t index) const {
    return index < stacks.size() && !stacks[index].layers.empty();
}

bool SurfaceEffectStore::hasAnyEffects() const {
    for (const auto& s : stacks) if (!s.layers.empty()) return true;
    return false;
}

bool SurfaceEffectStore::hasGeometry() const {
    for (const auto& s : stacks) if (s.effectiveGeometryActive()) return true;
    return false;
}

float SurfaceEffectStore::maxGeometryBound() const {
    float bound = 0.0f;
    for (const auto& s : stacks)
        bound = std::max(bound, s.effectiveGeometryBound());
    return bound;
}

bool SurfaceEffectStore::hasGraphLayer() const {
    for (const auto& s : stacks)
        if (!s.previewBypass && s.hasGraphLayer()) return true;
    return false;
}

bool SurfaceEffectStore::hasProceduralMaterialSource(
        const std::vector<bool>& proceduralMask) const {
    for (const auto& s : stacks)
        if (!s.previewBypass && s.hasProceduralMaterialSource(proceduralMask))
            return true;
    return false;
}

void SurfaceEffectStore::clear() {
    stacks.clear();
    ++revision;
}

uint64_t SurfaceEffectStore::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    mixHash(h, stacks.size());
    for (const auto& s : stacks) mixHash(h, s.contentHash());
    return h;
}

bool SurfaceEffectStore::validate(size_t materialCount,
                                  size_t definitionGraphCount,
                                  size_t entryGraphCount,
                                  std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    const size_t count = materialCount > 0 ? materialCount : stacks.size();
    for (size_t i = 0; i < stacks.size() && i < count; ++i) {
        std::string stackError;
        if (!stacks[i].validate(count, definitionGraphCount, entryGraphCount,
                                &stackError))
            return fail("material " + std::to_string(i) + ": " + stackError);
    }
    // Material-reference graph: an effect may sample another material's base
    // record, but must never recursively activate that material's own stack.
    // Reject self references and cycles (including via per-channel overrides).
    std::vector<std::vector<int>> edges(count);
    for (size_t i = 0; i < stacks.size() && i < count; ++i) {
        std::vector<int> refs;
        for (const auto& layer : stacks[i].layers)
            collectMaterialRefs(layer, refs);
        for (int ref : refs) {
            if (ref < 0 || static_cast<size_t>(ref) >= count) continue;
            if (static_cast<size_t>(ref) == i)
                return fail("material " + std::to_string(i) +
                            " surface effect references its own material");
            edges[i].push_back(ref);
        }
        std::sort(edges[i].begin(), edges[i].end());
        edges[i].erase(std::unique(edges[i].begin(), edges[i].end()), edges[i].end());
    }
    std::vector<uint8_t> state(count, 0u); // 0 unvisited, 1 visiting, 2 done
    std::function<bool(size_t)> visit = [&](size_t node) -> bool {
        state[node] = 1u;
        for (int next : edges[node]) {
            const size_t n = static_cast<size_t>(next);
            if (state[n] == 1u) return false;
            if (state[n] == 0u && !visit(n)) return false;
        }
        state[node] = 2u;
        return true;
    };
    for (size_t i = 0; i < count; ++i) {
        if (state[i] == 0u && !visit(i))
            return fail("surface effect material reference cycle detected");
    }
    if (error) error->clear();
    return true;
}

void SurfaceEffectStore::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("format"); w.string("vulkan-engine-surface-effect-store");
    w.key("schemaVersion"); w.integer(1);
    w.key("stacks");
    w.beginArray();
    for (const auto& s : stacks) s.writeJson(w);
    w.endArray();
    w.endObject();
}

std::string SurfaceEffectStore::toJsonString() const {
    JsonWriter w;
    writeJson(w);
    return w.str();
}

bool SurfaceEffectStore::readJson(const geojson::Value& node,
                                  SurfaceEffectStore& out,
                                  std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "surface effect store must be an object";
        return false;
    }
    int version = 0;
    if (const auto* v = node.find("schemaVersion"); v &&
        v->type == geojson::Value::Type::Number && std::isfinite(v->number))
        version = static_cast<int>(std::lround(v->number));
    if (version != 1) {
        if (error) *error = "unsupported surface effect store schemaVersion";
        return false;
    }
    if (const auto* fmt = node.find("format"); fmt &&
        fmt->type == geojson::Value::Type::String &&
        fmt->string != "vulkan-engine-surface-effect-store") {
        if (error) *error = "not a surface effect store document";
        return false;
    }
    SurfaceEffectStore store;
    if (const auto* arr = node.find("stacks"); arr && arr->isArray()) {
        store.stacks.resize(arr->array.size());
        for (size_t i = 0; i < arr->array.size(); ++i) {
            if (!SurfaceEffectStack::readJson(arr->array[i], store.stacks[i], error))
                return false;
        }
    }
    out = std::move(store);
    ++out.revision;
    if (error) error->clear();
    return true;
}

bool SurfaceEffectStore::saveToFile(const std::string& path,
                                    std::string* error) const {
    try {
        std::filesystem::path outPath(path);
        if (outPath.has_parent_path())
            std::filesystem::create_directories(outPath.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file) {
            if (error) *error = "failed to open surface effect store for writing";
            return false;
        }
        JsonWriter w;
        writeJson(w);
        file << w.str() << "\n";
        if (!file.good()) {
            if (error) *error = "failed to write surface effect store";
            return false;
        }
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
    if (error) error->clear();
    return true;
}

bool SurfaceEffectStore::loadFromFile(const std::string& path, size_t materialCount,
                                      std::string* error) {
    geojson::Value doc;
    std::string parseError;
    if (!geojson::parseFile(path, doc, parseError)) {
        if (error) *error = parseError.empty() ? "failed to read surface effect store"
                                               : parseError;
        return false;
    }
    SurfaceEffectStore loaded;
    if (!readJson(doc, loaded, error)) return false;
    if (materialCount > 0) loaded.stacks.resize(materialCount);
    *this = std::move(loaded);
    return true;
}

bool SurfaceEffectStore::loadFromJsonString(const std::string& json,
                                            size_t materialCount,
                                            std::string* error) {
    geojson::Value doc;
    std::string parseError;
    if (!geojson::parse(json, doc, parseError)) {
        if (error) *error = parseError.empty() ? "failed to parse surface effect store"
                                               : parseError;
        return false;
    }
    SurfaceEffectStore loaded;
    if (!readJson(doc, loaded, error)) return false;
    if (materialCount > 0) loaded.stacks.resize(materialCount);
    *this = std::move(loaded);
    return true;
}
