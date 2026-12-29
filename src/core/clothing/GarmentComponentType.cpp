#include "src/core/clothing/GarmentComponentType.hpp"

#include <cstring>

const char* garmentComponentTypeKey(GarmentComponentType type) {
    switch (type) {
        case GarmentComponentType::TorsoShell: return "torso_shell";
        case GarmentComponentType::Sleeve: return "sleeve";
        case GarmentComponentType::Leg: return "leg";
        case GarmentComponentType::NeckOpening: return "neck_opening";
        case GarmentComponentType::FrontOpening: return "front_opening";
        case GarmentComponentType::Collar: return "collar";
        case GarmentComponentType::Cuff: return "cuff";
        case GarmentComponentType::Waistband: return "waistband";
        case GarmentComponentType::Hem: return "hem";
        case GarmentComponentType::Hood: return "hood";
        case GarmentComponentType::ShoeSole: return "shoe_sole";
        case GarmentComponentType::ShoeUpper: return "shoe_upper";
        case GarmentComponentType::ShoeShaft: return "shoe_shaft";
        case GarmentComponentType::BeltBand: return "belt_band";
        case GarmentComponentType::BeltBuckle: return "belt_buckle";
        case GarmentComponentType::HatCrown: return "hat_crown";
        case GarmentComponentType::HatBrim: return "hat_brim";
        case GarmentComponentType::GloveHand: return "glove_hand";
        case GarmentComponentType::ScarfLoop: return "scarf_loop";
        case GarmentComponentType::ButtonRow: return "button_row";
        case GarmentComponentType::PocketPatch: return "pocket_patch";
        case GarmentComponentType::Zipper: return "zipper";
        case GarmentComponentType::Count: break;
    }
    return "unknown";
}

const char* garmentComponentTypeDisplayName(GarmentComponentType type) {
    switch (type) {
        case GarmentComponentType::TorsoShell: return "Torso Shell";
        case GarmentComponentType::Sleeve: return "Sleeve";
        case GarmentComponentType::Leg: return "Leg";
        case GarmentComponentType::NeckOpening: return "Neck Opening";
        case GarmentComponentType::FrontOpening: return "Front Opening";
        case GarmentComponentType::Collar: return "Collar";
        case GarmentComponentType::Cuff: return "Cuff";
        case GarmentComponentType::Waistband: return "Waistband";
        case GarmentComponentType::Hem: return "Hem";
        case GarmentComponentType::Hood: return "Hood";
        case GarmentComponentType::ShoeSole: return "Shoe Sole";
        case GarmentComponentType::ShoeUpper: return "Shoe Upper";
        case GarmentComponentType::ShoeShaft: return "Shoe Shaft";
        case GarmentComponentType::BeltBand: return "Belt Band";
        case GarmentComponentType::BeltBuckle: return "Belt Buckle";
        case GarmentComponentType::HatCrown: return "Hat Crown";
        case GarmentComponentType::HatBrim: return "Hat Brim";
        case GarmentComponentType::GloveHand: return "Glove Hand";
        case GarmentComponentType::ScarfLoop: return "Scarf Loop";
        case GarmentComponentType::ButtonRow: return "Button Row";
        case GarmentComponentType::PocketPatch: return "Pocket Patch";
        case GarmentComponentType::Zipper: return "Zipper";
        case GarmentComponentType::Count: break;
    }
    return "Unknown";
}

bool garmentComponentTypeFromKey(const char* key, GarmentComponentType& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(GarmentComponentType::Count); ++i) {
        const auto type = static_cast<GarmentComponentType>(i);
        if (std::strcmp(garmentComponentTypeKey(type), key) == 0) {
            out = type;
            return true;
        }
    }
    return false;
}

bool garmentComponentIsCutOnly(GarmentComponentType type) {
    return type == GarmentComponentType::NeckOpening ||
           type == GarmentComponentType::FrontOpening;
}

bool garmentComponentIsPairedByDefault(GarmentComponentType type) {
    switch (type) {
        case GarmentComponentType::Sleeve:
        case GarmentComponentType::Leg:
        case GarmentComponentType::Cuff:
        case GarmentComponentType::ShoeSole:
        case GarmentComponentType::ShoeUpper:
        case GarmentComponentType::ShoeShaft:
        case GarmentComponentType::GloveHand:
        case GarmentComponentType::PocketPatch:
            return true;
        default:
            return false;
    }
}
