#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "src/core/voice/expressive/ExpressiveDeliveryModel.hpp"
#include "src/core/voice/formant/FormantBlockRing.hpp"

namespace {

float clampF(float value, float lo, float hi, float fallback) {
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}

float softClip(float x, float threshold) {
    const float a = std::abs(x);
    if (a <= threshold) return x;
    const float sign = x < 0.0f ? -1.0f : 1.0f;
    const float range = std::max(1e-4f, 1.0f - threshold);
    const float y = threshold + range * std::tanh((a - threshold) / range);
    return sign * std::min(y, 1.0f);
}

}  // namespace

struct SpeechStreamingEngine::Impl {
    struct Job {
        uint32_t voiceId = 0;
        uint64_t generation = 0;
        FormantSynthesisPlan plan;
        FormantVoice voice;
        FormantSynthConfig synthConfig;
        std::unique_ptr<FormantSynthesizer> synth;
        std::vector<float> block;
    };

    struct VoiceSlot {
        FormantBlockRing ring;
        std::atomic<uint64_t> activeGeneration{0};
        std::atomic<bool> active{false};
        std::atomic<bool> paused{false};
        std::atomic<bool> producerBusy{false};
        std::atomic<float> userGain{1.0f};
        std::atomic<float> pan{0.0f};
        std::atomic<uint64_t> producedBlocks{0};
        std::atomic<uint64_t> consumedBlocks{0};
        std::atomic<uint64_t> underrunBlocks{0};
        std::atomic<uint64_t> underrunFrames{0};
        std::atomic<uint64_t> workerNanos{0};
        std::atomic<uint32_t> queueHighWater{0};
        std::atomic<uint64_t> expressiveUpdatesApplied{0};
        std::mutex expressiveMutex;
        ExpressiveParams pendingExpressive;
        float pendingExpressiveTransition = 0.08f;
        bool hasPendingExpressive = false;

        // Audio-thread-only mixer state.
        std::vector<float> scratchBlock;
        bool hasBlock = false;
        uint32_t blockCursor = 0;
        uint32_t blockLength = 0;
        bool blockEos = false;
        uint64_t blockGeneration = 0;
        uint64_t mixerGeneration = 0;
        float rampGain = 0.0f;
        float userGainCurrent = 1.0f;
    };

    SpeechStreamConfig config;
    bool configured = false;
    std::atomic<bool> shutdownFlag{false};
    std::vector<std::unique_ptr<VoiceSlot>> voices;
    std::vector<uint64_t> nextGeneration;

    std::mutex queueMutex;
    std::condition_variable queueCv;
    std::deque<std::shared_ptr<Job>> jobs;
    std::vector<std::thread> workers;

    std::atomic<uint64_t> producedBlocks{0};
    std::atomic<uint64_t> consumedBlocks{0};
    std::atomic<uint64_t> underrunBlocks{0};
    std::atomic<uint64_t> underrunFrames{0};
    std::atomic<uint64_t> cancelledUtterances{0};
    std::atomic<uint64_t> completedUtterances{0};
    std::atomic<uint64_t> failedJobs{0};
    std::atomic<uint64_t> expressiveUpdatesApplied{0};
    std::atomic<uint64_t> renderCalls{0};
    std::atomic<uint64_t> renderedFrames{0};
    std::atomic<float> peakMixed{0.0f};

    bool cancelled(const VoiceSlot& slot, uint64_t generation) const {
        return shutdownFlag.load(std::memory_order_acquire) ||
               slot.activeGeneration.load(std::memory_order_acquire) != generation;
    }

    void processJob(const std::shared_ptr<Job>& job, bool& requeue,
                    bool& throttle) {
        requeue = false;
        throttle = false;
        if (!job || job->voiceId >= voices.size()) return;
        VoiceSlot& slot = *voices[job->voiceId];
        if (cancelled(slot, job->generation)) return;
        if (!slot.producerBusy.exchange(true, std::memory_order_acq_rel)) {
            requeue = true;
            throttle = true;
            return;
        }
        if (cancelled(slot, job->generation)) {
            slot.producerBusy.store(false, std::memory_order_release);
            return;
        }
        if (!job->synth) {
            job->synth = std::make_unique<FormantSynthesizer>();
            std::string error;
            if (!job->synth->prepare(job->plan, job->voice, job->synthConfig,
                                     &error)) {
                failedJobs.fetch_add(1, std::memory_order_relaxed);
                uint64_t expected = job->generation;
                if (slot.activeGeneration.compare_exchange_strong(
                        expected, 0u, std::memory_order_acq_rel)) {
                    slot.active.store(false, std::memory_order_release);
                }
                job->synth.reset();
                slot.producerBusy.store(false, std::memory_order_release);
                return;
            }
            job->block.assign(job->synthConfig.blockFrames, 0.0f);
        }
        if (slot.ring.freeBlocks() == 0u) {
            slot.producerBusy.store(false, std::memory_order_release);
            requeue = true;
            throttle = true;
            return;
        }
        {
            bool hasUpdate = false;
            ExpressiveParams update;
            float transition = 0.08f;
            {
                std::lock_guard<std::mutex> lock(slot.expressiveMutex);
                if (slot.hasPendingExpressive) {
                    hasUpdate = true;
                    update = slot.pendingExpressive;
                    transition = slot.pendingExpressiveTransition;
                    slot.hasPendingExpressive = false;
                }
            }
            if (hasUpdate) {
                job->synth->setExpressiveTarget(update, transition);
                slot.expressiveUpdatesApplied.fetch_add(
                    1, std::memory_order_relaxed);
                expressiveUpdatesApplied.fetch_add(
                    1, std::memory_order_relaxed);
            }
        }
        const auto t0 = std::chrono::steady_clock::now();
        const std::size_t frames =
            job->synth->renderBlock(job->block.data(), job->block.size());
        const auto t1 = std::chrono::steady_clock::now();
        slot.workerNanos.fetch_add(
            static_cast<uint64_t>(
                std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0)
                    .count()),
            std::memory_order_relaxed);
        if (frames == 0u) {
            slot.producerBusy.store(false, std::memory_order_release);
            return;
        }
        if (cancelled(slot, job->generation)) {
            slot.producerBusy.store(false, std::memory_order_release);
            return;
        }
        const bool eos = job->synth->isFinished() ||
                         frames < static_cast<std::size_t>(job->block.size());
        const bool pushed = slot.ring.tryPush(
            job->block.data(), static_cast<uint32_t>(frames), job->generation,
            eos);
        if (pushed) {
            slot.producedBlocks.fetch_add(1, std::memory_order_relaxed);
            producedBlocks.fetch_add(1, std::memory_order_relaxed);
            const uint32_t occupancy = slot.ring.availableBlocks();
            uint32_t peak = slot.queueHighWater.load(std::memory_order_relaxed);
            while (occupancy > peak &&
                   !slot.queueHighWater.compare_exchange_weak(
                       peak, occupancy, std::memory_order_relaxed)) {
            }
        }
        slot.producerBusy.store(false, std::memory_order_release);
        if (!eos) {
            requeue = true;
            throttle = !pushed;
        }
    }

    void workerLoop() {
        while (true) {
            std::shared_ptr<Job> job;
            {
                std::unique_lock<std::mutex> lock(queueMutex);
                queueCv.wait(lock, [&]() {
                    return shutdownFlag.load(std::memory_order_acquire) ||
                           !jobs.empty();
                });
                if (shutdownFlag.load(std::memory_order_acquire)) return;
                job = jobs.front();
                jobs.pop_front();
            }
            bool requeue = false;
            bool throttle = false;
            processJob(job, requeue, throttle);
            if (requeue && !shutdownFlag.load(std::memory_order_acquire)) {
                bool stillValid = false;
                if (job && job->voiceId < voices.size()) {
                    stillValid = !cancelled(*voices[job->voiceId],
                                            job->generation);
                }
                if (stillValid) {
                    std::lock_guard<std::mutex> lock(queueMutex);
                    if (!shutdownFlag.load(std::memory_order_acquire))
                        jobs.push_back(job);
                }
                if (throttle)
                    std::this_thread::sleep_for(
                        std::chrono::microseconds(150));
                else
                    std::this_thread::yield();
            }
        }
    }

};

SpeechStreamingEngine::SpeechStreamingEngine() : impl_(std::make_unique<Impl>()) {}

SpeechStreamingEngine::~SpeechStreamingEngine() { shutdown(); }

bool SpeechStreamingEngine::configure(const SpeechStreamConfig& inputConfig,
                                      std::string* error) {
    if (impl_->configured) shutdown();
    SpeechStreamConfig config = inputConfig;
    if (!config.valid(error)) return false;
    impl_->config = config;
    impl_->voices.clear();
    impl_->nextGeneration.assign(config.maxVoices, 0u);
    impl_->voices.reserve(config.maxVoices);
    for (uint32_t i = 0; i < config.maxVoices; ++i) {
        auto slot = std::make_unique<Impl::VoiceSlot>();
        if (!slot->ring.configure(config.blockFrames, config.blocksPerVoice,
                                  error)) {
            impl_->voices.clear();
            return false;
        }
        slot->scratchBlock.assign(config.blockFrames, 0.0f);
        impl_->voices.push_back(std::move(slot));
    }
    impl_->shutdownFlag.store(false, std::memory_order_release);
    impl_->jobs.clear();
    impl_->configured = true;
    impl_->workers.clear();
    impl_->workers.reserve(config.workerCount);
    for (uint32_t i = 0; i < config.workerCount; ++i) {
        impl_->workers.emplace_back([this]() { impl_->workerLoop(); });
    }
    return true;
}

bool SpeechStreamingEngine::configured() const { return impl_->configured; }

const SpeechStreamConfig& SpeechStreamingEngine::config() const {
    return impl_->config;
}

bool SpeechStreamingEngine::submitPlan(uint32_t voiceId,
                                       const FormantSynthesisPlan& plan,
                                       const FormantVoice& inputVoice,
                                       float gain, float pan,
                                       std::string* error) {
    if (!impl_->configured) {
        if (error) *error = "streaming engine is not configured";
        return false;
    }
    if (voiceId >= impl_->voices.size()) {
        if (error) *error = "voiceId out of range";
        return false;
    }
    if (!plan.valid()) {
        if (error) *error = "invalid synthesis plan";
        return false;
    }
    if (plan.sampleRate != impl_->config.sampleRate) {
        if (error) *error = "plan sampleRate does not match engine";
        return false;
    }
    if (!std::isfinite(gain) || gain < 0.0f || gain > 2.0f) {
        if (error) *error = "gain outside [0, 2]";
        return false;
    }
    if (!std::isfinite(pan) || pan < -1.0f || pan > 1.0f) {
        if (error) *error = "pan outside [-1, 1]";
        return false;
    }
    if (impl_->shutdownFlag.load(std::memory_order_acquire)) {
        if (error) *error = "streaming engine is shutting down";
        return false;
    }
    FormantVoice voice = inputVoice;
    voice.sanitize();
    FormantSynthConfig synthConfig;
    synthConfig.sampleRate = impl_->config.sampleRate;
    synthConfig.blockFrames = impl_->config.blockFrames;
    Impl::VoiceSlot& slot = *impl_->voices[voiceId];
    {
        std::lock_guard<std::mutex> lock(impl_->queueMutex);
        if (impl_->jobs.size() >= impl_->config.jobQueueCapacity) {
            if (error) *error = "synthesis job queue is full";
            return false;
        }
    }
    const uint64_t generation = ++impl_->nextGeneration[voiceId];
    if (impl_->nextGeneration[voiceId] == 0u) ++impl_->nextGeneration[voiceId];
    uint64_t previous = slot.activeGeneration.exchange(
        generation, std::memory_order_acq_rel);
    if (previous != 0u)
        impl_->cancelledUtterances.fetch_add(1, std::memory_order_relaxed);
    slot.active.store(true, std::memory_order_release);
    slot.paused.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(slot.expressiveMutex);
        slot.hasPendingExpressive = false;
    }
    slot.userGain.store(gain, std::memory_order_release);
    slot.pan.store(pan, std::memory_order_release);
    auto job = std::make_shared<Impl::Job>();
    job->voiceId = voiceId;
    job->generation = generation;
    job->plan = plan;
    job->voice = voice;
    job->synthConfig = synthConfig;
    {
        std::lock_guard<std::mutex> lock(impl_->queueMutex);
        impl_->jobs.push_back(std::move(job));
    }
    impl_->queueCv.notify_one();
    return true;
}

bool SpeechStreamingEngine::replacePlan(uint32_t voiceId,
                                         const FormantSynthesisPlan& plan,
                                         const FormantVoice& voice, float gain,
                                         float pan, std::string* error) {
    return submitPlan(voiceId, plan, voice, gain, pan, error);
}

bool SpeechStreamingEngine::stopVoice(uint32_t voiceId) {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return false;
    Impl::VoiceSlot& slot = *impl_->voices[voiceId];
    const uint64_t previous =
        slot.activeGeneration.exchange(0u, std::memory_order_acq_rel);
    if (previous != 0u)
        impl_->cancelledUtterances.fetch_add(1, std::memory_order_relaxed);
    slot.active.store(false, std::memory_order_release);
    slot.paused.store(false, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(slot.expressiveMutex);
        slot.hasPendingExpressive = false;
    }
    return true;
}

bool SpeechStreamingEngine::cancelVoice(uint32_t voiceId) {
    return stopVoice(voiceId);
}

bool SpeechStreamingEngine::pauseVoice(uint32_t voiceId) {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return false;
    impl_->voices[voiceId]->paused.store(true, std::memory_order_release);
    return true;
}

bool SpeechStreamingEngine::resumeVoice(uint32_t voiceId) {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return false;
    impl_->voices[voiceId]->paused.store(false, std::memory_order_release);
    return true;
}

bool SpeechStreamingEngine::setVoiceGain(uint32_t voiceId, float gain) {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return false;
    if (!std::isfinite(gain) || gain < 0.0f || gain > 2.0f) return false;
    impl_->voices[voiceId]->userGain.store(gain, std::memory_order_release);
    return true;
}

bool SpeechStreamingEngine::setVoicePan(uint32_t voiceId, float pan) {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return false;
    if (!std::isfinite(pan) || pan < -1.0f || pan > 1.0f) return false;
    impl_->voices[voiceId]->pan.store(pan, std::memory_order_release);
    return true;
}

bool SpeechStreamingEngine::updateExpressive(uint32_t voiceId,
                                              const ExpressiveConfig& config,
                                              float transitionSeconds,
                                              std::string* error) {
    ExpressiveConfig checked = config;
    if (!checked.valid(error)) return false;
    return updateExpressiveParams(
        voiceId, ExpressiveDeliveryModel::resolve(checked, nullptr, nullptr),
        transitionSeconds, error);
}

bool SpeechStreamingEngine::updateExpressiveParams(
    uint32_t voiceId, const ExpressiveParams& inputParams,
    float transitionSeconds, std::string* error) {
    if (!impl_->configured) {
        if (error) *error = "streaming engine is not configured";
        return false;
    }
    if (voiceId >= impl_->voices.size()) {
        if (error) *error = "voiceId out of range";
        return false;
    }
    ExpressiveParams params = inputParams;
    if (!params.valid(error)) return false;
    if (!std::isfinite(transitionSeconds) || transitionSeconds < 0.0f ||
        transitionSeconds > 2.0f) {
        if (error) *error = "transitionSeconds outside [0, 2]";
        return false;
    }
    Impl::VoiceSlot& slot = *impl_->voices[voiceId];
    if (slot.activeGeneration.load(std::memory_order_acquire) == 0u ||
        !slot.active.load(std::memory_order_acquire)) {
        if (error) *error = "voice is not active";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(slot.expressiveMutex);
        slot.pendingExpressive = params;
        slot.pendingExpressiveTransition = transitionSeconds;
        slot.hasPendingExpressive = true;
    }
    return true;
}

void SpeechStreamingEngine::stopAll() {
    if (!impl_->configured) return;
    for (uint32_t i = 0; i < impl_->voices.size(); ++i) stopVoice(i);
}

void SpeechStreamingEngine::render(float* interleavedStereo,
                                   uint32_t frameCount) {
    if (!interleavedStereo || frameCount == 0u) return;
    const std::size_t samples = static_cast<std::size_t>(frameCount) * 2u;
    std::fill(interleavedStereo, interleavedStereo + samples, 0.0f);
    if (!impl_->configured) return;
    const SpeechStreamConfig& config = impl_->config;
    const float rampStep = config.fadeFrames > 0u
        ? 1.0f / static_cast<float>(config.fadeFrames)
        : 1.0f;
    const float userGainStep = rampStep * 0.5f;
    float localPeak = 0.0f;
    for (uint32_t vi = 0; vi < impl_->voices.size(); ++vi) {
        Impl::VoiceSlot& slot = *impl_->voices[vi];
        const uint64_t desired =
            slot.activeGeneration.load(std::memory_order_acquire);
        const bool paused = slot.paused.load(std::memory_order_acquire);
        if (slot.mixerGeneration != desired) {
            const bool fadingOld = slot.hasBlock && slot.rampGain > 0.0001f &&
                                   slot.blockGeneration != 0u &&
                                   slot.blockGeneration != desired;
            if (!fadingOld) {
                slot.hasBlock = false;
                slot.blockCursor = 0;
                slot.blockLength = 0;
                slot.blockEos = false;
                slot.blockGeneration = 0;
                slot.mixerGeneration = desired;
                slot.rampGain = 0.0f;
                if (slot.ring.configured()) {
                    if (desired != 0u)
                        slot.ring.discardOlderGenerations(desired);
                    else
                        slot.ring.discardOlderGenerations(0u);
                }
            }
        }
        if (desired == 0u && !slot.hasBlock && slot.rampGain <= 0.0f) {
            slot.mixerGeneration = desired;
            continue;
        }
        if (paused && desired != 0u && !slot.hasBlock &&
            slot.rampGain <= 0.0f) {
            continue;
        }
        const float targetUserGain =
            clampF(slot.userGain.load(std::memory_order_acquire), 0.0f, 2.0f, 1.0f);
        const float pan =
            clampF(slot.pan.load(std::memory_order_acquire), -1.0f, 1.0f, 0.0f);
        const float leftPan = pan <= 0.0f ? 1.0f : 1.0f - pan;
        const float rightPan = pan >= 0.0f ? 1.0f : 1.0f + pan;
        uint64_t localConsumedBlocks = 0;
        uint64_t localUnderrunBlocks = 0;
        uint64_t localUnderrunFrames = 0;
        for (uint32_t f = 0; f < frameCount; ++f) {
            const bool oldFade = slot.mixerGeneration != desired;
            const float targetRamp =
                (!oldFade && desired != 0u && !paused) ? 1.0f : 0.0f;
            float source = 0.0f;
            bool consumedSource = false;
            if (slot.hasBlock && slot.blockCursor < slot.blockLength) {
                const bool shouldConsume =
                    (targetRamp > slot.rampGain) || (slot.rampGain > 0.0f);
                if (shouldConsume) {
                    source = slot.scratchBlock[slot.blockCursor++];
                    consumedSource = true;
                }
            } else if (!slot.hasBlock) {
                const bool needFetch = (targetRamp > 0.0f) ||
                                       (oldFade && slot.rampGain > 0.0f) ||
                                       (paused && slot.rampGain > 0.0f);
                if (needFetch) {
                    bool got = false;
                    while (true) {
                        uint32_t frames = 0;
                        uint64_t gen = 0;
                        bool eos = false;
                        if (!slot.ring.tryPop(slot.scratchBlock.data(),
                                              config.blockFrames, frames, gen,
                                              eos))
                            break;
                        ++localConsumedBlocks;
                        if (gen != slot.mixerGeneration) continue;
                        slot.hasBlock = true;
                        slot.blockCursor = 0;
                        slot.blockLength = frames;
                        slot.blockEos = eos;
                        slot.blockGeneration = gen;
                        got = true;
                        break;
                    }
                    if (got) {
                        source = slot.scratchBlock[slot.blockCursor++];
                        consumedSource = true;
                    } else if (desired != 0u && !paused && !oldFade) {
                        ++localUnderrunBlocks;
                        localUnderrunFrames += frameCount - f;
                        slot.rampGain = 0.0f;
                        break;
                    } else if (oldFade || paused) {
                        slot.rampGain = 0.0f;
                        if (oldFade) {
                            slot.mixerGeneration = desired;
                            if (desired != 0u)
                                slot.ring.discardOlderGenerations(desired);
                            else
                                slot.ring.discardOlderGenerations(0u);
                        }
                    }
                }
            }
            if (consumedSource) {
                if (targetRamp > slot.rampGain)
                    slot.rampGain =
                        std::min(targetRamp, slot.rampGain + rampStep);
                else if (targetRamp < slot.rampGain)
                    slot.rampGain =
                        std::max(targetRamp, slot.rampGain - rampStep);
                if (oldFade && slot.rampGain <= 0.0f) {
                    slot.hasBlock = false;
                    slot.blockCursor = 0;
                    slot.blockLength = 0;
                    slot.blockEos = false;
                    slot.blockGeneration = 0;
                    slot.mixerGeneration = desired;
                    if (desired != 0u)
                        slot.ring.discardOlderGenerations(desired);
                    else
                        slot.ring.discardOlderGenerations(0u);
                    slot.rampGain = 0.0f;
                }
                if (slot.userGainCurrent < targetUserGain)
                    slot.userGainCurrent =
                        std::min(targetUserGain,
                                 slot.userGainCurrent + userGainStep);
                else if (slot.userGainCurrent > targetUserGain)
                    slot.userGainCurrent =
                        std::max(targetUserGain,
                                 slot.userGainCurrent - userGainStep);
                const float mixGain =
                    source * slot.rampGain * slot.userGainCurrent;
                interleavedStereo[2u * f] += mixGain * leftPan;
                interleavedStereo[2u * f + 1u] += mixGain * rightPan;
                if (slot.blockCursor >= slot.blockLength) {
                    const bool eos = slot.blockEos;
                    const uint64_t blockGen = slot.blockGeneration;
                    slot.hasBlock = false;
                    slot.blockCursor = 0;
                    slot.blockLength = 0;
                    slot.blockEos = false;
                    slot.blockGeneration = 0;
                    if (oldFade || slot.mixerGeneration != desired) {
                        slot.mixerGeneration = desired;
                        slot.rampGain = 0.0f;
                        if (desired != 0u)
                            slot.ring.discardOlderGenerations(desired);
                        else
                            slot.ring.discardOlderGenerations(0u);
                    } else if (eos && blockGen == desired) {
                        uint64_t expected = desired;
                        if (slot.activeGeneration.compare_exchange_strong(
                                expected, 0u, std::memory_order_acq_rel)) {
                            slot.active.store(false, std::memory_order_release);
                            impl_->completedUtterances.fetch_add(
                                1, std::memory_order_relaxed);
                            slot.mixerGeneration = 0u;
                        }
                        slot.rampGain = 0.0f;
                    }
                }
            } else if (oldFade && slot.rampGain > 0.0f) {
                slot.rampGain = std::max(0.0f, slot.rampGain - rampStep);
            }
        }
        if (localConsumedBlocks != 0u) {
            slot.consumedBlocks.fetch_add(localConsumedBlocks,
                                          std::memory_order_relaxed);
            impl_->consumedBlocks.fetch_add(localConsumedBlocks,
                                            std::memory_order_relaxed);
        }
        if (localUnderrunBlocks != 0u) {
            slot.underrunBlocks.fetch_add(localUnderrunBlocks,
                                          std::memory_order_relaxed);
            slot.underrunFrames.fetch_add(localUnderrunFrames,
                                          std::memory_order_relaxed);
            impl_->underrunBlocks.fetch_add(localUnderrunBlocks,
                                            std::memory_order_relaxed);
            impl_->underrunFrames.fetch_add(localUnderrunFrames,
                                            std::memory_order_relaxed);
        }
    }
    const float threshold = config.softClipThreshold;
    for (std::size_t i = 0; i < samples; ++i) {
        const float clipped = softClip(interleavedStereo[i], threshold);
        interleavedStereo[i] = clipped;
        const float a = std::abs(clipped);
        if (a > localPeak) localPeak = a;
    }
    if (!std::isfinite(localPeak)) localPeak = 0.0f;
    float previousPeak = impl_->peakMixed.load(std::memory_order_relaxed);
    while (localPeak > previousPeak &&
           !impl_->peakMixed.compare_exchange_weak(
               previousPeak, localPeak, std::memory_order_relaxed)) {
    }
    impl_->renderCalls.fetch_add(1, std::memory_order_relaxed);
    impl_->renderedFrames.fetch_add(frameCount, std::memory_order_relaxed);
}

uint32_t SpeechStreamingEngine::maxVoices() const {
    return impl_->configured ? static_cast<uint32_t>(impl_->voices.size()) : 0u;
}

bool SpeechStreamingEngine::voiceActive(uint32_t voiceId) const {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return false;
    return impl_->voices[voiceId]->active.load(std::memory_order_acquire);
}

uint64_t SpeechStreamingEngine::activeGeneration(uint32_t voiceId) const {
    if (!impl_->configured || voiceId >= impl_->voices.size()) return 0u;
    return impl_->voices[voiceId]->activeGeneration.load(
        std::memory_order_acquire);
}

SpeechStreamDiagnostics SpeechStreamingEngine::diagnostics() const {
    SpeechStreamDiagnostics d;
    d.configured = impl_->configured;
    if (!impl_->configured) return d;
    d.maxVoices = static_cast<uint32_t>(impl_->voices.size());
    d.sampleRate = static_cast<uint32_t>(impl_->config.sampleRate);
    d.blockFrames = impl_->config.blockFrames;
    d.totalRingBytes = impl_->config.totalRingBytes();
    for (const auto& slot : impl_->voices) {
        if (slot->active.load(std::memory_order_acquire)) ++d.activeVoices;
        d.producedBlocks += slot->producedBlocks.load(std::memory_order_relaxed);
        d.consumedBlocks += slot->consumedBlocks.load(std::memory_order_relaxed);
        d.underrunBlocks += slot->underrunBlocks.load(std::memory_order_relaxed);
        d.underrunFrames += slot->underrunFrames.load(std::memory_order_relaxed);
        d.workerTotalMs +=
            static_cast<double>(slot->workerNanos.load(std::memory_order_relaxed)) /
            1.0e6;
        d.expressiveUpdatesApplied +=
            slot->expressiveUpdatesApplied.load(std::memory_order_relaxed);
    }
    {
        std::lock_guard<std::mutex> lock(
            const_cast<Impl*>(impl_.get())->queueMutex);
        d.pendingJobs = static_cast<uint32_t>(impl_->jobs.size());
    }
    d.cancelledUtterances =
        impl_->cancelledUtterances.load(std::memory_order_relaxed);
    d.completedUtterances =
        impl_->completedUtterances.load(std::memory_order_relaxed);
    d.failedJobs = impl_->failedJobs.load(std::memory_order_relaxed);
    d.renderCalls = impl_->renderCalls.load(std::memory_order_relaxed);
    d.renderedFrames = impl_->renderedFrames.load(std::memory_order_relaxed);
    d.peakMixed = impl_->peakMixed.load(std::memory_order_relaxed);
    return d;
}

SpeechStreamVoiceDiagnostics SpeechStreamingEngine::voiceDiagnostics(
    uint32_t voiceId) const {
    SpeechStreamVoiceDiagnostics d;
    d.voiceId = voiceId;
    if (!impl_->configured || voiceId >= impl_->voices.size()) return d;
    const Impl::VoiceSlot& slot = *impl_->voices[voiceId];
    d.active = slot.active.load(std::memory_order_acquire);
    d.paused = slot.paused.load(std::memory_order_acquire);
    d.workerBusy = slot.producerBusy.load(std::memory_order_acquire);
    d.generation =
        slot.activeGeneration.load(std::memory_order_acquire);
    d.queueOccupancyBlocks = slot.ring.availableBlocks();
    d.queueHighWaterBlocks = slot.queueHighWater.load(std::memory_order_relaxed);
    d.producedBlocks = slot.producedBlocks.load(std::memory_order_relaxed);
    d.consumedBlocks = slot.consumedBlocks.load(std::memory_order_relaxed);
    d.underrunBlocks = slot.underrunBlocks.load(std::memory_order_relaxed);
    d.underrunFrames = slot.underrunFrames.load(std::memory_order_relaxed);
    d.workerMs =
        static_cast<double>(slot.workerNanos.load(std::memory_order_relaxed)) /
        1.0e6;
    d.expressiveUpdatesApplied =
        slot.expressiveUpdatesApplied.load(std::memory_order_relaxed);
    {
        std::lock_guard<std::mutex> lock(
            const_cast<Impl::VoiceSlot&>(slot).expressiveMutex);
        d.expressiveUpdatePending = slot.hasPendingExpressive;
    }
    d.userGain = slot.userGain.load(std::memory_order_relaxed);
    d.pan = slot.pan.load(std::memory_order_relaxed);
    return d;
}

void SpeechStreamingEngine::shutdown() {
    if (!impl_) return;
    impl_->shutdownFlag.store(true, std::memory_order_release);
    if (impl_->configured) {
        for (uint32_t i = 0; i < impl_->voices.size(); ++i) {
            impl_->voices[i]->activeGeneration.store(0u,
                                                     std::memory_order_release);
            impl_->voices[i]->active.store(false, std::memory_order_release);
        }
    }
    {
        std::lock_guard<std::mutex> lock(impl_->queueMutex);
        impl_->jobs.clear();
    }
    impl_->queueCv.notify_all();
    for (std::thread& t : impl_->workers)
        if (t.joinable()) t.join();
    impl_->workers.clear();
    impl_->voices.clear();
    impl_->configured = false;
}
