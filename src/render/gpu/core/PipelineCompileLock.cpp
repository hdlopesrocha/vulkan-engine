#include "src/render/gpu/core/PipelineCompileLock.hpp"

std::mutex& pipelineCompileMutex() {
    static std::mutex mutex;
    return mutex;
}
