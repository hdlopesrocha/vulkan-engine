#include "src/app/controllers/MatrixSphereRuntime.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

#include "src/world/scenes/document/SceneDocument.hpp"

bool MatrixSphereRuntime::configure(const SceneDocument* document) {
    settings_ = MatrixSphereSettings{};
    if (document) {
        const auto* node = document->sceneConfiguration.find("matrixSphere");
        if (node && node->isObject()) {
            std::string error;
            MatrixSphereSettings parsed;
            if (MatrixSphereSettings::readJson(*node, parsed, &error)) {
                settings_ = parsed;
            } else {
                std::cerr << "[MatrixSphere] scene matrixSphere configuration "
                             "invalid (" << error << "); using defaults"
                          << std::endl;
            }
        }
    }
    auto envFlag = [](const char* name) {
        const char* v = std::getenv(name);
        return v && *v && std::atoi(v) != 0;
    };
    if (envFlag("VULKAN_MATRIX_DISABLE_SHADOWS"))
        settings_.glyphShadowsEnabled = false;
    if (envFlag("VULKAN_MATRIX_DISABLE_FLARE"))
        settings_.lensFlareEnabled = false;
    if (envFlag("VULKAN_MATRIX_DISABLE_GLYPHS")) {
        settings_.rainBrightness = 0.0f;
        settings_.glyphShadowsEnabled = false;
        settings_.glyphShadowBetweenSymbols = false;
    }
    settings_.clamp();
    rain_.reconfigure(settings_);
    settingsHash_ = settings_.contentHash();
    hasAppliedSettings_ = true;
    timeSeconds_ = 0.0;
    configuredDocument_ = document;
    configured_ = true;
    std::cout << "[MatrixSphere] configured radius=" << settings_.sphereRadius
              << " streams=" << rain_.streamCount()
              << " chars=" << rain_.charsPerStream()
              << " glyphs=" << rain_.glyphCount()
              << " shadowRes=" << settings_.glyphShadowResolution
              << " orbit=" << settings_.cameraOrbitDegrees
              << " pushIn=" << settings_.cameraPushIn
              << " fov=" << settings_.cameraFovDegrees << std::endl;
    return true;
}

void MatrixSphereRuntime::clearConfiguration() {
    configured_ = false;
    configuredDocument_ = nullptr;
    hasAppliedSettings_ = false;
}

void MatrixSphereRuntime::applySettings(const MatrixSphereSettings& input,
                                        double timeSeconds) {
    MatrixSphereSettings next = input;
    next.clamp();
    const uint64_t nextHash = next.contentHash();
    if (!hasAppliedSettings_ || nextHash != settingsHash_) {
        settings_ = next;
        rain_.reconfigure(settings_);
        settingsHash_ = nextHash;
        hasAppliedSettings_ = true;
        configured_ = true;
        configuredDocument_ = nullptr;
        std::cout << "[MatrixSphere] applied radius=" << settings_.sphereRadius
                  << " streams=" << rain_.streamCount()
                  << " glyphs=" << rain_.glyphCount()
                  << " shadows=" << (settings_.glyphShadowsEnabled ? 1 : 0)
                  << " x" << settings_.glyphShadowResolution
                  << " flare=" << (settings_.lensFlareEnabled ? 1 : 0)
                  << std::endl;
    } else {
        // Equal logical content: keep the existing stream table untouched so
        // per-frame playback never rebuilds glyph descriptors.
        settings_ = next;
        configured_ = true;
    }
    timeSeconds_ = timeSeconds;
}

void MatrixSphereRuntime::update(double timeSeconds) {
    if (!hasAppliedSettings_) {
        settings_ = MatrixSphereSettings{};
        settings_.clamp();
        rain_.reconfigure(settings_);
        settingsHash_ = settings_.contentHash();
        hasAppliedSettings_ = true;
    }
    timeSeconds_ = timeSeconds;
}
