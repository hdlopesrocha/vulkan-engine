#pragma once

#include <cstdint>
#include <string>

// Provenance record for one of the five source reference maps of a pack.
// Studio definitions always list COLOR/HEIGHT/NORMAL/OCC/ROUGH even when an
// anomalous/degenerate map is superseded by authored SDF geometry.
struct ProceduralTextureReferenceMap {
    std::string mapName;
    std::string relativePath;
    std::string role;
    std::string channelSemantics;
    uint32_t width = 1024u;
    uint32_t height = 1024u;
    bool present = true;
    bool derivedFromSpec = false;
    bool generatedFallback = false;
    bool anomaly = false;
    std::string note;
};
