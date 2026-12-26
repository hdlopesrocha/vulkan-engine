// CPU tests for the offline render manifest, crash recovery and resume
// identity/validation handling.
// Build/run via scripts/test_animation_studio.sh.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb/stb_image_write.h>

#include "src/render/offline/ExportRecovery.hpp"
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
    m.sequenceName = "Main Shot";
    m.sequenceIndex = 0;
    m.sceneIdentity = "Scene|path";
    m.projectHash = 18446744073709551000ull; // > 2^63: tests string encoding
    m.settingsHash = 12345678901234567890ull; // > 2^53: tests exact round-trip
    m.sceneVersion = 77;
    m.frameRateNumerator = 30000;
    m.frameRateDenominator = 1001;
    m.width = 1920;
    m.height = 1080;
    m.outputFormat = "png";
    m.outputMode = "mp4";
    m.streamingEncode = false;
    m.colorSpace = "sRGB";
    m.qualityPreset = "high_quality";
    m.temporalSamples = 4;
    m.motionBlur = true;
    m.shutterAngleDeg = 180.0f;
    m.startFrame = 10;
    m.endFrame = 12;
    m.videoPath = "output/animation.mp4";
    return m;
}

bool writeTestPng(const std::string& path, uint32_t width, uint32_t height,
                  uint8_t seed) {
    std::vector<uint8_t> rgba(static_cast<size_t>(width) * height * 4);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i + 0] = static_cast<uint8_t>((i / 4 + seed * 17) & 0xff);
        rgba[i + 1] = static_cast<uint8_t>((seed * 31 + 7) & 0xff);
        rgba[i + 2] = static_cast<uint8_t>((i / 16 + seed * 5) & 0xff);
        rgba[i + 3] = 255;
    }
    return stbi_write_png(path.c_str(), static_cast<int>(width),
                          static_cast<int>(height), 4, rgba.data(),
                          static_cast<int>(width * 4)) != 0;
}

RenderManifest makeRecoveryIdentity(const std::string& videoPath) {
    RenderManifest m;
    m.projectName = "Recovery Test";
    m.sequenceName = "Shot A";
    m.sequenceIndex = 0;
    m.sceneIdentity = "Recovery Scene|assets/scenes/recovery.vkscene";
    m.projectHash = 0x123456789abcdef0ull;
    m.settingsHash = 0x0fedcba987654321ull;
    m.sceneVersion = 42;
    m.frameRateNumerator = 30;
    m.frameRateDenominator = 1;
    m.width = 8;
    m.height = 6;
    m.outputFormat = "png";
    m.outputMode = "image_sequence";
    m.streamingEncode = false;
    m.colorSpace = "sRGB (Rec.709 primaries, sRGB transfer)";
    m.qualityPreset = "standard";
    m.temporalSamples = 1;
    m.motionBlur = false;
    m.shutterAngleDeg = 180.0f;
    m.startFrame = 0;
    m.endFrame = 4;
    m.videoPath = videoPath;
    return m;
}

struct FrameFile {
    std::string filename;
    uint64_t bytes = 0;
    uint64_t checksum = 0;
};

FrameFile writeFrame(const std::string& dir, const RenderManifest& identity, int frame) {
    char name[64];
    std::snprintf(name, sizeof(name), "frame_%06d.png", frame);
    FrameFile f;
    f.filename = name;
    const std::string path = (std::filesystem::path(dir) / name).string();
    check(writeTestPng(path, identity.width, identity.height,
                       static_cast<uint8_t>(frame + 1)), "write test PNG frame");
    std::string err;
    check(ExportRecovery::inspectImageFile(path, "png", identity.width,
                                           identity.height, &f.bytes, &f.checksum,
                                           &err), "inspect test PNG frame");
    return f;
}

RenderManifest makeCompleteManifest(const std::string& dir,
                                    const RenderManifest& identity) {
    RenderManifest m = identity;
    for (int f = identity.startFrame; f <= identity.endFrame; ++f) {
        const FrameFile file = writeFrame(dir, identity, f);
        m.ensureEntry(f, f / 30.0, file.filename);
        m.markComplete(f, 0.01, 0.002, 0.003, file.bytes, file.checksum);
    }
    return m;
}

std::string freshDir(const std::string& name) {
    const std::string path = "logs/animation-studio/" + name;
    std::error_code ec;
    std::filesystem::remove_all(path, ec);
    std::filesystem::create_directories(path, ec);
    return path;
}

}  // namespace

int main() {
    RenderManifest m = makeManifest();
    m.ensureEntry(10, 10.0 / 30.0, "frame_000010.png");
    m.markComplete(10, 0.1, 0.02, 0.03, 12345, 987654321ull);
    m.ensureEntry(11, 11.0 / 30.0, "frame_000011.png");
    m.markFailed(11, "simulated write failure");
    check(m.isComplete(10), "completed frame tracked");
    check(!m.isComplete(11), "failed frame not complete");
    check(m.completedCount() == 1, "completed count");
    check(m.failedCount() == 1, "failed count");
    auto* e = m.find(10);
    check(e && e->bytes == 12345 && e->filename == "frame_000010.png",
          "entry metadata stored");
    check(e && e->checksum == 987654321ull, "entry checksum stored");
    check(m.missingFrames().size() == 2 &&
              m.missingFrames()[0] == 11 && m.missingFrames()[1] == 12,
          "missing frames list covers gap and pending range");
    e->status = RenderManifest::Status::Pending; // ensure failed/complete persist states tested below
    m.markComplete(10, 0.1, 0.02, 0.03, 12345, 987654321ull);

    const std::string json = m.serialize();
    check(json.find("vulkan-engine-render-manifest") != std::string::npos,
          "manifest format id present");
    check(json.find("\"settingsHash\": \"12345678901234567890\"") != std::string::npos,
          "64-bit hash serialized as exact string");
    check(json.find("\"projectHash\": \"18446744073709551000\"") != std::string::npos,
          "large project hash serialized exact");
    check(json.find("\"checksum\": \"987654321\"") != std::string::npos,
          "frame checksum serialized exact");
    check(json.find("\"sequence\"") != std::string::npos &&
              json.find("\"outputMode\": \"mp4\"") != std::string::npos &&
              json.find("\"missingFrames\"") != std::string::npos &&
              json.find("\"mp4EncodingComplete\"") != std::string::npos,
          "manifest serializes sequence/mode/missing/mp4 state");

    RenderManifest loaded;
    std::string error;
    check(loaded.deserialize(json, &error), "manifest deserializes");
    check(loaded.projectHash == m.projectHash, "project hash exact round-trip");
    check(loaded.settingsHash == m.settingsHash, "settings hash exact round-trip");
    check(loaded.sceneVersion == 77, "scene version round-trip");
    check(loaded.sequenceName == "Main Shot" && loaded.sequenceIndex == 0,
          "sequence identity round-trip");
    check(loaded.outputMode == "mp4" && loaded.videoPath == "output/animation.mp4",
          "output mode/video path round-trip");
    check(loaded.frameRateNumerator == 30000 && loaded.frameRateDenominator == 1001,
          "rational frame rate round-trip");
    check(loaded.sameIdentity(m), "identity matches after round-trip");
    check(loaded.isComplete(10), "completed entry round-trip");
    check(loaded.find(11)->status == RenderManifest::Status::Failed,
          "failed entry round-trip");
    check(loaded.find(10)->bytes == 12345, "entry byte count round-trip");
    check(loaded.find(10)->checksum == 987654321ull, "entry checksum round-trip");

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
    changed = loaded;
    changed.sequenceName = "Other Shot";
    check(!changed.sameIdentity(m), "sequence change invalidates identity");
    changed = loaded;
    changed.sequenceIndex = 1;
    check(!changed.sameIdentity(m), "sequence index change invalidates identity");
    changed = loaded;
    changed.outputMode = "image_sequence";
    check(!changed.sameIdentity(m), "output mode change invalidates identity");
    changed = loaded;
    changed.videoPath = "output/other.mp4";
    check(!changed.sameIdentity(m), "video path change invalidates identity");
    changed = loaded;
    changed.projectName = "Other Animation";
    check(!changed.sameIdentity(m), "animation name change invalidates identity");
    changed = loaded;
    changed.sceneVersion = 78;
    check(!changed.sameIdentity(m), "scene version change invalidates identity");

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

    // ── ExportRecovery crash/resume validation ────────────────────────────
    {
        const std::string dir = freshDir("offline_recovery_cpu/complete");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest complete = makeCompleteManifest(dir, identity);
        check(complete.saveToFile(manifestPath, &saveError), "complete manifest saved");
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.manifestExists && r.manifestValid && r.identityMatches,
              "complete export manifest detected and matched");
        check(r.complete && !r.recoverable && r.stage == ExportRecovery::Stage::None,
              "complete image export needs no resume");
        check(r.completedFrames == 5 && r.remainingFrames == 0 &&
                  r.missingFrames.empty() && r.invalidFrames.empty(),
              "complete export reports all 5 frames valid");
    }
    {
        const std::string dir = freshDir("offline_recovery_cpu/missing");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest manifest = makeCompleteManifest(dir, identity);
        check(manifest.saveToFile(manifestPath, &saveError), "missing-case manifest saved");
        std::filesystem::remove(dir + "/frame_000002.png", ec);
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.identityMatches && r.recoverable &&
                  r.stage == ExportRecovery::Stage::RenderFrames,
              "missing frame makes export resumable");
        check(r.completedFrames == 4 && r.remainingFrames == 1 &&
                  r.firstMissingFrame == 2 && r.missingFrames.size() == 1 &&
                  r.missingFrames[0] == 2 && r.invalidFrames.size() == 1,
              "missing frame 2 identified individually");
        const RenderManifest::Entry* entry = r.manifest.find(2);
        check(entry && entry->status == RenderManifest::Status::Pending,
              "missing complete entry demoted to pending");
        check(r.manifest.isComplete(0) && r.manifest.isComplete(4),
              "unaffected completed frames preserved");
    }
    {
        const std::string dir = freshDir("offline_recovery_cpu/corrupt");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest manifest = makeCompleteManifest(dir, identity);
        check(manifest.saveToFile(manifestPath, &saveError), "corrupt-case manifest saved");
        const std::string framePath = dir + "/frame_000001.png";
        const auto size = std::filesystem::file_size(framePath, ec);
        {
            std::fstream f(framePath, std::ios::binary | std::ios::in | std::ios::out);
            f.seekp(static_cast<std::streamoff>(size / 2));
            char c = 0;
            f.seekg(static_cast<std::streamoff>(size / 2));
            f.read(&c, 1);
            c ^= 0x5a;
            f.seekp(static_cast<std::streamoff>(size / 2));
            f.write(&c, 1);
        }
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.recoverable && r.stage == ExportRecovery::Stage::RenderFrames,
              "corrupted frame makes export resumable");
        check(r.completedFrames == 4 && r.remainingFrames == 1 &&
                  r.firstMissingFrame == 1 && r.invalidFrames.size() == 1 &&
                  r.invalidFrames[0] == 1,
              "corrupted frame 1 detected by checksum");
        check(r.manifest.find(1) &&
                  r.manifest.find(1)->status == RenderManifest::Status::Pending,
              "corrupted frame demoted to pending");
    }
    {
        const std::string dir = freshDir("offline_recovery_cpu/truncated");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest manifest = makeCompleteManifest(dir, identity);
        check(manifest.saveToFile(manifestPath, &saveError), "truncated-case manifest saved");
        const std::string framePath = dir + "/frame_000003.png";
        std::filesystem::resize_file(framePath, 24, ec);
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.invalidFrames.size() == 1 && r.invalidFrames[0] == 3 &&
                  r.firstMissingFrame == 3,
              "truncated PNG frame detected structurally");
    }
    {
        // A manifest that recorded frames 0,1,3,4 leaves an interior gap at 2;
        // the scan must not resume only from the highest recorded frame.
        const std::string dir = freshDir("offline_recovery_cpu/gap");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest manifest = identity;
        for (int f : {0, 1, 3, 4}) {
            const FrameFile file = writeFrame(dir, identity, f);
            manifest.ensureEntry(f, f / 30.0, file.filename);
            manifest.markComplete(f, 0.01, 0.002, 0.003, file.bytes, file.checksum);
        }
        const FrameFile file2 = writeFrame(dir, identity, 2); // orphan image
        (void)file2;
        check(manifest.saveToFile(manifestPath, &saveError), "gap-case manifest saved");
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.completedFrames == 4 && r.remainingFrames == 1 &&
                  r.firstMissingFrame == 2 && r.missingFrames.size() == 1 &&
                  r.missingFrames[0] == 2,
              "interior manifest gap detected at frame 2");
    }
    {
        const std::string dir = freshDir("offline_recovery_cpu/mismatch");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest complete = makeCompleteManifest(dir, identity);
        check(complete.saveToFile(manifestPath, &saveError), "mismatch manifest saved");
        RenderManifest changed = identity;
        changed.width = 16;
        changed.sequenceName = "Shot B";
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, changed, true);
        check(r.manifestExists && r.manifestValid && !r.identityMatches,
              "identity mismatch reported");
        check(!r.recoverable && r.stage == ExportRecovery::Stage::None,
              "mismatched export cannot be resumed");
        check(r.mismatchReason.find("resolution") != std::string::npos &&
                  r.mismatchReason.find("sequence") != std::string::npos,
              "mismatch explanation names changed fields");
    }
    {
        // Interrupted manifest write: final is corrupt/missing, temp is valid.
        const std::string dir = freshDir("offline_recovery_cpu/temp_manifest");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/animation.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest manifest = makeCompleteManifest(dir, identity);
        std::filesystem::remove(dir + "/frame_000004.png", ec);
        check(manifest.saveToFile(manifestPath, &saveError), "temp-case manifest saved");
        std::filesystem::rename(manifestPath, manifestPath + ".tmp", ec);
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.manifestExists && r.manifestValid && r.recoveredFromTemp,
              "valid temp manifest recovered after interrupted manifest write");
        check(r.recoverable && r.stage == ExportRecovery::Stage::RenderFrames &&
                  r.firstMissingFrame == 4,
              "recovered temp manifest still validates missing frame");
        // Corrupt final manifest with no temp fails cleanly.
        const std::string dir2 = freshDir("offline_recovery_cpu/bad_manifest");
        const std::string badPath = dir2 + "/manifest.json";
        {
            std::ofstream out(badPath, std::ios::binary | std::ios::trunc);
            out << "{broken";
        }
        ExportRecovery::Report badReport = ExportRecovery::analyze(
            badPath, dir2, identity, true);
        check(badReport.manifestExists && !badReport.manifestValid,
              "corrupt manifest detected without temp fallback");
        check(!badReport.recoverable && !badReport.complete,
              "corrupt manifest is not resumable");
    }
    {
        // MP4 two-stage: image sequence complete + missing video => encode only.
        const std::string dir = freshDir("offline_recovery_cpu/mp4");
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/out.mp4";
        RenderManifest identity = makeRecoveryIdentity(videoPath);
        identity.outputMode = "mp4";
        RenderManifest manifest = makeCompleteManifest(dir, identity);
        check(manifest.saveToFile(manifestPath, &saveError), "mp4 manifest saved");
        ExportRecovery::Report r = ExportRecovery::analyze(
            manifestPath, dir, identity, true);
        check(r.recoverable && r.stage == ExportRecovery::Stage::EncodeMp4 &&
                  r.completedFrames == 5 && r.remainingFrames == 0 &&
                  !r.complete && !r.mp4EncodingComplete,
              "complete image sequence stages MP4-only re-encode");
        {
            std::ofstream out(videoPath, std::ios::binary | std::ios::trunc);
            out << "not-a-real-mp4-but-non-empty";
        }
        manifest.mp4EncodingComplete = true;
        check(manifest.saveToFile(manifestPath, &saveError), "mp4 complete manifest saved");
        r = ExportRecovery::analyze(manifestPath, dir, identity, true);
        check(r.complete && !r.recoverable && r.stage == ExportRecovery::Stage::None &&
                  r.mp4EncodingComplete,
              "finished MP4 export is complete");
        std::filesystem::remove(videoPath, ec);
        r = ExportRecovery::analyze(manifestPath, dir, identity, true);
        check(r.recoverable && r.stage == ExportRecovery::Stage::EncodeMp4,
              "missing MP4 video after interrupted/failed encode offers re-encode");
        // Explicit encode-completed mode must still validate the frames.
        r = ExportRecovery::analyze(manifestPath, dir, identity, true, false);
        check(r.remainingFrames == 0 && r.invalidFrames.empty(),
              "explicit re-encode validates available image sequence");
        // keepImageSequence=false cleanup: finished MP4 stays complete even
        // when the frame images were removed.
        {
            std::ofstream out(videoPath, std::ios::binary | std::ios::trunc);
            out << "finished";
        }
        manifest.mp4EncodingComplete = true;
        check(manifest.saveToFile(manifestPath, &saveError), "mp4 cleanup manifest saved");
        for (int f = 0; f <= 4; ++f) {
            char name[64];
            std::snprintf(name, sizeof(name), "frame_%06d.png", f);
            std::filesystem::remove(std::filesystem::path(dir) / name, ec);
        }
        r = ExportRecovery::analyze(manifestPath, dir, identity, true);
        check(r.complete && r.mp4EncodingComplete && !r.recoverable,
              "finished MP4 remains complete after image sequence cleanup");
    }
    {
        // Atomic finalize + stale temp cleanup + full progress discard.
        const std::string dir = freshDir("offline_recovery_cpu/cleanup");
        const std::string temp = dir + "/payload.tmp";
        const std::string finalPath = dir + "/payload.bin";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            out << "atomic";
        }
        check(ExportRecovery::finalizeAtomicFile(temp, finalPath, &error),
              "atomic temp finalize succeeds");
        check(!std::filesystem::exists(temp, ec) &&
                  std::filesystem::exists(finalPath, ec),
              "temp replaced by final path");
        {
            std::ofstream out(finalPath, std::ios::binary | std::ios::trunc);
            out << "atomic";
        }
        const std::string manifestPath = dir + "/manifest.json";
        const std::string videoPath = dir + "/movie.mp4";
        const RenderManifest identity = makeRecoveryIdentity(videoPath);
        RenderManifest manifest = makeCompleteManifest(dir, identity);
        check(manifest.saveToFile(manifestPath, &saveError), "cleanup manifest saved");
        {
            std::ofstream out(videoPath, std::ios::binary | std::ios::trunc);
            out << "video";
        }
        {
            std::ofstream out(videoPath + ".tmp.mp4", std::ios::binary | std::ios::trunc);
            out << "partial";
        }
        {
            std::ofstream out(dir + "/frame_000000.png.tmp", std::ios::binary | std::ios::trunc);
            out << "partial";
        }
        {
            std::ofstream out(dir + "/keep.txt", std::ios::binary | std::ios::trunc);
            out << "unrelated";
        }
        const int stale = ExportRecovery::removeStaleTempFiles(dir, manifestPath, videoPath);
        check(stale >= 2 && !std::filesystem::exists(videoPath + ".tmp.mp4", ec) &&
                  !std::filesystem::exists(dir + "/frame_000000.png.tmp", ec),
              "stale frame/video temp files removed");
        check(std::filesystem::exists(dir + "/keep.txt", ec),
              "unrelated files untouched by stale temp cleanup");
        std::string discardError;
        const int removed = ExportRecovery::discardProgress(
            manifestPath, dir, videoPath, &manifest, &discardError);
        (void)discardError;
        check(removed >= 7, "discardProgress removes manifest, frames and video");
        check(!std::filesystem::exists(manifestPath, ec) &&
                  !std::filesystem::exists(videoPath, ec) &&
                  !std::filesystem::exists(dir + "/frame_000004.png", ec),
              "discarded export progress files removed");
        check(std::filesystem::exists(dir + "/keep.txt", ec),
              "unrelated file preserved by restart discard");
    }
    // Remove the temporary recovery test directories after the checks.
    std::filesystem::remove_all("logs/animation-studio/offline_recovery_cpu", ec);

    std::printf("animation offline test: %d checks, %d failure(s)\n", gChecks, gFailures);
    return gFailures == 0 ? 0 : 1;
}
