#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "src/core/animation/OverlayLayer.hpp"

// Deterministic CPU 2D overlay compositor for exported animation frames.
// Decodes image layers once with stb_image, rasterizes editable text layers
// once with stb_truetype, and opens Video layers through the optional FFmpeg
// reader (sequential RGBA frames at the sequence-local timeline time). Enabled
// layers are alpha-blended over the final sRGB RGBA8 frame in bottom-to-top
// order with per-layer opacity; Image/Video layers may apply a dominant-channel
// chroma key (green screen removal + spill suppression) before blending.
class OverlayCompositor {
public:
    explicit OverlayCompositor(std::vector<OverlayLayer> layers);
    ~OverlayCompositor();

    OverlayCompositor(const OverlayCompositor&) = delete;
    OverlayCompositor& operator=(const OverlayCompositor&) = delete;

    // Loads/caches all enabled image layers, opens video decoders and
    // rasterizes text overlays. Returns false with a descriptive error when a
    // referenced file is missing/invalid or FFmpeg is unavailable for video.
    bool prepare(std::string* error = nullptr);

    // Composites the prepared layers over `rgba` (top-down RGBA8,
    // width*height*4) at timeline time 0. Safe to call per frame from the
    // encoder worker after prepare().
    bool composite(std::vector<uint8_t>& rgba, uint32_t width, uint32_t height,
                   std::string* error = nullptr);

    // Timeline-aware overload: Video layers select the frame displayed at
    // `timeSeconds` (sequence-local seconds, looping or holding at the end).
    bool composite(std::vector<uint8_t>& rgba, uint32_t width, uint32_t height,
                   double timeSeconds, std::string* error = nullptr);

    bool empty() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
