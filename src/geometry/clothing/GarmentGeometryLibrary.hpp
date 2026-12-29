#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"

// Immutable content-hashed garment geometry template library shared across
// characters and garment instances. Mirrors CharacterGeometryLibrary:
// immutable shared templates, reference counting, duplicate content detection
// and content-hash keys; no mutable global state.
class GarmentGeometryLibrary {
public:
    GarmentGeometryLibrary() = default;
    GarmentGeometryLibrary(const GarmentGeometryLibrary&) = delete;
    GarmentGeometryLibrary& operator=(const GarmentGeometryLibrary&) = delete;

    void clear();
    GeometryTemplateKey createTemplate(const std::string& nameSpace,
                                       const std::string& name,
                                       uint32_t schemaVersion,
                                       GarmentGeometryTemplate geometry);
    bool registerTemplate(GarmentGeometryTemplate geometry,
                          GeometryTemplateKey* outKey = nullptr);

    const GarmentGeometryTemplate* find(
        const GeometryTemplateKey& key) const;
    bool resolveKey(const GeometryTemplateKey& requested,
                    GeometryTemplateKey& resolved) const;
    bool acquire(const GeometryTemplateKey& key);
    bool release(const GeometryTemplateKey& key);
    uint32_t referenceCount(const GeometryTemplateKey& key) const;

    size_t uniqueTemplateCount() const { return entries_.size(); }
    size_t totalReferences() const;
    double reuseRatio(size_t garmentInstances) const;
    std::vector<GeometryTemplateKey> keys() const;

private:
    struct Entry {
        std::shared_ptr<const GarmentGeometryTemplate> geometry;
        uint32_t references = 0;
    };
    std::map<std::string, Entry> entries_;
};
