#pragma once

#include <cstddef>
#include <functional>
#include <vector>

#include "src/core/types/MaterialProperties.hpp"
#include "src/world/scenes/MusicAudioFrame.hpp"

namespace scene {

// Owns the application-global secondary-SDF pattern material range. MusicScene
// uses the first nine of the fourteen catalogue slots; this class is the one
// place that decides their direction/operation and the music modulation.
class SceneMaterialController {
public:
    // Uploads one material index to the GPU. The controller stays independent
    // of Vulkan/MaterialManager so scene code can be tested without a device.
    using UploadFn = std::function<void(size_t, const MaterialProperties&)>;

    SceneMaterialController(std::vector<MaterialProperties>& materials,
                            UploadFn upload);

    // First of the fourteen pattern material slots.
    void setPatternBase(size_t base) { patternBase_ = base; }
    size_t patternBase() const { return patternBase_; }

    // `musicScene` points the patterns along the MusicScene capsule axes and
    // enables the displacement operation; false restores the authored
    // catalogue defaults (intersection, vertical direction).
    void configurePatterns(bool musicScene);

    // Modulates the nine pattern materials from the current analysis frame.
    // No-op while the frame is not playing.
    void updateMusic(const MusicAudioFrame& frame);

private:
    std::vector<MaterialProperties>& materials_;
    UploadFn upload_;
    size_t patternBase_ = 0;
};

} // namespace scene
