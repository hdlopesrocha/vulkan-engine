#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/materials/SurfaceEffectLayer.hpp"

class JsonWriter;

// Ordered surface-effect stack owned by one material slot. Layer IDs are
// unique within the stack and stable across reorder/duplicate/save-load. The
// preview fields are transient UI state (not serialized or part of the
// content hash) consumed by the GPU packer.
struct SurfaceEffectStack {
    std::vector<SurfaceEffectLayer> layers;
    uint32_t nextId = 1;

    // Transient editor preview state.
    bool previewBypass = false;
    bool previewDisableGeometry = false;
    int previewOnlyLayer = -1; // index into layers, -1 = all
    bool previewMaskOnly = false;

    SurfaceEffectLayer& addLayer(SurfaceEffectType type,
                                 const std::string& name = {});
    bool removeLayer(size_t index);
    bool duplicateLayer(size_t index);
    bool moveLayer(size_t from, size_t to);
    bool moveLayerUp(size_t index);
    bool moveLayerDown(size_t index);
    bool reorder(const std::vector<size_t>& newOrder);
    bool setEnabled(uint32_t layerId, bool enabled);
    void setAllEnabled(bool enabled);
    void clear();
    void reset();
    SurfaceEffectLayer* findLayer(uint32_t id);
    const SurfaceEffectLayer* findLayer(uint32_t id) const;
    size_t indexOfLayer(uint32_t id) const;
    void clearPreview();

    bool hasGeometry() const;
    bool hasGraphLayer() const;
    bool hasProceduralMaterialSource(const std::vector<bool>& proceduralMaterialMask) const;
    uint32_t enabledLayerCount() const;
    uint32_t enabledGeometryLayerCount() const;
    float maxGeometryBound() const;
    float minGeometryWavelength() const;
    float maxGeometryLipschitz() const;
    bool effectiveGeometryActive() const;
    float effectiveGeometryBound() const;

    bool validate(size_t materialCount = 0,
                  size_t definitionGraphCount = 113,
                  size_t entryGraphCount = 8,
                  std::string* error = nullptr) const;
    uint64_t contentHash() const;

    void writeJson(JsonWriter& writer) const;
    static bool readJson(const geojson::Value& node, SurfaceEffectStack& out,
                         std::string* error = nullptr);
};
