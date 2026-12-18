#include "src/app/scenes/SceneMaterialController.hpp"

#include "src/world/scenes/MusicAudioFrame.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <utility>

#include "src/core/types/SecondarySdfPattern.hpp"

namespace scene {

SceneMaterialController::SceneMaterialController(
    std::vector<MaterialProperties>& materials, UploadFn upload)
    : materials_(materials), upload_(std::move(upload)) {}

void SceneMaterialController::configurePatterns(bool musicScene) {
    if (materials_.empty()) return;
    if (patternBase_ + secondary_sdf::kCount - 1 > materials_.size()) return;
    for (int i = 0; i < secondary_sdf::kCount - 1; ++i) {
        const size_t index = patternBase_ + static_cast<size_t>(i);
        MaterialProperties& mat = materials_[index];
        mat.mappingMode = true;
        mat.textureIndex = 6; // neutral linoleum: the pattern relief is readable
        mat.displacementPattern = i + 1;
        // Catalogue scenes use the live animated 3D cell field for slot 3,
        // which keeps the cells solid and carves the borders. MusicScene keeps
        // the 2D displacing Voronoi so the audio can modulate that capsule
        // like the other eight slots.
        mat.voronoiGeometric = (i == 3) && !musicScene;
        mat.displacementPatternRepeat = 48.0f;
        mat.displacementSegmentTime = 0.0f;
        mat.displacementPatternRadius = 16.0f;
        mat.displacementPatternHeight = 36.0f;
        mat.displacementPatternTopRadius = 0.0f;
        mat.displacementPatternVariation = 0.15f;
        mat.displacementPatternAxis = glm::vec3(0.0f, 1.0f, 0.0f);
        mat.displacementPatternAxisMode = 0;
        mat.displacementPatternCaps = true;
        mat.displacementPatternTarget = 0;
        mat.displacementPatternBlend = 0.0f;
        mat.displacementPatternBlendEasing = 1.0f;
        mat.displacementPatternBlendRamp = 0.0f;
        mat.displacementPatternBlendRampOffset = 0.0f;
        mat.displacementPatternBlendRampLength = 0.0f;
        mat.displacementPatternTargetRadius = mat.displacementPatternRadius;
        mat.displacementPatternTargetHeight = mat.displacementPatternHeight;
        mat.displacementPatternTargetTopRadius = mat.displacementPatternTopRadius;
        mat.reflectionStrength = 0.05f;
        if (musicScene) {
            // Horizontal capsules: the secondary SDF axis follows the capsule
            // length. Slots 4 and 8 paint the two Z-aligned capsules; the
            // rest are X-aligned.
            mat.displacementPatternOperation = SecondarySdfOperation::Displace;
            mat.displacementPatternDisplacement = 10.0f;
            mat.displacementSegmentVelocity =
                (i == 4 || i == 8) ? glm::vec3(0.0f, 0.0f, 48.0f)
                                   : glm::vec3(48.0f, 0.0f, 0.0f);
            mat.displacementSegmentIntensity = 1.0f;
            mat.displacementStrength = 1.0f;
        } else {
            // Authored catalogue defaults (SceneMaterialTable pattern block).
            mat.displacementPatternOperation = SecondarySdfOperation::Intersection;
            mat.displacementPatternDisplacement = 4.0f;
            mat.displacementSegmentVelocity = glm::vec3(0.0f, 48.0f, 0.0f);
            mat.displacementSegmentIntensity = 1.0f;
            mat.displacementStrength = 1.0f;
        }
        if (upload_) upload_(index, mat);
    }
    std::cout << "[SceneMaterialController] secondary-SDF pattern materials: "
              << (musicScene ? "music scene" : "catalogue defaults") << "\n";
}

void SceneMaterialController::updateMusic(const MusicAudioFrame& frame) {
    if (materials_.empty()) return;
    if (patternBase_ + 9 > materials_.size()) return;

    const float energies[3] = {frame.bass, frame.mid, frame.high};
    const float beat = frame.playing
        ? std::clamp(frame.beat, 0.0f, 1.0f) : 0.0f;
    const float loudness = frame.playing
        ? std::clamp(frame.amplitude, 0.0f, 1.0f) : 0.0f;

    for (int i = 0; i < 9; ++i) {
        const size_t index = patternBase_ + static_cast<size_t>(i);
        MaterialProperties& mat = materials_[index];
        // Rotate bass/mid/high across the nine slots; the capsules painted
        // with each slot react to its own band.
        const float band = std::clamp(
            energies[i % 3] * (0.35f + 0.65f * loudness), 0.0f, 1.0f);
        const float drive = frame.playing
            ? std::clamp(band * 1.25f + 0.35f * beat, 0.0f, 1.0f) : 0.0f;
        const float displacement = 2.0f + 8.0f * drive;
        const float intensity = frame.playing ? (0.2f + 0.8f * drive) : 0.0f;
        if (std::abs(mat.displacementPatternDisplacement - displacement) < 0.01f &&
            std::abs(mat.displacementSegmentIntensity - intensity) < 0.005f) {
            continue;
        }
        mat.displacementPatternDisplacement = displacement;
        mat.displacementSegmentIntensity = intensity;
        if (upload_) upload_(index, mat);
    }
}

} // namespace scene
