#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/core/animation/OverlayLayer.hpp"

// Deterministic CPU 2D overlay compositor for exported animation frames.
// Decodes image layers once with stb_image, rasterizes editable text layers
// once with stb_truetype, then alpha-blends every enabled layer over the final
// sRGB RGBA8 frame in bottom-to-top order with per-layer opacity.
class OverlayCompositor {
public:
    explicit OverlayCompositor(std::vector<OverlayLayer> layers);
    ~OverlayCompositor();

    OverlayCompositor(const OverlayCompositor&) = delete;
    OverlayCompositor& operator=(const OverlayCompositor&) = delete;

    // Loads/caches all enabled image and text layers. Returns false with a
    // descriptive error when a referenced file is missing or invalid.
    bool prepare(std::string* error = nullptr);

    // Composites the prepared layers over `rgba` (top-down RGBA8, width*height*4).
    // Safe to call per frame from the encoder worker after prepare().
    bool composite(std::vector<uint8_t>& rgba, uint32_t width, uint32_t height,
                   std::string* error = nullptr);

    bool empty() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
