#pragma once

#include <mutex>

// Global serialization point for driver pipeline compilation.
//
// vkCreateGraphicsPipelines / vkCreateComputePipelines can spend a long time
// inside the vendor compiler for the large raymarch shaders. Creating several
// of them concurrently (the async renderer-init groups, the texture mixer and
// the main thread) has been observed to deadlock inside RADV's shader
// compiler. Every pipeline creation goes through this mutex so the driver only
// ever compiles one pipeline at a time; the renderers keep their own async
// setup, they just serialize the vkCreate*Pipelines call itself.
std::mutex& pipelineCompileMutex();

// Scoped helper: run one pipeline creation call under the compile mutex.
template <typename Fn>
decltype(auto) withPipelineCompileLock(Fn&& fn) {
    std::lock_guard<std::mutex> lock(pipelineCompileMutex());
    return fn();
}
