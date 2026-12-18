#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/geometry/procedural/ProceduralSdfGraph.hpp"

// Result of CPU-side static graph validation (authoring/compilation only).
// Counts feed the studio definition quality record; errors/warnings feed the
// node editor and tests.
struct ProceduralSdfGraphValidation {
    bool valid = false;
    bool complete = false;  // has geometry + multi-scale noise + realism/material
    uint32_t nodeCount = 0;
    uint32_t enabledNodes = 0;
    uint32_t domainNodes = 0;
    uint32_t geometryNodes = 0;
    uint32_t noiseNodes = 0;
    uint32_t csgNodes = 0;
    uint32_t displacementNodes = 0;
    uint32_t realismNodes = 0;
    uint32_t materialNodes = 0;
    uint32_t scaleLevels = 0;  // bitmask of macro/medium/micro coverage
    uint32_t uniqueMaterials = 0;
    float qualityScore = 0.0f;
    std::vector<std::string> errors;
    std::vector<std::string> warnings;
};

bool validateProceduralSdfGraph(const ProceduralSdfGraph& graph,
                                ProceduralSdfGraphValidation* out = nullptr);
