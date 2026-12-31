#pragma once

#include <cstdint>
#include <string_view>

#include "src/geometry/procedural/ProceduralTextureEntry.hpp"

// Dedicated, append-only Football Stadium procedural material profiles.
// The 113 source-catalogue slots (0..112) stay untouched. The authored
// stadium profile document uses append-only profile slots 113..166, while the
// engine's material/brush table already uses 113..145 for terrain mixers and
// 146..198 for paint/video/extra/pattern slots. Stadium models therefore use
// the dedicated free material slots 199..252; the mapping below is one-to-one
// and keeps every CPU/GPU material index disjoint from the terrain-mix
// namespace. The loader returns stable pointers into the cached document; the
// CPU settings, packer, material table and scene-program validators share this
// one source of truth.
class StadiumMaterialProfiles {
public:
    static constexpr uint32_t kSourceCount = 113u;
    // Canonical profile slots in assets/materials/stadium.vkprocedural.
    static constexpr uint32_t kBaseSlot = kSourceCount;              // 113
    static constexpr uint32_t kProfileCount = 54u;
    static constexpr uint32_t kSlotCount = kBaseSlot + kProfileCount; // 167
    // Dedicated material/brush slots (unused placeholders between the video
    // cube slot 198 and the reserved Lab slot 253).
    static constexpr uint32_t kMaterialBase = 199u;
    static constexpr uint32_t kMaterialSlotCount = kProfileCount;
    static constexpr uint32_t kMaterialSlotLimit =
        kMaterialBase + kMaterialSlotCount;                           // 253

    // True for a canonical stadium profile slot (113..166).
    static bool validSlot(uint32_t slot) {
        return slot >= kBaseSlot && slot < kSlotCount;
    }

    // True for a dedicated stadium material/brush base (199..252).
    static bool validMaterialBase(uint32_t base) {
        return base >= kMaterialBase && base < kMaterialSlotLimit;
    }

    // True for any material base a model may reference: the 113 source bases
    // or a dedicated stadium material base. The terrain-mix and paint/video
    // ranges 113..198 are deliberately excluded.
    static bool isSupportedMaterialBase(uint32_t base) {
        return base < kSourceCount || validMaterialBase(base);
    }

    // One-to-one profile-slot <-> material-base mapping (0 when invalid).
    static uint32_t profileSlotForMaterialBase(uint32_t base) {
        return validMaterialBase(base)
                   ? kBaseSlot + (base - kMaterialBase)
                   : 0u;
    }
    static uint32_t materialBaseForProfileSlot(uint32_t slot) {
        return validSlot(slot) ? kMaterialBase + (slot - kBaseSlot) : 0u;
    }

    // nullptr when slot is outside the appended stadium range or the document
    // could not be loaded.
    static const ProceduralTextureEntry* entry(uint32_t slot);
    // Resolves a dedicated material base (199..252) to the same profile entry.
    static const ProceduralTextureEntry* entryForMaterialBase(uint32_t base);
    // Finds the canonical profile slot for an authored profile name.
    static bool findSlot(std::string_view name, uint32_t& slot);
    // Finds the dedicated material base for an authored profile name.
    static bool findMaterialBase(std::string_view name, uint32_t& base);
    // Human-readable profile name for diagnostics (empty when invalid).
    static const char* profileName(uint32_t slot);
    static const char* profileNameForMaterialBase(uint32_t base);
    // True when the stadium profile document loaded without validation errors.
    static bool available();
};
