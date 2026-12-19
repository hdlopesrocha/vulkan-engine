// CPU tests for the offline render manifest and resume identity handling.
// Build/run via scripts/test_animation_studio.sh.
#include <cstdio>
#include <filesystem>
#include <string>

#include "src/render/offline/RenderManifest.hpp"

namespace {

int gChecks = 0;
int gFailures = 0;

void check(bool condition, const char* what) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        std::fprintf(stderr, "FAIL: %s\n", what);
    }
}

RenderManifest makeManifest() {
    RenderManifest m;
    m.projectName = "Manifest Test";
    m.sceneIdentity = "Scene|path";
    m.projectHash = 18446744073709551000ull; // > 2^63: tests string encoding
    m.settingsHash = 12345678901234567890ull; // > 2^53: tests exact round-trip
    m.sceneVersion = 77;
    m.frameRateNumerator = 30000;
    m.frameRateDenominator = 1001;
    m.width = 1920;
    m.height = 1080;
    m.outputFormat = "png";
    m.colorSpace = "sRGB";
    m.qualityPreset = "high_quality";
    m.temporalSamples = 4;
    m.motionBlur = true;
    m.shutterAngleDeg = 180.0f;
    m.startFrame = 10;
    m.endFrame = 12;
    return m;
}

}  // namespace

int main() {
    RenderManifest m = makeManifest();
    m.ensureEntry(10, 10.0 / 30.0, "frame_000010.png");
    m.markComplete(10, 0.1, 0.02, 0.03, 12345);
    m.ensureEntry(11, 11.0 / 30.0, "frame_000011.png");
    m.markFailed(11, "simulated write failure");
    check(m.isComplete(10), "completed frame tracked");
    check(!m.isComplete(11), "failed frame not complete");
    check(m.completedCount() == 1, "completed count");
    check(m.failedCount() == 1, "failed count");
    auto* e = m.find(10);
    check(e && e->bytes == 12345 && e->filename == "frame_000010.png",
          "entry metadata stored");
    e->status = RenderManifest::Status::Pending; // ensure failed/complete persist states tested below
    m.markComplete(10, 0.1, 0.02, 0.03, 12345);

    const std::string json = m.serialize();
    check(json.find("vulkan-engine-render-manifest") != std::string::npos,
          "manifest format id present");
    check(json.find("\"settingsHash\": \"12345678901234567890\"") != std::string::npos,
          "64-bit hash serialized as exact string");
    check(json.find("\"projectHash\": \"18446744073709551000\"") != std::string::npos,
          "large project hash serialized exact");

    RenderManifest loaded;
    std::string error;
    check(loaded.deserialize(json, &error), "manifest deserializes");
    check(loaded.projectHash == m.projectHash, "project hash exact round-trip");
    check(loaded.settingsHash == m.settingsHash, "settings hash exact round-trip");
    check(loaded.sceneVersion == 77, "scene version round-trip");
    check(loaded.frameRateNumerator == 30000 && loaded.frameRateDenominator == 1001,
          "rational frame rate round-trip");
    check(loaded.sameIdentity(m), "identity matches after round-trip");
    check(loaded.isComplete(10), "completed entry round-trip");
    check(loaded.find(11)->status == RenderManifest::Status::Failed,
          "failed entry round-trip");
    check(loaded.find(10)->bytes == 12345, "entry byte count round-trip");

    // Identity changes invalidate resume/cache reuse.
    RenderManifest changed = loaded;
    changed.width = 1280;
    check(!changed.sameIdentity(m), "resolution change invalidates identity");
    changed = loaded;
    changed.settingsHash += 1;
    check(!changed.sameIdentity(m), "settings hash change invalidates identity");
    changed = loaded;
    changed.temporalSamples = 1;
    check(!changed.sameIdentity(m), "temporal sampling change invalidates identity");
    changed = loaded;
    changed.motionBlur = false;
    check(!changed.sameIdentity(m), "motion blur change invalidates identity");
    changed = loaded;
    changed.startFrame = 0;
    check(!changed.sameIdentity(m), "frame range change invalidates identity");

    // File round-trip under logs/animation-studio (agent log convention).
    const std::string path = "logs/animation-studio/test_manifest.json";
    std::string saveError;
    check(m.saveToFile(path, &saveError), "manifest atomic save");
    RenderManifest fromFile;
    check(fromFile.loadFromFile(path, &saveError), "manifest load from file");
    check(fromFile.sameIdentity(m) && fromFile.completedCount() == 1,
          "manifest file round-trip preserves identity/completion");
    std::error_code ec;
    std::filesystem::remove(path, ec);

    // Malformed inputs fail cleanly.
    RenderManifest bad;
    check(!bad.deserialize("{broken", &error), "malformed manifest rejected");
    check(!bad.deserialize("{\"format\":\"wrong\"}", &error),
          "unknown manifest format rejected");
    check(!bad.loadFromFile("logs/animation-studio/does_not_exist.json", &error),
          "missing manifest file rejected");

    std::printf("animation offline test: %d checks, %d failure(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
