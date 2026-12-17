#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ProceduralSdfGraph.hpp"
#include "ProceduralTextureQualityInfo.hpp"
#include "ProceduralTextureReferenceMap.hpp"
#include "ProceduralTextureSourceMetrics.hpp"
#include "ProceduralTextureStudioParameter.hpp"

// Complete authored definition of one of the 113 procedural textures. Each
// definition owns its individual SDF graph, reusable node parameters, material
// slots, reference-map provenance, source measurements, quality tier and
// validation result. GPU packing consumes only `graph`; the remaining data is
// authoring/validation/UI metadata.
struct ProceduralTextureStudioDefinition {
    uint32_t id = 0u;
    std::string name;
    std::string category;
    std::string subtype;
    std::string description;
    ProceduralTextureSourceMetrics source;
    ProceduralSdfGraph graph;
    std::array<ProceduralTextureReferenceMap, 5> referenceMaps;
    std::vector<ProceduralTextureStudioParameter> parameters;
    ProceduralTextureQualityInfo quality;
    uint64_t graphHash = 0u;
    std::string validationSummary;
};
