#pragma once

#include <array>
#include <string>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/GeometryTemplateKey.hpp"
#include "src/core/io/GeoJsonValue.hpp"

// Persistent character definition: stable identity, proportional metadata,
// skeletal rest hierarchy, anatomical profile and per-region template
// references. It never holds octree/GPU/transient indices and round-trips
// through deterministic JSON. Older JSON documents without the anatomy block
// or granular region entries load with defaults.
class CharacterDefinition {
public:
    std::string id = "character.human.base";
    std::string name = "Human Walker";
    std::string ageProfile = "adult";
    float heightScale = 1.0f;
    CharacterSkeleton skeleton;
    CharacterAnatomyProfile anatomy;
    std::array<GeometryTemplateKey, kCharacterRegionCount> regionTemplates;
    std::array<bool, kCharacterRegionCount> regionVisible;

    CharacterDefinition();

    static CharacterDefinition defaultHuman();
    bool validate(std::string* error = nullptr) const;
    geojson::Value toJson() const;
    bool fromJson(const geojson::Value& node, std::string* error = nullptr);
    uint64_t contentHash() const;
};
