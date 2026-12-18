#pragma once

#include <mutex>

// Legacy global serialization point for driver pipeline compilation.
//
// Retained for compatibility with any out-of-tree call site. In-tree pipeline
// creation now goes through PipelineManager/PipelineRegistry, whose per-key
// slots and configurable compile-credit semaphore (default one concurrent
// driver call, preserving RADV 680M stability) replace the single global lock;
// registry/layout/module state is never locked while the driver compiles.
std::mutex& pipelineCompileMutex();

// Scoped helper: run one pipeline creation call under the compile mutex.
template <typename Fn>
decltype(auto) withPipelineCompileLock(Fn&& fn) {
    std::lock_guard<std::mutex> lock(pipelineCompileMutex());
    return fn();
}
