#pragma once

#include <cstdint>
#include <string_view>

#include "src/geometry/procedural/ProceduralTextureEntry.hpp"

// Dedicated, append-only Football Stadium procedural material profiles.
// The 113 source-catalogue slots (0..112) stay untouched; stadium profiles
// occupy slots 113..157 from assets/materials/stadium.vkprocedural. The
// loader returns stable pointers into the cached document; the CPU settings,
// packer, material table and scene-program validators share this one source
// of truth.
class StadiumMaterialProfiles {
public:
    static constexpr uint32_t kBaseSlot = 113u;
    static constexpr uint32_t kProfileCount = 54u;
    static constexpr uint32_t kSlotCount = kBaseSlot + kProfileCount;

    static bool validSlot(uint32_t slot) {
        return slot >= kBaseSlot && slot < kSlotCount;
    }

    // nullptr when slot is outside the appended stadium range or the document
    // could not be loaded.
    static const ProceduralTextureEntry* entry(uint32_t slot);
    // Finds the appended slot for an authored profile name; false when absent.
    static bool findSlot(std::string_view name, uint32_t& slot);
    // Human-readable profile name for diagnostics (empty when invalid).
    static const char* profileName(uint32_t slot);
    // True when the stadium profile document loaded without validation errors.
    static bool available();
};
