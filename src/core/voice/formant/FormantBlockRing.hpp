#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

// Bounded single-producer/single-consumer block queue for streaming PCM.
// configure() allocates once; tryPush/tryPop/discardOlderGenerations perform no
// allocation, blocking or logging and are safe for a producer thread and a
// consumer thread. Memory ordering: producer writes the slot then publishes
// writeCounter_ with release; consumer reads writeCounter_ with acquire before
// reading the slot, then publishes readCounter_ with release; producer reads
// readCounter_ with acquire. reset() must only be called while both sides are
// quiescent.
class FormantBlockRing {
public:
    FormantBlockRing() = default;

    bool configure(uint32_t blockFrames, uint32_t blockCount,
                   std::string* error = nullptr);
    bool configured() const;
    uint32_t blockFrames() const;
    uint32_t blockCount() const;
    void reset();

    uint32_t availableBlocks() const;
    uint32_t freeBlocks() const;

    bool tryPush(const float* samples, uint32_t frames, uint64_t generation,
                 bool eos);
    bool tryPop(float* out, uint32_t capacity, uint32_t& outFrames,
                uint64_t& outGeneration, bool& outEos);
    uint32_t discardOlderGenerations(uint64_t activeGeneration);

private:
    std::vector<float> pcm_;
    std::vector<uint64_t> generation_;
    std::vector<uint32_t> frames_;
    std::vector<uint8_t> eos_;
    uint32_t blockFrames_ = 0;
    uint32_t blockCount_ = 0;
    // Monotonic free-running counters; slot = counter % blockCount_.
    std::atomic<uint64_t> writeCounter_{0};
    std::atomic<uint64_t> readCounter_{0};
};
