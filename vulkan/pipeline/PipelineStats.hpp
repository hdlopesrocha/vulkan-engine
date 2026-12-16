#pragma once

#include <cstdint>
#include <string>

// Snapshot of unified pipeline diagnostics. Counters are cumulative since
// startup; timings are milliseconds.
struct PipelineStats {
    uint64_t totalRequests = 0;
    uint64_t graphicsRequests = 0;
    uint64_t computeRequests = 0;

    uint64_t uniquePipelines = 0;
    uint64_t graphicsUnique = 0;
    uint64_t computeUnique = 0;

    uint64_t deduplicatedRequests = 0;
    uint64_t graphicsDeduplicated = 0;
    uint64_t computeDeduplicated = 0;

    uint64_t cacheLoaded = 0;
    uint64_t cacheLoadBytes = 0;
    double cacheLoadMs = 0.0;
    uint64_t cacheSaved = 0;
    uint64_t cacheSaveBytes = 0;
    double cacheSaveMs = 0.0;

    uint64_t shaderModulesCreated = 0;
    uint64_t shaderModuleReuses = 0;

    uint64_t descriptorSetLayoutsCreated = 0;
    uint64_t descriptorSetLayoutReuses = 0;
    uint64_t pipelineLayoutsCreated = 0;
    uint64_t pipelineLayoutReuses = 0;

    uint64_t pipelineLibraryComponentsCreated = 0;
    uint64_t pipelineLibraryComponentReuses = 0;
    uint64_t pipelineLibraryLinkedPipelines = 0;
    bool pipelineLibrariesSupported = false;
    bool pipelineLibrariesEnabled = false;

    uint64_t creationFailures = 0;
    uint64_t compileQueueSize = 0;
    uint64_t activeCompilationWorkers = 0;
    uint64_t compileWorkers = 0;

    uint64_t totalCompileCount = 0;
    double totalCompileMs = 0.0;
    double averageCompileMs = 0.0;
    double maxCompileMs = 0.0;
    double graphicsCompileMs = 0.0;
    double computeCompileMs = 0.0;
    uint64_t graphicsCompileCount = 0;
    uint64_t computeCompileCount = 0;

    uint64_t pipelineBinariesSupported = 0;
    uint64_t pipelineBinariesRestored = 0;
    uint64_t pipelineBinariesStored = 0;
    uint64_t pipelineBinaryRestoreMisses = 0;

    uint64_t sceneSwitches = 0;
    uint64_t prewarmRequirementsQueued = 0;
    uint64_t prewarmRequirementsReused = 0;
    uint64_t prewarmRequirementsCancelled = 0;

    std::string format() const;
};
