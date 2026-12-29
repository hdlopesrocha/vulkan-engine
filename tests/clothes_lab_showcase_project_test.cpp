// CPU contract test for Phase 10 ClothesLabShowcaseProject: canonical 4.0 s
// and optional 8.0 s Animation Studio projects, camera timeline keys,
// deterministic serialization/reload, render settings and autotest modes.
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <unordered_map>

#include "src/app/controllers/ClothesLabShowcaseProject.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationSequence.hpp"
#include "src/core/animation/AnimationTrack.hpp"
#include "src/core/animation/AnimationValue.hpp"
#include "tests/clothes_lab_test_support.hpp"

using namespace std;

static bool finiteVec(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

static void testRenderSettings() {
    RenderSettings rs = ClothesLabShowcaseProject::defaultRenderSettings("out", false);
    clothesCheck(rs.width == 1280u && rs.height == 720u,
                 "canonical showcase default is 1280x720");
    clothesCheck(rs.outputMode == OutputMode::Mp4 &&
                     rs.videoCodec == VideoCodec::H264 && rs.audioEnabled == false,
                 "canonical showcase exports silent H.264 MP4");
    clothesCheck(rs.videoPath == ClothesLabShowcaseProject::kVideoFileName &&
                     string(rs.videoPath) == "clothes_lab_showcase_4s.mp4" &&
                     rs.outputDirectory == "out",
                 "canonical video filename/output directory set");
    clothesCheck(rs.qualityPreset == RenderQualityPreset::Custom &&
                     rs.overrideRayMarching == -1 && rs.overrideShadows == -1 &&
                     rs.overrideReflections == -1 && rs.overrideClouds == -1 &&
                     rs.frameRangeAll && rs.keepImageSequence == false,
                 "default settings preserve Maximum preset via -1 overrides");
    RenderSettings ext = ClothesLabShowcaseProject::defaultRenderSettings("out", true);
    clothesCheck(ext.videoPath == ClothesLabShowcaseProject::kExtendedVideoFileName &&
                     string(ext.videoPath) == "clothes_lab_showcase_8s.mp4",
                 "optional extended video filename set");
    clothesCheck(ClothesLabShowcaseProject::isAutotestMode("clothes_lab_showcase") &&
                     ClothesLabShowcaseProject::isAutotestMode("clothes-lab-showcase") &&
                     ClothesLabShowcaseProject::isAutotestMode("clothes_lab_showcase_extended") &&
                     !ClothesLabShowcaseProject::isAutotestMode("other"),
                 "autotest aliases recognized");
    clothesCheck(!ClothesLabShowcaseProject::isExtendedMode("clothes_lab_showcase") &&
                     ClothesLabShowcaseProject::isExtendedMode("clothes_lab_showcase_extended") &&
                     ClothesLabShowcaseProject::isExtendedMode("clothes-lab-showcase-extended"),
                 "extended mode distinguishes optional 8s edit");
}

static void testShowcaseProjectTimeline(bool extended) {
    const string scenePath = "assets/scenes/clothes-lab-showcase.vkscene";
    RenderSettings rs =
        ClothesLabShowcaseProject::defaultRenderSettings("out", extended);
    AnimationProject project = ClothesLabShowcaseProject::buildProject(
        scenePath, nullptr, rs, extended);
    const double duration = extended
        ? ClothesLabShowcaseProject::kExtendedDurationSeconds
        : ClothesLabShowcaseProject::kDurationSeconds;
    const int frames = extended ? ClothesLabShowcaseProject::kExtendedFrameCount
                                : ClothesLabShowcaseProject::kFrameCount;
    clothesCheck(std::abs(project.durationSeconds - duration) < 1e-9,
                 string(extended ? "extended" : "canonical") +
                     " project duration exact");
    clothesCheck(std::abs(project.frameRate() - 30.0) < 1e-9 &&
                     frames == static_cast<int>(std::llround(duration * 30.0)),
                 "project runs at 30 FPS with correct frame count");
    clothesCheck(project.name == (extended
                     ? ClothesLabShowcaseProject::kExtendedProjectName
                     : ClothesLabShowcaseProject::kProjectName),
                 "project name matches canonical/extended identity");
    clothesCheck(!project.description.empty() &&
                     project.description.find("Clothes Lab") != string::npos,
                 "project description documents Clothes Lab showcase");
    clothesCheck(project.sequences.size() == 1u,
                 "single showcase sequence");
    if (project.sequences.empty()) return;
    const AnimationSequence& seq = project.sequences[0];
    clothesCheck(seq.name == (extended ? ClothesLabShowcaseProject::kExtendedSequenceName
                                       : ClothesLabShowcaseProject::kSequenceName),
                 "sequence name matches mode");
    clothesCheck(std::abs(seq.durationSeconds - duration) < 1e-9,
                 "sequence duration matches project duration");
    clothesCheck(std::abs(seq.renderSettings.width - 1280.0) < 1e-9 &&
                     std::abs(seq.renderSettings.height - 720.0) < 1e-9,
                 "sequence render settings carry 1280x720");
    clothesCheck(seq.overlayLayers.size() == 1u &&
                     seq.overlayLayers[0].id == "branding-banner",
                 "showcase retains standard branding overlay layer");
    clothesCheck(seq.camera.showPath && seq.camera.lookAtTargetActive,
                 "showcase camera path/look-at metadata enabled");
    const AnimationTrack* pos = seq.findTrack("camera.position");
    const AnimationTrack* tgt = seq.findTrack("camera.target");
    const AnimationTrack* fov = seq.findTrack("camera.fov");
    const AnimationTrack* roll = seq.findTrack("camera.roll");
    clothesCheck(pos && tgt && fov && roll && pos->keyframes.size() >= 9u &&
                     tgt->keyframes.size() >= 8u && fov->keyframes.size() >= 5u &&
                     roll->keyframes.size() >= 1u,
                 "all camera tracks created with keyed timeline");
    if (!pos || !tgt || !fov || !roll) return;
    double prevTime = -1.0;
    bool ordered = true;
    for (const AnimationKeyframe& k : pos->keyframes) {
        if (k.timeSeconds < prevTime - 1e-9 || k.timeSeconds < 0.0 ||
            k.timeSeconds > duration + 1e-9)
            ordered = false;
        prevTime = k.timeSeconds;
        if (k.timeSeconds > duration + 1e-9) ordered = false;
    }
    clothesCheck(ordered && std::abs(pos->keyframes.front().timeSeconds) < 1e-9 &&
                     std::abs(pos->keyframes.back().timeSeconds - duration) < 1e-9,
                 "camera position keyframes span exactly [0, duration] in order");
    for (double t : {0.0, 0.25, 0.5, 1.0, 1.5, 2.0, 2.5, 3.0, 3.5, duration}) {
        AnimationValue pv, tv, fv, rv;
        const bool havePos = pos->evaluate(t, pv);
        const bool haveTgt = tgt->evaluate(t, tv);
        const bool haveFov = fov->evaluate(t, fv);
        const bool haveRoll = roll->evaluate(t, rv);
        clothesCheck(havePos && haveTgt && haveFov && haveRoll &&
                         finiteVec(pv.vec3()) && finiteVec(tv.vec3()) &&
                         std::isfinite(fv.v.x) &&
                         fv.v.x > 20.0f && fv.v.x < 70.0f &&
                         std::isfinite(rv.v.x),
                     "camera tracks evaluate finite pose/fov at t=" +
                         to_string(t));
        if (havePos && haveTgt)
            clothesCheck(glm::distance(pv.vec3(), tv.vec3()) > 0.3f &&
                             glm::distance(pv.vec3(), tv.vec3()) < 5.0f,
                         "camera stays outside and close to subject at t=" +
                             to_string(t));
    }
    // Close-up segment reaches 36 degree framing around 2.0-2.5 s canonical.
    AnimationValue closeFov;
    const double closeTime = extended ? 3.4 : 2.1;
    clothesCheck(fov->evaluate(closeTime, closeFov) &&
                     closeFov.v.x < 38.0f &&
                     closeFov.v.x > 34.0f,
                 "material close-up uses tighter 36-degree FOV");
    // Deterministic build and project serialization round-trip.
    AnimationProject second = ClothesLabShowcaseProject::buildProject(
        scenePath, nullptr, rs, extended);
    clothesCheck(second.contentHash() == project.contentHash(),
                 "showcase project build deterministic/content-hash stable");
    const string serialized = project.serialize();
    AnimationProject restored;
    string error;
    clothesCheck(restored.deserialize(serialized, &error),
                 "showcase project serializes/deserializes: " + error);
    clothesCheck(restored.sequences.size() == 1u &&
                     std::abs(restored.durationSeconds - duration) < 1e-9 &&
                     restored.contentHash() == project.contentHash(),
                 "serialized showcase project round-trips identically");
    clothesCheck(serialized.find("clothes_lab_showcase_4s.mp4") != string::npos ||
                     serialized.find("clothes_lab_showcase_8s.mp4") != string::npos,
                 "serialized project carries correct video filename");
    // Resolution override support.
    RenderSettings hd = ClothesLabShowcaseProject::defaultRenderSettings("out", extended);
    hd.width = 1920;
    hd.height = 1080;
    AnimationProject hdProject = ClothesLabShowcaseProject::buildProject(
        scenePath, nullptr, hd, extended);
    clothesCheck(hdProject.sequences.size() == 1u &&
                     hdProject.sequences[0].renderSettings.width == 1920u &&
                     hdProject.sequences[0].renderSettings.height == 1080u &&
                     std::abs(hdProject.durationSeconds - duration) < 1e-9,
                 "resolution override preserves exact duration/frame rate");
    clothesCheck(project.sceneRecipe.sceneType ==
                     ClothesLabShowcaseProject::kSceneTypeId &&
                     project.sceneReferencePath() == scenePath,
                 "project references the dedicated Clothes Lab showcase scene");
    clothesCheck(project.sceneRecipe.requiredFeatures.size() >= 4u &&
                     std::find(project.sceneRecipe.requiredFeatures.begin(),
                               project.sceneRecipe.requiredFeatures.end(),
                               "human-character") !=
                         project.sceneRecipe.requiredFeatures.end(),
                 "project recipe carries character/SDF required features");
}

int main() {
    testRenderSettings();
    testShowcaseProjectTimeline(false);
    testShowcaseProjectTimeline(true);
    clothesCheck(ClothesLabShowcaseProject::kFrameCount == 120 &&
                     ClothesLabShowcaseProject::kExtendedFrameCount == 240 &&
                     ClothesLabShowcaseProject::kFrameRate == 30,
                 "canonical 4.0s is 120 frames and extended 8.0s is 240 at 30fps");
    std::cout << (gClothesFailures == 0 ? "PASS" : "FAIL") << ": "
              << gClothesChecks << " checks, " << gClothesFailures
              << " failures\n";
    return gClothesFailures == 0 ? 0 : 1;
}
