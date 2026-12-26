#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/render/offline/RenderManifest.hpp"

// Crash-safe export recovery helpers shared by the offline encoder, the MP4
// encoder, the Animation Studio controller and CPU tests.
//
// The manifest records one entry per frame with an FNV-1a checksum over the
// final image file. Recovery scans every frame in the requested range (never
// trusting only the highest completed frame number), validates presence,
// size, container structure and checksum, demotes missing/corrupt entries and
// classifies the remaining work as frame rendering or MP4 re-encoding.
class ExportRecovery {
public:
    enum class Stage {
        None = 0,
        RenderFrames = 1,
        EncodeMp4 = 2
    };

    struct Report {
        bool manifestExists = false;
        bool manifestValid = false;
        bool recoveredFromTemp = false;
        bool identityMatches = false;
        bool recoverable = false;
        bool complete = false;
        Stage stage = Stage::None;
        std::string mismatchReason;
        std::string loadError;

        RenderManifest manifest; // sanitized matching manifest when valid
        int totalFrames = 0;
        int completedFrames = 0;
        int remainingFrames = 0;
        int firstMissingFrame = -1;
        std::vector<int> missingFrames;
        std::vector<int> invalidFrames;
        int demotedFrames = 0;
        bool mp4EncodingComplete = false;
    };

    static uint64_t checksumBytes(const uint8_t* data, size_t size);
    static uint64_t checksumFile(const std::string& path, uint64_t* sizeOut,
                                 std::string* error = nullptr);

    // Validates container structure (PNG signature/IHDR/IEND chunk walk or EXR
    // magic/version/dataWindow/scanline table) and computes the file byte size
    // and checksum. Returns false with a descriptive error on corruption.
    static bool inspectImageFile(const std::string& path, const std::string& format,
                                 uint32_t width, uint32_t height,
                                 uint64_t* bytesOut, uint64_t* checksumOut,
                                 std::string* error = nullptr);

    // inspectImageFile plus optional expected byte size/checksum comparison.
    // Expected values <= 0 are treated as "not recorded" (legacy manifests).
    static bool validateImageFile(const std::string& path, const std::string& format,
                                  uint32_t width, uint32_t height,
                                  uint64_t expectedBytes, uint64_t expectedChecksum,
                                  uint64_t* bytesOut = nullptr,
                                  uint64_t* checksumOut = nullptr,
                                  std::string* error = nullptr);

    // Fsyncs the completed temp file, atomically renames it over finalPath and
    // fsyncs the parent directory. Used for images, manifests and MP4 output.
    static bool finalizeAtomicFile(const std::string& tempPath,
                                   const std::string& finalPath,
                                   std::string* error = nullptr);

    // Inspects a manifest (falling back to manifestPath + ".tmp" after an
    // interrupted manifest write), validates identity and every frame in the
    // requested range, demotes missing/corrupt complete entries in the returned
    // sanitized manifest and classifies remaining work.
    static Report analyze(const std::string& manifestPath,
                          const std::string& sequenceDirectory,
                          const RenderManifest& identity,
                          bool validateFiles = true,
                          bool allowMp4CompleteShortcut = true);

    static std::string describeIdentityMismatch(const RenderManifest& stored,
                                                const RenderManifest& current);

    // Removes stale image/video/manifest temp files left by an interrupted
    // write. Safe to call after the manifest has been loaded or re-saved.
    static int removeStaleTempFiles(const std::string& sequenceDirectory,
                                    const std::string& manifestPath,
                                    const std::string& videoPath);

    // Discards all progress belonging to an interrupted export (manifest-listed
    // frames, frame_* image files, manifest/temp files and video/temp output).
    // Unrelated files in the directory are preserved.
    static int discardProgress(const std::string& manifestPath,
                               const std::string& sequenceDirectory,
                               const std::string& videoPath,
                               const RenderManifest* manifest,
                               std::string* error = nullptr);
};
