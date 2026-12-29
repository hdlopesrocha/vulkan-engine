#pragma once

#include <cstdint>

// Layer classes define the default spatial ordering of garments on the body.
// Explicit priority and per-region relationships refine ordering; this is not
// a single global sort. Values append only.
enum class GarmentLayerClass : uint32_t {
    BaseInner = 0,
    InnerUpper,
    Mid,
    Outer,
    LowerBody,
    Footwear,
    Accessories,
    Count
};

// Coverage slots are bit flags used for slot-scoped replacement and
// compatibility validation. They are semantic body coverage masks, not layer
// order.
inline constexpr uint32_t kGarmentCoverSlotUpperTorso = 1u << 0;
inline constexpr uint32_t kGarmentCoverSlotArms = 1u << 1;
inline constexpr uint32_t kGarmentCoverSlotLowerBody = 1u << 2;
inline constexpr uint32_t kGarmentCoverSlotFeet = 1u << 3;
inline constexpr uint32_t kGarmentCoverSlotHead = 1u << 4;
inline constexpr uint32_t kGarmentCoverSlotNeck = 1u << 5;
inline constexpr uint32_t kGarmentCoverSlotWaist = 1u << 6;
inline constexpr uint32_t kGarmentCoverSlotHands = 1u << 7;
inline constexpr uint32_t kGarmentCoverSlotAll =
    kGarmentCoverSlotUpperTorso | kGarmentCoverSlotArms |
    kGarmentCoverSlotLowerBody | kGarmentCoverSlotFeet |
    kGarmentCoverSlotHead | kGarmentCoverSlotNeck |
    kGarmentCoverSlotWaist | kGarmentCoverSlotHands;

const char* garmentLayerClassKey(GarmentLayerClass layer);
const char* garmentLayerClassDisplayName(GarmentLayerClass layer);
bool garmentLayerClassFromKey(const char* key, GarmentLayerClass& out);
int garmentLayerDefaultPriority(GarmentLayerClass layer);
const char* garmentCoverageSlotKey(uint32_t slotBit);
bool garmentCoverageSlotFromKey(const char* key, uint32_t& outMask);
