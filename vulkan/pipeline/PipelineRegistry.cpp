#include "PipelineRegistry.hpp"

#include <chrono>
#include <cstring>
#include <exception>
#include <utility>

struct PipelineRegistry::Slot {
    mutable std::mutex mutex;
    std::condition_variable cv;
    PipelineState state = PipelineState::NotRequested;
    VkPipeline pipeline = VK_NULL_HANDLE;
    uint64_t refs = 0;
    bool graphics = true;
    std::string key;
    std::string name;
    std::string error;
    double compileMs = 0.0;
};

namespace {
std::string makeKey(bool graphics, const std::vector<uint8_t>& bytes) {
    std::string key;
    key.reserve(bytes.size() + 1);
    key.push_back(graphics ? '\x01' : '\x02');
    key.append(reinterpret_cast<const char*>(bytes.data()), bytes.size());
    return key;
}

double elapsedMs(std::chrono::steady_clock::time_point start) {
    return std::chrono::duration<double, std::milli>(
               std::chrono::steady_clock::now() - start)
        .count();
}
} // namespace

PipelineRegistry::PipelineRegistry(DestroyPipelineFn destroy,
                                   unsigned maxConcurrentCompiles,
                                   bool deduplicate)
    : destroy_(std::move(destroy)),
      deduplicate_(deduplicate),
      maxConcurrentCompiles_(maxConcurrentCompiles == 0
                                 ? 1u
                                 : maxConcurrentCompiles) {
    counters_.maxConcurrentCompiles = maxConcurrentCompiles_;
}

PipelineRegistry::~PipelineRegistry() { destroyAll(); }

void PipelineRegistry::acquireCompileSlot() {
    std::unique_lock<std::mutex> lock(compileMutex_);
    compileCv_.wait(lock, [&] {
        return activeCompiles_ < maxConcurrentCompiles_;
    });
    ++activeCompiles_;
}

void PipelineRegistry::releaseCompileSlot() {
    std::lock_guard<std::mutex> lock(compileMutex_);
    if (activeCompiles_ > 0) --activeCompiles_;
    compileCv_.notify_one();
}

VkPipeline PipelineRegistry::getOrCreate(bool graphics, const std::string& key,
                                         const CreatePipelineFn& create,
                                         const char* name, std::string* error) {
    if (!deduplicate_) {
        {
            std::lock_guard<std::mutex> lock(statsMutex_);
            ++counters_.totalRequests;
            if (graphics) ++counters_.graphicsRequests;
            else ++counters_.computeRequests;
        }
        VkPipeline created = VK_NULL_HANDLE;
        acquireCompileSlot();
        const auto start = std::chrono::steady_clock::now();
        VkResult result = VK_ERROR_INITIALIZATION_FAILED;
        try {
            result = create ? create(&created) : VK_ERROR_INITIALIZATION_FAILED;
        } catch (const std::exception& e) {
            if (error) *error = e.what();
            result = VK_ERROR_INITIALIZATION_FAILED;
        } catch (...) {
            if (error) *error = "unknown exception during pipeline creation";
            result = VK_ERROR_INITIALIZATION_FAILED;
        }
        const double compileMs = elapsedMs(start);
        releaseCompileSlot();
        const bool success = result == VK_SUCCESS && created != VK_NULL_HANDLE;
        {
            std::lock_guard<std::mutex> lock(statsMutex_);
            ++counters_.totalCompileCount;
            if (graphics) ++counters_.graphicsCompileCount;
            else ++counters_.computeCompileCount;
            counters_.totalCompileMs += compileMs;
            if (graphics) counters_.graphicsCompileMs += compileMs;
            else counters_.computeCompileMs += compileMs;
            if (compileMs > counters_.maxCompileMs)
                counters_.maxCompileMs = compileMs;
            if (success) {
                ++counters_.uniquePipelines;
                if (graphics) ++counters_.graphicsUnique;
                else ++counters_.computeUnique;
            } else {
                ++counters_.creationFailures;
            }
        }
        if (!success) {
            if (error && error->empty())
                *error = "vkCreate pipeline failed";
            return VK_NULL_HANDLE;
        }
        (void)name;
        return created;
    }
    std::shared_ptr<Slot> slot;
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        auto it = slots_.find(key);
        if (it == slots_.end()) {
            slot = std::make_shared<Slot>();
            slot->graphics = graphics;
            slot->key = key;
            slot->name = name ? name : "";
            slots_.emplace(key, slot);
        } else {
            slot = it->second;
        }
    }
    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        ++counters_.totalRequests;
        if (graphics) ++counters_.graphicsRequests;
        else ++counters_.computeRequests;
    }

    VkPipeline created = VK_NULL_HANDLE;
    bool compileSucceeded = false;
    double compileMs = 0.0;
    bool waited = false;

    std::unique_lock<std::mutex> slotLock(slot->mutex);
    for (;;) {
        switch (slot->state) {
        case PipelineState::Ready:
            ++slot->refs;
            {
                std::lock_guard<std::mutex> lock(statsMutex_);
                ++counters_.deduplicatedRequests;
                if (graphics) ++counters_.graphicsDeduplicated;
                else ++counters_.computeDeduplicated;
            }
            return slot->pipeline;
        case PipelineState::Compiling:
            waited = true;
            slot->cv.wait(slotLock);
            continue;
        case PipelineState::Failed:
            if (waited) {
                if (error) *error = slot->error;
                return VK_NULL_HANDLE;
            }
            // Explicit retry after an earlier failure.
            slot->state = PipelineState::NotRequested;
            slot->error.clear();
            continue;
        case PipelineState::NotRequested:
        case PipelineState::Queued:
            slot->state = PipelineState::Compiling;
            if (name) slot->name = name;
            slot->error.clear();
            break;
        }
        break;
    }
    slotLock.unlock();

    acquireCompileSlot();
    const auto start = std::chrono::steady_clock::now();
    VkResult result = VK_ERROR_INITIALIZATION_FAILED;
    try {
        result = create ? create(&created) : VK_ERROR_INITIALIZATION_FAILED;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        result = VK_ERROR_INITIALIZATION_FAILED;
    } catch (...) {
        if (error) *error = "unknown exception during pipeline creation";
        result = VK_ERROR_INITIALIZATION_FAILED;
    }
    compileMs = elapsedMs(start);
    releaseCompileSlot();

    compileSucceeded = (result == VK_SUCCESS && created != VK_NULL_HANDLE);
    if (compileSucceeded) {
        // Publish under map->slot lock order so release() can never miss the
        // handle while a waiter is already returning it.
        std::lock_guard<std::mutex> mapLock(mapMutex_);
        std::lock_guard<std::mutex> lock(slot->mutex);
        slot->pipeline = created;
        slot->state = PipelineState::Ready;
        slot->refs = 1;
        slot->compileMs = compileMs;
        handleSlots_[reinterpret_cast<uintptr_t>(created)] = slot;
        {
            std::lock_guard<std::mutex> statsLock(statsMutex_);
            ++counters_.uniquePipelines;
            if (graphics) ++counters_.graphicsUnique;
            else ++counters_.computeUnique;
            ++counters_.totalCompileCount;
            if (graphics) ++counters_.graphicsCompileCount;
            else ++counters_.computeCompileCount;
            counters_.totalCompileMs += compileMs;
            if (graphics) counters_.graphicsCompileMs += compileMs;
            else counters_.computeCompileMs += compileMs;
            if (compileMs > counters_.maxCompileMs)
                counters_.maxCompileMs = compileMs;
        }
        slot->cv.notify_all();
        return created;
    }

    const std::string failureMessage =
        (error && !error->empty()) ? *error
                                   : "vkCreate pipeline failed";
    if (error) *error = failureMessage;
    {
        std::lock_guard<std::mutex> lock(slot->mutex);
        slot->state = PipelineState::Failed;
        slot->error = failureMessage;
        slot->cv.notify_all();
    }
    {
        std::lock_guard<std::mutex> lock(statsMutex_);
        ++counters_.creationFailures;
        ++counters_.totalCompileCount;
        if (graphics) ++counters_.graphicsCompileCount;
        else ++counters_.computeCompileCount;
        counters_.totalCompileMs += compileMs;
        if (graphics) counters_.graphicsCompileMs += compileMs;
        else counters_.computeCompileMs += compileMs;
        if (compileMs > counters_.maxCompileMs)
            counters_.maxCompileMs = compileMs;
    }
    return VK_NULL_HANDLE;
}

VkPipeline PipelineRegistry::getOrCreateGraphics(const GraphicsPipelineDesc& desc,
                                                 const CreatePipelineFn& create,
                                                 const char* name,
                                                 std::string* error) {
    return getOrCreate(true, makeKey(true, desc.serialize()), create, name,
                       error);
}

VkPipeline PipelineRegistry::getOrCreateCompute(const ComputePipelineDesc& desc,
                                                const CreatePipelineFn& create,
                                                const char* name,
                                                std::string* error) {
    return getOrCreate(false, makeKey(false, desc.serialize()), create, name,
                       error);
}

VkPipeline PipelineRegistry::find(bool graphics, const std::string& key) const {
    (void)graphics;
    std::shared_ptr<Slot> slot;
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        auto it = slots_.find(key);
        if (it == slots_.end()) return VK_NULL_HANDLE;
        slot = it->second;
    }
    std::lock_guard<std::mutex> lock(slot->mutex);
    return slot->state == PipelineState::Ready ? slot->pipeline : VK_NULL_HANDLE;
}

VkPipeline PipelineRegistry::findGraphics(const GraphicsPipelineDesc& desc) const {
    return find(true, makeKey(true, desc.serialize()));
}

VkPipeline PipelineRegistry::findCompute(const ComputePipelineDesc& desc) const {
    return find(false, makeKey(false, desc.serialize()));
}

PipelineState PipelineRegistry::state(bool graphics, const std::string& key) const {
    (void)graphics;
    std::shared_ptr<Slot> slot;
    {
        std::lock_guard<std::mutex> lock(mapMutex_);
        auto it = slots_.find(key);
        if (it == slots_.end()) return PipelineState::NotRequested;
        slot = it->second;
    }
    std::lock_guard<std::mutex> lock(slot->mutex);
    return slot->state;
}

PipelineState PipelineRegistry::graphicsState(
    const GraphicsPipelineDesc& desc) const {
    return state(true, makeKey(true, desc.serialize()));
}

PipelineState PipelineRegistry::computeState(
    const ComputePipelineDesc& desc) const {
    return state(false, makeKey(false, desc.serialize()));
}

bool PipelineRegistry::release(VkPipeline pipeline) {
    if (pipeline == VK_NULL_HANDLE) return false;
    DestroyPipelineFn destroy;
    VkPipeline toDestroy = VK_NULL_HANDLE;
    {
        std::lock_guard<std::mutex> mapLock(mapMutex_);
        auto it = handleSlots_.find(reinterpret_cast<uintptr_t>(pipeline));
        if (it == handleSlots_.end()) return false;
        std::shared_ptr<Slot> slot = it->second;
        std::lock_guard<std::mutex> slotLock(slot->mutex);
        if (slot->refs > 0) --slot->refs;
        if (slot->refs == 0) {
            toDestroy = slot->pipeline;
            slot->pipeline = VK_NULL_HANDLE;
            slot->state = PipelineState::NotRequested;
            handleSlots_.erase(it);
            slots_.erase(slot->key);
            destroy = destroy_;
        }
    }
    if (toDestroy != VK_NULL_HANDLE && destroy) destroy(toDestroy);
    return toDestroy != VK_NULL_HANDLE;
}

void PipelineRegistry::destroyAll() {
    std::vector<std::shared_ptr<Slot>> toDestroySlots;
    DestroyPipelineFn destroy;
    {
        std::lock_guard<std::mutex> mapLock(mapMutex_);
        toDestroySlots.reserve(slots_.size());
        for (const auto& [key, slot] : slots_) {
            (void)key;
            toDestroySlots.push_back(slot);
        }
        slots_.clear();
        handleSlots_.clear();
        destroy = destroy_;
    }
    std::vector<VkPipeline> pipelines;
    for (const auto& slot : toDestroySlots) {
        std::lock_guard<std::mutex> lock(slot->mutex);
        if (slot->pipeline != VK_NULL_HANDLE) {
            pipelines.push_back(slot->pipeline);
            slot->pipeline = VK_NULL_HANDLE;
            slot->state = PipelineState::NotRequested;
        }
    }
    if (destroy) {
        for (VkPipeline pipeline : pipelines) destroy(pipeline);
    }
}

PipelineRegistry::Counters PipelineRegistry::counters() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    Counters copy = counters_;
    {
        std::lock_guard<std::mutex> compileLock(compileMutex_);
        copy.activeCompileSlots = activeCompiles_;
    }
    return copy;
}

size_t PipelineRegistry::liveCount() const {
    std::lock_guard<std::mutex> lock(mapMutex_);
    size_t count = 0;
    for (const auto& [key, slot] : slots_) {
        (void)key;
        std::lock_guard<std::mutex> slotLock(slot->mutex);
        if (slot->state == PipelineState::Ready) ++count;
    }
    return count;
}
