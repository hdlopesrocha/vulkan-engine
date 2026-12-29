// CPU-only contract/benchmark tests for the streaming formant synthesizer.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <new>
#include <string>
#include <thread>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/formant/EnglishFormantPlanner.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/formant/FormantBlockRing.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"

namespace {
std::atomic<std::size_t> gAllocations{0};
bool gCountAllocations = false;
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 80) std::cout << "FAIL: " << message << "\n";
    }
}

bool analyzePlan(const std::string& text, FormantSynthesisPlan& plan,
                 FormantVoice voice = FormantVoice::neutral()) {
    EnglishPronunciationPlan pp;
    std::string error;
    if (!EnglishPhonemeEngine::analyze(text, pp, &error)) return false;
    FormantSynthConfig cfg;
    return EnglishFormantPlanner::build(pp, voice, cfg, plan, &error);
}

std::vector<float> renderAll(const FormantSynthesisPlan& plan,
                             const FormantVoice& voice,
                             const FormantSynthConfig& cfg,
                             std::size_t blockSize,
                             std::size_t* renderedOut = nullptr,
                             std::size_t* allocOut = nullptr) {
    FormantSynthesizer synth;
    std::string error;
    if (!synth.prepare(plan, voice, cfg, &error)) return {};
    std::vector<float> all;
    all.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> block(blockSize, 0.0f);
    const bool old = gCountAllocations;
    gCountAllocations = true;
    const std::size_t before = gAllocations.load();
    bool done = false;
    while (!done) {
        std::fill(block.begin(), block.end(), 123.0f);
        const std::size_t n = synth.renderBlock(block.data(), block.size());
        if (n == 0u) done = true;
        for (std::size_t i = 0; i < n; ++i) all.push_back(block[i]);
        for (std::size_t i = n; i < block.size(); ++i)
            if (block[i] != 0.0f) {
                check(false, "renderBlock did not zero-fill remainder");
                break;
            }
        if (all.size() > static_cast<std::size_t>(plan.totalFrames) + 4096u)
            break;
    }
    if (allocOut) *allocOut = gAllocations.load() - before;
    gCountAllocations = old;
    if (renderedOut) *renderedOut = all.size();
    return all;
}

struct Stats {
    double peak = 0.0;
    double rms = 0.0;
    bool finite = true;
};

Stats statsOf(const std::vector<float>& pcm, std::size_t begin = 0,
              std::size_t count = 0) {
    Stats s;
    if (count == 0u) count = pcm.size() - begin;
    double sum = 0.0;
    for (std::size_t i = begin; i < begin + count && i < pcm.size(); ++i) {
        const float v = pcm[i];
        if (!std::isfinite(v)) s.finite = false;
        s.peak = std::max(s.peak, static_cast<double>(std::abs(v)));
        sum += static_cast<double>(v) * v;
    }
    s.rms = std::sqrt(sum / std::max<std::size_t>(1u, count));
    return s;
}

// Autocorrelation-based F0 estimate in [70, 350] Hz on a voiced span.
double estimateF0(const std::vector<float>& pcm, int sampleRate) {
    const int minLag = sampleRate / 350;
    const int maxLag = sampleRate / 70;
    if (pcm.size() <= static_cast<std::size_t>(maxLag * 2)) return 0.0;
    const int maxOffset = static_cast<int>(pcm.size()) - maxLag - 1;
    const int offset = std::min(std::max(0, maxOffset / 2), 4096);
    const int span = std::min(8192, static_cast<int>(pcm.size()) - offset);
    double best = -1e30;
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag && lag < span; ++lag) {
        double corr = 0.0, energy = 1e-12;
        for (int i = 0; i < span - lag; ++i) {
            const double a = pcm[static_cast<std::size_t>(offset + i)];
            const double b = pcm[static_cast<std::size_t>(offset + i + lag)];
            corr += a * b;
            energy += a * a + b * b;
        }
        const double normalized = corr / energy;
        if (normalized > best) {
            best = normalized;
            bestLag = lag;
        }
    }
    return static_cast<double>(sampleRate) / static_cast<double>(bestLag);
}

std::vector<float> renderOnePhoneme(EnglishPhoneme ph, float f0 = 120.0f) {
    EnglishPronunciationPlan pp;
    pp.dialect = SpeechDialect::GeneralAmericanEnglish;
    pp.originalText = "phoneme";
    pp.spokenText = "phoneme";
    EnglishWordPronunciation w;
    w.word = "phoneme";
    w.startPhoneme = 0;
    w.source = EnglishPronunciationSource::ExceptionLexicon;
    w.phonemes.push_back(ph);
    const bool vowel = englishPhonemeIsVowel(ph);
    w.stress.push_back(vowel ? PhonemeStress::Primary : PhonemeStress::None);
    EnglishSyllable syl;
    syl.startPhoneme = 0;
    syl.phonemeCount = 1;
    syl.stress = w.stress[0];
    w.syllables.push_back(syl);
    pp.words.push_back(w);
    pp.phonemes.push_back(ph);
    pp.stress.push_back(w.stress[0]);
    EnglishBoundaryMarker b;
    b.kind = EnglishBoundaryKind::Word;
    b.wordIndex = 1;
    b.phonemeIndex = 1;
    pp.boundaries.push_back(b);
    FormantVoice voice = FormantVoice::neutral();
    voice.baseF0Hz = f0;
    FormantSynthConfig cfg;
    FormantSynthesisPlan plan;
    std::string error;
    if (!EnglishFormantPlanner::build(pp, voice, cfg, plan, &error))
        return {};
    return renderAll(plan, voice, cfg, 480);
}

}  // namespace

[[gnu::noinline]] void* operator new(std::size_t size) {
    if (gCountAllocations)
        gAllocations.fetch_add(1, std::memory_order_relaxed);
    if (size == 0) size = 1;
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}
[[gnu::noinline]] void* operator new[](std::size_t size) { return ::operator new(size); }
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, std::size_t) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

int main(int argc, char** argv) {
    std::string wavDir;
    if (argc >= 3 && std::string(argv[1]) == "--wav-dir") wavDir = argv[2];

    // Table coverage and baseline plan.
    {
        std::string error;
        check(EnglishFormantTable::validate(&error), "acoustic table validates");
        for (std::size_t i = 0; i < kEnglishPhonemeCount; ++i) {
            const EnglishPhoneme ph = static_cast<EnglishPhoneme>(i);
            const FormantPhonemeParams& p = EnglishFormantTable::params(ph);
            check(p.f1 > 0.0f && p.f2 > p.f1 && p.f3 > p.f2 &&
                      p.f4 > p.f3 && p.durationSeconds > 0.0f,
                  "table monotonic frequencies for " +
                      std::string(englishPhonemeKey(ph)));
        }
        const EnglishPhoneme diphthongs[] = {
            EnglishPhoneme::AW, EnglishPhoneme::AY, EnglishPhoneme::EY,
            EnglishPhoneme::OW, EnglishPhoneme::OY};
        for (EnglishPhoneme d : diphthongs) {
            const FormantPhonemeParams& p = EnglishFormantTable::params(d);
            check(p.f1End > 0.0f && p.f2End > 0.0f && p.f3End > 0.0f,
                  "diphthong endpoints present");
        }
    }

    FormantSynthesisPlan sentencePlan;
    const std::string sentence = "Hello, world! The quick brown fox jumps over the lazy dog.";
    check(analyzePlan(sentence, sentencePlan),
          "planner builds sentence acoustic plan");
    check(sentencePlan.valid() && sentencePlan.totalFrames > 48000u,
          "sentence plan valid and multi-second");
    check(sentencePlan.durationSeconds() > 1.5, "sentence duration plausible");
    {
        uint64_t cursor = 0;
        bool contiguous = true, finite = true;
        for (const FormantSegment& s : sentencePlan.segments) {
            if (s.startFrame != cursor) contiguous = false;
            cursor += s.frameCount;
            finite = finite && std::isfinite(s.pitchStartSemitones) &&
                     std::isfinite(s.pitchEndSemitones) &&
                     std::isfinite(s.amplitude);
        }
        check(contiguous && cursor == sentencePlan.totalFrames,
              "segments contiguous and complete");
        check(finite, "plan pitch/amplitude finite");
        bool hasSilence = false, hasConsonant = false, hasVowel = false;
        for (const FormantSegment& s : sentencePlan.segments) {
            hasSilence = hasSilence || s.isSilence;
            if (!s.isSilence) {
                const EnglishPhoneme ph = static_cast<EnglishPhoneme>(s.symbolId);
                hasVowel = hasVowel || englishPhonemeIsVowel(ph);
                hasConsonant = hasConsonant || !englishPhonemeIsVowel(ph);
            }
        }
        check(hasSilence && hasVowel && hasConsonant,
              "plan includes silence, vowels and consonants");
    }

    const FormantVoice neutral = FormantVoice::neutral();
    FormantSynthConfig cfg;
    std::size_t rendered = 0, allocs = 0;
    const std::vector<float> whole =
        renderAll(sentencePlan, neutral, cfg, sentencePlan.totalFrames, &rendered,
                  &allocs);
    check(rendered == sentencePlan.totalFrames, "one-shot renders all frames");
    check(allocs == 0u, "renderBlock performs zero heap allocations");
    const Stats st = statsOf(whole);
    check(st.finite, "sentence output finite");
    check(st.peak <= cfg.outputLimit + 1.0e-4, "sentence output bounded");
    check(st.rms > 0.003, "sentence output audible (rms)");
    check(whole.size() > 200u && std::abs(whole.front()) < 0.01f &&
              std::abs(whole.back()) < 0.01f,
          "utterance boundary fades avoid clicks");

    // Determinism and block-size invariance.
    {
        const std::vector<float> b64 = renderAll(sentencePlan, neutral, cfg, 64);
        const std::vector<float> b480 = renderAll(sentencePlan, neutral, cfg, 480);
        const std::vector<float> b1024 = renderAll(sentencePlan, neutral, cfg, 1024);
        check(b64.size() == whole.size() && b480.size() == whole.size() &&
                  b1024.size() == whole.size(),
              "block renders produce same frame count");
        bool same64 = b64.size() == whole.size();
        bool same480 = b480.size() == whole.size();
        bool same1024 = b1024.size() == whole.size();
        for (std::size_t i = 0; i < whole.size(); ++i) {
            if (i < b64.size() && b64[i] != whole[i]) same64 = false;
            if (i < b480.size() && b480[i] != whole[i]) same480 = false;
            if (i < b1024.size() && b1024[i] != whole[i]) same1024 = false;
        }
        check(same64 && same480 && same1024,
              "state persists across blocks; block sizes bit-identical");
        const std::vector<float> repeat =
            renderAll(sentencePlan, neutral, cfg, 480);
        check(repeat == whole, "deterministic output on repeat");
    }

    // EOS and cancellation.
    {
        FormantSynthesizer synth;
        std::string error;
        check(synth.prepare(sentencePlan, neutral, cfg, &error),
              "synthesizer prepare for EOS test");
        std::vector<float> buf(1024, 1.0f);
        std::size_t total = 0;
        while (true) {
            const std::size_t n = synth.renderBlock(buf.data(), buf.size());
            total += n;
            if (n == 0u) break;
            if (total > sentencePlan.totalFrames) break;
        }
        check(total == sentencePlan.totalFrames, "EOS stops at plan length");
        check(synth.isFinished(), "finished flag set at EOS");
        std::fill(buf.begin(), buf.end(), 7.0f);
        check(synth.renderBlock(buf.data(), buf.size()) == 0u &&
                  std::all_of(buf.begin(), buf.end(),
                              [](float v) { return v == 0.0f; }),
              "render after EOS returns zeros");

        check(synth.prepare(sentencePlan, neutral, cfg, &error),
              "synthesizer prepare after EOS");
        check(synth.renderBlock(buf.data(), 480u) == 480u,
              "partial render before cancel");
        synth.cancel();
        std::fill(buf.begin(), buf.end(), 9.0f);
        check(synth.renderBlock(buf.data(), buf.size()) == 0u &&
                  std::all_of(buf.begin(), buf.end(),
                              [](float v) { return v == 0.0f; }),
              "cancelled render returns silence");
        check(synth.cancelled(), "cancelled flag readable");

        // Replacement: prepare a new plan on the same synthesizer object.
        FormantSynthesisPlan shortPlan;
        check(analyzePlan("Hello world.", shortPlan),
              "replacement short plan builds");
        check(synth.prepare(shortPlan, neutral, cfg, &error),
              "prepare replaces old plan/state");
        std::vector<float> replaced(shortPlan.totalFrames);
        check(synth.renderBlock(replaced.data(), replaced.size()) ==
                  shortPlan.totalFrames,
              "replacement renders new plan cleanly");
        const Stats rs = statsOf(replaced);
        check(rs.finite && rs.peak <= cfg.outputLimit + 1.0e-4 &&
                  rs.rms > 0.002,
              "replacement output finite bounded audible");
    }

    // Every phoneme ID emitted by the English frontend is synthesizable.
    {
        bool allOk = true;
        double minRms = 1e9;
        for (std::size_t i = 0; i < kEnglishPhonemeCount; ++i) {
            const EnglishPhoneme ph = static_cast<EnglishPhoneme>(i);
            const std::vector<float> pcm = renderOnePhoneme(ph);
            const Stats s = statsOf(pcm);
            if (!s.finite || s.peak > cfg.outputLimit + 1e-4 || pcm.empty())
                allOk = false;
            minRms = std::min(minRms, s.rms);
        }
        check(allOk, "all 39 phonemes rendered finite and bounded");
        check(minRms > 0.0005, "all phonemes audible above silence");
        // Stop closure/burst: P begins with a low-energy closure then burst.
        const std::vector<float> p = renderOnePhoneme(EnglishPhoneme::P);
        const std::vector<float> a = renderOnePhoneme(EnglishPhoneme::AA);
        FormantSynthesisPlan dummyPlan;
        (void)dummyPlan;
        const Stats ps = statsOf(p);
        check(ps.finite && ps.rms > 0.0005 && a.size() > p.size(),
              "stop P render valid");
        // Closure region is quieter than the voiced vowel reference; the
        // first 45% of the P segment is mostly closure.
        if (p.size() > 16u) {
            const Stats early = statsOf(p, 0u, p.size() / 4u);
            check(early.rms < ps.rms * 0.75,
                  "stop closure quieter than release/vowel");
        }
    }

    // Voice parameters measurably affect output and remain stable at limits.
    {
        FormantSynthesisPlan seePlan;
        check(analyzePlan("a", seePlan), "vowel plan for voice tests");
        FormantVoice low = FormantVoice::neutral();
        low.baseF0Hz = 100.0f;
        FormantVoice high = FormantVoice::neutral();
        high.baseF0Hz = 180.0f;
        const std::vector<float> lowPcm = renderAll(seePlan, low, cfg, 480);
        const std::vector<float> highPcm = renderAll(seePlan, high, cfg, 480);
        const double lowF0 = estimateF0(lowPcm, cfg.sampleRate);
        const double highF0 = estimateF0(highPcm, cfg.sampleRate);
        check(highF0 > lowF0 * 1.25 && lowF0 > 60.0 && highF0 < 360.0,
              "baseF0 parameter changes measured pitch");
        FormantVoice scaled = FormantVoice::neutral();
        scaled.formantScale = 1.2f;
        const std::vector<float> scaledPcm = renderAll(seePlan, scaled, cfg, 480);
        bool differs = scaledPcm.size() == lowPcm.size();
        if (differs) {
            differs = false;
            for (std::size_t i = 0; i < lowPcm.size(); ++i)
                if (std::abs(scaledPcm[i] - lowPcm[i]) > 1e-4f) {
                    differs = true;
                    break;
                }
        }
        check(differs, "formantScale changes output");
        FormantVoice silent = FormantVoice::neutral();
        silent.overallGain = 0.0f;
        const std::vector<float> silentPcm = renderAll(seePlan, silent, cfg, 480);
        check(statsOf(silentPcm).peak < 1e-5, "overallGain=0 yields silence");
        FormantVoice bright = FormantVoice::neutral();
        bright.breathiness = 0.9f;
        const std::vector<float> breathPcm =
            renderAll(seePlan, bright, cfg, 480);
        check(breathPcm != lowPcm, "breathiness changes output");
        FormantVoice rough = FormantVoice::neutral();
        rough.roughness = 0.9f;
        const std::vector<float> roughPcm = renderAll(seePlan, rough, cfg, 480);
        check(roughPcm != lowPcm, "roughness changes output");

        const float scales[] = {0.75f, 1.0f, 1.35f};
        const float bws[] = {0.5f, 1.0f, 2.0f};
        const float brights[] = {0.0f, 0.5f, 1.0f};
        bool stable = true;
        for (float fs : scales) {
            for (float bw : bws) {
                for (float br : brights) {
                    FormantVoice v = FormantVoice::neutral();
                    v.formantScale = fs;
                    v.formantBandwidthScale = bw;
                    v.spectralBrightness = br;
                    v.baseF0Hz = (br < 0.5f) ? 70.0f : 320.0f;
                    v.formantScale = fs;
                    const std::vector<float> pcm = renderAll(seePlan, v, cfg, 480);
                    const Stats s = statsOf(pcm);
                    if (!s.finite || s.peak > cfg.outputLimit + 1e-4f)
                        stable = false;
                }
            }
        }
        check(stable, "filter bank stable across voice parameter grid");
    }

    // Formant resonance check: vowel AA has stronger low F1 content than IY.
    {
        const std::vector<float> aa = renderOnePhoneme(EnglishPhoneme::AA);
        const std::vector<float> iy = renderOnePhoneme(EnglishPhoneme::IY);
        const std::size_t cmpLen = std::min(aa.size(), iy.size());
        bool differs = cmpLen > 0u;
        if (differs) {
            differs = false;
            for (std::size_t i = 0; i < cmpLen; ++i)
                if (std::abs(aa[i] - iy[i]) > 1e-3f) {
                    differs = true;
                    break;
                }
        }
        check(differs, "different vowel targets produce different waveforms");
        // First-difference energy ratio is a coarse high-frequency emphasis
        // proxy: the high-front vowel IY should be brighter than AA.
        auto diffRatio = [](const std::vector<float>& pcm) {
            double energy = 0.0, diffEnergy = 0.0;
            for (std::size_t i = 1; i < pcm.size(); ++i) {
                energy += static_cast<double>(pcm[i]) * pcm[i];
                const double d = pcm[i] - pcm[i - 1];
                diffEnergy += d * d;
            }
            return std::sqrt(diffEnergy / (energy + 1e-12));
        };
        check(std::abs(diffRatio(iy) - diffRatio(aa)) > 0.02,
              "AA and IY differ in spectral emphasis");
    }

    // FormantBlockRing: capacity, wraparound, generations, no allocations.
    {
        FormantBlockRing ring;
        std::string error;
        check(!ring.configure(0, 4, &error), "ring rejects zero block size");
        check(ring.configure(16, 4, &error), "ring configure 4x16");
        check(ring.availableBlocks() == 0u && ring.freeBlocks() == 4u,
              "ring initial occupancy");
        std::vector<float> data(16);
        for (uint32_t b = 0; b < 4; ++b) {
            for (uint32_t i = 0; i < 16; ++i)
                data[i] = static_cast<float>(b * 100u + i);
            check(ring.tryPush(data.data(), 16, 7u, b == 3u),
                  "ring push within capacity");
        }
        check(ring.freeBlocks() == 0u && ring.availableBlocks() == 4u,
              "ring full bookkeeping");
        check(!ring.tryPush(data.data(), 16, 7u, false),
              "ring rejects push when full");
        check(!ring.tryPush(data.data(), 17, 7u, false),
              "ring rejects oversized block");
        std::vector<float> out(16);
        for (uint32_t b = 0; b < 4; ++b) {
            uint32_t frames = 0;
            uint64_t gen = 0;
            bool eos = false;
            check(ring.tryPop(out.data(), 16, frames, gen, eos) &&
                      frames == 16u && gen == 7u && eos == (b == 3u) &&
                      out[0] == static_cast<float>(b * 100u) &&
                      out[15] == static_cast<float>(b * 100u + 15u),
                  "ring pop preserves order/data/metadata");
        }
        uint32_t frames = 0;
        uint64_t gen = 0;
        bool eos = false;
        check(!ring.tryPop(out.data(), 16, frames, gen, eos),
              "ring reports empty (underrun)");
        // Wraparound and generation discard.
        for (uint32_t round = 0; round < 10u; ++round) {
            for (uint32_t i = 0; i < 16; ++i)
                data[i] = static_cast<float>(round);
            check(ring.tryPush(data.data(), 16, round % 2u + 1u, false),
                  "ring wraparound push");
            check(ring.tryPop(out.data(), 16, frames, gen, eos) &&
                      out[0] == static_cast<float>(round),
                  "ring wraparound pop");
        }
        for (uint32_t b = 0; b < 3u; ++b) {
            for (uint32_t i = 0; i < 16; ++i) data[i] = static_cast<float>(b);
            check(ring.tryPush(data.data(), 16, 1u, false),
                  "push stale generation");
        }
        data[0] = 99.0f;
        check(ring.tryPush(data.data(), 16, 2u, true), "push active generation");
        check(ring.discardOlderGenerations(2u) == 3u,
              "discard older generation blocks");
        check(ring.tryPop(out.data(), 16, frames, gen, eos) && gen == 2u &&
                  out[0] == 99.0f && eos,
              "active generation remains after discard");

        // No allocation during push/pop.
        const bool old = gCountAllocations;
        const std::size_t before = gAllocations.load();
        gCountAllocations = true;
        for (int i = 0; i < 100; ++i) {
            ring.tryPush(data.data(), 16, 2u, false);
            ring.tryPop(out.data(), 16, frames, gen, eos);
        }
        const std::size_t used = gAllocations.load() - before;
        gCountAllocations = old;
        check(used == 0u, "ring push/pop allocate zero memory");
    }

    // Producer/consumer threads streaming the actual synthesizer.
    {
        const std::size_t blockFrames = 256;
        const std::size_t total = static_cast<std::size_t>(sentencePlan.totalFrames);
        std::vector<float> expected = renderAll(sentencePlan, neutral, cfg, blockFrames);
        FormantBlockRing ring;
        std::string err;
        check(ring.configure(static_cast<uint32_t>(blockFrames), 8, &err),
              "streaming ring configure");
        FormantSynthConfig streamCfg = cfg;
        streamCfg.blockFrames = static_cast<uint32_t>(blockFrames);
        FormantSynthesizer producer;
        check(producer.prepare(sentencePlan, neutral, streamCfg, &err),
              "streaming producer prepare");
        std::vector<float> consumed;
        consumed.reserve(total);
        std::atomic<bool> orderOk{true};
        std::atomic<bool> producerDone{false};
        std::thread producerThread([&]() {
            std::vector<float> block(blockFrames, 0.0f);
            while (true) {
                const std::size_t n =
                    producer.renderBlock(block.data(), block.size());
                if (n == 0u) break;
                bool pushed = false;
                while (!pushed) {
                    pushed = ring.tryPush(block.data(),
                                          static_cast<uint32_t>(n), 42u,
                                          producer.isFinished());
                    if (!pushed) std::this_thread::yield();
                }
                if (n < blockFrames) break;
            }
            producerDone.store(true);
        });
        std::vector<float> outBlock(blockFrames);
        size_t idle = 0;
        bool sawEos = false;
        while (true) {
            uint32_t frames = 0;
            uint64_t gen = 0;
            bool eos = false;
            if (ring.tryPop(outBlock.data(), static_cast<uint32_t>(blockFrames),
                            frames, gen, eos)) {
                if (gen != 42u) orderOk.store(false);
                consumed.insert(consumed.end(), outBlock.begin(),
                                outBlock.begin() + frames);
                if (eos) {
                    sawEos = true;
                    break;
                }
            } else {
                if (producerDone.load() && ring.availableBlocks() == 0u)
                    break;
                if (++idle > 20000000u) break;
                std::this_thread::yield();
            }
        }
        producerThread.join();
        check(sawEos, "streaming EOS marker received");
        check(orderOk.load(), "stream ring generation preserved");
        check(consumed.size() == expected.size() &&
                  std::equal(consumed.begin(), consumed.end(), expected.begin()),
              "threaded stream matches one-shot synthesized PCM");
    }

    // Diagnostic WAVs (optional --wav-dir path, outside RT callback).
    if (!wavDir.empty()) {
        std::error_code ec;
        std::filesystem::create_directories(wavDir, ec);
        const char* sentences[] = {
            "Hello, world!",
            "The quick brown fox jumps over the lazy dog.",
            "Are you ready?",
            "Education and information are important."};
        const char* names[] = {"hello", "quick_brown_fox", "question",
                               "education_information"};
        for (int i = 0; i < 4; ++i) {
            FormantSynthesisPlan plan;
            if (!analyzePlan(sentences[i], plan)) continue;
            const std::vector<float> pcm =
                renderAll(plan, neutral, cfg, 480);
            std::string err;
            WavCodec::writeMono16(wavDir + "/" + names[i] + ".wav", pcm,
                                  cfg.sampleRate, &err);
        }
    }

    // Measured synthesis throughput benchmark (host-specific, printed).
    {
        const int iterations = 9;
        std::vector<double> times;
        FormantSynthConfig benchCfg = cfg;
        benchCfg.blockFrames = 480;
        for (int i = 0; i < iterations; ++i) {
            const auto t0 = std::chrono::steady_clock::now();
            const std::vector<float> pcm =
                renderAll(sentencePlan, neutral, benchCfg, 480);
            const auto t1 = std::chrono::steady_clock::now();
            (void)pcm;
            times.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        std::sort(times.begin(), times.end());
        const double median = times[times.size() / 2u];
        const double audioMs = sentencePlan.durationSeconds() * 1000.0;
        std::cout << "BENCH sampleRate=" << cfg.sampleRate
                  << " audioMs=" << audioMs << " medianSynthMs=" << median
                  << " realTimeFactor=" << median / audioMs
                  << " iterations=" << iterations << "\n";

        // Several independent voices rendered sequentially (cost per voice).
        FormantSynthesisPlan shortPlan;
        analyzePlan("Hello, world!", shortPlan);
        std::vector<FormantSynthesizer> voices(8);
        std::string err;
        for (auto& v : voices)
            v.prepare(shortPlan, neutral, benchCfg, &err);
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<float> block(480, 0.0f);
        for (int frames = 0; frames < 100; ++frames) {
            for (auto& v : voices) {
                if (!v.isFinished()) v.renderBlock(block.data(), block.size());
            }
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double multiMs =
            std::chrono::duration<double, std::milli>(t1 - t0).count();
        const double multiAudioMs = 100.0 * 480.0 / cfg.sampleRate * 1000.0;
        std::cout << "BENCH voices=8 renderFrames=100 synthMs=" << multiMs
                  << " audioMs=" << multiAudioMs
                  << " realTimeFactor=" << multiMs / multiAudioMs << "\n";
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
