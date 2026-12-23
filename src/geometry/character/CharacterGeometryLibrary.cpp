#include "src/geometry/character/CharacterGeometryLibrary.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/geometry/character/CharacterAnatomyBuilder.hpp"

namespace {

CharacterPrimitive makeEllipsoid(const glm::vec3& center,
                                 const glm::vec3& radii,
                                 CharacterMaterialStyle style) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::Ellipsoid;
    p.center = center;
    p.radii = radii;
    p.style = style;
    return p;
}

CharacterPrimitive makeSphere(const glm::vec3& center, float radius,
                              CharacterMaterialStyle style) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::Sphere;
    p.center = center;
    p.radii = glm::vec3(radius);
    p.style = style;
    return p;
}

CharacterPrimitive makeCapsule(const glm::vec3& center, float rBottom,
                                float rTop, float halfLength,
                                CharacterMaterialStyle style) {
    CharacterPrimitive p;
    p.kind = CharacterPrimitiveKind::TaperedCapsule;
    p.center = center;
    p.radii = glm::vec3(rBottom, rTop, halfLength);
    p.style = style;
    return p;
}

}  // namespace

void CharacterGeometryLibrary::clear() {
    entries_.clear();
}

void CharacterGeometryLibrary::createDefaultHumanTemplates() {
    auto add = [&](const char* name, std::vector<CharacterPrimitive> primitives) {
        createTemplate("human.base", name, 1, std::move(primitives));
    };
    add("head", {
        makeEllipsoid({0.0f, 0.095f, 0.005f}, {0.090f, 0.105f, 0.100f},
                      CharacterMaterialStyle::Skin),
        makeEllipsoid({0.0f, 0.035f, 0.025f}, {0.068f, 0.052f, 0.072f},
                      CharacterMaterialStyle::Skin),
        makeCapsule({0.0f, 0.075f, 0.098f}, 0.013f, 0.010f, 0.022f,
                    CharacterMaterialStyle::Skin),
        makeEllipsoid({0.0f, 0.128f, -0.012f}, {0.094f, 0.068f, 0.096f},
                      CharacterMaterialStyle::Hair),
        makeEllipsoid({-0.034f, 0.105f, 0.090f}, {0.012f, 0.008f, 0.007f},
                      CharacterMaterialStyle::Eye),
        makeEllipsoid({0.034f, 0.105f, 0.090f}, {0.012f, 0.008f, 0.007f},
                      CharacterMaterialStyle::Eye),
    });
    add("neck", {
        makeCapsule({0.0f, 0.035f, 0.0f}, 0.047f, 0.042f, 0.055f,
                    CharacterMaterialStyle::Skin),
    });
    add("thorax", {
        makeEllipsoid({0.0f, 0.02f, 0.0f}, {0.185f, 0.185f, 0.112f},
                      CharacterMaterialStyle::Shirt),
        makeSphere({0.205f, 0.17f, 0.0f}, 0.058f,
                   CharacterMaterialStyle::Shirt),
        makeSphere({-0.205f, 0.17f, 0.0f}, 0.058f,
                   CharacterMaterialStyle::Shirt),
    });
    add("abdomen", {
        makeEllipsoid({0.0f, 0.0f, 0.0f}, {0.150f, 0.155f, 0.100f},
                      CharacterMaterialStyle::Shirt),
    });
    add("pelvis", {
        makeEllipsoid({0.0f, -0.035f, 0.0f}, {0.158f, 0.118f, 0.102f},
                      CharacterMaterialStyle::Pants),
    });
    add("upper-arm", {
        makeCapsule({0.0f, -0.145f, 0.0f}, 0.041f, 0.050f, 0.125f,
                    CharacterMaterialStyle::Shirt),
    });
    add("forearm", {
        makeCapsule({0.0f, -0.12f, 0.0f}, 0.031f, 0.041f, 0.115f,
                    CharacterMaterialStyle::Skin),
    });
    add("hand", {
        makeEllipsoid({0.0f, -0.055f, 0.002f}, {0.040f, 0.060f, 0.022f},
                      CharacterMaterialStyle::Skin),
        makeEllipsoid({0.0f, -0.113f, 0.004f}, {0.034f, 0.047f, 0.019f},
                      CharacterMaterialStyle::Skin),
        makeEllipsoid({0.036f, -0.055f, 0.012f}, {0.015f, 0.032f, 0.018f},
                      CharacterMaterialStyle::Skin),
    });
    add("thigh", {
        makeCapsule({0.0f, -0.225f, 0.0f}, 0.070f, 0.086f, 0.210f,
                    CharacterMaterialStyle::Pants),
    });
    add("lower-leg", {
        makeCapsule({0.0f, -0.205f, 0.0f}, 0.036f, 0.058f, 0.200f,
                    CharacterMaterialStyle::Pants),
    });
    add("foot", {
        makeEllipsoid({0.0f, -0.040f, 0.035f}, {0.050f, 0.040f, 0.115f},
                      CharacterMaterialStyle::Shoes),
        makeEllipsoid({0.0f, -0.030f, -0.035f}, {0.052f, 0.050f, 0.055f},
                      CharacterMaterialStyle::Shoes),
    });
}

GeometryTemplateKey CharacterGeometryLibrary::createAnatomyTemplate(
    const CharacterSkeleton& skeleton, const CharacterAnatomyProfile& profile,
    const std::string& name, uint32_t schemaVersion) {
    std::vector<CharacterPrimitive> primitives =
        CharacterAnatomyBuilder::buildAll(skeleton, profile);
    return createTemplate("human.anatomy", name, schemaVersion,
                          std::move(primitives));
}

GeometryTemplateKey CharacterGeometryLibrary::createTemplate(
    const std::string& nameSpace, const std::string& name,
    uint32_t schemaVersion, std::vector<CharacterPrimitive> primitives) {
    GeometryTemplateKey key;
    key.nameSpace = nameSpace;
    key.name = name;
    key.schemaVersion = std::max<uint32_t>(schemaVersion, 1u);
    key.contentHash = 0;

    CharacterGeometryTemplate geometry(std::move(primitives));
    geometry.key = key;
    geometry.sanitizeAndComputeBounds();
    key.contentHash = geometry.computeContentHash();
    geometry.key = key;
    if (!geometry.valid()) return key;

    const std::string canonical = key.canonicalString();
    auto it = entries_.find(canonical);
    if (it != entries_.end()) return it->second.geometry->key;

    // Duplicate content detection across name aliases in the same namespace.
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        if (entry.geometry &&
            entry.geometry->key.nameSpace == key.nameSpace &&
            entry.geometry->key.contentHash == key.contentHash &&
            entry.geometry->key.schemaVersion == key.schemaVersion) {
            return entry.geometry->key;
        }
    }

    Entry entry;
    entry.geometry =
        std::make_shared<const CharacterGeometryTemplate>(std::move(geometry));
    entry.references = 0;
    entries_.emplace(canonical, std::move(entry));
    return key;
}

bool CharacterGeometryLibrary::registerTemplate(
    CharacterGeometryTemplate geometry) {
    geometry.sanitizeAndComputeBounds();
    if (!geometry.valid() || !geometry.key.valid()) return false;
    const uint64_t hash = geometry.computeContentHash();
    if (geometry.key.contentHash != 0 && geometry.key.contentHash != hash)
        return false;
    geometry.key.contentHash = hash;
    const std::string canonical = geometry.key.canonicalString();
    if (entries_.find(canonical) != entries_.end()) return true;
    Entry entry;
    entry.geometry =
        std::make_shared<const CharacterGeometryTemplate>(std::move(geometry));
    entries_.emplace(canonical, std::move(entry));
    return true;
}

const CharacterGeometryTemplate* CharacterGeometryLibrary::find(
    const GeometryTemplateKey& key) const {
    if (!key.valid()) return nullptr;
    if (key.contentHash != 0) {
        const auto it = entries_.find(key.canonicalString());
        return it != entries_.end() ? it->second.geometry.get() : nullptr;
    }
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        if (!entry.geometry) continue;
        const GeometryTemplateKey& k = entry.geometry->key;
        if (k.nameSpace == key.nameSpace && k.name == key.name &&
            k.schemaVersion == key.schemaVersion)
            return entry.geometry.get();
    }
    return nullptr;
}

bool CharacterGeometryLibrary::resolveKey(const GeometryTemplateKey& requested,
                                         GeometryTemplateKey& resolved) const {
    const CharacterGeometryTemplate* geometry = find(requested);
    if (!geometry) return false;
    resolved = geometry->key;
    return true;
}

bool CharacterGeometryLibrary::acquire(const GeometryTemplateKey& key) {
    GeometryTemplateKey resolved;
    if (!resolveKey(key, resolved)) return false;
    const auto it = entries_.find(resolved.canonicalString());
    if (it == entries_.end()) return false;
    ++it->second.references;
    return true;
}

bool CharacterGeometryLibrary::release(const GeometryTemplateKey& key) {
    GeometryTemplateKey resolved;
    if (!resolveKey(key, resolved)) return false;
    const auto it = entries_.find(resolved.canonicalString());
    if (it == entries_.end()) return false;
    if (it->second.references > 0) --it->second.references;
    return true;
}

uint32_t CharacterGeometryLibrary::referenceCount(
    const GeometryTemplateKey& key) const {
    GeometryTemplateKey resolved;
    if (!resolveKey(key, resolved)) return 0;
    const auto it = entries_.find(resolved.canonicalString());
    return it != entries_.end() ? it->second.references : 0;
}

GeometryTemplateKey CharacterGeometryLibrary::cloneForEdit(
    const GeometryTemplateKey& source,
    std::vector<CharacterPrimitive> editedPrimitives,
    const std::string& newName) {
    const CharacterGeometryTemplate* original = find(source);
    if (!original) return GeometryTemplateKey{};
    const GeometryTemplateKey& oldKey = original->key;
    return createTemplate(oldKey.nameSpace,
                          newName.empty() ? oldKey.name : newName,
                          oldKey.schemaVersion + 1,
                          std::move(editedPrimitives));
}

size_t CharacterGeometryLibrary::totalReferences() const {
    size_t total = 0;
    for (const auto& [key, entry] : entries_) {
        (void)key;
        total += entry.references;
    }
    return total;
}

double CharacterGeometryLibrary::reuseRatio(size_t regionInstances) const {
    if (entries_.empty()) return 0.0;
    return static_cast<double>(regionInstances) /
           static_cast<double>(entries_.size());
}

std::vector<GeometryTemplateKey> CharacterGeometryLibrary::keys() const {
    std::vector<GeometryTemplateKey> out;
    out.reserve(entries_.size());
    for (const auto& [key, entry] : entries_) {
        (void)key;
        if (entry.geometry) out.push_back(entry.geometry->key);
    }
    return out;
}

glm::vec3 CharacterGeometryLibrary::safeInverseScale(const glm::vec3& scale) {
    glm::vec3 inv(1.0f);
    for (int i = 0; i < 3; ++i) {
        float s = std::isfinite(scale[i]) ? scale[i] : 1.0f;
        if (std::abs(s) < 1.0e-5f) s = s < 0.0f ? -1.0e-5f : 1.0e-5f;
        inv[i] = 1.0f / s;
    }
    return inv;
}

float CharacterGeometryLibrary::minScale(const glm::vec3& scale) {
    return std::min(std::max(std::abs(scale.x), 1.0e-5f),
                    std::min(std::max(std::abs(scale.y), 1.0e-5f),
                             std::max(std::abs(scale.z), 1.0e-5f)));
}

float CharacterGeometryLibrary::evaluateWorld(
    const GeometryTemplateKey& key, const glm::vec3& worldPoint,
    const glm::vec3& position, const glm::quat& rotation,
    const glm::vec3& scale, float* localDistance) const {
    const CharacterGeometryTemplate* geometry = find(key);
    if (!geometry) {
        if (localDistance) *localDistance = 1.0e30f;
        return 1.0e30f;
    }
    const glm::quat q = glm::normalize(rotation);
    const glm::vec3 localPoint =
        safeInverseScale(scale) * (glm::conjugate(q) * (worldPoint - position));
    const float local = geometry->evaluateLocal(localPoint);
    if (localDistance) *localDistance = local;
    return local * minScale(scale);
}

float CharacterGeometryLibrary::evaluateLayerWorld(
    const GeometryTemplateKey& key, const glm::vec3& worldPoint,
    const glm::vec3& position, const glm::quat& rotation,
    const glm::vec3& scale, AnatomicalLayer layer) const {
    const CharacterGeometryTemplate* geometry = find(key);
    if (!geometry) return 1.0e30f;
    const glm::quat q = glm::normalize(rotation);
    const glm::vec3 localPoint =
        safeInverseScale(scale) * (glm::conjugate(q) * (worldPoint - position));
    return geometry->evaluateLayerLocal(localPoint, layer) * minScale(scale);
}

bool CharacterGeometryLibrary::normalWorld(
    const GeometryTemplateKey& key, const glm::vec3& worldPoint,
    const glm::vec3& position, const glm::quat& rotation,
    const glm::vec3& scale, glm::vec3& outNormal,
    float* localDistance) const {
    const CharacterGeometryTemplate* geometry = find(key);
    if (!geometry) return false;
    const glm::quat q = glm::normalize(rotation);
    const glm::vec3 invScale = safeInverseScale(scale);
    const glm::vec3 localPoint =
        invScale * (glm::conjugate(q) * (worldPoint - position));
    if (localDistance) *localDistance = geometry->evaluateLocal(localPoint);
    const glm::vec3 localNormal = geometry->normalLocal(localPoint);
    // Inverse-transpose of a non-uniform/mirrored affine scale: divide by the
    // signed scale; the global normalizing rotation preserves handedness.
    glm::vec3 worldNormal = q * (localNormal * invScale);
    const float length = glm::length(worldNormal);
    if (!(length > 1.0e-8f)) return false;
    outNormal = worldNormal / length;
    return true;
}

float CharacterGeometryLibrary::conservativeWorldDistance(
    float localDistance, const glm::vec3& scale) {
    return localDistance * minScale(scale);
}

float CharacterGeometryLibrary::conservativeStep(float approximateDistance,
                                                 float errorBound,
                                                 float lipschitzBound) {
    if (!std::isfinite(approximateDistance)) return 0.0f;
    const float error = std::isfinite(errorBound)
        ? std::max(errorBound, 0.0f) : 0.0f;
    const float lip = std::isfinite(lipschitzBound)
        ? std::max(lipschitzBound, 1.0e-4f) : 1.0f;
    return std::max(0.0f, std::abs(approximateDistance) - error) / lip;
}
