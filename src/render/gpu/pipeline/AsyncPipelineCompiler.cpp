#include "src/render/gpu/pipeline/AsyncPipelineCompiler.hpp"

#include <algorithm>
#include <chrono>
#include <exception>

namespace {
size_t priorityIndex(PipelinePriority priority) {
    switch (priority) {
    case PipelinePriority::High:
        return 0;
    case PipelinePriority::Medium:
        return 1;
    case PipelinePriority::Low:
        return 2;
    }
    return 2;
}
} // namespace

AsyncPipelineCompiler::AsyncPipelineCompiler(unsigned workerCount,
                                             size_t maxQueueSize)
    : workerCount_(std::max(1u, workerCount)), maxQueueSize_(maxQueueSize) {
    workers_.reserve(workerCount_);
    for (unsigned i = 0; i < workerCount_; ++i) {
        workers_.emplace_back([this] { workerLoop(); });
    }
}

AsyncPipelineCompiler::~AsyncPipelineCompiler() { shutdown(); }

bool AsyncPipelineCompiler::enqueue(const std::string& key,
                                    PipelinePriority priority, Job job) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (stopping_) return false;
    auto it = tasks_.find(key);
    if (it != tasks_.end()) {
        switch (it->second.state) {
        case PipelineState::Queued:
        case PipelineState::Compiling:
        case PipelineState::Ready:
            return false;
        case PipelineState::Failed:
        case PipelineState::NotRequested:
            break;
        }
    }
    if (maxQueueSize_ > 0 && queuedCount_ >= maxQueueSize_) return false;
    if (!job) return false;
    tasks_[key] = TaskInfo{PipelineState::Queued, 0.0};
    queues_[priorityIndex(priority)].push_back(PendingJob{key, std::move(job)});
    ++queuedCount_;
    ++counters_.queued;
    cv_.notify_one();
    return true;
}

bool AsyncPipelineCompiler::cancel(const std::string& key) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = tasks_.find(key);
    if (it == tasks_.end() || it->second.state != PipelineState::Queued)
        return false;
    it->second.state = PipelineState::NotRequested;
    if (queuedCount_ > 0) --queuedCount_;
    ++counters_.cancelled;
    cv_.notify_all();
    return true;
}

bool AsyncPipelineCompiler::waitFor(const std::string& key) {
    std::unique_lock<std::mutex> lock(mutex_);
    auto it = tasks_.find(key);
    if (it == tasks_.end()) return false;
    cv_.wait(lock, [&] {
        auto current = tasks_.find(key);
        return current == tasks_.end() ||
               (current->second.state != PipelineState::Queued &&
                current->second.state != PipelineState::Compiling);
    });
    auto current = tasks_.find(key);
    return current != tasks_.end() &&
           current->second.state == PipelineState::Ready;
}

PipelineState AsyncPipelineCompiler::state(const std::string& key) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = tasks_.find(key);
    return it == tasks_.end() ? PipelineState::NotRequested
                              : it->second.state;
}

bool AsyncPipelineCompiler::isReady(const std::string& key) const {
    return state(key) == PipelineState::Ready;
}

void AsyncPipelineCompiler::waitIdle() {
    std::unique_lock<std::mutex> lock(mutex_);
    cv_.wait(lock, [&] { return queuedCount_ == 0 && activeWorkers_ == 0; });
}

void AsyncPipelineCompiler::shutdown() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) return;
        stopping_ = true;
        for (auto& queue : queues_) queue.clear();
        queuedCount_ = 0;
        for (auto& [key, info] : tasks_) {
            (void)key;
            if (info.state == PipelineState::Queued) {
                info.state = PipelineState::NotRequested;
                ++counters_.cancelled;
            }
        }
        cv_.notify_all();
    }
    for (std::thread& worker : workers_) {
        if (worker.joinable()) worker.join();
    }
    workers_.clear();
}

size_t AsyncPipelineCompiler::queueSize() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return queuedCount_;
}

unsigned AsyncPipelineCompiler::activeWorkers() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return activeWorkers_;
}

unsigned AsyncPipelineCompiler::configuredWorkers() const {
    return workerCount_;
}

AsyncPipelineCompiler::Counters AsyncPipelineCompiler::counters() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return counters_;
}

bool AsyncPipelineCompiler::popNext(PendingJob& out) {
    for (size_t i = 0; i < queues_.size(); ++i) {
        while (!queues_[i].empty()) {
            PendingJob candidate = std::move(queues_[i].front());
            queues_[i].pop_front();
            auto it = tasks_.find(candidate.key);
            if (it == tasks_.end() ||
                it->second.state != PipelineState::Queued) {
                continue; // cancelled task
            }
            it->second.state = PipelineState::Compiling;
            if (queuedCount_ > 0) --queuedCount_;
            out = std::move(candidate);
            return true;
        }
    }
    return false;
}

void AsyncPipelineCompiler::workerLoop() {
    for (;;) {
        PendingJob job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [&] { return stopping_ || queuedCount_ > 0; });
            if (stopping_ && queuedCount_ == 0) return;
            if (!popNext(job)) continue;
            ++activeWorkers_;
            ++counters_.started;
        }

        const auto start = std::chrono::steady_clock::now();
        bool ok = false;
        try {
            ok = job.job ? job.job() : false;
        } catch (...) {
            ok = false;
        }
        const double ms = std::chrono::duration<double, std::milli>(
                              std::chrono::steady_clock::now() - start)
                              .count();

        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (activeWorkers_ > 0) --activeWorkers_;
            auto it = tasks_.find(job.key);
            if (it != tasks_.end()) {
                it->second.state =
                    ok ? PipelineState::Ready : PipelineState::Failed;
                it->second.lastMs = ms;
            }
            if (ok) ++counters_.completed;
            else ++counters_.failed;
            counters_.totalMs += ms;
            if (ms > counters_.maxMs) counters_.maxMs = ms;
            const uint64_t finished = counters_.completed + counters_.failed;
            counters_.averageMs =
                finished == 0 ? 0.0 : counters_.totalMs / double(finished);
            cv_.notify_all();
        }
    }
}
