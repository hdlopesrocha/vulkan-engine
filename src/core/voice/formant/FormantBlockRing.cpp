#include "src/core/voice/formant/FormantBlockRing.hpp"

#include <algorithm>

bool FormantBlockRing::configure(uint32_t blockFrames, uint32_t blockCount,
                                 std::string* error) {
    if (blockFrames == 0u || blockCount == 0u) {
        if (error) *error = "blockFrames and blockCount must be positive";
        return false;
    }
    if (blockFrames > 65536u || blockCount > 65536u) {
        if (error) *error = "block ring dimensions too large";
        return false;
    }
    const uint64_t samples =
        static_cast<uint64_t>(blockFrames) * blockCount;
    if (samples > 16u * 1024u * 1024u) {
        if (error) *error = "block ring memory budget exceeded";
        return false;
    }
    blockFrames_ = blockFrames;
    blockCount_ = blockCount;
    pcm_.assign(static_cast<std::size_t>(samples), 0.0f);
    generation_.assign(blockCount, 0u);
    frames_.assign(blockCount, 0u);
    eos_.assign(blockCount, 0u);
    reset();
    return true;
}

bool FormantBlockRing::configured() const {
    return blockFrames_ > 0u && blockCount_ > 0u;
}

uint32_t FormantBlockRing::blockFrames() const { return blockFrames_; }
uint32_t FormantBlockRing::blockCount() const { return blockCount_; }

void FormantBlockRing::reset() {
    writeCounter_.store(0u, std::memory_order_relaxed);
    readCounter_.store(0u, std::memory_order_relaxed);
}

uint32_t FormantBlockRing::availableBlocks() const {
    if (!configured()) return 0u;
    const uint64_t write = writeCounter_.load(std::memory_order_acquire);
    const uint64_t read = readCounter_.load(std::memory_order_acquire);
    if (write <= read) return 0u;
    return static_cast<uint32_t>(std::min<uint64_t>(write - read, blockCount_));
}

uint32_t FormantBlockRing::freeBlocks() const {
    if (!configured()) return 0u;
    return blockCount_ - availableBlocks();
}

bool FormantBlockRing::tryPush(const float* samples, uint32_t frames,
                               uint64_t generation, bool eos) {
    if (!configured() || !samples || frames == 0u || frames > blockFrames_)
        return false;
    const uint64_t write = writeCounter_.load(std::memory_order_relaxed);
    const uint64_t read = readCounter_.load(std::memory_order_acquire);
    if (write - read >= blockCount_) return false;
    const std::size_t slot =
        static_cast<std::size_t>(write % blockCount_);
    float* dst = pcm_.data() + slot * blockFrames_;
    std::copy(samples, samples + frames, dst);
    frames_[slot] = frames;
    generation_[slot] = generation;
    eos_[slot] = eos ? 1u : 0u;
    writeCounter_.store(write + 1u, std::memory_order_release);
    return true;
}

bool FormantBlockRing::tryPop(float* out, uint32_t capacity,
                              uint32_t& outFrames, uint64_t& outGeneration,
                              bool& outEos) {
    outFrames = 0u;
    outGeneration = 0u;
    outEos = false;
    if (!configured() || !out) return false;
    const uint64_t read = readCounter_.load(std::memory_order_relaxed);
    const uint64_t write = writeCounter_.load(std::memory_order_acquire);
    if (read == write) return false;
    const std::size_t slot =
        static_cast<std::size_t>(read % blockCount_);
    const uint32_t storedFrames = frames_[slot];
    if (capacity < storedFrames) return false;
    std::copy(pcm_.data() + slot * blockFrames_,
              pcm_.data() + slot * blockFrames_ + storedFrames, out);
    outFrames = storedFrames;
    outGeneration = generation_[slot];
    outEos = eos_[slot] != 0u;
    readCounter_.store(read + 1u, std::memory_order_release);
    return true;
}

uint32_t FormantBlockRing::discardOlderGenerations(uint64_t activeGeneration) {
    if (!configured()) return 0u;
    // Consumer-side discard: only this thread advances readCounter_. Bound
    // work to the currently queued blocks to keep the operation predictable.
    uint32_t discarded = 0u;
    for (uint32_t i = 0; i < blockCount_; ++i) {
        const uint64_t read = readCounter_.load(std::memory_order_relaxed);
        const uint64_t write = writeCounter_.load(std::memory_order_acquire);
        if (read == write) break;
        const std::size_t slot =
            static_cast<std::size_t>(read % blockCount_);
        if (generation_[slot] == activeGeneration) break;
        readCounter_.store(read + 1u, std::memory_order_release);
        ++discarded;
    }
    return discarded;
}
