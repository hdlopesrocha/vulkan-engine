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
    src/render/gpu/pipeline/PipelineHash.cpp
    src/render/gpu/pipeline/ShaderStageKey.cpp
    src/render/gpu/pipeline/GraphicsPipelineDesc.cpp
    src/render/gpu/pipeline/ComputePipelineDesc.cpp
    src/render/gpu/pipeline/DescriptorSetLayoutDesc.cpp
    src/render/gpu/pipeline/DescriptorSetLayoutRegistry.cpp
    src/render/gpu/pipeline/PipelineLayoutDesc.cpp
    src/render/gpu/pipeline/PipelineLayoutRegistry.cpp
    src/render/gpu/pipeline/ShaderModuleCache.cpp
    src/render/gpu/pipeline/PipelineRegistry.cpp
    src/render/gpu/pipeline/AsyncPipelineCompiler.cpp
    src/render/gpu/pipeline/PipelinePrewarmer.cpp
    src/render/gpu/pipeline/PipelineCacheIdentity.cpp
    src/render/gpu/pipeline/PipelineCacheStore.cpp
    src/render/gpu/pipeline/GraphicsPipelineLibrary.cpp
    src/render/gpu/pipeline/PipelineBinaryCache.cpp
    src/render/gpu/pipeline/PipelineStats.cpp
    src/render/gpu/pipeline/PipelineManager.cpp
)

g++ -std=c++23 -O2 -Wall -Wextra -pthread \
    -Ithird_party/Vulkan-Headers/include -I. \
    $(pkg-config --cflags vulkan 2>/dev/null || true) \
    "${SRC[@]}" \
    $(pkg-config --libs vulkan 2>/dev/null || echo -lvulkan) \
    -o "$OUT"

"$OUT"
