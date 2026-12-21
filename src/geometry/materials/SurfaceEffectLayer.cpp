#include "src/geometry/materials/SurfaceEffectLayer.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>

#include "src/core/io/JsonWriter.hpp"

namespace {

float finiteOr(float v, float fallback) {
    return std::isfinite(v) ? v : fallback;
}

glm::vec3 finiteVec3(const glm::vec3& v, const glm::vec3& fallback) {
    return glm::vec3(finiteOr(v.x, fallback.x), finiteOr(v.y, fallback.y),
                     finiteOr(v.z, fallback.z));
}

float readFloat(const geojson::Value& node, const char* key, float fallback) {
    const auto* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<float>(v->number);
}

int readInt(const geojson::Value& node, const char* key, int fallback) {
    const auto* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<int>(std::lround(v->number));
}

uint32_t readUInt(const geojson::Value& node, const char* key, uint32_t fallback) {
    const auto* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Number || !std::isfinite(v->number))
        return fallback;
    return static_cast<uint32_t>(std::llround(
        std::clamp(v->number, 0.0, 4294967295.0)));
}

bool readBool(const geojson::Value& node, const char* key, bool fallback) {
    const auto* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::Bool) return fallback;
    return v->boolean;
}

std::string readString(const geojson::Value& node, const char* key,
                       const std::string& fallback) {
    const auto* v = node.find(key);
    if (!v || v->type != geojson::Value::Type::String) return fallback;
    return v->string;
}

glm::vec3 readVec3(const geojson::Value& node, const char* key,
                   const glm::vec3& fallback) {
    const auto* v = node.find(key);
    if (!v || !v->isArray() || v->array.size() < 3) return fallback;
    glm::vec3 out = fallback;
    for (int i = 0; i < 3; ++i) {
        const auto& c = v->array[static_cast<size_t>(i)];
        if (c.type != geojson::Value::Type::Number || !std::isfinite(c.number))
            return fallback;
        out[i] = static_cast<float>(c.number);
    }
    return out;
}

void writeVec3(JsonWriter& w, const glm::vec3& v) {
    w.beginArray(); w.number(v.x); w.number(v.y); w.number(v.z); w.endArray();
}

void mixHash(uint64_t& h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ull + (h << 6u) + (h >> 2u);
    h *= 1099511628211ull;
}

void mixHashF(uint64_t& h, float v) {
    const uint32_t bits = std::isfinite(v)
        ? static_cast<uint32_t>(std::llround(static_cast<double>(v) * 100000.0))
        : 0xffffffffu;
    mixHash(h, static_cast<uint64_t>(bits));
}

void mixHashVec3(uint64_t& h, const glm::vec3& v) {
    mixHashF(h, v.x); mixHashF(h, v.y); mixHashF(h, v.z);
}

void mixHashString(uint64_t& h, std::string_view text) {
    for (unsigned char c : text) mixHash(h, static_cast<uint64_t>(c));
    mixHash(h, 0xffull);
}

void writeChannel(JsonWriter& w, const SurfaceEffectChannelSettings& c) {
    w.beginObject();
    w.key("enabled"); w.boolean(c.enabled);
    w.key("intensity"); w.number(c.intensity);
    w.key("blendMode"); w.string(surfaceEffectBlendModeName(c.blendMode));
    w.key("coverage"); w.number(c.coverage);
    w.key("scale"); w.number(c.scale);
    w.key("materialIndex"); w.integer(c.materialIndex);
    w.endObject();
}

void readChannel(const geojson::Value* node, SurfaceEffectChannelSettings& c) {
    if (!node || !node->isObject()) return;
    c.enabled = readBool(*node, "enabled", c.enabled);
    c.intensity = readFloat(*node, "intensity", c.intensity);
    if (const auto* s = node->find("blendMode"); s && s->type == geojson::Value::Type::String)
        c.blendMode = surfaceEffectBlendModeFromName(s->string.c_str());
    c.coverage = readFloat(*node, "coverage", c.coverage);
    c.scale = readFloat(*node, "scale", c.scale);
    c.materialIndex = readInt(*node, "materialIndex", c.materialIndex);
}

} // namespace

const char* surfaceEffectTypeName(SurfaceEffectType type) {
    switch (type) {
        case SurfaceEffectType::None: return "none";
        case SurfaceEffectType::Scratches: return "scratches";
        case SurfaceEffectType::Erosion: return "erosion";
        case SurfaceEffectType::Polish: return "polish";
        case SurfaceEffectType::Cracks: return "cracks";
        case SurfaceEffectType::Rust: return "rust";
        case SurfaceEffectType::Corrosion: return "corrosion";
        case SurfaceEffectType::Dirt: return "dirt";
        case SurfaceEffectType::Pores: return "pores";
        case SurfaceEffectType::Moss: return "moss";
        case SurfaceEffectType::Lichen: return "lichen";
        case SurfaceEffectType::WetFilm: return "wetfilm";
        case SurfaceEffectType::Weathering: return "weathering";
        case SurfaceEffectType::Chips: return "chips";
        case SurfaceEffectType::Grain: return "grain";
        case SurfaceEffectType::PaintWear: return "paintwear";
        case SurfaceEffectType::Mineral: return "mineral";
        case SurfaceEffectType::Graph: return "graph";
        case SurfaceEffectType::MaterialLayer: return "materiallayer";
        case SurfaceEffectType::SmoothSdf: return "smoothsdf";
        default: return "none";
    }
}

SurfaceEffectType surfaceEffectTypeFromName(const char* name) {
    if (!name) return SurfaceEffectType::None;
    for (uint32_t i = 0; i < kSurfaceEffectTypeCount; ++i) {
        const auto type = static_cast<SurfaceEffectType>(i);
        if (std::string_view(surfaceEffectTypeName(type)) == name) return type;
    }
    return SurfaceEffectType::None;
}

bool surfaceEffectTypeSupportsGeometry(SurfaceEffectType type) {
    switch (type) {
        case SurfaceEffectType::Scratches:
        case SurfaceEffectType::Erosion:
        case SurfaceEffectType::Cracks:
        case SurfaceEffectType::Pores:
        case SurfaceEffectType::Chips:
        case SurfaceEffectType::Weathering:
        case SurfaceEffectType::SmoothSdf:
        case SurfaceEffectType::Graph:
            return true;
        default:
            return false;
    }
}

const char* surfaceEffectModeName(SurfaceEffectMode mode) {
    return mode == SurfaceEffectMode::Geometric ? "geometric" : "visual";
}

SurfaceEffectMode surfaceEffectModeFromName(const char* name) {
    return (name && std::string_view(name) == "geometric")
        ? SurfaceEffectMode::Geometric : SurfaceEffectMode::Visual;
}

const char* surfaceEffectSpaceName(SurfaceEffectSpace space) {
    switch (space) {
        case SurfaceEffectSpace::World: return "world";
        case SurfaceEffectSpace::Surface: return "surface";
        case SurfaceEffectSpace::Object: return "object";
        case SurfaceEffectSpace::Triplanar: return "triplanar";
        default: return "surface";
    }
}

SurfaceEffectSpace surfaceEffectSpaceFromName(const char* name) {
    if (!name) return SurfaceEffectSpace::Surface;
    if (std::string_view(name) == "world") return SurfaceEffectSpace::World;
    if (std::string_view(name) == "surface") return SurfaceEffectSpace::Surface;
    if (std::string_view(name) == "object" || std::string_view(name) == "local")
        return SurfaceEffectSpace::Object;
    if (std::string_view(name) == "triplanar" || std::string_view(name) == "normal")
        return SurfaceEffectSpace::Triplanar;
    return SurfaceEffectSpace::Surface;
}

const char* surfaceEffectMaskTypeName(SurfaceEffectMaskType type) {
    switch (type) {
        case SurfaceEffectMaskType::None: return "none";
        case SurfaceEffectMaskType::Sphere: return "sphere";
        case SurfaceEffectMaskType::Capsule: return "capsule";
        case SurfaceEffectMaskType::RoundedBox: return "roundedbox";
        case SurfaceEffectMaskType::Box: return "box";
        case SurfaceEffectMaskType::Cylinder: return "cylinder";
        case SurfaceEffectMaskType::Cone: return "cone";
        case SurfaceEffectMaskType::Torus: return "torus";
        case SurfaceEffectMaskType::Segment: return "segment";
        case SurfaceEffectMaskType::RepeatedPrimitive: return "repeatedprimitive";
        case SurfaceEffectMaskType::Voronoi: return "voronoi";
        case SurfaceEffectMaskType::Worley: return "worley";
        case SurfaceEffectMaskType::Perlin: return "perlin";
        case SurfaceEffectMaskType::Fbm: return "fbm";
        case SurfaceEffectMaskType::Ridged: return "ridged";
        case SurfaceEffectMaskType::Directional: return "directional";
        case SurfaceEffectMaskType::Anisotropic: return "anisotropic";
        case SurfaceEffectMaskType::Fracture: return "fracture";
        case SurfaceEffectMaskType::Graph: return "graph";
        default: return "none";
    }
}

SurfaceEffectMaskType surfaceEffectMaskTypeFromName(const char* name) {
    if (!name) return SurfaceEffectMaskType::None;
    for (uint32_t i = 0; i < kSurfaceEffectMaskTypeCount; ++i) {
        const auto type = static_cast<SurfaceEffectMaskType>(i);
        if (std::string_view(surfaceEffectMaskTypeName(type)) == name) return type;
    }
    return SurfaceEffectMaskType::None;
}

bool surfaceEffectMaskIsPrimitive(SurfaceEffectMaskType type) {
    return type >= SurfaceEffectMaskType::Sphere &&
           type <= SurfaceEffectMaskType::RepeatedPrimitive;
}

const char* surfaceEffectBlendModeName(SurfaceEffectBlendMode mode) {
    switch (mode) {
        case SurfaceEffectBlendMode::Normal: return "normal";
        case SurfaceEffectBlendMode::Multiply: return "multiply";
        case SurfaceEffectBlendMode::Add: return "add";
        case SurfaceEffectBlendMode::Overlay: return "overlay";
        case SurfaceEffectBlendMode::Screen: return "screen";
        case SurfaceEffectBlendMode::Replace: return "replace";
        case SurfaceEffectBlendMode::MaskedMaterial: return "maskedmaterial";
        default: return "normal";
    }
}

SurfaceEffectBlendMode surfaceEffectBlendModeFromName(const char* name) {
    if (!name) return SurfaceEffectBlendMode::Normal;
    for (uint32_t i = 0; i < kSurfaceEffectBlendModeCount; ++i) {
        const auto mode = static_cast<SurfaceEffectBlendMode>(i);
        if (std::string_view(surfaceEffectBlendModeName(mode)) == name) return mode;
    }
    return SurfaceEffectBlendMode::Normal;
}

const char* surfaceEffectGeometryOperationName(SurfaceEffectGeometryOperation op) {
    switch (op) {
        case SurfaceEffectGeometryOperation::Displace: return "displace";
        case SurfaceEffectGeometryOperation::SmoothCarve: return "smoothcarve";
        case SurfaceEffectGeometryOperation::SmoothProtrude: return "smoothprotrude";
        case SurfaceEffectGeometryOperation::SmoothUnion: return "smoothunion";
        case SurfaceEffectGeometryOperation::SmoothIntersection: return "smoothintersection";
        case SurfaceEffectGeometryOperation::SmoothSubtraction: return "smoothsubtraction";
        default: return "displace";
    }
}

SurfaceEffectGeometryOperation surfaceEffectGeometryOperationFromName(const char* name) {
    if (!name) return SurfaceEffectGeometryOperation::Displace;
    for (uint32_t i = 0; i < kSurfaceEffectGeometryOperationCount; ++i) {
        const auto op = static_cast<SurfaceEffectGeometryOperation>(i);
        if (std::string_view(surfaceEffectGeometryOperationName(op)) == name) return op;
    }
    return SurfaceEffectGeometryOperation::Displace;
}

SurfaceEffectChannelSettings& SurfaceEffectChannels::at(int index) {
    switch (index) {
        case 0: return albedo;
        case 1: return normal;
        case 2: return roughness;
        case 3: return metallic;
        case 4: return ao;
        case 5: return height;
        case 6: return emissive;
        default: return wetness;
    }
}

const SurfaceEffectChannelSettings& SurfaceEffectChannels::at(int index) const {
    return const_cast<SurfaceEffectChannels*>(this)->at(index);
}

void SurfaceEffectChannels::setAllEnabled(bool enabled) {
    for (int i = 0; i < 8; ++i) at(i).enabled = enabled;
}

const char* surfaceEffectChannelName(int channel) {
    static const char* names[8] = {
        "albedo", "normal", "roughness", "metallic",
        "ao", "height", "emissive", "wetness"};
    return (channel >= 0 && channel < 8) ? names[channel] : "albedo";
}

bool SurfaceEffectLayer::usesPrimitiveMaskSdf() const {
    return surfaceEffectMaskIsPrimitive(maskType);
}

bool SurfaceEffectLayer::requiresGraph() const {
    return type == SurfaceEffectType::Graph ||
           maskType == SurfaceEffectMaskType::Graph;
}

bool SurfaceEffectLayer::requiresMaterial() const {
    return type == SurfaceEffectType::MaterialLayer;
}

void SurfaceEffectLayer::setTypeDefaults() {
    const std::string n = name.empty() || name == "Effect"
        ? std::string(surfaceEffectTypeName(type)) : name;
    name = n;
    mode = SurfaceEffectMode::Visual;
    channels.setAllEnabled(false);
    blendMode = SurfaceEffectBlendMode::Normal;
    blendAmount = 1.0f;
    maskType = SurfaceEffectMaskType::None;
    maskRepeat = 1.0f;
    maskDensity = 1.0f;
    maskThreshold = 0.5f;
    maskEdge = 0.1f;
    maskVariation = 0.3f;
    maskWarp = 0.0f;
    maskGraphIndex = -1;
    graphIndex = (type == SurfaceEffectType::Graph) ? 0 : -1;
    graphEntryTable = false;
    materialIndex = -1;
    space = SurfaceEffectSpace::Surface;
    switch (type) {
        case SurfaceEffectType::Scratches:
            intensity = 0.85f; spatialScale = glm::vec3(0.18f); frequency = 1.0f;
            threshold = 0.35f; edgeWidth = 0.08f; seed = 101u;
            orientation = glm::vec3(0.0f, 1.0f, 0.0f);
            direction = glm::vec3(0.35f, 0.25f, 1.0f);
            channels.albedo = {true, 0.35f, SurfaceEffectBlendMode::Multiply, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.75f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.35f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.55f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.003f; depth = 0.006f; maxBound = 0.01f;
            wavelength = 0.05f; lipschitz = 2.5f;
            tint = glm::vec3(0.72f, 0.74f, 0.78f);
            geometryOperation = SurfaceEffectGeometryOperation::Displace;
            break;
        case SurfaceEffectType::Erosion:
            intensity = 0.8f; spatialScale = glm::vec3(0.45f); frequency = 1.0f;
            threshold = 0.42f; edgeWidth = 0.12f; seed = 211u;
            channels.albedo = {true, 0.45f, SurfaceEffectBlendMode::Multiply, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.45f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.35f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 1.0f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.006f; depth = 0.014f; maxBound = 0.022f;
            wavelength = 0.12f; lipschitz = 3.0f;
            tint = glm::vec3(0.52f, 0.49f, 0.44f);
            break;
        case SurfaceEffectType::Polish:
            intensity = 0.85f; spatialScale = glm::vec3(0.6f); frequency = 1.0f;
            threshold = 0.45f; edgeWidth = 0.18f; seed = 307u;
            channels.normal = {true, 0.6f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.25f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.wetness = {true, 0.15f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.002f;
            tint = glm::vec3(0.85f, 0.86f, 0.90f);
            break;
        case SurfaceEffectType::Cracks:
            intensity = 0.9f; spatialScale = glm::vec3(0.35f); frequency = 1.0f;
            threshold = 0.25f; edgeWidth = 0.06f; seed = 401u;
            channels.albedo = {true, 0.85f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.5f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 1.0f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.008f; depth = 0.025f; maxBound = 0.035f;
            wavelength = 0.09f; lipschitz = 3.0f;
            tint = glm::vec3(0.08f, 0.07f, 0.06f);
            break;
        case SurfaceEffectType::Rust:
        case SurfaceEffectType::Corrosion:
            intensity = 0.85f; spatialScale = glm::vec3(0.28f); frequency = 1.0f;
            threshold = 0.52f; edgeWidth = 0.14f; seed = (type == SurfaceEffectType::Rust) ? 503u : 541u;
            channels.albedo = {true, 0.9f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.45f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.75f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.85f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.4f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.004f;
            tint = (type == SurfaceEffectType::Rust)
                ? glm::vec3(0.46f, 0.20f, 0.07f)
                : glm::vec3(0.22f, 0.33f, 0.24f);
            break;
        case SurfaceEffectType::Dirt:
            intensity = 0.8f; spatialScale = glm::vec3(0.55f); frequency = 1.0f;
            threshold = 0.38f; edgeWidth = 0.16f; seed = 607u;
            channels.albedo = {true, 0.75f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.65f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.5f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            tint = glm::vec3(0.17f, 0.13f, 0.09f);
            break;
        case SurfaceEffectType::Pores:
            intensity = 0.7f; spatialScale = glm::vec3(0.10f); frequency = 1.0f;
            threshold = 0.38f; edgeWidth = 0.08f; seed = 701u;
            channels.albedo = {true, 0.5f, SurfaceEffectBlendMode::Multiply, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.6f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.4f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.65f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.9f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.003f; depth = 0.01f; maxBound = 0.015f;
            wavelength = 0.03f; lipschitz = 3.0f;
            break;
        case SurfaceEffectType::Moss:
        case SurfaceEffectType::Lichen:
            intensity = 0.8f; spatialScale = glm::vec3(0.34f); frequency = 1.0f;
            threshold = 0.5f; edgeWidth = 0.16f; seed = (type == SurfaceEffectType::Moss) ? 809u : 829u;
            channels.albedo = {true, 0.88f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.55f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.9f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.45f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.006f;
            tint = (type == SurfaceEffectType::Moss)
                ? glm::vec3(0.12f, 0.26f, 0.07f)
                : glm::vec3(0.43f, 0.46f, 0.32f);
            break;
        case SurfaceEffectType::WetFilm:
            intensity = 0.8f; spatialScale = glm::vec3(0.65f); frequency = 1.0f;
            threshold = 0.4f; edgeWidth = 0.22f; seed = 907u;
            channels.albedo = {true, 0.35f, SurfaceEffectBlendMode::Multiply, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.92f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.wetness = {true, 1.0f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.15f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            tint = glm::vec3(0.03f, 0.05f, 0.06f);
            break;
        case SurfaceEffectType::Weathering:
            intensity = 0.75f; spatialScale = glm::vec3(0.5f); frequency = 1.0f;
            threshold = 0.45f; edgeWidth = 0.15f; seed = 1009u;
            channels.albedo = {true, 0.5f, SurfaceEffectBlendMode::Overlay, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.4f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.45f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.25f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.004f; depth = 0.008f; maxBound = 0.012f;
            wavelength = 0.10f; lipschitz = 2.5f;
            tint = glm::vec3(0.62f, 0.60f, 0.55f);
            break;
        case SurfaceEffectType::Chips:
            intensity = 0.85f; spatialScale = glm::vec3(0.20f); frequency = 1.0f;
            threshold = 0.55f; edgeWidth = 0.07f; seed = 1103u;
            channels.albedo = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.5f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.5f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.5f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 1.0f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.007f; depth = 0.022f; maxBound = 0.03f;
            wavelength = 0.06f; lipschitz = 3.0f;
            tint = glm::vec3(0.68f, 0.65f, 0.60f);
            break;
        case SurfaceEffectType::Grain:
            intensity = 0.55f; spatialScale = glm::vec3(0.04f); frequency = 1.0f;
            threshold = 0.5f; edgeWidth = 0.15f; seed = 1201u;
            channels.albedo = {true, 0.25f, SurfaceEffectBlendMode::Overlay, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.45f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.3f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.002f;
            break;
        case SurfaceEffectType::PaintWear:
            intensity = 0.85f; spatialScale = glm::vec3(0.3f); frequency = 1.0f;
            threshold = 0.5f; edgeWidth = 0.12f; seed = 1301u;
            channels.albedo = {true, 0.85f, SurfaceEffectBlendMode::MaskedMaterial, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.5f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.6f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.005f;
            tint = glm::vec3(0.48f, 0.46f, 0.42f);
            break;
        case SurfaceEffectType::Mineral:
            intensity = 0.7f; spatialScale = glm::vec3(0.16f); frequency = 1.0f;
            threshold = 0.55f; edgeWidth = 0.08f; seed = 1409u;
            channels.albedo = {true, 0.55f, SurfaceEffectBlendMode::Overlay, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.35f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.55f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.55f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.emissive = {false, 0.35f, SurfaceEffectBlendMode::Add, 1.0f, 1.0f, -1};
            channels.height = {true, 0.6f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.003f;
            tint = glm::vec3(0.55f, 0.52f, 0.48f);
            emissiveColor = glm::vec3(0.9f, 0.55f, 0.2f);
            break;
        case SurfaceEffectType::Graph:
            intensity = 0.8f; spatialScale = glm::vec3(0.5f); frequency = 1.0f;
            threshold = 0.5f; edgeWidth = 0.15f; seed = 1501u;
            graphIndex = 0;
            channels.albedo = {true, 0.75f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.4f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.6f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.4f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.004f;
            break;
        case SurfaceEffectType::MaterialLayer:
            intensity = 0.85f; spatialScale = glm::vec3(0.35f); frequency = 1.0f;
            threshold = 0.5f; edgeWidth = 0.15f; seed = 1601u;
            channels.albedo = {true, 1.0f, SurfaceEffectBlendMode::MaskedMaterial, 1.0f, 1.0f, -1};
            channels.normal = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.roughness = {true, 0.8f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.metallic = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.ao = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            channels.height = {true, 0.7f, SurfaceEffectBlendMode::Normal, 1.0f, 1.0f, -1};
            heightScale = 0.003f;
            break;
        case SurfaceEffectType::SmoothSdf:
            mode = SurfaceEffectMode::Geometric;
            intensity = 0.75f; spatialScale = glm::vec3(0.4f); frequency = 1.0f;
            threshold = 0.5f; edgeWidth = 0.2f; seed = 1709u;
            maskType = SurfaceEffectMaskType::Sphere;
            maskRadius = 0.25f; maskRepeat = 1.0f;
            geometryOperation = SurfaceEffectGeometryOperation::SmoothCarve;
            depth = 0.02f; maxBound = 0.03f; wavelength = 0.12f;
            lipschitz = 1.5f; smoothness = 0.025f; heightScale = 0.0f;
            tint = glm::vec3(0.75f);
            break;
        default:
            break;
    }
    clamp();
}

void SurfaceEffectLayer::clamp() {
    name = name.empty() ? std::string(surfaceEffectTypeName(type)) : name;
    if (name.size() > 96) name.resize(96);
    intensity = std::clamp(finiteOr(intensity, 1.0f), 0.0f, 2.0f);
    spatialScale = finiteVec3(spatialScale, glm::vec3(0.25f));
    spatialScale.x = std::clamp(spatialScale.x, 0.001f, 100.0f);
    spatialScale.y = std::clamp(spatialScale.y, 0.001f, 100.0f);
    spatialScale.z = std::clamp(spatialScale.z, 0.001f, 100.0f);
    frequency = std::clamp(finiteOr(frequency, 1.0f), 0.01f, 64.0f);
    threshold = std::clamp(finiteOr(threshold, 0.45f), 0.0f, 1.0f);
    edgeWidth = std::clamp(finiteOr(edgeWidth, 0.08f), 0.001f, 1.0f);
    orientation = finiteVec3(orientation, glm::vec3(0, 1, 0));
    direction = finiteVec3(direction, glm::vec3(0, 0, 1));
    const float dl = glm::length(direction);
    if (dl < 1e-5f) direction = glm::vec3(0, 0, 1);
    const float ol = glm::length(orientation);
    if (ol < 1e-5f) orientation = glm::vec3(0, 1, 0);
    blendAmount = std::clamp(finiteOr(blendAmount, 1.0f), 0.0f, 1.0f);
    maskRadius = std::clamp(finiteOr(maskRadius, 0.25f), 0.001f, 100.0f);
    maskLength = std::clamp(finiteOr(maskLength, 1.0f), 0.001f, 100.0f);
    maskWidth = std::clamp(finiteOr(maskWidth, 0.25f), 0.001f, 100.0f);
    maskHeight = std::clamp(finiteOr(maskHeight, 0.5f), 0.001f, 100.0f);
    maskRepeat = std::clamp(finiteOr(maskRepeat, 1.0f), 0.01f, 128.0f);
    maskDensity = std::clamp(finiteOr(maskDensity, 1.0f), 0.0f, 4.0f);
    maskThreshold = std::clamp(finiteOr(maskThreshold, 0.5f), 0.0f, 1.0f);
    maskEdge = std::clamp(finiteOr(maskEdge, 0.1f), 0.001f, 1.0f);
    maskDirection = finiteVec3(maskDirection, glm::vec3(0, 0, 1));
    maskOrientation = finiteVec3(maskOrientation, glm::vec3(0, 1, 0));
    if (glm::length(maskDirection) < 1e-5f) maskDirection = glm::vec3(0, 0, 1);
    if (glm::length(maskOrientation) < 1e-5f) maskOrientation = glm::vec3(0, 1, 0);
    maskVariation = std::clamp(finiteOr(maskVariation, 0.3f), 0.0f, 1.0f);
    maskWarp = std::clamp(finiteOr(maskWarp, 0.0f), 0.0f, 4.0f);
    maskGraphIndex = std::clamp(maskGraphIndex, -1, 4095);
    graphIndex = std::clamp(graphIndex, -1, 4095);
    materialIndex = std::clamp(materialIndex, -1, 65535);
    for (int i = 0; i < 8; ++i) {
        auto& ch = channels.at(i);
        ch.intensity = std::clamp(finiteOr(ch.intensity, 1.0f), 0.0f, 4.0f);
        ch.coverage = std::clamp(finiteOr(ch.coverage, 1.0f), 0.0f, 1.0f);
        ch.scale = std::clamp(finiteOr(ch.scale, 1.0f), 0.01f, 64.0f);
        ch.materialIndex = std::clamp(ch.materialIndex, -1, 65535);
        if (static_cast<uint32_t>(ch.blendMode) >= kSurfaceEffectBlendModeCount)
            ch.blendMode = SurfaceEffectBlendMode::Normal;
    }
    depth = std::clamp(finiteOr(depth, 0.01f), -0.25f, 0.25f);
    maxBound = std::clamp(finiteOr(maxBound, std::fabs(depth)), 0.0f, 0.5f);
    if (maxBound < std::fabs(depth) * 0.5f) maxBound = std::fabs(depth);
    wavelength = std::clamp(finiteOr(wavelength, 0.08f), 0.002f, 20.0f);
    lipschitz = std::clamp(finiteOr(lipschitz, 2.0f), 1.0f, 1024.0f);
    smoothness = std::clamp(finiteOr(smoothness, 0.01f), 0.0001f, 1.0f);
    heightScale = std::clamp(finiteOr(heightScale, 0.004f), 0.0f, 0.5f);
    lodScale = std::clamp(finiteOr(lodScale, 1.0f), 0.25f, 16.0f);
    lodBias = std::clamp(finiteOr(lodBias, 0.0f), -4.0f, 4.0f);
    tint = glm::clamp(finiteVec3(tint, glm::vec3(1.0f)), glm::vec3(0.0f), glm::vec3(4.0f));
    emissiveColor = glm::clamp(finiteVec3(emissiveColor, glm::vec3(0.0f)),
                               glm::vec3(0.0f), glm::vec3(8.0f));
    if (type == SurfaceEffectType::SmoothSdf) mode = SurfaceEffectMode::Geometric;
    if (mode == SurfaceEffectMode::Geometric &&
        !surfaceEffectTypeSupportsGeometry(type)) {
        mode = SurfaceEffectMode::Visual;
    }
    if (static_cast<uint32_t>(type) >= kSurfaceEffectTypeCount)
        type = SurfaceEffectType::None;
    if (static_cast<uint32_t>(space) >= static_cast<uint32_t>(SurfaceEffectSpace::Count))
        space = SurfaceEffectSpace::World;
    if (static_cast<uint32_t>(maskType) >= kSurfaceEffectMaskTypeCount)
        maskType = SurfaceEffectMaskType::None;
    if (static_cast<uint32_t>(geometryOperation) >= kSurfaceEffectGeometryOperationCount)
        geometryOperation = SurfaceEffectGeometryOperation::Displace;
}

bool SurfaceEffectLayer::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (type == SurfaceEffectType::None) return fail("effect type is None");
    if (static_cast<uint32_t>(type) >= kSurfaceEffectTypeCount)
        return fail("effect type out of range");
    if (static_cast<uint32_t>(mode) > static_cast<uint32_t>(SurfaceEffectMode::Geometric))
        return fail("execution mode out of range");
    if (static_cast<uint32_t>(space) >= static_cast<uint32_t>(SurfaceEffectSpace::Count))
        return fail("coordinate space out of range");
    if (static_cast<uint32_t>(maskType) >= kSurfaceEffectMaskTypeCount)
        return fail("mask type out of range");
    if (static_cast<uint32_t>(blendMode) >= kSurfaceEffectBlendModeCount)
        return fail("blend mode out of range");
    if (static_cast<uint32_t>(geometryOperation) >= kSurfaceEffectGeometryOperationCount)
        return fail("geometry operation out of range");
    if (!std::isfinite(intensity) || intensity < 0.0f || intensity > 2.0f)
        return fail("intensity out of range");
    if (!std::isfinite(frequency) || frequency <= 0.0f) return fail("frequency invalid");
    if (!std::isfinite(threshold) || threshold < 0.0f || threshold > 1.0f)
        return fail("threshold out of range");
    if (!std::isfinite(edgeWidth) || edgeWidth <= 0.0f || edgeWidth > 1.0f)
        return fail("edgeWidth out of range");
    if (!std::isfinite(blendAmount) || blendAmount < 0.0f || blendAmount > 1.0f)
        return fail("blendAmount out of range");
    if (!std::isfinite(maskRadius) || maskRadius <= 0.0f ||
        !std::isfinite(maskLength) || maskLength <= 0.0f ||
        !std::isfinite(maskWidth) || maskWidth <= 0.0f ||
        !std::isfinite(maskHeight) || maskHeight <= 0.0f ||
        !std::isfinite(maskRepeat) || maskRepeat <= 0.0f ||
        !std::isfinite(maskDensity) || maskDensity < 0.0f ||
        !std::isfinite(maskThreshold) || maskThreshold < 0.0f || maskThreshold > 1.0f ||
        !std::isfinite(maskEdge) || maskEdge <= 0.0f ||
        !std::isfinite(maskVariation) || !std::isfinite(maskWarp))
        return fail("mask setting invalid");
    if (!std::isfinite(lodScale) || lodScale <= 0.0f ||
        !std::isfinite(lodBias) || lodBias < -4.0f || lodBias > 4.0f)
        return fail("LOD setting invalid");
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(spatialScale[i]) || spatialScale[i] <= 0.0f)
            return fail("spatial scale invalid");
        if (!std::isfinite(direction[i]) || !std::isfinite(orientation[i]))
            return fail("direction/orientation invalid");
        if (!std::isfinite(maskDirection[i]) || !std::isfinite(maskOrientation[i]))
            return fail("mask direction/orientation invalid");
        if (!std::isfinite(tint[i]) || tint[i] < 0.0f ||
            !std::isfinite(emissiveColor[i]) || emissiveColor[i] < 0.0f)
            return fail("tint/emissive invalid");
    }
    if (glm::length(direction) < 1e-6f) return fail("direction is zero");
    if (glm::length(orientation) < 1e-6f) return fail("orientation is zero");
    if (glm::length(maskDirection) < 1e-6f) return fail("mask direction is zero");
    if (glm::length(maskOrientation) < 1e-6f) return fail("mask orientation is zero");
    if (mode == SurfaceEffectMode::Geometric && !surfaceEffectTypeSupportsGeometry(type))
        return fail("effect type does not support geometric mode");
    if (type == SurfaceEffectType::SmoothSdf && mode != SurfaceEffectMode::Geometric)
        return fail("SmoothSdf must be geometric");
    if (type == SurfaceEffectType::Graph && graphIndex < 0)
        return fail("Graph effect needs graphIndex");
    if (maskType == SurfaceEffectMaskType::Graph && maskGraphIndex < 0)
        return fail("Graph mask needs maskGraphIndex");
    if (requiresMaterial() && materialIndex < 0)
        return fail("MaterialLayer needs materialIndex");
    bool anyChannel = false;
    for (int i = 0; i < 8; ++i) {
        const auto& ch = channels.at(i);
        if (static_cast<uint32_t>(ch.blendMode) >= kSurfaceEffectBlendModeCount)
            return fail("channel blend mode out of range");
        if (!std::isfinite(ch.intensity) || ch.intensity < 0.0f ||
            !std::isfinite(ch.coverage) || ch.coverage < 0.0f || ch.coverage > 1.0f ||
            !std::isfinite(ch.scale) || ch.scale <= 0.0f)
            return fail("channel setting invalid");
        anyChannel = anyChannel || ch.enabled;
    }
    if (!anyChannel && !isGeometric())
        return fail("visual layer has no enabled channels");
    if (!std::isfinite(depth) || !std::isfinite(maxBound) || !std::isfinite(wavelength) ||
        !std::isfinite(lipschitz) || !std::isfinite(smoothness) || !std::isfinite(heightScale))
        return fail("geometry setting non-finite");
    if (wavelength <= 0.0f || lipschitz <= 0.0f || smoothness <= 0.0f)
        return fail("geometry wavelength/lipschitz/smoothness invalid");
    if (maxBound < 0.0f) return fail("maxBound negative");
    if (isGeometric() && maxBound <= 0.0f)
        return fail("geometric layer needs positive maxBound");
    if (isGeometric() && maxBound < std::fabs(depth) * 0.5f)
        return fail("maxBound is smaller than the geometric depth");
    if (isSmoothCsg() && !usesPrimitiveMaskSdf() &&
        maskType != SurfaceEffectMaskType::Graph)
        return fail("smooth CSG needs a primitive or Graph mask type");
    if (error) error->clear();
    return true;
}

uint64_t SurfaceEffectLayer::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    mixHash(h, id);
    mixHashString(h, name);
    mixHash(h, static_cast<uint64_t>(type));
    mixHash(h, enabled ? 1u : 0u);
    mixHash(h, static_cast<uint64_t>(mode));
    mixHashF(h, intensity);
    mixHashVec3(h, spatialScale);
    mixHashF(h, frequency); mixHashF(h, threshold); mixHashF(h, edgeWidth);
    mixHashVec3(h, orientation); mixHashVec3(h, direction);
    mixHash(h, seed);
    mixHash(h, static_cast<uint64_t>(space));
    mixHash(h, static_cast<uint64_t>(blendMode));
    mixHashF(h, blendAmount);
    mixHash(h, static_cast<uint64_t>(maskType));
    mixHashF(h, maskRadius); mixHashF(h, maskLength); mixHashF(h, maskWidth);
    mixHashF(h, maskHeight); mixHashF(h, maskRepeat); mixHashF(h, maskDensity);
    mixHashF(h, maskThreshold); mixHashF(h, maskEdge);
    mixHashVec3(h, maskDirection); mixHashVec3(h, maskOrientation);
    mixHashF(h, maskVariation); mixHashF(h, maskWarp);
    mixHash(h, static_cast<uint64_t>(static_cast<int64_t>(maskGraphIndex)));
    mixHash(h, static_cast<uint64_t>(static_cast<int64_t>(graphIndex)));
    mixHash(h, graphEntryTable ? 1u : 0u);
    mixHash(h, static_cast<uint64_t>(static_cast<int64_t>(materialIndex)));
    for (int i = 0; i < 8; ++i) {
        const auto& ch = channels.at(i);
        mixHash(h, ch.enabled ? 1u : 0u);
        mixHashF(h, ch.intensity);
        mixHash(h, static_cast<uint64_t>(ch.blendMode));
        mixHashF(h, ch.coverage); mixHashF(h, ch.scale);
        mixHash(h, static_cast<uint64_t>(static_cast<int64_t>(ch.materialIndex)));
    }
    mixHash(h, static_cast<uint64_t>(geometryOperation));
    mixHashF(h, depth); mixHashF(h, maxBound); mixHashF(h, wavelength);
    mixHashF(h, lipschitz); mixHashF(h, smoothness); mixHashF(h, heightScale);
    mixHashF(h, lodScale); mixHashF(h, lodBias);
    mixHashVec3(h, tint); mixHashVec3(h, emissiveColor);
    return h;
}

void SurfaceEffectLayer::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("id"); w.integer(static_cast<long long>(id));
    w.key("name"); w.string(name);
    w.key("type"); w.string(surfaceEffectTypeName(type));
    w.key("enabled"); w.boolean(enabled);
    w.key("mode"); w.string(surfaceEffectModeName(mode));
    w.key("space"); w.string(surfaceEffectSpaceName(space));
    w.key("intensity"); w.number(intensity);
    w.key("spatialScale"); writeVec3(w, spatialScale);
    w.key("frequency"); w.number(frequency);
    w.key("threshold"); w.number(threshold);
    w.key("edgeWidth"); w.number(edgeWidth);
    w.key("orientation"); writeVec3(w, orientation);
    w.key("direction"); writeVec3(w, direction);
    w.key("seed"); w.integer(seed);
    w.key("blendMode"); w.string(surfaceEffectBlendModeName(blendMode));
    w.key("blendAmount"); w.number(blendAmount);
    w.key("mask");
    w.beginObject();
    w.key("type"); w.string(surfaceEffectMaskTypeName(maskType));
    w.key("radius"); w.number(maskRadius);
    w.key("length"); w.number(maskLength);
    w.key("width"); w.number(maskWidth);
    w.key("height"); w.number(maskHeight);
    w.key("repeat"); w.number(maskRepeat);
    w.key("density"); w.number(maskDensity);
    w.key("threshold"); w.number(maskThreshold);
    w.key("edge"); w.number(maskEdge);
    w.key("direction"); writeVec3(w, maskDirection);
    w.key("orientation"); writeVec3(w, maskOrientation);
    w.key("variation"); w.number(maskVariation);
    w.key("warp"); w.number(maskWarp);
    w.key("graphIndex"); w.integer(maskGraphIndex);
    w.endObject();
    w.key("graphIndex"); w.integer(graphIndex);
    w.key("graphEntryTable"); w.boolean(graphEntryTable);
    w.key("materialIndex"); w.integer(materialIndex);
    w.key("channels");
    w.beginObject();
    for (int i = 0; i < 8; ++i) {
        w.key(surfaceEffectChannelName(i));
        writeChannel(w, channels.at(i));
    }
    w.endObject();
    w.key("geometry");
    w.beginObject();
    w.key("operation"); w.string(surfaceEffectGeometryOperationName(geometryOperation));
    w.key("depth"); w.number(depth);
    w.key("maxBound"); w.number(maxBound);
    w.key("wavelength"); w.number(wavelength);
    w.key("lipschitz"); w.number(lipschitz);
    w.key("smoothness"); w.number(smoothness);
    w.key("heightScale"); w.number(heightScale);
    w.endObject();
    w.key("lodScale"); w.number(lodScale);
    w.key("lodBias"); w.number(lodBias);
    w.key("tint"); writeVec3(w, tint);
    w.key("emissiveColor"); writeVec3(w, emissiveColor);
    w.endObject();
}

bool SurfaceEffectLayer::readJson(const geojson::Value& node, SurfaceEffectLayer& out,
                                  std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "surface effect layer must be an object";
        return false;
    }
    SurfaceEffectLayer l;
    l.id = readUInt(node, "id", l.id);
    l.name = readString(node, "name", l.name);
    if (const auto* v = node.find("type"); v && v->type == geojson::Value::Type::String)
        l.type = surfaceEffectTypeFromName(v->string.c_str());
    l.enabled = readBool(node, "enabled", l.enabled);
    if (const auto* v = node.find("mode"); v && v->type == geojson::Value::Type::String)
        l.mode = surfaceEffectModeFromName(v->string.c_str());
    if (const auto* v = node.find("space"); v && v->type == geojson::Value::Type::String)
        l.space = surfaceEffectSpaceFromName(v->string.c_str());
    l.intensity = readFloat(node, "intensity", l.intensity);
    l.spatialScale = readVec3(node, "spatialScale", l.spatialScale);
    l.frequency = readFloat(node, "frequency", l.frequency);
    l.threshold = readFloat(node, "threshold", l.threshold);
    l.edgeWidth = readFloat(node, "edgeWidth", l.edgeWidth);
    l.orientation = readVec3(node, "orientation", l.orientation);
    l.direction = readVec3(node, "direction", l.direction);
    l.seed = readUInt(node, "seed", l.seed);
    if (const auto* v = node.find("blendMode"); v && v->type == geojson::Value::Type::String)
        l.blendMode = surfaceEffectBlendModeFromName(v->string.c_str());
    l.blendAmount = readFloat(node, "blendAmount", l.blendAmount);
    if (const auto* m = node.find("mask"); m && m->isObject()) {
        if (const auto* v = m->find("type"); v && v->type == geojson::Value::Type::String)
            l.maskType = surfaceEffectMaskTypeFromName(v->string.c_str());
        l.maskRadius = readFloat(*m, "radius", l.maskRadius);
        l.maskLength = readFloat(*m, "length", l.maskLength);
        l.maskWidth = readFloat(*m, "width", l.maskWidth);
        l.maskHeight = readFloat(*m, "height", l.maskHeight);
        l.maskRepeat = readFloat(*m, "repeat", l.maskRepeat);
        l.maskDensity = readFloat(*m, "density", l.maskDensity);
        l.maskThreshold = readFloat(*m, "threshold", l.maskThreshold);
        l.maskEdge = readFloat(*m, "edge", l.maskEdge);
        l.maskDirection = readVec3(*m, "direction", l.maskDirection);
        l.maskOrientation = readVec3(*m, "orientation", l.maskOrientation);
        l.maskVariation = readFloat(*m, "variation", l.maskVariation);
        l.maskWarp = readFloat(*m, "warp", l.maskWarp);
        l.maskGraphIndex = readInt(*m, "graphIndex", l.maskGraphIndex);
    }
    l.graphIndex = readInt(node, "graphIndex", l.graphIndex);
    l.graphEntryTable = readBool(node, "graphEntryTable", l.graphEntryTable);
    l.materialIndex = readInt(node, "materialIndex", l.materialIndex);
    if (const auto* c = node.find("channels"); c && c->isObject()) {
        for (int i = 0; i < 8; ++i)
            readChannel(c->find(surfaceEffectChannelName(i)), l.channels.at(i));
    }
    if (const auto* g = node.find("geometry"); g && g->isObject()) {
        if (const auto* v = g->find("operation"); v && v->type == geojson::Value::Type::String)
            l.geometryOperation = surfaceEffectGeometryOperationFromName(v->string.c_str());
        l.depth = readFloat(*g, "depth", l.depth);
        l.maxBound = readFloat(*g, "maxBound", l.maxBound);
        l.wavelength = readFloat(*g, "wavelength", l.wavelength);
        l.lipschitz = readFloat(*g, "lipschitz", l.lipschitz);
        l.smoothness = readFloat(*g, "smoothness", l.smoothness);
        l.heightScale = readFloat(*g, "heightScale", l.heightScale);
    }
    l.lodScale = readFloat(node, "lodScale", l.lodScale);
    l.lodBias = readFloat(node, "lodBias", l.lodBias);
    l.tint = readVec3(node, "tint", l.tint);
    l.emissiveColor = readVec3(node, "emissiveColor", l.emissiveColor);
    l.clamp();
    std::string validationError;
    if (!l.validate(&validationError)) {
        if (error) *error = "surface effect layer invalid: " + validationError;
        return false;
    }
    out = std::move(l);
    if (error) error->clear();
    return true;
}
