#pragma once

#include <cstdint>

// Reusable procedural garment component types. Values append only; string keys
// are persisted in garment documents.
enum class GarmentComponentType : uint32_t {
    TorsoShell = 0,
    Sleeve,
    Leg,
    NeckOpening,
    FrontOpening,
    Collar,
    Cuff,
    Waistband,
    Hem,
    Hood,
    ShoeSole,
    ShoeUpper,
    ShoeShaft,
    BeltBand,
    BeltBuckle,
    HatCrown,
    HatBrim,
    GloveHand,
    ScarfLoop,
    ButtonRow,
    PocketPatch,
    Zipper,
    // Advanced construction details (append-only; persistent string keys).
    Seam,
    Panel,
    Fold,
    Pleat,
    Drawstring,
    BeltLoop,
    Lapel,
    ShoeTongue,
    ShoeLace,
    ShoeToeCap,
    ShoeHeel,
    ShoePanel,
    Count
};

const char* garmentComponentTypeKey(GarmentComponentType type);
const char* garmentComponentTypeDisplayName(GarmentComponentType type);
bool garmentComponentTypeFromKey(const char* key, GarmentComponentType& out);
bool garmentComponentIsCutOnly(GarmentComponentType type);
bool garmentComponentIsPairedByDefault(GarmentComponentType type);
