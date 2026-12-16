#!/usr/bin/env bash
# CPU-only tests for the unified pipeline management subsystem.
# Compiles tests/pipeline_test.cpp with the Vulkan-free pipeline sources (the
# vendored headers supply the Vulkan types; no Vulkan device or window needed).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

OUT="${TMPDIR:-/tmp}/pipeline_test"
SRC=(
    tests/pipeline_test.cpp
    vulkan/pipeline/PipelineHash.cpp
    vulkan/pipeline/ShaderStageKey.cpp
    vulkan/pipeline/GraphicsPipelineDesc.cpp
    vulkan/pipeline/ComputePipelineDesc.cpp
    vulkan/pipeline/DescriptorSetLayoutDesc.cpp
    vulkan/pipeline/DescriptorSetLayoutRegistry.cpp
    vulkan/pipeline/PipelineLayoutDesc.cpp
    vulkan/pipeline/PipelineLayoutRegistry.cpp
    vulkan/pipeline/ShaderModuleCache.cpp
    vulkan/pipeline/PipelineRegistry.cpp
    vulkan/pipeline/AsyncPipelineCompiler.cpp
    vulkan/pipeline/PipelinePrewarmer.cpp
    vulkan/pipeline/PipelineCacheIdentity.cpp
    vulkan/pipeline/PipelineCacheStore.cpp
    vulkan/pipeline/GraphicsPipelineLibrary.cpp
    vulkan/pipeline/PipelineBinaryCache.cpp
    vulkan/pipeline/PipelineStats.cpp
    vulkan/pipeline/PipelineManager.cpp
)

g++ -std=c++23 -O2 -Wall -Wextra -pthread \
    -Ithird_party/Vulkan-Headers/include -I. \
    $(pkg-config --cflags vulkan 2>/dev/null || true) \
    "${SRC[@]}" \
    $(pkg-config --libs vulkan 2>/dev/null || echo -lvulkan) \
    -o "$OUT"

"$OUT"
