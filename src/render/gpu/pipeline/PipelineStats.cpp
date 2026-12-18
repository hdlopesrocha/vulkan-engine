#include "src/render/gpu/pipeline/PipelineStats.hpp"

#include <cstdio>
#include <sstream>

std::string PipelineStats::format() const {
    std::ostringstream out;
    char line[256];
    out << "[PipelineStats] requests=" << totalRequests
        << " unique=" << uniquePipelines
        << " deduplicated=" << deduplicatedRequests
        << " (graphics " << graphicsUnique << "/" << graphicsRequests
        << ", compute " << computeUnique << "/" << computeRequests << ")\n";

    std::snprintf(line, sizeof(line),
                  "  compile: count=%llu total=%.2fms avg=%.2fms max=%.2fms "
                  "failures=%llu queue=%llu workers=%llu active=%llu\n",
                  static_cast<unsigned long long>(totalCompileCount),
                  totalCompileMs, averageCompileMs, maxCompileMs,
                  static_cast<unsigned long long>(creationFailures),
                  static_cast<unsigned long long>(compileQueueSize),
                  static_cast<unsigned long long>(compileWorkers),
                  static_cast<unsigned long long>(activeCompilationWorkers));
    out << line;
    std::snprintf(line, sizeof(line),
                  "  reuse: shaderModules=%llu (reused %llu) "
                  "pipelineLayouts=%llu (reused %llu) "
                  "descriptorSetLayouts=%llu (reused %llu)\n",
                  static_cast<unsigned long long>(shaderModulesCreated),
                  static_cast<unsigned long long>(shaderModuleReuses),
                  static_cast<unsigned long long>(pipelineLayoutsCreated),
                  static_cast<unsigned long long>(pipelineLayoutReuses),
                  static_cast<unsigned long long>(descriptorSetLayoutsCreated),
                  static_cast<unsigned long long>(descriptorSetLayoutReuses));
    out << line;
    std::snprintf(line, sizeof(line),
                  "  libraries: supported=%d enabled=%d components=%llu "
                  "(reused %llu) linked=%llu\n",
                  pipelineLibrariesSupported ? 1 : 0,
                  pipelineLibrariesEnabled ? 1 : 0,
                  static_cast<unsigned long long>(pipelineLibraryComponentsCreated),
                  static_cast<unsigned long long>(pipelineLibraryComponentReuses),
                  static_cast<unsigned long long>(pipelineLibraryLinkedPipelines));
    out << line;
    std::snprintf(line, sizeof(line),
                  "  binaries: supported=%llu restored=%llu stored=%llu "
                  "misses=%llu\n",
                  static_cast<unsigned long long>(pipelineBinariesSupported),
                  static_cast<unsigned long long>(pipelineBinariesRestored),
                  static_cast<unsigned long long>(pipelineBinariesStored),
                  static_cast<unsigned long long>(pipelineBinaryRestoreMisses));
    out << line;
    std::snprintf(line, sizeof(line),
                  "  cache: load=%llu bytes %.2fms save=%llu bytes %.2fms\n",
                  static_cast<unsigned long long>(cacheLoadBytes), cacheLoadMs,
                  static_cast<unsigned long long>(cacheSaveBytes), cacheSaveMs);
    out << line;
    std::snprintf(line, sizeof(line),
                  "  prewarm: sceneSwitches=%llu queued=%llu reused=%llu "
                  "cancelled=%llu\n",
                  static_cast<unsigned long long>(sceneSwitches),
                  static_cast<unsigned long long>(prewarmRequirementsQueued),
                  static_cast<unsigned long long>(prewarmRequirementsReused),
                  static_cast<unsigned long long>(prewarmRequirementsCancelled));
    out << line;
    return out.str();
}
