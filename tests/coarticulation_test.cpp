// CPU-only tests + diagnostics for context-dependent coarticulation.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/coarticulation/CoarticulationConfig.hpp"
#include "src/core/voice/coarticulation/CoarticulationModel.hpp"
#include "src/core/voice/formant/EnglishFormantPlanner.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;

void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 100) std::cout << "FAIL: " << message << "\n";
    }
}

struct Item {
    EnglishPhoneme ph = EnglishPhoneme::AA;
    bool silence = false;
    bool wordStart = false;
    double seconds = 0.12;
};

FormantSynthesisPlan makePlan(const std::vector<Item>& items,
                              int sampleRate = 48000) {
    FormantSynthesisPlan plan;
    plan.sampleRate = sampleRate;
    plan.seed = 1234u;
    FormantSynthConfig cfg;
    cfg.sampleRate = sampleRate;
    FormantVoice voice = FormantVoice::neutral();
    FormantSynthConfig synthCfg = cfg;
    uint64_t cursor = 0;
    for (const Item& item : items) {
        FormantSegment seg;
        seg.symbolId = static_cast<uint16_t>(item.ph);
        seg.startFrame = cursor;
        seg.frameCount = static_cast<uint32_t>(
            std::max<double>(1.0, static_cast<double>(std::llround(item.seconds * sampleRate))));
        seg.isSilence = item.silence;
        seg.wordStart = item.wordStart;
        seg.target = item.silence ? [] {
            FormantPhonemeParams p;
            p.f1 = 500.0f; p.f2 = 1500.0f; p.f3 = 2500.0f; p.f4 = 3500.0f;
            p.voiced = 0.0f; p.noise = 0.0f; p.amplitude = 0.0f;
            return p;
        }() : EnglishFormantTable::params(item.ph);
        if (!item.silence) {
            const EnglishPhonemeFeatures f =
                EnglishPhonemeTraits::features(item.ph);
            if (f.vowel) {
                seg.stress = 1.0f;
                seg.target.amplitude = 1.0f;
            }
        }
        seg.amplitude = item.silence ? 0.0f : 1.0f;
        plan.segments.push_back(seg);
        cursor += seg.frameCount;
    }
    plan.totalFrames = cursor;
    (void)voice;
    (void)synthCfg;
    return plan;
}

std::vector<float> render(const FormantSynthesisPlan& plan,
                          std::size_t blockSize = 480,
                          const FormantVoice& voice = FormantVoice::neutral()) {
    FormantSynthesizer synth;
    FormantSynthConfig cfg;
    cfg.sampleRate = plan.sampleRate;
    std::string error;
    if (!synth.prepare(plan, voice, cfg, &error)) return {};
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> block(blockSize, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(block.data(), block.size());
        if (n == 0u) break;
        out.insert(out.end(), block.begin(), block.begin() + n);
        if (out.size() > plan.totalFrames + 200000u) break;
    }
    return out;
}

FormantSynthesisPlan buildTextPlan(const std::string& text,
                                   const VoiceIdentityProfile& profile,
                                   const ProsodyConfig& prosody = {}) {
    EnglishPronunciationPlan pp;
    std::string error;
    if (!EnglishPhonemeEngine::analyze(text, pp, &error)) return {};
    FormantSynthesisPlan plan;
    FormantSynthConfig cfg;
    if (!ProsodyEngine::buildSynthesisPlan(pp, profile.toFormantVoice(), cfg,
                                           prosody, plan, &error))
        return {};
    return plan;
}

double segmentRms(const std::vector<float>& pcm, uint64_t begin,
                  uint64_t count) {
    if (begin >= pcm.size()) return 0.0;
    const uint64_t end = std::min<uint64_t>(pcm.size(), begin + count);
    double sum = 0.0;
    for (uint64_t i = begin; i < end; ++i)
        sum += static_cast<double>(pcm[i]) * pcm[i];
    return std::sqrt(sum / static_cast<double>(std::max<uint64_t>(1, end - begin)));
}

}  // namespace

int main(int argc, char** argv) {
    std::string wavDir;
    if (argc >= 3 && std::string(argv[1]) == "--wav-dir") wavDir = argv[2];

    // Phonetic feature coverage for all 39 English phonemes.
    {
        bool allValid = true;
        int vowels = 0, consonants = 0;
        for (std::size_t i = 0; i < kEnglishPhonemeCount; ++i) {
            const EnglishPhoneme ph = static_cast<EnglishPhoneme>(i);
            const EnglishPhonemeFeatures f = EnglishPhonemeTraits::features(ph);
            if (f.vowel == f.consonant) allValid = false;
            if (f.vowel) {
                ++vowels;
                if (f.manner != PhonemeManner::Vowel) allValid = false;
            } else {
                ++consonants;
                if (f.manner == PhonemeManner::Vowel) allValid = false;
            }
            if (!f.vowel && !f.labial && !f.coronal && !f.dorsal && !f.glottal)
                allValid = false;
        }
        check(allValid && vowels == 15 && consonants == 24,
              "all 39 GA phonemes have consistent feature records");
    }

    // Disabled config is a no-op; enabled preserves stop landmarks and adds
    // bounded vowel/consonant transitions.
    {
        std::vector<Item> items = {
            {EnglishPhoneme::P, false, true, 0.075},
            {EnglishPhoneme::IY, false, false, 0.12},
            {EnglishPhoneme::T, false, true, 0.075}};
        const FormantSynthesisPlan base = makePlan(items);
        FormantSynthesisPlan disabled = base;
        CoarticulationConfig off;
        off.enabled = false;
        CoarticulationDiagnostics diag;
        CoarticulationModel::apply(disabled, off, &diag);
        bool identical = disabled.segments.size() == base.segments.size();
        for (std::size_t i = 0; i < base.segments.size() && identical; ++i) {
            identical = disabled.segments[i].target.f1 ==
                            base.segments[i].target.f1 &&
                        disabled.segments[i].target.f2 ==
                            base.segments[i].target.f2 &&
                        disabled.segments[i].formantTransitionScale ==
                            base.segments[i].formantTransitionScale;
        }
        check(identical, "disabled coarticulation leaves targets untouched");
        FormantSynthesisPlan on = base;
        CoarticulationConfig cfg;
        CoarticulationModel::apply(on, cfg, &diag);
        check(diag.segmentsVisited == 3u && diag.transitionsApplied > 0u &&
                  diag.vowelTransitions > 0u &&
                  diag.consonantTransitions > 0u,
              "coarticulation diagnostics report transitions");
        check(diag.maxFormantShiftHz > 0.0f && diag.meanAbsFormantShiftHz > 0.0f,
              "transition shift diagnostics populated");
        // Consonant landmarks preserved exactly.
        for (std::size_t i = 0; i < base.segments.size(); ++i) {
            if (base.segments[i].isSilence) continue;
            const FormantPhonemeParams& a = base.segments[i].target;
            const FormantPhonemeParams& b = on.segments[i].target;
            check(a.closure == b.closure && a.burst == b.burst &&
                      a.voiced == b.voiced && a.noise == b.noise,
                  "closure/burst/voicing/noise levels preserved");
            check(std::isfinite(b.f1) && std::isfinite(b.f2) &&
                      std::isfinite(b.f3),
                  "coarticulated frequencies finite");
        }
        // Stop/fricative transitions are faster than vowel transitions.
        check(on.segments[0].formantTransitionScale <
                  on.segments[1].formantTransitionScale &&
                  on.segments[2].formantTransitionScale <
                      on.segments[1].formantTransitionScale,
              "obstruent transition scales shorter than vowel");
        check(on.segments[0].noiseTransitionScale < 1.0f,
              "obstruent noise transition scale is crisp");
    }

    // Vowel carryover/anticipation follows consonant place; vowel-to-vowel
    // transition is bounded; diphthong endpoints move appropriately.
    {
        auto vowel = [](EnglishPhoneme first, EnglishPhoneme vowelPh,
                        EnglishPhoneme last) {
            FormantSynthesisPlan p = makePlan({
                {first, false, true, 0.075},
                {vowelPh, false, false, 0.12},
                {last, false, true, 0.075}});
            CoarticulationModel::apply(p);
            return p;
        };
        const FormantSynthesisPlan pIY = vowel(EnglishPhoneme::P,
                                               EnglishPhoneme::IY,
                                               EnglishPhoneme::S);
        const FormantSynthesisPlan tIY = vowel(EnglishPhoneme::T,
                                               EnglishPhoneme::IY,
                                               EnglishPhoneme::S);
        const FormantSynthesisPlan sIY = vowel(EnglishPhoneme::S,
                                               EnglishPhoneme::IY,
                                               EnglishPhoneme::T);
        const FormantPhonemeParams& baseIY =
            EnglishFormantTable::params(EnglishPhoneme::IY);
        check(pIY.segments[1].target.f2 < tIY.segments[1].target.f2 &&
                  tIY.segments[1].target.f2 < baseIY.f2 &&
                  sIY.segments[1].target.f2 < baseIY.f2,
              "labial/alveolar carryover lowers IY F2 in place order");
        check(pIY.segments[1].target.f2 >= baseIY.f2 * 0.76f &&
                  pIY.segments[1].target.f2 <= baseIY.f2 * 1.24f,
              "vowel formant shift bounded to preserve identity");
        // Anticipation from following consonant (P vs T).
        const FormantSynthesisPlan aP = vowel(EnglishPhoneme::S,
                                              EnglishPhoneme::AA,
                                              EnglishPhoneme::P);
        const FormantSynthesisPlan aT = vowel(EnglishPhoneme::S,
                                              EnglishPhoneme::AA,
                                              EnglishPhoneme::T);
        check(aP.segments[1].target.f2 < aT.segments[1].target.f2,
              "anticipatory labial lowers F2 more than alveolar");
        // Vowel-to-vowel: target of first moves toward second and vice versa.
        FormantSynthesisPlan vv = makePlan({
            {EnglishPhoneme::AA, false, true, 0.12},
            {EnglishPhoneme::IY, false, true, 0.12}});
        const FormantPhonemeParams baseAA =
            EnglishFormantTable::params(EnglishPhoneme::AA);
        CoarticulationModel::apply(vv);
        check(vv.segments[0].target.f2 > baseAA.f2,
              "vowel-to-vowel anticipation raises AA F2 toward IY");
        check(vv.segments[1].target.f2 < baseIY.f2,
              "vowel-to-vowel carryover lowers IY F2 toward AA");
        // Diphthong endpoint movement.
        FormantSynthesisPlan diph = makePlan({
            {EnglishPhoneme::W, false, true, 0.075},
            {EnglishPhoneme::AY, false, false, 0.16},
            {EnglishPhoneme::T, false, true, 0.075}});
        const FormantPhonemeParams baseAY =
            EnglishFormantTable::params(EnglishPhoneme::AY);
        CoarticulationDiagnostics ddiag;
        CoarticulationModel::apply(diph, CoarticulationConfig{}, &ddiag);
        check(diph.segments[1].target.f2 < baseAY.f2 &&
                  diph.segments[1].target.f2End < baseAY.f2End,
              "diphthong start/end targets reflect both contexts");
        check(ddiag.diphthongTransitions > 0u,
              "diphthong transition diagnostic counted");
    }

    // Nasal spread, silence reset, word-boundary reduction.
    {
        FormantSynthesisPlan nasal = makePlan({
            {EnglishPhoneme::AA, false, true, 0.12},
            {EnglishPhoneme::N, false, false, 0.075},
            {EnglishPhoneme::AA, false, true, 0.12}});
        CoarticulationDiagnostics nd;
        CoarticulationModel::apply(nasal, CoarticulationConfig{}, &nd);
        check(nasal.segments[0].target.nasal > 0.0f &&
                  nasal.segments[2].target.nasal > 0.0f &&
                  nd.nasalTransitions > 0u,
              "nasal neighbors add bounded nasal spread to vowels");
        check(nasal.segments[0].target.nasal <= 0.55f,
              "nasal spread bounded");
        // Silence resets context.
        FormantSynthesisPlan paused = makePlan({
            {EnglishPhoneme::P, false, true, 0.075},
            {EnglishPhoneme::AA, false, true, 0.12}});
        FormantPhonemeParams pSilence;
        pSilence.f1 = 500.0f; pSilence.f2 = 1500.0f;
        pSilence.f3 = 2500.0f; pSilence.f4 = 3500.0f;
        pSilence.voiced = 0.0f; pSilence.noise = 0.0f; pSilence.amplitude = 0.0f;
        // Build [P, silence, AA] manually.
        FormantSynthesisPlan withSilence;
        withSilence.sampleRate = 48000;
        withSilence.seed = 1u;
        const FormantSynthesisPlan pOnly = makePlan({
            {EnglishPhoneme::P, false, true, 0.075}});
        const FormantSynthesisPlan aaOnly = makePlan({
            {EnglishPhoneme::AA, false, true, 0.12}});
        withSilence.segments.push_back(pOnly.segments[0]);
        FormantSegment sil;
        sil.symbolId = 0;
        sil.frameCount = 4800;
        sil.isSilence = true;
        sil.target = pSilence;
        sil.amplitude = 0.0f;
        withSilence.segments.push_back(sil);
        withSilence.segments.push_back(aaOnly.segments[0]);
        uint64_t cursor = 0;
        for (FormantSegment& s : withSilence.segments) {
            s.startFrame = cursor;
            cursor += s.frameCount;
        }
        withSilence.totalFrames = cursor;
        CoarticulationDiagnostics sd;
        CoarticulationModel::apply(withSilence, CoarticulationConfig{}, &sd);
        const FormantPhonemeParams baseAA =
            EnglishFormantTable::params(EnglishPhoneme::AA);
        check(std::abs(withSilence.segments[2].target.f2 - baseAA.f2) < 0.01f,
              "silence resets preceding consonant carryover");
        check(sd.boundariesSkipped > 0u,
              "silence boundary skip counted");
        check(!paused.segments.empty(), "baseline paused plan constructed");

        // Word boundary scales coarticulation down.
        FormantSynthesisPlan sameWord = makePlan({
            {EnglishPhoneme::P, false, true, 0.075},
            {EnglishPhoneme::IY, false, false, 0.12}});
        FormantSynthesisPlan nextWord = makePlan({
            {EnglishPhoneme::P, false, true, 0.075},
            {EnglishPhoneme::IY, false, true, 0.12}});
        CoarticulationModel::apply(sameWord);
        CoarticulationModel::apply(nextWord);
        const float shiftSame = baseAA.f1; // placeholder to keep variables used
        (void)shiftSame;
        const FormantPhonemeParams baseIY =
            EnglishFormantTable::params(EnglishPhoneme::IY);
        const float deltaSame =
            std::abs(sameWord.segments[1].target.f2 - baseIY.f2);
        const float deltaWord =
            std::abs(nextWord.segments[1].target.f2 - baseIY.f2);
        check(deltaWord > 0.0f && deltaWord < deltaSame * 0.95f,
              "word boundary attenuates cross-word coarticulation");
    }

    // Duration/stress integration, fricative energy preservation and
    // streaming continuity/independent state.
    {
        FormantSynthesisPlan shortV = makePlan({
            {EnglishPhoneme::P, false, true, 0.055},
            {EnglishPhoneme::IY, false, false, 0.055}});
        FormantSynthesisPlan longV = makePlan({
            {EnglishPhoneme::P, false, true, 0.075},
            {EnglishPhoneme::IY, false, false, 0.25}});
        CoarticulationModel::apply(shortV);
        CoarticulationModel::apply(longV);
        check(shortV.segments[1].formantTransitionScale <
                  longV.segments[1].formantTransitionScale,
              "shorter vowel gets shorter transition window");
        FormantSynthesisPlan stressed = makePlan({
            {EnglishPhoneme::P, false, true, 0.075},
            {EnglishPhoneme::IY, false, false, 0.12}});
        FormantSynthesisPlan unstressed = stressed;
        unstressed.segments[1].stress = 0.0f;
        CoarticulationModel::apply(stressed);
        CoarticulationModel::apply(unstressed);
        check(stressed.segments[1].formantTransitionScale >=
                  unstressed.segments[1].formantTransitionScale,
              "stress slightly lengthens transition scale");

        // Fricative noise preserved and rendered with fast onset.
        FormantSynthesisPlan fric = makePlan({
            {EnglishPhoneme::S, false, true, 0.12},
            {EnglishPhoneme::AA, false, true, 0.18}});
        const float noiseBefore = fric.segments[0].target.noise;
        CoarticulationModel::apply(fric);
        check(fric.segments[0].target.noise == noiseBefore &&
                  fric.segments[0].noiseTransitionScale < 1.0f,
              "fricative noise level preserved with fast transition");
        const std::vector<float> fricPcm = render(fric);
        check(!fricPcm.empty() && segmentRms(fricPcm, 0, 480) > 0.0005,
              "fricative onset energy present in first 10 ms");
        const std::vector<float> b64 = render(fric, 64);
        const std::vector<float> b480 = render(fric, 480);
        check(b64.size() == fricPcm.size() && b64 == b480 &&
                  b480 == fricPcm,
              "coarticulated synthesis block-size invariant");

        // Independent state for concurrent characters.
        const FormantSynthesisPlan planA = buildTextPlan(
            "pa ta ka", VoiceIdentityPresets::lowerPitched());
        const FormantSynthesisPlan planB = buildTextPlan(
            "see, say, cat, father, boot.",
            VoiceIdentityPresets::higherPitched());
        check(planA.valid() && planB.valid(),
              "voice profile pipeline plans valid with coarticulation");
        FormantSynthesizer synthA, synthB;
        FormantSynthConfig cfg;
        std::string error;
        check(synthA.prepare(planA, VoiceIdentityPresets::lowerPitched()
                                         .toFormantVoice(), cfg, &error) &&
                  synthB.prepare(planB, VoiceIdentityPresets::higherPitched()
                                           .toFormantVoice(), cfg, &error),
              "two coarticulated synths prepare");
        std::vector<float> interA, interB;
        std::vector<float> ba(480), bb(480);
        while (true) {
            const std::size_t na = synthA.renderBlock(ba.data(), 480);
            const std::size_t nb = synthB.renderBlock(bb.data(), 480);
            if (na == 0u && nb == 0u) break;
            interA.insert(interA.end(), ba.begin(), ba.begin() + na);
            interB.insert(interB.end(), bb.begin(), bb.begin() + nb);
        }
        const std::vector<float> soloA = render(
            planA, 480, VoiceIdentityPresets::lowerPitched().toFormantVoice());
        const std::vector<float> soloB = render(
            planB, 480, VoiceIdentityPresets::higherPitched().toFormantVoice());
        check(interA == soloA && interB == soloB &&
                  interA != interB,
              "coarticulated concurrent characters are independent");
        // Cancellation/replacement safety at FormantSynthesizer level.
        FormantSynthesizer cancelSynth;
        cancelSynth.prepare(planA, VoiceIdentityPresets::lowerPitched()
                                       .toFormantVoice(), cfg, &error);
        std::vector<float> tmp(480);
        cancelSynth.renderBlock(tmp.data(), 480);
        cancelSynth.cancel();
        for (float& v : tmp) v = 3.0f;
        check(cancelSynth.renderBlock(tmp.data(), 480) == 0u &&
                  std::all_of(tmp.begin(), tmp.end(),
                              [](float v) { return v == 0.0f; }),
              "cancelled coarticulated stream returns silence");
        check(cancelSynth.prepare(planB, VoiceIdentityPresets::higherPitched()
                                              .toFormantVoice(), cfg, &error) &&
                  cancelSynth.renderBlock(tmp.data(), 480) == 480u,
              "replacement plan resets coarticulation stream cleanly");
        // Render output finite/bounded on pipeline plans.
        auto finiteBounded = [](const std::vector<float>& pcm) {
            for (float v : pcm)
                if (!std::isfinite(v) || std::abs(v) > 1.0f) return false;
            return !pcm.empty();
        };
        check(finiteBounded(interA) && finiteBounded(interB),
              "pipeline coarticulated output finite and bounded");
    }

    // Profile timing/voice scaling effect on transition window and audio.
    {
        VoiceIdentityProfile fast = VoiceIdentityPresets::midRange();
        fast.speakingRate = 1.5f;
        VoiceIdentityProfile slow = VoiceIdentityPresets::midRange();
        slow.speakingRate = 0.75f;
        const FormantSynthesisPlan pf = buildTextPlan("banana", fast);
        const FormantSynthesisPlan ps = buildTextPlan("banana", slow);
        check(pf.valid() && ps.valid(), "fast/slow plans valid");
        check(pf.totalFrames < ps.totalFrames,
              "voice rate preference changes planned frames");
        const FormantVoice vf = fast.toFormantVoice();
        const FormantVoice vs = slow.toFormantVoice();
        const std::vector<float> pcmF = render(pf, 480, vf);
        const std::vector<float> pcmS = render(ps, 480, vs);
        check(pcmF.size() < pcmS.size() && !pcmF.empty() && !pcmS.empty(),
              "voice rate changes rendered duration");
        // Two profiles with different formant scaling still coarticulate; the
        // synthesis plan target is unscaled (voice scales in renderer), and
        // outputs differ.
        VoiceIdentityProfile high = VoiceIdentityPresets::higherPitched();
        const FormantSynthesisPlan ph = buildTextPlan("banana", high);
        const std::vector<float> pcmH = render(ph, 480, high.toFormantVoice());
        check(ph.valid() && !pcmH.empty() && pcmH != pcmF,
              "voice identity affects rendered coarticulated speech");
        bool finite = true;
        for (float v : pcmH)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) finite = false;
        check(finite, "higher profile coarticulated output bounded");
    }

    // Diagnostics WAVs and performance measurement.
    {
        auto writeWav = [&](const std::string& name,
                            const FormantSynthesisPlan& plan,
                            const FormantVoice& voice) {
            if (wavDir.empty() || !plan.valid()) return;
            const std::vector<float> pcm = render(plan, 480, voice);
            std::string err;
            WavCodec::writeMono16(wavDir + "/" + name, pcm, plan.sampleRate,
                                  &err);
        };
        if (!wavDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(wavDir, ec);
            const char* phrases[] = {
                "See, say, cat, father, boot, book.",
                "The quick brown fox jumps over the lazy dog.",
                "Are you ready? What are you doing?",
                "First, we listen carefully. Then we speak clearly."};
            const char* names[] = {"vowels", "quick_brown_fox", "questions",
                                   "connected_speech"};
            for (int i = 0; i < 4; ++i) {
                const FormantSynthesisPlan plan = buildTextPlan(
                    phrases[i], VoiceIdentityPresets::midRange());
                writeWav(std::string("coarticulation_") + names[i] + ".wav",
                         plan, VoiceIdentityPresets::midRange().toFormantVoice());
            }
            // Synthetic minimal pairs for transition listening.
            const std::vector<std::vector<Item>> pairs = {
                {{EnglishPhoneme::P, false, true, 0.075},
                 {EnglishPhoneme::IY, false, false, 0.16}},
                {{EnglishPhoneme::T, false, true, 0.075},
                 {EnglishPhoneme::IY, false, false, 0.16}},
                {{EnglishPhoneme::K, false, true, 0.075},
                 {EnglishPhoneme::IY, false, false, 0.16}},
                {{EnglishPhoneme::AA, false, true, 0.12},
                 {EnglishPhoneme::M, false, false, 0.075},
                 {EnglishPhoneme::AA, false, true, 0.12}},
                {{EnglishPhoneme::AA, false, true, 0.12},
                 {EnglishPhoneme::S, false, false, 0.075},
                 {EnglishPhoneme::AA, false, true, 0.12}}};
            const char* pairNames[] = {"pi", "ti", "ki", "ama", "asa"};
            for (std::size_t i = 0; i < pairs.size(); ++i) {
                FormantSynthesisPlan p = makePlan(pairs[i]);
                CoarticulationModel::apply(p);
                writeWav(std::string("coarticulation_") + pairNames[i] + ".wav",
                         p, FormantVoice::neutral());
            }
        }

        // Performance: coarticulation pass + streaming render timing.
        const FormantSynthesisPlan longPlan = buildTextPlan(
            "The quick brown fox jumps over the lazy dog, and then it keeps "
            "running through the forest for a while.",
            VoiceIdentityPresets::midRange());
        check(longPlan.valid(), "performance plan valid");
        std::vector<double> applyMs, synthMs;
        for (int i = 0; i < 9; ++i) {
            FormantSynthesisPlan copy = longPlan;
            const auto t0 = std::chrono::steady_clock::now();
            CoarticulationModel::apply(copy);
            const auto t1 = std::chrono::steady_clock::now();
            applyMs.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
            const std::vector<float> pcm = render(copy);
            const auto t2 = std::chrono::steady_clock::now();
            (void)pcm;
            synthMs.push_back(
                std::chrono::duration<double, std::milli>(t2 - t1).count());
        }
        std::sort(applyMs.begin(), applyMs.end());
        std::sort(synthMs.begin(), synthMs.end());
        const double medApply = applyMs[applyMs.size() / 2u];
        const double medSynth = synthMs[synthMs.size() / 2u];
        const double audioMs = longPlan.durationSeconds() * 1000.0;
        std::cout << "BENCH coarticulationPlanMs=" << medApply
                  << " synthMs=" << medSynth
                  << " audioMs=" << audioMs
                  << " realTimeFactor=" << (medApply + medSynth) / audioMs
                  << " segments=" << longPlan.segments.size()
                  << " iterations=9\n";
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
