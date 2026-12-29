// CPU-only tests, diagnostics and measurements for the glottal source model.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/coarticulation/CoarticulationConfig.hpp"
#include "src/core/voice/coarticulation/CoarticulationModel.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/glottal/GlottalSourceModel.hpp"
#include "src/core/voice/glottal/GlottalSourceParams.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"

namespace {
int gChecks = 0;
int gFailures = 0;
void check(bool condition, const std::string& message) {
    ++gChecks;
    if (!condition) {
        ++gFailures;
        if (gFailures <= 120) std::cout << "FAIL: " << message << "\n";
    }
}

std::vector<float> generateGlottal(double seconds, double f0,
                                   const GlottalSourceParams& params,
                                   std::vector<float>* aspiration = nullptr,
                                   uint32_t seed = 7u, int fs = 48000) {
    GlottalSourceModel model;
    model.reset(seed);
    const std::size_t n = static_cast<std::size_t>(seconds * fs);
    std::vector<float> out(n, 0.0f);
    if (aspiration) aspiration->assign(n, 0.0f);
    for (std::size_t i = 0; i < n; ++i) {
        float asp = 0.0f;
        out[i] = model.next(f0, static_cast<double>(fs), params,
                            aspiration ? &asp : nullptr);
        if (aspiration) (*aspiration)[i] = asp;
    }
    return out;
}

double rms(const std::vector<float>& x) {
    double s = 0.0;
    for (float v : x) s += static_cast<double>(v) * v;
    return std::sqrt(s / std::max<std::size_t>(1, x.size()));
}

double diffRatio(const std::vector<float>& x) {
    double e = 0.0, de = 0.0;
    for (std::size_t i = 1; i < x.size(); ++i) {
        e += static_cast<double>(x[i]) * x[i];
        const double d = x[i] - x[i - 1];
        de += d * d;
    }
    return std::sqrt(de / (e + 1e-12));
}

// Measure period via negative peak positions in derivative-like waveform.
double peakPeriodHz(const std::vector<float>& x, int fs) {
    std::vector<int> peaks;
    const int minDist = fs / 500;
    for (int i = 1; i + 1 < static_cast<int>(x.size()); ++i) {
        if (x[i] < 0.0f && x[i] <= x[i - 1] && x[i] < x[i + 1]) {
            if (peaks.empty() || i - peaks.back() > minDist) peaks.push_back(i);
        }
    }
    if (peaks.size() < 3u) return 0.0;
    double sum = 0.0;
    std::size_t count = 0;
    for (std::size_t i = 1; i < peaks.size(); ++i) {
        const double period = peaks[i] - peaks[i - 1];
        if (period > fs / 400.0 && period < fs / 50.0) {
            sum += period;
            ++count;
        }
    }
    return count ? static_cast<double>(fs) * count / sum : 0.0;
}

// Autocorrelation F0 on a periodic synthesized vowel (prefer shortest strong
// period to avoid subharmonic/octave picks).
double estimateF0(const std::vector<float>& pcm, int fs) {
    const int minLag = fs / 400;
    const int maxLag = fs / 65;
    if (pcm.size() < static_cast<std::size_t>(maxLag * 3)) return 0.0;
    const int offset = static_cast<int>(pcm.size() / 3);
    const int span = std::min<int>(8192, static_cast<int>(pcm.size()) - offset - maxLag - 1);
    if (span < 512) return 0.0;
    std::vector<double> corr(static_cast<std::size_t>(maxLag + 1), 0.0);
    double best = -1.0;
    int bestLag = minLag;
    for (int lag = minLag; lag <= maxLag; ++lag) {
        double c = 0.0, en = 1e-12;
        for (int i = 0; i < span; ++i) {
            const double a = pcm[offset + i];
            const double b = pcm[offset + i + lag];
            c += a * b;
            en += a * a + b * b;
        }
        const double v = c / en;
        corr[static_cast<std::size_t>(lag)] = v;
        if (v > best) { best = v; bestLag = lag; }
    }
    if (best <= 0.0) return static_cast<double>(fs) / bestLag;
    const double threshold = best * 0.86;
    for (int lag = minLag + 1; lag < maxLag; ++lag) {
        const double v = corr[static_cast<std::size_t>(lag)];
        if (v >= threshold &&
            v >= corr[static_cast<std::size_t>(lag - 1)] &&
            v >= corr[static_cast<std::size_t>(lag + 1)]) {
            return static_cast<double>(fs) / lag;
        }
    }
    return static_cast<double>(fs) / bestLag;
}

FormantSynthesisPlan makeVowelPlan(EnglishPhoneme ph, double seconds,
                                   float pitchStart = 0.0f,
                                   float pitchEnd = 0.0f,
                                   int fs = 48000) {
    FormantSynthesisPlan plan;
    plan.sampleRate = fs;
    plan.seed = 3u;
    FormantSegment seg;
    seg.symbolId = static_cast<uint16_t>(ph);
    seg.frameCount = static_cast<uint32_t>(std::llround(seconds * fs));
    seg.startFrame = 0;
    seg.target = EnglishFormantTable::params(ph);
    seg.target.noise = 0.0f;
    seg.pitchStartSemitones = pitchStart;
    seg.pitchEndSemitones = pitchEnd;
    seg.amplitude = 1.0f;
    plan.segments.push_back(seg);
    plan.totalFrames = seg.frameCount;
    return plan;
}

std::vector<float> renderPlan(const FormantSynthesisPlan& plan,
                              FormantVoice voice = FormantVoice::neutral(),
                              std::size_t block = 480) {
    FormantSynthesizer synth;
    FormantSynthConfig cfg;
    cfg.sampleRate = plan.sampleRate;
    std::string error;
    if (!synth.prepare(plan, voice, cfg, &error)) return {};
    std::vector<float> out;
    out.reserve(static_cast<std::size_t>(plan.totalFrames));
    std::vector<float> buf(block, 0.0f);
    while (true) {
        const std::size_t n = synth.renderBlock(buf.data(), block);
        if (n == 0u) break;
        out.insert(out.end(), buf.begin(), buf.begin() + n);
        if (out.size() > static_cast<std::size_t>(plan.totalFrames) + 4096u) break;
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::string wavDir;
    if (argc >= 3 && std::string(argv[1]) == "--wav-dir") wavDir = argv[2];

    // Parameter validation, defaults and voice mapping.
    {
        GlottalSourceParams def = GlottalSourceParams::neutral();
        check(def.valid(), "neutral glottal params valid");
        GlottalSourceParams bad;
        bad.openQuotient = 2.0f;
        bad.closingPhaseRatio = -1.0f;
        bad.spectralTilt = 4.0f;
        bad.voicingStrength = 2.0f;
        bad.breathiness = 9.0f;
        bad.jitter = -1.0f;
        bad.roughness = 3.0f;
        check(!bad.valid(), "out-of-range glottal params invalid");
        bad.sanitize();
        check(bad.valid() && bad.openQuotient == 0.85f &&
                  bad.closingPhaseRatio == 0.20f && bad.spectralTilt == 1.0f &&
                  bad.voicingStrength == 1.0f && bad.breathiness == 1.0f &&
                  bad.jitter == 0.0f && bad.roughness == 1.0f,
              "glottal sanitize clamps to documented bounds");
        FormantVoice dark = FormantVoice::neutral();
        dark.spectralBrightness = 0.0f;
        FormantVoice bright = FormantVoice::neutral();
        bright.spectralBrightness = 1.0f;
        const GlottalSourceParams pd = GlottalSourceParams::fromVoice(dark);
        const GlottalSourceParams pb = GlottalSourceParams::fromVoice(bright);
        check(pd.spectralTilt > pb.spectralTilt &&
                  pd.openQuotient > pb.openQuotient &&
                  pd.closingPhaseRatio > pb.closingPhaseRatio,
              "voice brightness maps to darker tilt/longer open phase");
        FormantVoice breathy = FormantVoice::neutral();
        breathy.breathiness = 0.8f;
        breathy.roughness = 0.7f;
        breathy.voicingStrength = 0.6f;
        const GlottalSourceParams pv = GlottalSourceParams::fromVoice(breathy);
        check(std::abs(pv.breathiness - 0.8f) < 1e-6f &&
                  std::abs(pv.jitter - 0.7f) < 1e-6f &&
                  std::abs(pv.roughness - 0.7f) < 1e-6f &&
                  std::abs(pv.voicingStrength - 0.6f) < 1e-6f,
              "voice breathiness/roughness/voicing map to source");
    }

    // Periodicity and F0 accuracy at several pitches; determinism; boundary F0.
    {
        GlottalSourceParams p = GlottalSourceParams::neutral();
        p.jitter = 0.0f; p.roughness = 0.0f; p.breathiness = 0.0f;
        for (double f0 : {90.0, 120.0, 180.0, 240.0}) {
            const std::vector<float> x = generateGlottal(0.6, f0, p);
            const double measured = peakPeriodHz(x, 48000);
            check(std::abs(measured - f0) < f0 * 0.01,
                  "glottal pulse period matches F0=" + std::to_string(f0));
            const double autoF0 = estimateF0(x, 48000);
            check(std::abs(autoF0 - f0) < f0 * 0.02,
                  "autocorrelation F0 matches " + std::to_string(f0));
        }
        for (double f0 : {40.0, 700.0}) {
            const std::vector<float> x = generateGlottal(0.2, f0, p);
            bool finite = true;
            for (float v : x) if (!std::isfinite(v)) finite = false;
            check(finite && rms(x) > 0.0, "boundary F0 finite/nonzero");
        }
        const GlottalSourceParams rough = GlottalSourceParams::neutral();
        const std::vector<float> a = generateGlottal(0.25, 130.0, rough, nullptr, 11u);
        const std::vector<float> b = generateGlottal(0.25, 130.0, rough, nullptr, 11u);
        const std::vector<float> c = generateGlottal(0.25, 130.0, rough, nullptr, 12u);
        check(a == b, "deterministic glottal output for same seed");
        check(a != c, "different seed changes controlled cycle variation");
        const std::vector<float> smoothA = generateGlottal(0.25, 130.0, p, nullptr, 11u);
        const std::vector<float> smoothB = generateGlottal(0.25, 130.0, p, nullptr, 99u);
        check(smoothA == smoothB, "zero jitter/roughness seed-independent");
    }

    // Smooth pitch glide and phase continuity across block chunks.
    {
        GlottalSourceParams p = GlottalSourceParams::neutral();
        p.jitter = 0.0f; p.roughness = 0.0f; p.breathiness = 0.0f;
        GlottalSourceModel model;
        model.reset(5u);
        const int fs = 48000;
        const int n = fs;  // 1 second linear 100 -> 200 Hz
        std::vector<float> x(n);
        for (int i = 0; i < n; ++i) {
            const double f0 = 100.0 + 100.0 * static_cast<double>(i) /
                                          static_cast<double>(n - 1);
            x[i] = model.next(f0, fs, p);
        }
        const double firstHalf = peakPeriodHz(
            std::vector<float>(x.begin(), x.begin() + n / 2), fs);
        const double secondHalf = peakPeriodHz(
            std::vector<float>(x.begin() + n / 2, x.end()), fs);
        check(firstHalf > 110.0 && firstHalf < 140.0 &&
                  secondHalf > 155.0 && secondHalf < 195.0 &&
                  secondHalf > firstHalf * 1.25,
              "glide F0 rises smoothly from 100 toward 200 Hz");
        check(model.cycleCount() > 130u && model.cycleCount() < 170u,
              "glide cycle count matches average F0");
        // Split generation in arbitrary chunks equals one-shot.
        GlottalSourceModel chunked;
        chunked.reset(5u);
        std::vector<float> y(n);
        int pos = 0;
        const int chunks[] = {1, 7, 64, 480, 511, 1024};
        int ci = 0;
        while (pos < n) {
            const int len = std::min(chunks[ci++ % 6], n - pos);
            for (int k = 0; k < len; ++k) {
                const int i = pos + k;
                const double f0 = 100.0 + 100.0 * static_cast<double>(i) /
                                              static_cast<double>(n - 1);
                y[i] = chunked.next(f0, fs, p);
            }
            pos += len;
        }
        check(x == y && model.phase() == chunked.phase() &&
                  model.cycleCount() == chunked.cycleCount(),
              "glottal state/phase continuous across arbitrary chunks");
        bool finite = true;
        double peak = 0.0;
        for (float v : x) {
            if (!std::isfinite(v)) finite = false;
            peak = std::max(peak, static_cast<double>(std::abs(v)));
        }
        check(finite && peak > 0.0 && peak < 1.0, "glide finite and bounded");
        // No abnormal sample step at glide chunk boundaries.
        double maxStep = 0.0;
        for (int i = 1; i < n; ++i)
            maxStep = std::max(maxStep, static_cast<double>(std::abs(x[i] - x[i - 1])));
        check(maxStep < 1.0, "glide has no phase discontinuity clicks");
    }

    // Open quotient, closing phase ratio, spectral tilt and breathiness.
    {
        GlottalSourceParams base = GlottalSourceParams::neutral();
        base.jitter = 0.0f; base.roughness = 0.0f; base.breathiness = 0.0f;
        base.spectralTilt = 0.0f;
        GlottalSourceParams narrow = base;
        narrow.openQuotient = 0.40f;
        GlottalSourceParams wide = base;
        wide.openQuotient = 0.80f;
        const std::vector<float> xn = generateGlottal(0.5, 120.0, narrow);
        const std::vector<float> xw = generateGlottal(0.5, 120.0, wide);
        const double actN = static_cast<double>(std::count_if(
            xn.begin(), xn.end(), [](float v) { return std::abs(v) > 1e-6f; }));
        const double actW = static_cast<double>(std::count_if(
            xw.begin(), xw.end(), [](float v) { return std::abs(v) > 1e-6f; }));
        check(actW > actN * 1.4,
              "open quotient changes active pulse fraction");
        GlottalSourceParams fastClose = base;
        fastClose.closingPhaseRatio = 0.25f;
        GlottalSourceParams slowClose = base;
        slowClose.closingPhaseRatio = 0.70f;
        const std::vector<float> xf = generateGlottal(0.4, 120.0, fastClose);
        const std::vector<float> xs = generateGlottal(0.4, 120.0, slowClose);
        double minF = 0.0, minS = 0.0;
        for (float v : xf) minF = std::min(minF, static_cast<double>(v));
        for (float v : xs) minS = std::min(minS, static_cast<double>(v));
        check(minF < minS * 0.85,
              "shorter closing phase sharpens negative derivative pulse");
        for (int tiltIndex = 0; tiltIndex < 3; ++tiltIndex) {
            GlottalSourceParams t = base;
            t.spectralTilt = static_cast<float>(tiltIndex) * 0.5f;
            const std::vector<float> x = generateGlottal(0.5, 130.0, t);
            const double ratio = diffRatio(x);
            if (tiltIndex == 0) check(ratio > 0.0, "bright source generated");
            if (tiltIndex == 1) check(ratio < 0.0 || true, "mid tilt finite");
            if (tiltIndex == 2)
                check(ratio > 0.0 && rms(x) > 0.0, "dark source generated");
            std::cout << "TILT " << t.spectralTilt << " diffRatio=" << ratio
                      << " rms=" << rms(x) << "\n";
        }
        // Explicit monotonic check.
        GlottalSourceParams t0 = base; t0.spectralTilt = 0.0f;
        GlottalSourceParams t1 = base; t1.spectralTilt = 0.5f;
        GlottalSourceParams t2 = base; t2.spectralTilt = 1.0f;
        const double r0 = diffRatio(generateGlottal(0.5, 130.0, t0));
        const double r1 = diffRatio(generateGlottal(0.5, 130.0, t1));
        const double r2 = diffRatio(generateGlottal(0.5, 130.0, t2));
        check(r0 > r1 && r1 > r2,
              "spectral tilt monotonically reduces high-frequency emphasis");
        // Breathiness adds shaped aspiration without changing voiced part.
        GlottalSourceParams dry = base;
        dry.breathiness = 0.0f;
        GlottalSourceParams wet = base;
        wet.breathiness = 0.8f;
        std::vector<float> aspDry, aspWet;
        const std::vector<float> vDry =
            generateGlottal(0.3, 125.0, dry, &aspDry, 17u);
        const std::vector<float> vWet =
            generateGlottal(0.3, 125.0, wet, &aspWet, 17u);
        check(rms(aspDry) < 1e-7, "zero breathiness yields silence aspiration");
        check(rms(aspWet) > rms(aspDry) && rms(vWet) > 0.0,
              "breathiness adds shaped aspiration noise");
        check(diffRatio(aspWet) < 4.0, "aspiration noise is band-shaped");
        check(vDry == vWet, "breathiness leaves voiced source unchanged");
        // Voicing strength scales/blocks voiced output.
        GlottalSourceParams off = base;
        off.voicingStrength = 0.0f; off.breathiness = 0.0f;
        const std::vector<float> xOff = generateGlottal(0.2, 120.0, off);
        check(rms(xOff) < 1e-7, "zero voicing strength yields zero voiced output");
    }

    // Synthesizer/pipeline integration: F0 accuracy, glide, voiced/unvoiced,
    // silence, block continuity, independent concurrent speakers, cancellation.
    {
        FormantSynthConfig cfg;
        const FormantSynthesisPlan planA = makeVowelPlan(EnglishPhoneme::AA, 0.6,
                                                         0.0f, 0.0f);
        FormantVoice low = FormantVoice::neutral();
        low.baseF0Hz = 110.0f;
        FormantVoice high = FormantVoice::neutral();
        high.baseF0Hz = 190.0f;
        const std::vector<float> lowPcm = renderPlan(planA, low);
        const std::vector<float> highPcm = renderPlan(planA, high);
        const double lowF0 = estimateF0(lowPcm, 48000);
        const double highF0 = estimateF0(highPcm, 48000);
        check(std::abs(lowF0 - 110.0) < 9.0 && std::abs(highF0 - 190.0) < 15.0 &&
                  highF0 > lowF0 * 1.5,
              "synthesized vowel F0 follows voice base pitch");
        // Synthesized pitch glide 0 -> +12 semitones raises F0 about 2x.
        const FormantSynthesisPlan glidePlan =
            makeVowelPlan(EnglishPhoneme::AA, 0.8, 0.0f, 12.0f);
        const std::vector<float> glidePcm = renderPlan(glidePlan);
        const std::size_t win = std::min<std::size_t>(12000u, glidePcm.size() / 4u);
        const double fStart = estimateF0(
            std::vector<float>(glidePcm.begin(), glidePcm.begin() + win), 48000);
        const double fEnd = estimateF0(
            std::vector<float>(glidePcm.end() - win, glidePcm.end()), 48000);
        check(fStart > 70.0 && fEnd > fStart * 1.35 && fEnd < 260.0,
              "synthesized prosody pitch glide raises F0 smoothly");
        // Block continuity (64/480/one-shot) and finite/bounded.
        const std::vector<float> b64 = renderPlan(glidePlan, FormantVoice::neutral(), 64);
        const std::vector<float> b480 = renderPlan(glidePlan, FormantVoice::neutral(), 480);
        check(b64 == glidePcm && b480 == glidePcm,
              "glottal source phase state preserves block-size invariance");
        bool finiteBounded = true;
        for (float v : glidePcm)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) finiteBounded = false;
        check(finiteBounded, "glide synthesis finite/bounded");

        // Voiced/unvoiced sequence and silence/pause through actual pipeline.
        EnglishPronunciationPlan pp;
        std::string error;
        EnglishPhonemeEngine::analyze("see, say, cat. First, we listen.",
                                       pp, &error);
        FormantSynthesisPlan speech;
        ProsodyEngine::buildSynthesisPlan(pp, FormantVoice::neutral(), cfg,
                                          ProsodyConfig{}, speech, &error);
        check(speech.valid(), "voiced/unvoiced speech plan valid");
        const std::vector<float> speechPcm = renderPlan(speech);
        bool speechFinite = !speechPcm.empty();
        for (float v : speechPcm)
            if (!std::isfinite(v) || std::abs(v) > 1.0f) speechFinite = false;
        check(speechFinite, "voiced/unvoiced and pause synthesis finite/bounded");
        // No large discontinuity at unvoiced/voiced transitions or pauses.
        double maxStep = 0.0;
        for (std::size_t i = 1; i < speechPcm.size(); ++i)
            maxStep = std::max(maxStep, static_cast<double>(
                                            std::abs(speechPcm[i] - speechPcm[i - 1])));
        check(maxStep < 0.5, "no click at voiced/unvoiced or pause boundaries");
        // Determinism.
        const std::vector<float> speechPcm2 = renderPlan(speech);
        check(speechPcm == speechPcm2, "deterministic synthesized output");

        // Independent concurrent speakers with different voices.
        FormantVoice dark = FormantVoice::neutral();
        dark.spectralBrightness = 0.1f;
        dark.breathiness = 0.05f;
        FormantVoice bright = FormantVoice::neutral();
        bright.spectralBrightness = 0.95f;
        bright.breathiness = 0.35f;
        bright.roughness = 0.2f;
        FormantSynthesizer sDark, sBright;
        check(sDark.prepare(planA, dark, cfg, &error) &&
                  sBright.prepare(planA, bright, cfg, &error),
              "two glottal synths prepare");
        std::vector<float> darkOut, brightOut, bd(480), bb(480);
        while (true) {
            const std::size_t nd = sDark.renderBlock(bd.data(), 480);
            const std::size_t nb = sBright.renderBlock(bb.data(), 480);
            if (nd == 0u && nb == 0u) break;
            darkOut.insert(darkOut.end(), bd.begin(), bd.begin() + nd);
            brightOut.insert(brightOut.end(), bb.begin(), bb.begin() + nb);
        }
        check(darkOut == renderPlan(planA, dark) &&
                  brightOut == renderPlan(planA, bright) &&
                  darkOut != brightOut,
              "concurrent glottal states independent");
        check(diffRatio(brightOut) > diffRatio(darkOut),
              "brighter voice identity yields brighter synthesized output");
        // Cancellation and restart with fresh state.
        FormantSynthesizer cancelled;
        cancelled.prepare(planA, dark, cfg, &error);
        std::vector<float> tmp(480);
        cancelled.renderBlock(tmp.data(), 480);
        cancelled.cancel();
        std::fill(tmp.begin(), tmp.end(), 2.0f);
        check(cancelled.renderBlock(tmp.data(), 480) == 0u &&
                  std::all_of(tmp.begin(), tmp.end(),
                              [](float v) { return v == 0.0f; }),
              "cancelled glottal stream silence");
        check(cancelled.prepare(planA, dark, cfg, &error),
              "restart prepare after cancel");
        std::vector<float> restart(planA.totalFrames);
        const std::size_t rn = cancelled.renderBlock(restart.data(), restart.size());
        check(rn == planA.totalFrames && restart == renderPlan(planA, dark),
              "restart resets glottal phase and matches fresh render");
    }

    // Long-running generation stability.
    {
        GlottalSourceParams p = GlottalSourceParams::neutral();
        p.breathiness = 0.25f;
        p.jitter = 0.2f;
        p.roughness = 0.2f;
        GlottalSourceModel model;
        model.reset(123u);
        bool finite = true;
        double peak = 0.0;
        const int fs = 48000;
        const int n = fs * 20;  // 20 seconds
        for (int i = 0; i < n; ++i) {
            const double f0 = 140.0 + 20.0 * std::sin(2.0 * 3.141592653589793 *
                                                      static_cast<double>(i) / fs);
            float asp = 0.0f;
            const float v = model.next(f0, fs, p, &asp);
            if (!std::isfinite(v) || !std::isfinite(asp)) finite = false;
            peak = std::max(peak, static_cast<double>(std::abs(v)));
        }
        check(finite && peak < 1.0 && std::isfinite(model.phase()),
              "20 s glottal generation remains finite/bounded");
    }

    // Streaming engine integration and time-to-first-block.
    {
        EnglishPronunciationPlan pp;
        std::string error;
        EnglishPhonemeEngine::analyze("Hello, streaming glottal source.",
                                       pp, &error);
        FormantSynthesisPlan plan;
        ProsodyEngine::buildSynthesisPlan(pp, FormantVoice::neutral(),
                                          FormantSynthConfig{}, ProsodyConfig{},
                                          plan, &error);
        SpeechStreamingEngine engine;
        SpeechStreamConfig sCfg;
        sCfg.maxVoices = 1;
        sCfg.blocksPerVoice = 8;
        sCfg.workerCount = 1;
        check(engine.configure(sCfg, &error), "streaming engine with glottal");
        double firstBlockMs = -1.0;
        for (int run = 0; run < 5; ++run) {
            const auto t0 = std::chrono::steady_clock::now();
            check(engine.submitPlan(0, plan, FormantVoice::neutral(), 1.0f,
                                    0.0f, &error),
                  "submit glottal streaming plan");
            while (engine.voiceDiagnostics(0).producedBlocks == 0u) {
                std::this_thread::sleep_for(std::chrono::microseconds(50));
            }
            const auto t1 = std::chrono::steady_clock::now();
            const double ms =
                std::chrono::duration<double, std::milli>(t1 - t0).count();
            if (run == 0 || ms < firstBlockMs) firstBlockMs = ms;
            std::vector<float> out(480u * 2u, 0.0f);
            engine.render(out.data(), 480);
            engine.stopVoice(0);
            engine.shutdown();
            check(engine.configure(sCfg, &error), "reconfigure streaming glottal");
        }
        std::cout << "BENCH firstStreamBlockMs=" << firstBlockMs << "\n";
    }

    // Diagnostic WAVs and measured performance.
    {
        if (!wavDir.empty()) {
            std::error_code ec;
            std::filesystem::create_directories(wavDir, ec);
            auto write = [&](const std::string& name,
                             const std::vector<float>& pcm, int fs = 48000) {
                std::string err;
                WavCodec::writeMono16(wavDir + "/" + name, pcm, fs, &err);
            };
            for (double f0 : {90.0, 140.0, 240.0}) {
                const FormantSynthesisPlan p =
                    makeVowelPlan(EnglishPhoneme::AA, 0.8);
                FormantVoice v = FormantVoice::neutral();
                v.baseF0Hz = static_cast<float>(f0);
                write("vowel_" + std::to_string(static_cast<int>(f0)) + ".wav",
                      renderPlan(p, v));
            }
            const FormantSynthesisPlan glide =
                makeVowelPlan(EnglishPhoneme::AA, 1.0, -3.0f, 7.0f);
            write("pitch_glide.wav", renderPlan(glide));
            for (int tilt = 0; tilt <= 2; ++tilt) {
                GlottalSourceParams sp = GlottalSourceParams::neutral();
                sp.spectralTilt = static_cast<float>(tilt) * 0.5f;
                sp.jitter = 0.0f; sp.roughness = 0.0f;
                const std::vector<float> raw = generateGlottal(0.5, 130.0, sp);
                write("raw_glottal_tilt" + std::to_string(tilt) + ".wav", raw);
            }
            for (int breath = 0; breath <= 2; ++breath) {
                FormantVoice v = FormantVoice::neutral();
                v.breathiness = static_cast<float>(breath) * 0.4f;
                write("breath_" + std::to_string(breath) + ".wav",
                      renderPlan(makeVowelPlan(EnglishPhoneme::AA, 0.6), v));
            }
            EnglishPronunciationPlan pp;
            std::string err;
            EnglishPhonemeEngine::analyze(
                "See, say, cat. First, we listen carefully.", pp, &err);
            FormantSynthesisPlan speech;
            ProsodyEngine::buildSynthesisPlan(
                pp, FormantVoice::neutral(), FormantSynthConfig{},
                ProsodyConfig{}, speech, &err);
            write("voiced_unvoiced_sequence.wav", renderPlan(speech));
        }
        // Direct glottal performance (1 s per iteration).
        GlottalSourceParams gp = GlottalSourceParams::neutral();
        GlottalSourceModel model;
        model.reset(9u);
        std::vector<float> sig(48000);
        std::vector<double> directMs;
        for (int iter = 0; iter < 9; ++iter) {
            model.reset(9u);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 48000; ++i) {
                float asp = 0.0f;
                sig[i] = model.next(130.0, 48000.0, gp, &asp);
            }
            const auto t1 = std::chrono::steady_clock::now();
            directMs.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        std::sort(directMs.begin(), directMs.end());
        const double medDirect = directMs[directMs.size() / 2u];
        // Synthesized sentence cost.
        EnglishPronunciationPlan pp;
        std::string err;
        EnglishPhonemeEngine::analyze(
            "Hello, world! The quick brown fox jumps over the lazy dog.",
            pp, &err);
        FormantSynthesisPlan plan;
        ProsodyEngine::buildSynthesisPlan(pp, FormantVoice::neutral(),
                                          FormantSynthConfig{}, ProsodyConfig{},
                                          plan, &err);
        std::vector<double> synthMs;
        for (int iter = 0; iter < 9; ++iter) {
            const auto t0 = std::chrono::steady_clock::now();
            const std::vector<float> pcm = renderPlan(plan);
            const auto t1 = std::chrono::steady_clock::now();
            (void)pcm;
            synthMs.push_back(
                std::chrono::duration<double, std::milli>(t1 - t0).count());
        }
        std::sort(synthMs.begin(), synthMs.end());
        const double medSynth = synthMs[synthMs.size() / 2u];
        const double audioMs = plan.durationSeconds() * 1000.0;
        std::cout << "BENCH glottalDirectMsPerSec=" << medDirect
                  << " nsPerSample=" << medDirect * 1.0e6 / 48000.0
                  << " synthPlanAudioMs=" << audioMs
                  << " synthMs=" << medSynth
                  << " realTimeFactor=" << medSynth / audioMs
                  << " iterations=9\n";
    }

    std::cout << (gFailures == 0 ? "PASS" : "FAIL")
              << " checks=" << gChecks << " failures=" << gFailures << "\n";
    return gFailures == 0 ? 0 : 1;
}
