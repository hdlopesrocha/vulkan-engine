#pragma once

#include "src/render/gpu/pipeline/PipelinePriority.hpp"
#include "src/render/gpu/pipeline/PipelineState.hpp"

#include <array>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

// Priority worker pool for asynchronous pipeline compilation. Duplicate
// requests for an active/ready key are suppressed; queued requests can be
// cancelled safely before they start. Jobs return true on success.
class AsyncPipelineCompiler {
public:
    using Job = std::function<bool()>;

    struct Counters {
        uint64_t queued = 0;
        uint64_t started = 0;
        uint64_t completed = 0;
        uint64_t failed = 0;
        uint64_t cancelled = 0;
        double totalMs = 0.0;
        double maxMs = 0.0;
        double averageMs = 0.0;
    };

    explicit AsyncPipelineCompiler(unsigned workerCount = 1,
                                    size_t maxQueueSize = 0);
    ~AsyncPipelineCompiler();

    AsyncPipelineCompiler(const AsyncPipelineCompiler&) = delete;
    AsyncPipelineCompiler& operator=(const AsyncPipelineCompiler&) = delete;

    bool enqueue(const std::string& key, PipelinePriority priority, Job job);
    bool cancel(const std::string& key);
    bool waitFor(const std::string& key);
    PipelineState state(const std::string& key) const;
    bool isReady(const std::string& key) const;
    void waitIdle();
    void shutdown();

    size_t queueSize() const;
    unsigned activeWorkers() const;
    unsigned configuredWorkers() const;
    Counters counters() const;

private:
    struct PendingJob {
        std::string key;
        Job job;
    };
    struct TaskInfo {
        PipelineState state = PipelineState::NotRequested;
        double lastMs = 0.0;
    };

    void workerLoop();
    bool popNext(PendingJob& out);

    unsigned workerCount_ = 1;
    size_t maxQueueSize_ = 0;

    mutable std::mutex mutex_;
    std::condition_variable cv_;
    bool stopping_ = false;
    unsigned activeWorkers_ = 0;
    size_t queuedCount_ = 0;
    std::array<std::deque<PendingJob>, 3> queues_;
    std::unordered_map<std::string, TaskInfo> tasks_;
    std::vector<std::thread> workers_;
    Counters counters_{};
};
