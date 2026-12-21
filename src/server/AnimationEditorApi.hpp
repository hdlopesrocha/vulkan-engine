#pragma once

// Thin transport/adapters layer for the Animation Graph Editor.
// (This header intentionally has no rendering/Vulkan dependencies.)
//
// The authoritative animation project, command registry, validation and
// offline render pipeline already live in src/core/animation and
// src/app/controllers/AnimationStudioController. This class only exposes them
// over the existing JSON text-frame transport (and a video GET file route) so
// the Vue web editor can load/save/validate real `.vkanim` documents and ask
// the existing Animation Studio controller to render them. It contains no
// renderer/encoder/worker implementation.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace agentjson { class Value; }

// One render status snapshot mapped from AnimationStudioController diagnostics
// by the host app (or a test callback).
struct AnimationEditorRenderStatus {
    // "idle", "rendering", "encoding", "completed", "failed"
    std::string state = "idle";
    std::string statusMessage;
    std::string error;
    bool active = false;
    int currentFrame = 0;
    int totalFrames = 0;
    uint64_t submittedFrames = 0;
    uint64_t encodedFrames = 0;
    uint64_t failedFrames = 0;
    int mp4Progress = 0;
    int mp4Total = 0;
    double elapsedSeconds = 0.0;
    double estimatedRemainingSeconds = 0.0;
    std::string outputDirectory;
    std::string videoPath;
};

class AnimationEditorApi {
public:
    struct RenderCallbacks {
        // Called on the app render thread. `projectPath` is a temporary job
        // copy of the validated project with MP4 output settings applied.
        std::function<bool(const std::string& projectPath, std::string* error)> start;
        // Called on the app render thread; fills the current controller
        // diagnostics mapped to AnimationEditorRenderStatus.
        std::function<bool(AnimationEditorRenderStatus& out, std::string* error)> status;
        std::function<void()> cancel;
    };

    // `projectRoot` empty auto-detects the repository root from the current
    // working directory (bin/ -> parent). Used only for default project
    // discovery/output paths; individual requests may pass explicit paths.
    explicit AnimationEditorApi(std::string projectRoot = {});

    void setRenderCallbacks(RenderCallbacks callbacks);

    // Handles one `animation.*` JSON command (same envelope as the agent
    // WebSocket API: {"id":..., "cmd":"animation....", ...}) and returns one
    // JSON response string.
    std::string handleText(const std::string& payload);

    // Resolves GET /animation/video?job=<id> to the rendered MP4 file. Returns
    // false with an HTTP status/error unless the render job has completed and
    // the produced video exists. Called from a transport client thread.
    bool resolveVideo(const std::string& query, std::string& filePath,
                      std::string& contentType, std::string& error, int& status);

    bool hasRenderBackend() const { return static_cast<bool>(callbacks_.start); }
    std::string projectRoot() const { return root_.string(); }
    bool isAnimationCommand(const std::string& payload) const;

    // Thread-safe render status publishing for the app render loop. During an
    // offline render VulkanApp::drawFrame() skips MyApp::update(), so status
    // requests must read this mutex-protected snapshot instead of marshalling
    // onto the render-thread command queue.
    void updateRenderStatus(const AnimationEditorRenderStatus& status);
    bool isRenderBusy() const;
    bool cancelRequested() const { return cancelRequested_.load(std::memory_order_relaxed); }
    bool consumeCancelRequest() {
        return cancelRequested_.exchange(false, std::memory_order_relaxed);
    }

    // Exposed for documentation/tests.
    static std::string registryJson();

private:
    struct RenderJob {
        std::string id;
        std::string sourcePath;
        std::string jobProjectPath;
        std::string outputDirectory;
        std::string videoPath;
        std::string state = "idle";
        std::string statusMessage;
        std::string error;
        double progress = 0.0;
        int currentFrame = 0;
        int totalFrames = 0;
        uint64_t submittedFrames = 0;
        uint64_t encodedFrames = 0;
        uint64_t failedFrames = 0;
        int mp4Progress = 0;
        int mp4Total = 0;
        double elapsedSeconds = 0.0;
        double estimatedRemainingSeconds = 0.0;
        bool videoAvailable = false;
        bool active = false;
        bool cancelRequested = false;
        uint64_t generation = 0;
    };

    struct ValidationIssue {
        std::string message;
        std::string commandId;
    };
    struct ValidationResult {
        bool valid = true;
        std::vector<ValidationIssue> errors;
        std::vector<std::string> warnings;
        std::map<std::string, std::string> commandErrors;
    };

    std::string handleCommand(const agentjson::Value& command);
    std::string handleRegistry(const agentjson::Value& command);
    std::string handleProjectNew(const agentjson::Value& command);
    std::string handleProjectsList(const agentjson::Value& command);
    std::string handleProjectLoad(const agentjson::Value& command);
    std::string handleProjectSave(const agentjson::Value& command);
    std::string handleProjectValidate(const agentjson::Value& command);
    std::string handleRenderStart(const agentjson::Value& command);
    std::string handleRenderStatus(const agentjson::Value& command);
    std::string handleRenderCancel(const agentjson::Value& command);

    std::filesystem::path detectRoot() const;
    std::filesystem::path resolveInputPath(const std::string& path, bool forSave) const;
    std::string displayPath(const std::filesystem::path& path) const;
    std::filesystem::path jobRoot() const;
    void updateJobFromStatus(const AnimationEditorRenderStatus& status,
                             RenderJob& job) const;
    std::string jobJson(const RenderJob& job, const std::string& id) const;
    bool validateProjectDocument(const std::string& rawJson,
                                 const std::string& projectPath,
                                 bool checkAssets, ValidationResult& out) const;

    std::filesystem::path root_;
    RenderCallbacks callbacks_;
    mutable std::mutex mutex_;
    std::map<std::string, RenderJob> jobs_;
    std::string activeJobId_;
    uint64_t nextJobCounter_ = 1;
    AnimationEditorRenderStatus lastStatus_;
    std::atomic<bool> cancelRequested_{false};
};
