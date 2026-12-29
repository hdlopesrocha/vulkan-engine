#pragma once

#include <cstdint>

// Standard inspection views for the Clothes Lab orbit camera.
enum class ClothesLabCameraView : uint32_t {
    ThreeQuarter = 0,
    Front,
    Side,
    Rear,
    CloseUpTorso,
    CloseUpWaist,
    CloseUpFeet,
    Count
};
const char* clothesLabCameraViewKey(ClothesLabCameraView view);
const char* clothesLabCameraViewDisplayName(ClothesLabCameraView view);
bool clothesLabCameraViewFromKey(const char* key, ClothesLabCameraView& out);
