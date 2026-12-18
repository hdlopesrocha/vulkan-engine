#pragma once

#include "src/render/gpu/pipeline/AsyncPipelineCompiler.hpp"
#include "src/render/gpu/pipeline/PipelinePriority.hpp"

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

// Scene-aware pipeline prewarming. A scene declares its essential and optional
// pipeline requirements; activation queues missing requirements at their
// priority, waits only for essential ones, and cancels stale queued optional
// work when switching scenes without destroying ready pipelines.
class PipelinePrewarmer {
public:
    struct Requirement {
        std::string key;
        PipelinePriority priority = PipelinePriority::High;
        bool essential = false;
        AsyncPipelineCompiler::Job create;
    };

    struct Counters {
        uint64_t sceneSwitches = 0;
        uint64_t queued = 0;
        uint64_t reused = 0;
        uint64_t cancelled = 0;
        uint64_t essentialFailures = 0;
    };

    explicit PipelinePrewarmer(AsyncPipelineCompiler& compiler);

    void declareScene(const std::string& sceneName,
                      std::vector<Requirement> requirements);
    void clearScene(const std::string& sceneName);
    bool activateScene(const std::string& sceneName,
                       bool waitForEssential = true);
    bool isActive(const std::string& sceneName) const;
    std::string activeScene() const;
    Counters counters() const;

private:
    AsyncPipelineCompiler& compiler_;

    mutable std::mutex mutex_;
    std::unordered_map<std::string, std::vector<Requirement>> scenes_;
    std::string activeScene_;
    std::vector<std::string> activeOptionalKeys_;
    Counters counters_{};
};
