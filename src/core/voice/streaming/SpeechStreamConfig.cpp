#include "src/core/voice/streaming/SpeechStreamConfig.hpp"

#include <algorithm>
#include <cmath>

namespace {
constexpr uint32_t kMaxVoicesHard = 16u;
}  // namespace

void SpeechStreamConfig::sanitize() {
    sampleRate = 48000;
    channels = 2u;
    if (blockFrames < 32u) blockFrames = 32u;
    if (blockFrames > 4096u) blockFrames = 4096u;
    if (blocksPerVoice < 2u) blocksPerVoice = 2u;
    if (blocksPerVoice > 128u) blocksPerVoice = 128u;
    if (maxVoices < 1u) maxVoices = 1u;
    if (maxVoices > kMaxVoicesHard) maxVoices = kMaxVoicesHard;
    if (workerCount < 1u) workerCount = 1u;
    if (workerCount > 8u) workerCount = 8u;
    if (fadeFrames > static_cast<uint32_t>(sampleRate)) fadeFrames =
        static_cast<uint32_t>(sampleRate);
    if (jobQueueCapacity < 1u) jobQueueCapacity = 1u;
    if (jobQueueCapacity > 256u) jobQueueCapacity = 256u;
    if (!std::isfinite(softClipThreshold)) softClipThreshold = 0.80f;
    softClipThreshold = std::clamp(softClipThreshold, 0.1f, 0.99f);
}

bool SpeechStreamConfig::valid(std::string* error) const {
    if (sampleRate != 48000) {
        if (error) *error = "streaming core requires 48000 Hz output";
        return false;
    }
    if (channels != 2u) {
        if (error) *error = "streaming core outputs stereo (2 channels)";
        return false;
    }
    if (blockFrames < 32u || blockFrames > 4096u) {
        if (error) *error = "blockFrames outside [32, 4096]";
        return false;
    }
    if (blocksPerVoice < 2u || blocksPerVoice > 128u) {
        if (error) *error = "blocksPerVoice outside [2, 128]";
        return false;
    }
    if (maxVoices < 1u || maxVoices > kMaxVoicesHard) {
        if (error) *error = "maxVoices outside [1, 16]";
        return false;
    }
    if (workerCount < 1u || workerCount > 8u) {
        if (error) *error = "workerCount outside [1, 8]";
        return false;
    }
    if (fadeFrames > static_cast<uint32_t>(sampleRate)) {
        if (error) *error = "fadeFrames exceeds one second";
        return false;
    }
    if (jobQueueCapacity < 1u || jobQueueCapacity > 256u) {
        if (error) *error = "jobQueueCapacity outside [1, 256]";
        return false;
    }
    if (!std::isfinite(softClipThreshold) || softClipThreshold < 0.1f ||
        softClipThreshold > 0.99f) {
        if (error) *error = "softClipThreshold outside [0.1, 0.99]";
        return false;
    }
    return true;
}

uint64_t SpeechStreamConfig::ringBytesPerVoice() const {
    return static_cast<uint64_t>(blockFrames) * blocksPerVoice * sizeof(float) +
           static_cast<uint64_t>(blocksPerVoice) * (sizeof(uint64_t) +
                                                     sizeof(uint32_t) + 1u);
}

uint64_t SpeechStreamConfig::totalRingBytes() const {
    return ringBytesPerVoice() * static_cast<uint64_t>(maxVoices);
}
