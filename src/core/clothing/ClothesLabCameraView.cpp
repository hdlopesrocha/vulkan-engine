#include "src/core/clothing/ClothesLabCameraView.hpp"

#include <cstring>

const char* clothesLabCameraViewKey(ClothesLabCameraView view) {
    switch (view) {
        case ClothesLabCameraView::ThreeQuarter: return "three_quarter";
        case ClothesLabCameraView::Front: return "front";
        case ClothesLabCameraView::Side: return "side";
        case ClothesLabCameraView::Rear: return "rear";
        case ClothesLabCameraView::CloseUpTorso: return "closeup_torso";
        case ClothesLabCameraView::CloseUpWaist: return "closeup_waist";
        case ClothesLabCameraView::CloseUpFeet: return "closeup_feet";
        case ClothesLabCameraView::Count: break;
    }
    return "unknown";
}

const char* clothesLabCameraViewDisplayName(ClothesLabCameraView view) {
    switch (view) {
        case ClothesLabCameraView::ThreeQuarter: return "Three-Quarter";
        case ClothesLabCameraView::Front: return "Front";
        case ClothesLabCameraView::Side: return "Side";
        case ClothesLabCameraView::Rear: return "Rear";
        case ClothesLabCameraView::CloseUpTorso: return "Torso Close-Up";
        case ClothesLabCameraView::CloseUpWaist: return "Waist Close-Up";
        case ClothesLabCameraView::CloseUpFeet: return "Footwear Close-Up";
        case ClothesLabCameraView::Count: break;
    }
    return "Unknown";
}

bool clothesLabCameraViewFromKey(const char* key, ClothesLabCameraView& out) {
    if (!key) return false;
    for (uint32_t i = 0;
         i < static_cast<uint32_t>(ClothesLabCameraView::Count); ++i) {
        const auto view = static_cast<ClothesLabCameraView>(i);
        if (std::strcmp(clothesLabCameraViewKey(view), key) == 0) {
            out = view;
            return true;
        }
    }
    return false;
}
