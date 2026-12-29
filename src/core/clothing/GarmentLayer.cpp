#include "src/core/clothing/GarmentLayer.hpp"

#include <cstring>

const char* garmentLayerClassKey(GarmentLayerClass layer) {
    switch (layer) {
        case GarmentLayerClass::BaseInner: return "base_inner";
        case GarmentLayerClass::InnerUpper: return "inner_upper";
        case GarmentLayerClass::Mid: return "mid";
        case GarmentLayerClass::Outer: return "outer";
        case GarmentLayerClass::LowerBody: return "lower_body";
        case GarmentLayerClass::Footwear: return "footwear";
        case GarmentLayerClass::Accessories: return "accessories";
        case GarmentLayerClass::Count: break;
    }
    return "unknown";
}

const char* garmentLayerClassDisplayName(GarmentLayerClass layer) {
    switch (layer) {
        case GarmentLayerClass::BaseInner: return "Base / Undershirt";
        case GarmentLayerClass::InnerUpper: return "Inner Upper Body";
        case GarmentLayerClass::Mid: return "Mid Layer";
        case GarmentLayerClass::Outer: return "Outer Layer";
        case GarmentLayerClass::LowerBody: return "Lower Body";
        case GarmentLayerClass::Footwear: return "Footwear";
        case GarmentLayerClass::Accessories: return "Accessories";
        case GarmentLayerClass::Count: break;
    }
    return "Unknown";
}

bool garmentLayerClassFromKey(const char* key, GarmentLayerClass& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentLayerClass::Count); ++i) {
        const auto layer = static_cast<GarmentLayerClass>(i);
        if (std::strcmp(garmentLayerClassKey(layer), key) == 0) {
            out = layer;
            return true;
        }
    }
    return false;
}

int garmentLayerDefaultPriority(GarmentLayerClass layer) {
    switch (layer) {
        case GarmentLayerClass::BaseInner: return 10;
        case GarmentLayerClass::InnerUpper: return 20;
        case GarmentLayerClass::Mid: return 30;
        case GarmentLayerClass::Outer: return 40;
        case GarmentLayerClass::LowerBody: return 20;
        case GarmentLayerClass::Footwear: return 30;
        case GarmentLayerClass::Accessories: return 50;
        case GarmentLayerClass::Count: break;
    }
    return 0;
}

const char* garmentCoverageSlotKey(uint32_t slotBit) {
    switch (slotBit) {
        case kGarmentCoverSlotUpperTorso: return "upper_torso";
        case kGarmentCoverSlotArms: return "arms";
        case kGarmentCoverSlotLowerBody: return "lower_body";
        case kGarmentCoverSlotFeet: return "feet";
        case kGarmentCoverSlotHead: return "head";
        case kGarmentCoverSlotNeck: return "neck";
        case kGarmentCoverSlotWaist: return "waist";
        case kGarmentCoverSlotHands: return "hands";
        default: break;
    }
    return "unknown";
}

bool garmentCoverageSlotFromKey(const char* key, uint32_t& outMask) {
    if (!key) return false;
    static const uint32_t kSlots[] = {
        kGarmentCoverSlotUpperTorso, kGarmentCoverSlotArms,
        kGarmentCoverSlotLowerBody, kGarmentCoverSlotFeet,
        kGarmentCoverSlotHead, kGarmentCoverSlotNeck,
        kGarmentCoverSlotWaist, kGarmentCoverSlotHands};
    for (uint32_t slot : kSlots) {
        if (std::strcmp(garmentCoverageSlotKey(slot), key) == 0) {
            outMask |= slot;
            return true;
        }
    }
    return false;
}
