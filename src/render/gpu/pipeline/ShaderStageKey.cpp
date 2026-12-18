#include "src/render/gpu/pipeline/ShaderStageKey.hpp"

#include "src/render/gpu/pipeline/PipelineHash.hpp"

std::vector<uint8_t> ShaderStageKey::serialize() const {
    std::vector<uint8_t> out;
    PipelineHash::appendEnum(out, stage);
    PipelineHash::appendString(out, entryPoint);
    PipelineHash::appendU64(out, moduleHash);
    PipelineHash::appendU64(out, moduleSize);
    PipelineHash::appendU32(out, static_cast<uint32_t>(specialization.size()));
    PipelineHash::appendBytes(out, specialization.data(), specialization.size());
    return out;
}
