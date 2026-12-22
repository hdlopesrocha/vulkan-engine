#pragma once

#include <cstdint>
#include <vector>

#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/core/types/BrushImage.hpp"
#include "src/core/types/MaterialProperties.hpp"

// Dedicated Surface Effects Lab material/stack setup shared by the app (which
// reserves material slots 254..286 before texture upload) and the generic
// `.vkscene` document builder. It contains no scene geometry: the lab objects
// and floor are authored in `assets/scenes/surface-effects-lab.vkscene`.
class SurfaceEffectLabSetup {
public:
    static constexpr uint32_t kBase = kSurfaceEffectLabMaterialBase;
    static constexpr int kColumns = 5;
    static constexpr int kRows = 6;
    static constexpr int kExtraSlots = 2;
    static constexpr int kSourceByColumn[kColumns] = {5, 7, 25, 12, 33};

    static int slotFor(int column, int row) { return column * kRows + row; }
    static int materialIndexForSlot(int slot) {
        return static_cast<int>(kBase) + slot;
    }

    static void configureLabMaterials(std::vector<MaterialProperties>& materials,
                                      std::vector<BrushImage>& brushMap);
    static void configureStacks(SurfaceEffectStore& store);
};
