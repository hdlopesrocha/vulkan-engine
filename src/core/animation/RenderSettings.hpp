#pragma once

#include <cstdint>
#include <string>

#include "src/core/animation/ImageFormat.hpp"
#include "src/core/animation/OutputMode.hpp"
#include "src/core/animation/RenderQualityPreset.hpp"
#include "src/core/animation/VideoCodec.hpp"

// Serializable export/render settings for a sequence (and project defaults).
// Quality overrides use sentinel values (-1 / false) meaning "leave the
// existing engine setting unchanged" so the renderer's own Settings remain the
// single owner of each value.
struct RenderSettings {
    OutputMode outputMode = OutputMode::ImageSequence;
    ImageFormat imageFormat = ImageFormat::Png;
    VideoCodec videoCodec = VideoCodec::H264;
    bool streamingEncode = false;
    bool keepImageSequence = true;

    uint32_t width = 1280;
    uint32_t height = 720;

    RenderQualityPreset qualityPreset = RenderQualityPreset::Standard;

    int temporalSamples = 1;
    bool motionBlur = false;
    float shutterAngleDeg = 180.0f;

    bool frameRangeAll = true;
    int frameStart = -1;  // -1 = first frame of the sequence
    int frameEnd = -1;    // -1 = last frame of the sequence

    std::string outputDirectory = "animation_output";
    std::string videoPath = "animation.mp4";
    std::string manifestPath = "manifest.json";

    int encoderQueueCapacity = 2;
    int readbackRingSize = 3;
    bool resume = true;
    bool overwriteExisting = false;

    bool cacheEnabled = false;

    // MP4 encoder settings.
    int crf = 18;
    int bitrateKbps = 0; // 0 = CRF quality mode; >0 = target bitrate
    std::string preset = "medium";
    bool audioEnabled = true;
    int audioBitrateKbps = 192;

    // Optional visual/debug output selection (DebugMode index; 0 = Beauty).
    int debugPass = 0;

    // Offline quality overrides applied on top of the existing engine Settings
    // for the render session, then restored. -1 / false = untouched.
    int overrideRaycastPixelSize = -1;
    int overrideSdfMaxSteps = -1;
    int overrideSdfSmokeSamples = -1;
    int overrideShadowMaxSteps = -1;
    int overrideVegetationRenderScalePercent = -1;
    int overrideCloudRaymarchSteps = -1;
    int overrideCloudLightSteps = -1;
    int overrideReflections = -1;   // -1 untouched, 0 off, 1 on
    int overrideRefractions = -1;
    int overrideShadows = -1;
    int overrideClouds = -1;
    int overrideVegetation = -1;
    int overrideRayMarching = -1;
};
