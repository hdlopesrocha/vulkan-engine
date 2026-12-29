#include "src/geometry/clothing/GarmentGeometryLibrary.hpp"

#include <algorithm>
#include <utility>

void GarmentGeometryLibrary::clear() {
    entries_.clear();
}

GeometryTemplateKey GarmentGeometryLibrary::createTemplate(
    const std::string& nameSpace, const std::string& name,
    uint32_t schemaVersion, GarmentGeometryTemplate geometry) {
    GeometryTemplateKey key;
    key.nameSpace = nameSpace;
    key.name = name;
    key.schemaVersion = std::max<uint32_t>(schemaVersion, 1u);
    key.contentHash = 0u;
    geometry.key = key;
    geometry.schemaVersion = key.schemaVersion;
    geometry.buildModel();
    if (!geometry.valid()) return key;
    key.contentHash = geometry.computeContentHash();
    geometry.key = key;

    // Duplicate-content detection across aliases in the same namespace.
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        if (!entry.geometry) continue;
        const GeometryTemplateKey& existing = entry.geometry->key;
        if (existing.nameSpace == key.nameSpace &&
            existing.schemaVersion == key.schemaVersion &&
            existing.contentHash == key.contentHash)
            return existing;
    }
    const std::string canonical = key.canonicalString();
    auto existing = entries_.find(canonical);
    if (existing != entries_.end()) return existing->second.geometry->key;
    Entry entry;
    entry.geometry =
        std::make_shared<const GarmentGeometryTemplate>(std::move(geometry));
    entry.references = 0u;
    entries_.emplace(canonical, std::move(entry));
    return key;
}

bool GarmentGeometryLibrary::registerTemplate(GarmentGeometryTemplate geometry,
                                              GeometryTemplateKey* outKey) {
    geometry.buildModel();
    if (!geometry.valid()) return false;
    if (geometry.key.name.empty()) geometry.key.name = geometry.garmentId;
    if (geometry.key.nameSpace.empty()) geometry.key.nameSpace = "garment";
    geometry.key.schemaVersion =
        std::max<uint32_t>(geometry.key.schemaVersion, 1u);
    const uint64_t hash = geometry.computeContentHash();
    if (geometry.key.contentHash != 0u &&
        geometry.key.contentHash != hash &&
        geometry.key.contentHash != 0u) {
        // Content hash mismatch means the caller mutated geometry after
        // keying; reject instead of silently registering stale metadata.
        return false;
    }
    geometry.key.contentHash = hash;
    const std::string canonical = geometry.key.canonicalString();
    auto it = entries_.find(canonical);
    if (it != entries_.end()) {
        if (outKey) *outKey = it->second.geometry->key;
        return true;
    }
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        if (!entry.geometry) continue;
        const GeometryTemplateKey& existing = entry.geometry->key;
        if (existing.nameSpace == geometry.key.nameSpace &&
            existing.schemaVersion == geometry.key.schemaVersion &&
            existing.contentHash == hash) {
            if (outKey) *outKey = existing;
            return true;
        }
    }
    Entry entry;
    entry.geometry =
        std::make_shared<const GarmentGeometryTemplate>(std::move(geometry));
    entry.references = 0u;
    if (outKey) *outKey = entry.geometry->key;
    entries_.emplace(canonical, std::move(entry));
    return true;
}

const GarmentGeometryTemplate* GarmentGeometryLibrary::find(
    const GeometryTemplateKey& key) const {
    if (!key.valid()) return nullptr;
    if (key.contentHash != 0u) {
        const auto it = entries_.find(key.canonicalString());
        return it != entries_.end() ? it->second.geometry.get() : nullptr;
    }
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        if (!entry.geometry) continue;
        const GeometryTemplateKey& existing = entry.geometry->key;
        if (existing.nameSpace == key.nameSpace && existing.name == key.name &&
            existing.schemaVersion == key.schemaVersion)
            return entry.geometry.get();
    }
    return nullptr;
}

bool GarmentGeometryLibrary::resolveKey(const GeometryTemplateKey& requested,
                                        GeometryTemplateKey& resolved) const {
    const GarmentGeometryTemplate* geometry = find(requested);
    if (!geometry) return false;
    resolved = geometry->key;
    return true;
}

bool GarmentGeometryLibrary::acquire(const GeometryTemplateKey& key) {
    GeometryTemplateKey resolved;
    if (!resolveKey(key, resolved)) return false;
    const auto it = entries_.find(resolved.canonicalString());
    if (it == entries_.end()) return false;
    ++it->second.references;
    return true;
}

bool GarmentGeometryLibrary::release(const GeometryTemplateKey& key) {
    GeometryTemplateKey resolved;
    if (!resolveKey(key, resolved)) return false;
    const auto it = entries_.find(resolved.canonicalString());
    if (it == entries_.end()) return false;
    if (it->second.references > 0u) --it->second.references;
    return true;
}

uint32_t GarmentGeometryLibrary::referenceCount(
    const GeometryTemplateKey& key) const {
    GeometryTemplateKey resolved;
    if (!resolveKey(key, resolved)) return 0u;
    const auto it = entries_.find(resolved.canonicalString());
    return it != entries_.end() ? it->second.references : 0u;
}

size_t GarmentGeometryLibrary::totalReferences() const {
    size_t total = 0;
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        total += entry.references;
    }
    return total;
}

double GarmentGeometryLibrary::reuseRatio(size_t garmentInstances) const {
    if (entries_.empty()) return 0.0;
    return static_cast<double>(garmentInstances) /
           static_cast<double>(entries_.size());
}

std::vector<GeometryTemplateKey> GarmentGeometryLibrary::keys() const {
    std::vector<GeometryTemplateKey> out;
    out.reserve(entries_.size());
    for (const auto& [entryKey, entry] : entries_) {
        (void)entryKey;
        if (entry.geometry) out.push_back(entry.geometry->key);
    }
    return out;
}
