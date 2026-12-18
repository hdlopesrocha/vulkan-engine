#include "src/render/gpu/pipeline/ComputePipelineDesc.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

std::vector<uint8_t> ComputePipelineDesc::serialize() const {
    std::vector<uint8_t> out;
    PipelineHash::appendU32(out, static_cast<uint32_t>(flags));
    const std::vector<uint8_t> stageBytes = stage.serialize();
    PipelineHash::appendU32(out, static_cast<uint32_t>(stageBytes.size()));
    PipelineHash::appendBytes(out, stageBytes.data(), stageBytes.size());
    PipelineHash::appendU32(out, static_cast<uint32_t>(layoutKey.size()));
    PipelineHash::appendBytes(out, layoutKey.data(), layoutKey.size());
    PipelineHash::appendI32(out, basePipelineIndex);
    return out;
}
