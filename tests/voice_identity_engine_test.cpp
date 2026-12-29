// CPU-only contract/benchmark test for the versioned voice identity engine.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <new>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/identity/VoiceIdentityProfile.hpp"
#include "src/core/voice/identity/VoiceIdentityRuntime.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"

namespace {
std::atomic<std::size_t> gAllocations{0};
bool gCountAllocations = false;
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

struct PipelinePlan {
    FormantSynthesisPlan plan;
    FormantVoice voice;
    FormantSynthConfig config;
};

bool buildPlan(const std::string& text, const VoiceIdentityProfile& profile,
               PipelinePlan& out, const ProsodyConfig& prosody = {}) {
    EnglishPronunciationPlan pp;
    std::string error;
    if (!EnglishPhonemeEngine::analyze(text, pp, &error)) return false;
    out.voice = profile.toFormantVoice();
    if (!ProsodyEngine::buildSynthesisPlan(pp, out.voice, out.config, prosody,
                                           out.plan, &error))
        return false;
    return out.plan.valid();
}

std::vector<float> renderAll(const PipelinePlan& p, std::size_t blockSize = 480,
                             std::size_t limit = 0) {
    FormantSynthesizer synth;
    std::string err;
    if (!synth.prepare(p.plan, p.voice, p.config, &err)) return {};
    const std::size_t total = limit == 0u
        ? static_cast<std::size_t>(p.plan.totalFrames)
        : std::min<std::size_t>(limit, static_cast<std::size_t>(p.plan.totalFrames));
    std::vector<float> out;
    out.reserve(total);
    std::vector<float> block(blockSize, 0.0f);
    while (out.size() < total) {
        const std::size_t want = std::min(blockSize, total - out.size());
        const std::size_t n = synth.renderBlock(block.data(), want);
        if (n == 0u) break;
        out.insert(out.end(), block.begin(), block.begin() + n);
    }
    return out;
}

double estimateF0(const std::vector<float>& pcm, int sampleRate,
                  double startFraction = 0.30, double spanFraction = 0.35) {
    const std::size_t begin = static_cast<std::size_t>(pcm.size() * startFraction);
    const std::size_t span = static_cast<std::size_t>(pcm.size() * spanFraction);
    if (span < 2000u || begin + span >= pcm.size()) return 0.0;
    const int minLag = sampleRate / 350;
    const int maxLag = sampleRate / 65;
    if (span < static_cast<std::size_t>(maxLag + 200)) return 0.0;
    double best = -1e30;
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        double corr = 0.0, energy = 1e-12;
        for (std::size_t i = 0; i + static_cast<std::size_t>(lag) < span; ++i) {
            const double a = pcm[begin + i];
            const double b = pcm[begin + i + static_cast<std::size_t>(lag)];
            corr += a * b;
            energy += a * a + b * b;
        }
        const double normalized = corr / energy;
        if (normalized > best && lag > minLag + 1) {
            // Prefer the smallest local maximum close to the best score to
            // avoid subharmonic picks on periodic signals.
            if (best > 0.0 && normalized < best * 0.98) continue;
            best = normalized;
            bestLag = lag;
        } else if (best < 0.0) {
            best = normalized;
            bestLag = lag;
        }
    }
    return static_cast<double>(sampleRate) / static_cast<double>(bestLag);
}

double maxStep(const std::vector<float>& pcm, std::size_t begin, std::size_t end) {
    double maxDiff = 0.0;
    for (std::size_t i = std::max<std::size_t>(begin, 1u);
         i < std::min(end, pcm.size()); ++i) {
        maxDiff = std::max(maxDiff,
                           static_cast<double>(std::abs(pcm[i] - pcm[i - 1])));
    }
    return maxDiff;
}

double rms(const std::vector<float>& pcm) {
    double sum = 0.0;
    for (float v : pcm) sum += static_cast<double>(v) * v;
    return std::sqrt(sum / std::max<std::size_t>(1, pcm.size()));
}

}  // namespace

[[gnu::noinline]] void* operator new(std::size_t size) {
    if (gCountAllocations)
        gAllocations.fetch_add(1, std::memory_order_relaxed);
    if (size == 0u) size = 1u;
    void* p = std::malloc(size);
    if (!p) throw std::bad_alloc();
    return p;
}
[[gnu::noinline]] void* operator new[](std::size_t size) {
    return ::operator new(size);
}
[[gnu::noinline]] void operator delete(void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete(void* p, std::size_t) noexcept { std::free(p); }
[[gnu::noinline]] void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

int main(int argc, char** argv) {
    std::string wavDir;
    if (argc >= 3 && std::string(argv[1]) == "--wav-dir") wavDir = argv[2];

    // Default profile, parameter bounds, mapping consistency.
    {
        VoiceIdentityProfile def;
        check(def.valid(), "default identity valid");
        check(def.version == 1u, "default version is 1");
        check(def.contentHash() != 0u, "default hash nonzero");
        const FormantVoice voice = def.toFormantVoice();
        const FormantVoice neutral = FormantVoice::neutral();
        check(voice.baseF0Hz == neutral.baseF0Hz &&
                  voice.pitchRangeSemitones == neutral.pitchRangeSemitones &&
                  voice.pitchVariation == neutral.pitchVariation &&
                  voice.formantScale == neutral.formantScale &&
                  voice.formantBandwidthScale == neutral.formantBandwidthScale &&
                  voice.overallGain == neutral.overallGain &&
                  voice.breathiness == neutral.breathiness &&
                  voice.spectralBrightness == neutral.spectralBrightness &&
                  voice.roughness == neutral.roughness &&
                  voice.voicingStrength == neutral.voicingStrength &&
                  voice.speakingRate == neutral.speakingRate,
              "default identity maps exactly to neutral FormantVoice");
        VoiceIdentityProfile bad = def;
        bad.baseF0Hz = 5000.0f;
        bad.pitchRangeSemitones = -5.0f;
        bad.pitchVariation = 4.0f;
        bad.formantScale = 10.0f;
        bad.formantBandwidthScale = -2.0f;
        bad.overallGain = 99.0f;
        bad.breathiness = 9.0f;
        bad.spectralBrightness = -1.0f;
        bad.roughness = 3.0f;
        bad.voicingStrength = 5.0f;
        bad.speakingRate = 7.0f;
        check(!bad.valid(), "out-of-range profile invalid before sanitize");
        bad.sanitize();
        check(bad.valid(), "sanitize clamps profile into valid ranges");
        check(bad.baseF0Hz == 320.0f && bad.pitchRangeSemitones == 0.0f &&
                  bad.pitchVariation == 1.0f && bad.formantScale == 1.35f &&
                  bad.formantBandwidthScale == 0.5f && bad.overallGain == 1.5f &&
                  bad.breathiness == 1.0f && bad.spectralBrightness == 0.0f &&
                  bad.roughness == 1.0f && bad.voicingStrength == 1.0f &&
                  bad.speakingRate == 2.0f,
              "sanitize clamps to documented bounds");
        bad.id.clear();
        bad.name.clear();
        bad.sanitize();
        check(!bad.id.empty() && !bad.name.empty(),
              "sanitize supplies non-empty id/name");
        VoiceIdentityProfile round =
            VoiceIdentityProfile::fromFormantVoice(neutral, "custom", "Custom");
        check(round.valid() && round.toFormantVoice().baseF0Hz ==
                                   neutral.baseF0Hz,
              "fromFormantVoice roundtrip");
    }

    // Presets: neutral names, multiple acoustic traits differentiated.
    {
        const VoiceIdentityProfile lower = VoiceIdentityPresets::lowerPitched();
        const VoiceIdentityProfile mid = VoiceIdentityPresets::midRange();
        const VoiceIdentityProfile higher = VoiceIdentityPresets::higherPitched();
        check(lower.valid() && mid.valid() && higher.valid(),
              "presets valid");
        check(lower.id != mid.id && mid.id != higher.id &&
                  lower.id != higher.id,
              "preset ids distinct");
        auto hasGenderLabel = [](const std::string& name) {
            std::string lowerName = name;
            for (char& c : lowerName)
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return lowerName.find("male") != std::string::npos ||
                   lowerName.find("female") != std::string::npos ||
                   lowerName.find("man") != std::string::npos ||
                   lowerName.find("woman") != std::string::npos;
        };
        check(!hasGenderLabel(lower.name) && !hasGenderLabel(mid.name) &&
                  !hasGenderLabel(higher.name),
              "presets use neutral non-gender labels");
        check(lower.baseF0Hz < mid.baseF0Hz && mid.baseF0Hz < higher.baseF0Hz,
              "preset F0 order lower < mid < higher");
        check(lower.formantScale < mid.formantScale &&
                  mid.formantScale < higher.formantScale,
              "preset formant scale order");
        auto differingFields = [](const VoiceIdentityProfile& a,
                                  const VoiceIdentityProfile& b) {
            int count = 0;
            if (a.baseF0Hz != b.baseF0Hz) ++count;
            if (a.pitchRangeSemitones != b.pitchRangeSemitones) ++count;
            if (a.pitchVariation != b.pitchVariation) ++count;
            if (a.formantScale != b.formantScale) ++count;
            if (a.formantBandwidthScale != b.formantBandwidthScale) ++count;
            if (a.overallGain != b.overallGain) ++count;
            if (a.breathiness != b.breathiness) ++count;
            if (a.spectralBrightness != b.spectralBrightness) ++count;
            if (a.roughness != b.roughness) ++count;
            if (a.voicingStrength != b.voicingStrength) ++count;
            if (a.speakingRate != b.speakingRate) ++count;
            return count;
        };
        check(differingFields(lower, mid) >= 5 &&
                  differingFields(mid, higher) >= 5 &&
                  differingFields(lower, higher) >= 8,
              "presets differ across multiple acoustic parameters");
        check(lower.contentHash() != mid.contentHash() &&
                  mid.contentHash() != higher.contentHash() &&
                  lower.contentHash() != higher.contentHash(),
              "preset hashes distinct");
        // Actual synthesis signal differences and pitch ordering.
        PipelinePlan lp, mp, hp;
        check(buildPlan("a", lower, lp) && buildPlan("a", mid, mp) &&
                  buildPlan("a", higher, hp),
              "preset synthesis plans build");
        const std::vector<float> lPcm = renderAll(lp);
        const std::vector<float> mPcm = renderAll(mp);
        const std::vector<float> hPcm = renderAll(hp);
        check(!lPcm.empty() && !mPcm.empty() && !hPcm.empty(),
              "preset audio rendered");
        const double lF0 = estimateF0(lPcm, 48000);
        const double mF0 = estimateF0(mPcm, 48000);
        const double hF0 = estimateF0(hPcm, 48000);
        check(lF0 > 60.0 && lF0 < 140.0, "lower preset measured F0 low");
        check(mF0 > lF0 * 1.10 && hF0 > mF0 * 1.25,
              "preset measured F0 order low < mid < high");
        check(rms(lPcm) > 0.001 && rms(mPcm) > 0.001 && rms(hPcm) > 0.001,
              "preset audio audible");
        auto allFinite = [](const std::vector<float>& pcm) {
            for (float v : pcm)
                if (!std::isfinite(v) || std::abs(v) > 0.951f) return false;
            return true;
        };
        check(allFinite(lPcm) && allFinite(mPcm) && allFinite(hPcm),
              "preset audio finite and bounded");
        check(lPcm != mPcm && mPcm != hPcm && lPcm != hPcm,
              "preset audio differs between all pairs");
    }

    // Serialization and invalid input handling.
    {
        const VoiceIdentityProfile source = VoiceIdentityPresets::lowerPitched();
        const geojson::Value json = source.toJson();
        VoiceIdentityProfile loaded;
        std::string error;
        check(loaded.fromJson(json, &error), "JSON roundtrip succeeds");
        check(loaded.id == source.id && loaded.name == source.name &&
                  loaded.version == source.version &&
                  loaded.contentHash() == source.contentHash(),
              "JSON roundtrip preserves identity/hash");
        check(loaded.baseF0Hz == source.baseF0Hz &&
                  loaded.pitchRangeSemitones == source.pitchRangeSemitones &&
                  loaded.pitchVariation == source.pitchVariation &&
                  loaded.formantScale == source.formantScale &&
                  loaded.formantBandwidthScale == source.formantBandwidthScale &&
                  loaded.overallGain == source.overallGain &&
                  loaded.breathiness == source.breathiness &&
                  loaded.spectralBrightness == source.spectralBrightness &&
                  loaded.roughness == source.roughness &&
                  loaded.voicingStrength == source.voicingStrength &&
                  loaded.speakingRate == source.speakingRate,
              "JSON roundtrip preserves all acoustic fields");
        const std::string dir = "logs/english-voice-identity/tests/tmp";
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const std::string path = dir + "/lower.vkidentity";
        check(source.saveToFile(path, &error), "identity saveToFile");
        VoiceIdentityProfile fileLoaded;
        check(fileLoaded.loadFromFile(path, &error) &&
                  fileLoaded.contentHash() == source.contentHash(),
              "identity loadFromFile roundtrip");
        // Invalid inputs must fail without mutating target.
        VoiceIdentityProfile guard = source;
        geojson::Value wrongVersion = json;
        if (auto* member = documentJsonMutableMember(wrongVersion, "version"))
            member->number = 2.0;
        check(!guard.fromJson(wrongVersion, &error) &&
                  guard.contentHash() == source.contentHash(),
              "unsupported version rejected without mutation");
        geojson::Value missingName = json;
        geojson::Value copy;
        copy.type = geojson::Value::Type::Object;
        for (const auto& [key, value] : missingName.object)
            if (key != "name") documentJsonSetMember(copy, key, value);
        missingName = copy;
        check(!guard.fromJson(missingName, &error) &&
                  guard.contentHash() == source.contentHash(),
              "missing name rejected");
        geojson::Value outOfRange = json;
        if (auto* member = documentJsonMutableMember(outOfRange, "baseF0Hz"))
            member->number = 5000.0;
        check(!guard.fromJson(outOfRange, &error) &&
                  guard.contentHash() == source.contentHash(),
              "out-of-range field rejected");
        geojson::Value wrongType = json;
        if (auto* member = documentJsonMutableMember(wrongType, "formantScale")) {
            member->type = geojson::Value::Type::String;
            member->string = "big";
        }
        check(!guard.fromJson(wrongType, &error) &&
                  guard.contentHash() == source.contentHash(),
              "wrong field type rejected");
        geojson::Value notObject;
        notObject.type = geojson::Value::Type::Number;
        notObject.number = 1.0;
        check(!guard.fromJson(notObject, &error) &&
                  guard.contentHash() == source.contentHash(),
              "non-object JSON rejected");
        VoiceIdentityProfile missingField = source;
        geojson::Value noRate = json;
        geojson::Value cleaned;
        cleaned.type = geojson::Value::Type::Object;
        for (const auto& [key, value] : noRate.object)
            if (key != "speakingRate") documentJsonSetMember(cleaned, key, value);
        noRate = cleaned;
        check(!missingField.fromJson(noRate, &error),
              "missing numeric field rejected");
    }

    // Per-character runtime isolation, invalid updates, independent synthesis.
    {
        VoiceIdentityRuntime a;
        VoiceIdentityRuntime b;
        check(a.profile().id == VoiceIdentityPresets::midRange().id &&
                  b.profile().id == a.profile().id,
              "runtimes default to mid-range profile");
        std::string error;
        VoiceIdentityProfile invalid = VoiceIdentityPresets::lowerPitched();
        invalid.baseF0Hz = 1.0f;
        check(!a.setProfile(invalid, &error) &&
                  a.profile().id == VoiceIdentityPresets::midRange().id,
              "invalid runtime profile rejected without mutation");
        check(a.setProfile(VoiceIdentityPresets::lowerPitched(), &error),
              "runtime setProfile lower");
        check(b.setProfile(VoiceIdentityPresets::higherPitched(), &error),
              "runtime setProfile higher");
        check(a.profile().id == "voice.identity.lower" &&
                  b.profile().id == "voice.identity.higher",
              "runtime profiles isolated");
        check(a.formantVoice().baseF0Hz < b.formantVoice().baseF0Hz,
              "mapped runtime voices separate");
        PipelinePlan plan;
        check(buildPlan("a", a.profile(), plan), "runtime plan builds");
        FormantSynthesizer synthA, synthB;
        check(synthA.prepare(plan.plan, a.formantVoice(), plan.config, &error) &&
                  synthB.prepare(plan.plan, b.formantVoice(), plan.config, &error),
              "two character synths prepare");
        std::vector<float> outA, outB;
        std::vector<float> blockA(480), blockB(480);
        while (true) {
            const std::size_t na = synthA.renderBlock(blockA.data(), 480);
            const std::size_t nb = synthB.renderBlock(blockB.data(), 480);
            if (na == 0u && nb == 0u) break;
            outA.insert(outA.end(), blockA.begin(), blockA.begin() + na);
            outB.insert(outB.end(), blockB.begin(), blockB.begin() + nb);
        }
        const std::vector<float> soloA = renderAll(plan, 480, 0);
        // Rebuild solo B using b's voice.
        FormantSynthesizer synthSoloB;
        synthSoloB.prepare(plan.plan, b.formantVoice(), plan.config, &error);
        std::vector<float> soloB(plan.plan.totalFrames);
        synthSoloB.renderBlock(soloB.data(), soloB.size());
        check(outA == soloA && outB == soloB,
              "interleaved multi-character synthesis independent");
        check(outA != outB, "different character identities produce different audio");
        // Switching A does not alter B.
        check(a.setProfile(VoiceIdentityPresets::midRange(), &error),
              "runtime A changes profile");
        check(b.profile().id == "voice.identity.higher",
              "runtime B profile unaffected by A");
        // switchTo applies target to a synthesizer.
        FormantSynthesizer targetSynth;
        check(targetSynth.prepare(plan.plan, a.formantVoice(), plan.config, &error),
              "target synth prepare");
        check(a.switchTo(targetSynth, VoiceIdentityPresets::higherPitched(), 0.05f,
                         &error),
              "runtime switchTo higher");
        check(std::abs(targetSynth.targetVoice().baseF0Hz -
                       VoiceIdentityPresets::higherPitched().baseF0Hz) < 1e-3f,
              "switchTo updates synth target voice");
        check(a.profile().id == "voice.identity.higher",
              "switchTo updates runtime profile");
        check(!a.switchTo(targetSynth, invalid, 0.05f, &error) &&
                  a.profile().id == "voice.identity.higher",
              "invalid switchTo rejected without mutation");
        check(!a.switchTo(targetSynth, VoiceIdentityPresets::lowerPitched(), -1.0f,
                          &error),
              "negative transition rejected");
    }

    // Runtime profile switching smoothing, phase continuity, block invariance.
    {
        const VoiceIdentityProfile low = VoiceIdentityPresets::lowerPitched();
        const VoiceIdentityProfile high = VoiceIdentityPresets::higherPitched();
        PipelinePlan lowPlan, highPlan;
        check(buildPlan("a a a a a a", low, lowPlan) &&
                  buildPlan("a a a a a a", high, highPlan),
              "switch test plans build");
        FormantSynthesizer synth;
        std::string error;
        check(synth.prepare(lowPlan.plan, low.toFormantVoice(), lowPlan.config,
                            &error),
              "switch test synth prepare");
        const std::size_t beforeFrames =
            std::max<std::size_t>(480u, (lowPlan.plan.totalFrames / 3u / 480u) * 480u);
        std::vector<float> before(beforeFrames);
        const std::size_t nBefore =
            synth.renderBlock(before.data(), beforeFrames);
        check(nBefore == beforeFrames, "pre-switch render");
        const double f0Before = estimateF0(before, 48000, 0.30, 0.40);
        synth.setVoiceTarget(high.toFormantVoice(), 0.06f);
        check(std::abs(synth.voice().baseF0Hz - low.baseF0Hz) < 1e-4f,
              "setVoiceTarget does not jump current voice immediately");
        check(std::abs(synth.targetVoice().baseF0Hz - high.baseF0Hz) < 1e-3f,
              "target voice stored immediately");
        std::vector<float> firstBlock(480);
        synth.renderBlock(firstBlock.data(), firstBlock.size());
        const float afterOneBlock = synth.voice().baseF0Hz;
        check(afterOneBlock > low.baseF0Hz &&
                  afterOneBlock < high.baseF0Hz - 1.0f,
              "voice smoothly moves toward target after one block");
        std::vector<float> after;
        std::vector<float> block(480);
        while (true) {
            const std::size_t n = synth.renderBlock(block.data(), block.size());
            if (n == 0u) break;
            after.insert(after.end(), block.begin(), block.begin() + n);
        }
        const double f0After = estimateF0(after, 48000, 0.35, 0.35);
        check(f0After > f0Before * 1.25,
              "smoothed switch measurably raises F0");
        check(std::abs(synth.voice().baseF0Hz - high.baseF0Hz) <
                  high.baseF0Hz * 0.02f,
              "voice converges near target after long render");
        std::vector<float> joined = before;
        joined.insert(joined.end(), firstBlock.begin(), firstBlock.end());
        joined.insert(joined.end(), after.begin(), after.end());
        check(std::isfinite(f0Before) && std::isfinite(f0After),
              "pitch estimates finite");
        const double switchStep = maxStep(joined, beforeFrames - 64,
                                          beforeFrames + 480 + 64);
        const double globalStep = maxStep(joined, 1, joined.size());
        check(switchStep <= globalStep * 1.05 + 1e-5,
              "voice switch has no abnormal sample discontinuity");
        // Immediate (zero transition) differs from smoothed transition.
        FormantSynthesizer immediate;
        check(immediate.prepare(lowPlan.plan, low.toFormantVoice(),
                                lowPlan.config, &error),
              "immediate synth prepare");
        std::vector<float> pre(beforeFrames);
        immediate.renderBlock(pre.data(), pre.size());
        immediate.setVoiceTarget(high.toFormantVoice(), 0.0f);
        check(std::abs(immediate.voice().baseF0Hz - high.baseF0Hz) < 1e-3f,
              "zero transition applies target immediately");
        std::vector<float> immediateAfter(beforeFrames);
        immediate.renderBlock(immediateAfter.data(), immediateAfter.size());
        check(immediateAfter != after,
              "smoothed and immediate switching differ");

        // Block-size invariance with a switch at an exact shared sample.
        const std::size_t switchAt = 4800u;
        auto renderWithSwitch = [&](std::size_t blockSize) {
            FormantSynthesizer s;
            std::string e;
            s.prepare(lowPlan.plan, low.toFormantVoice(), lowPlan.config, &e);
            std::vector<float> out;
            std::vector<float> b(blockSize);
            bool switched = false;
            while (out.size() < lowPlan.plan.totalFrames) {
                if (!switched && s.renderedFrames() >= switchAt) {
                    s.setVoiceTarget(high.toFormantVoice(), 0.05f);
                    switched = true;
                }
                const std::size_t want = std::min<std::size_t>(
                    blockSize, lowPlan.plan.totalFrames - out.size());
                const std::size_t n = s.renderBlock(b.data(), want);
                if (n == 0u) break;
                out.insert(out.end(), b.begin(), b.begin() + n);
            }
            return out;
        };
        const std::vector<float> sw480 = renderWithSwitch(480);
        const std::vector<float> sw64 = renderWithSwitch(64);
        check(sw480.size() == sw64.size() && sw480 == sw64,
              "voice switch is block-size invariant at sample boundary");
    }

    // No allocations during renderBlock and setVoiceTarget; diagnostics and
    // performance measurements.
    {
        PipelinePlan plan;
        check(buildPlan("The quick brown fox jumps over the lazy dog.",
                        VoiceIdentityPresets::midRange(), plan),
              "benchmark plan builds");
        FormantSynthesizer synth;
        std::string error;
        check(synth.prepare(plan.plan, plan.voice, plan.config, &error),
              "benchmark synth prepare");
        std::vector<float> block(480, 0.0f);
        const VoiceIdentityProfile low = VoiceIdentityPresets::lowerPitched();
        const VoiceIdentityProfile high = VoiceIdentityPresets::higherPitched();
        gCountAllocations = true;
        const std::size_t before = gAllocations.load();
        for (int i = 0; i < 40; ++i) {
            if (i == 10) synth.setVoiceTarget(low.toFormantVoice(), 0.05f);
            if (i == 25) synth.setVoiceTarget(high.toFormantVoice(), 0.05f);
            synth.renderBlock(block.data(), block.size());
        }
        const std::size_t used = gAllocations.load() - before;
        gCountAllocations = false;
        check(used == 0u, "renderBlock and setVoiceTarget allocate zero memory");

        std::vector<double> times;
        for (int i = 0; i < 9; ++i) {
            FormantSynthesizer s;
            s.prepare(plan.plan, plan.voice, plan.config, &error);
            std::vector<float> out(plan.plan.totalFrames);
            const auto t0 = std::chrono::steady_clock::now();
            std::size_t got = 0;
            while (got < out.size()) {
                const std::size_t want =
                    std::min<std::size_t>(480, out.size() - got);
                const std::size_t n = s.renderBlock(out.data() + got, want);
                if (n == 0u) break;
                got += n;
            }
            const auto t1 = std::chrono::steady_clock::now();
            times.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        std::sort(times.begin(), times.end());
        const double median = times[times.size() / 2u];
        const double audioMs = plan.plan.durationSeconds() * 1000.0;
        std::cout << "BENCH audioMs=" << audioMs << " medianSynthMs=" << median
                  << " realTimeFactor=" << median / audioMs
                  << " iterations=9\n";

        // Switch stress benchmark: 16 switches over 1 s of audio.
        FormantSynthesizer switched;
        switched.prepare(plan.plan, plan.voice, plan.config, &error);
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<float> swBlock(480, 0.0f);
        for (int i = 0; i < 100; ++i) {
            if (i % 6 == 0)
                switched.setVoiceTarget(
                    (i % 12 == 0 ? low : high).toFormantVoice(), 0.06f);
            switched.renderBlock(swBlock.data(), swBlock.size());
        }
        const auto t1 = std::chrono::steady_clock::now();
        const double swMs =
            std::chrono::duration<double, std::milli>(t1 - t0).count();
        std::cout << "BENCH switchStress audioMs=1000 synthMs=" << swMs
                  << " realTimeFactor=" << swMs / 1000.0 << "\n";

        if (!wavDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(wavDir, ec);
            const VoiceIdentityProfile presets[] = {
                VoiceIdentityPresets::lowerPitched(),
                VoiceIdentityPresets::midRange(),
                VoiceIdentityPresets::higherPitched()};
            const char* names[] = {"lower", "mid", "higher"};
            for (int i = 0; i < 3; ++i) {
                PipelinePlan wp;
                if (!buildPlan("Hello, world! This is my voice.", presets[i], wp))
                    continue;
                const std::vector<float> pcm = renderAll(wp);
                std::string err;
                WavCodec::writeMono16(wavDir + "/identity_" +
                                          std::string(names[i]) + ".wav",
                                      pcm, wp.config.sampleRate, &err);
            }
            // Switched profile example.
            PipelinePlan wp;
            if (buildPlan("Hello, this voice changes smoothly.", 
                          VoiceIdentityPresets::lowerPitched(), wp)) {
                FormantSynthesizer s;
                s.prepare(wp.plan, wp.voice, wp.config, &error);
                const std::size_t total = wp.plan.totalFrames;
                std::vector<float> pcm(total);
                std::size_t got = 0;
                while (got < total) {
                    if (got >= total / 3u && got < total / 3u + 480u) {
                        s.setVoiceTarget(
                            VoiceIdentityPresets::higherPitched().toFormantVoice(),
                            0.08f);
                    }
                    const std::size_t want =
                        std::min<std::size_t>(480, total - got);
                    const std::size_t n = s.renderBlock(pcm.data() + got, want);
                    if (n == 0u) break;
                    got += n;
                }
                if (got > 0u) pcm.resize(got);
                std::string err;
                WavCodec::writeMono16(wavDir + "/identity_switch.wav", pcm,
                                      wp.config.sampleRate, &err);
            }
        }
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
