#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "src/core/clothing/GarmentCategory.hpp"
#include "src/core/clothing/GarmentComponent.hpp"
#include "src/core/clothing/GarmentFitParameters.hpp"
#include "src/core/clothing/GarmentFitProfile.hpp"
#include "src/core/clothing/GarmentLayer.hpp"
#include "src/core/clothing/GarmentMaterialSlot.hpp"
#include "src/core/clothing/GarmentSubcategory.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Persistent reusable garment definition (catalogue asset content). It stores
// authored metrics/components/material slots/layer/compatibility data only;
// never fitted/world geometry, GPU buffers, octree nodes or transient caches.
class GarmentDefinition {
public:
    static constexpr uint32_t kSchemaVersion = 1;

    std::string id;
    std::string name;
    std::string description;
    std::string designId;
    GarmentCategory category = GarmentCategory::UpperBody;
    GarmentSubcategory subcategory = GarmentSubcategory::TShirt;
    uint32_t schemaVersion = kSchemaVersion;

    std::vector<std::string> attachmentRegions;
    GarmentLayerClass layerClass = GarmentLayerClass::InnerUpper;
    int layerPriority = 20;
    uint32_t coverageMask = kGarmentCoverSlotUpperTorso;
    std::vector<GarmentLayerClass> compatibleLayers;

    GarmentFitProfile defaultFitProfile = GarmentFitProfile::Regular;
    GarmentFitParameters defaultFit = GarmentFitParameters::forProfile(
        GarmentFitProfile::Regular);
    std::vector<GarmentFitProfile> supportedFitProfiles{GarmentFitProfile::Fitted,
        GarmentFitProfile::Regular, GarmentFitProfile::Loose,
        GarmentFitProfile::Oversized};

    std::vector<GarmentMaterialSlot> materialSlots;
    std::vector<GarmentComponent> components;

    std::map<std::string, std::vector<std::string>> variations;
    std::vector<std::string> tags;
    std::vector<std::string> requiresTags;
    std::vector<std::string> conflictsTags;
    std::vector<std::string> supportedBodies{"reference_human"};
    geojson::Value extraFields;

    const GarmentMaterialSlot* findMaterialSlot(const std::string& slot) const;
    GarmentMaterialSlot* findMaterialSlot(const std::string& slot);
    const GarmentComponent* findComponent(const std::string& componentId) const;
    GarmentComponent* findComponent(const std::string& componentId);
    bool supportsFit(GarmentFitProfile profile) const;
    std::vector<std::string> availableMaterialProfiles() const;

    void sanitize();
    bool validate(std::string* error = nullptr) const;

    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    uint64_t contentHash() const;
};
