#include "src/core/voice/diagnostics/SpeechAnalyzer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/voice/phoneme/EnglishPhoneme.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"

namespace {
constexpr double kPi = 3.14159265358979323846;

void analyzeSpectrum(const std::vector<float>& pcm, int sampleRate,
                     SpeechAnalysis& out) {
    if (pcm.empty() || sampleRate <= 0) return;
    const std::size_t frameLen = 256u;
    if (pcm.size() < frameLen) return;
    const int bins = 60;
    double centroidSum = 0.0, lowSum = 0.0, midSum = 0.0, highSum = 0.0;
    double totalPowerAll = 0.0;
    int frames = 0;
    const std::size_t maxWindows = 4u;
    for (std::size_t w = 0; w < maxWindows; ++w) {
        const double frac = maxWindows == 1u ? 0.5
            : 0.08 + 0.74 * static_cast<double>(w) /
                         static_cast<double>(maxWindows - 1u);
        std::size_t start = static_cast<std::size_t>(
            frac * static_cast<double>(pcm.size() > frameLen
                                          ? pcm.size() - frameLen : 1u));
        if (start + frameLen > pcm.size()) start = pcm.size() - frameLen;
        double rmsLocal = 0.0;
        for (std::size_t n = 0; n < frameLen; ++n)
            rmsLocal += static_cast<double>(pcm[start + n]) *
                        pcm[start + n];
        if (rmsLocal / static_cast<double>(frameLen) < 1.0e-8) continue;
        double num = 0.0, den = 0.0, low = 0.0, mid = 0.0, high = 0.0;
        for (int k = 1; k <= bins; ++k) {
            const double f = 100.0 * static_cast<double>(k);  // 100..6000 Hz
            const double omega = 2.0 * kPi * f / static_cast<double>(sampleRate);
            double re = 0.0, im = 0.0;
            for (std::size_t n = 0; n < frameLen; ++n) {
                const double win = 0.5 - 0.5 * std::cos(
                    2.0 * kPi * static_cast<double>(n) /
                    static_cast<double>(frameLen - 1u));
                const double v = static_cast<double>(pcm[start + n]) * win;
                re += v * std::cos(omega * static_cast<double>(n));
                im -= v * std::sin(omega * static_cast<double>(n));
            }
            const double power = re * re + im * im;
            num += f * power;
            den += power;
            if (f <= 700.0) low += power;
            else if (f < 2500.0) mid += power;
            else high += power;
        }
        if (den > 1.0e-12) {
            centroidSum += num / den;
            lowSum += low;
            midSum += mid;
            highSum += high;
            totalPowerAll += den;
            ++frames;
        }
    }
    if (frames > 0 && totalPowerAll > 1.0e-12) {
        out.spectralCentroidHz = centroidSum / static_cast<double>(frames);
        out.lowBandRatio = lowSum / totalPowerAll;
        out.midBandRatio = midSum / totalPowerAll;
        out.highBandRatio = highSum / totalPowerAll;
    }
}

void analyzePitch(const std::vector<float>& pcm, int sampleRate,
                  SpeechAnalysis& out) {
    if (pcm.empty() || sampleRate <= 0) return;
    const std::size_t frameLen = 2048u;
    const std::size_t hop = 1024u;
    if (pcm.size() < frameLen) return;
    const int minLag = std::max(2, sampleRate / 400);
    const int maxLag = std::min(static_cast<int>(frameLen / 2),
                                sampleRate / 65);
    std::vector<double> f0s;
    std::vector<double> hnrs;
    std::size_t totalFrames = 0u;
    for (std::size_t start = 0; start + frameLen <= pcm.size(); start += hop) {
        ++totalFrames;
        double energy = 0.0;
        for (std::size_t i = 0; i < frameLen; ++i) {
            const double v = pcm[start + i];
            energy += v * v;
        }
        const double frameRms = std::sqrt(energy / static_cast<double>(frameLen));
        if (frameRms < 2.0e-4) continue;
        double best = 0.0;
        int bestLag = minLag;
        for (int lag = minLag; lag <= maxLag; ++lag) {
            double corr = 0.0, e0 = 1e-12, e1 = 1e-12;
            const std::size_t span = frameLen - static_cast<std::size_t>(lag);
            for (std::size_t i = 0; i < span; ++i) {
                const double a = pcm[start + i];
                const double b = pcm[start + i + static_cast<std::size_t>(lag)];
                corr += a * b;
                e0 += a * a;
                e1 += b * b;
            }
            const double norm = corr / std::sqrt(e0 * e1);
            if (norm > best) {
                best = norm;
                bestLag = lag;
            }
        }
        if (best > 0.45) {
            f0s.push_back(static_cast<double>(sampleRate) /
                          static_cast<double>(bestLag));
            const double r = std::clamp(best, 0.01, 0.999);
            hnrs.push_back(10.0 * std::log10(r / (1.0 - r)));
        }
    }
    out.voicedFraction = totalFrames > 0u
        ? static_cast<double>(f0s.size()) / static_cast<double>(totalFrames)
        : 0.0;
    if (f0s.empty()) return;
    std::sort(f0s.begin(), f0s.end());
    std::sort(hnrs.begin(), hnrs.end());
    out.f0MinHz = f0s.front();
    out.f0MaxHz = f0s.back();
    out.f0MedianHz = f0s[f0s.size() / 2u];
    out.estimatedHnrDb = hnrs[hnrs.size() / 2u];
    if (out.f0MinHz > 0.0 && out.f0MaxHz > out.f0MinHz)
        out.f0RangeSemitones =
            12.0 * std::log2(out.f0MaxHz / out.f0MinHz);
}

}  // namespace

SpeechAnalysis SpeechAnalyzer::analyzePcm(const std::vector<float>& pcm,
                                          int sampleRate,
                                          uint32_t blockFrames) {
    SpeechAnalysis out;
    out.sampleRate = sampleRate;
    out.sampleCount = pcm.size();
    out.durationSeconds = sampleRate > 0
        ? static_cast<double>(pcm.size()) / static_cast<double>(sampleRate)
        : 0.0;
    double sum = 0.0, sq = 0.0;
    for (std::size_t i = 0; i < pcm.size(); ++i) {
        const float v = pcm[i];
        if (!std::isfinite(v)) {
            ++out.nonFiniteSamples;
            continue;
        }
        out.peak = std::max(out.peak, static_cast<double>(std::abs(v)));
        if (std::abs(v) >= 0.999f) ++out.clippedSamples;
        sum += v;
        sq += static_cast<double>(v) * v;
        if (i > 0u) {
            const float prev = pcm[i - 1u];
            if (std::isfinite(prev))
                out.maxSampleStep = std::max(
                    out.maxSampleStep,
                    static_cast<double>(std::abs(v - prev)));
        }
    }
    if (!pcm.empty()) {
        out.dcOffset = sum / static_cast<double>(pcm.size());
        out.rms = std::sqrt(sq / static_cast<double>(pcm.size()));
    }
    if (blockFrames > 0u) {
        out.blockFramesChecked = blockFrames;
        for (std::size_t i = blockFrames; i < pcm.size(); i += blockFrames) {
            if (!std::isfinite(pcm[i]) || !std::isfinite(pcm[i - 1u])) continue;
            out.maxBlockBoundaryStep = std::max(
                out.maxBlockBoundaryStep,
                static_cast<double>(std::abs(pcm[i] - pcm[i - 1u])));
        }
    }
    analyzeSpectrum(pcm, sampleRate, out);
    analyzePitch(pcm, sampleRate, out);
    return out;
}

SpeechAnalysis SpeechAnalyzer::analyzePlan(const FormantSynthesisPlan& plan) {
    SpeechAnalysis out;
    out.sampleRate = plan.sampleRate;
    out.sampleCount = plan.totalFrames;
    out.durationSeconds = plan.durationSeconds();
    out.segmentCount = static_cast<uint32_t>(plan.segments.size());
    for (const FormantSegment& seg : plan.segments) {
        const double seconds = plan.sampleRate > 0
            ? static_cast<double>(seg.frameCount) /
                  static_cast<double>(plan.sampleRate)
            : 0.0;
        if (seg.isSilence) {
            out.silenceSeconds += seconds;
            continue;
        }
        ++out.phonemeCount;
        if (seg.wordStart) ++out.wordCount;
        const auto ph = static_cast<EnglishPhoneme>(seg.symbolId);
        if (englishPhonemeIsValid(ph)) {
            const EnglishPhonemeFeatures f = EnglishPhonemeTraits::features(ph);
            if (f.manner == PhonemeManner::Fricative ||
                f.manner == PhonemeManner::Affricate)
                out.fricativeSeconds += seconds;
        }
        if (seg.target.closure > 0.0f)
            out.stopClosureSeconds +=
                seconds * static_cast<double>(seg.target.closure);
        if (seg.target.voiced > 0.001f) out.voicedSeconds += seconds;
        else if (seg.target.noise > 0.001f) out.unvoicedSeconds += seconds;
    }
    return out;
}

std::string SpeechAnalyzer::describe(const SpeechAnalysis& a) {
    std::ostringstream os;
    os << "duration=" << a.durationSeconds
       << "s samples=" << a.sampleCount
       << " sr=" << a.sampleRate
       << " rms=" << a.rms << " peak=" << a.peak
       << " dc=" << a.dcOffset
       << " clipped=" << a.clippedSamples
       << " nonFinite=" << a.nonFiniteSamples
       << " maxStep=" << a.maxSampleStep
       << " blockStep=" << a.maxBlockBoundaryStep
       << " centroid=" << a.spectralCentroidHz
       << "Hz low=" << a.lowBandRatio
       << " mid=" << a.midBandRatio
       << " high=" << a.highBandRatio
       << " f0med=" << a.f0MedianHz
       << "Hz f0min=" << a.f0MinHz
       << " f0max=" << a.f0MaxHz
       << " f0range=" << a.f0RangeSemitones
       << "st voiced=" << a.voicedFraction
       << " hnr=" << a.estimatedHnrDb << "dB"
       << " segs=" << a.segmentCount
       << " phonemes=" << a.phonemeCount
       << " words=" << a.wordCount
       << " voicedS=" << a.voicedSeconds
       << " unvoicedS=" << a.unvoicedSeconds
       << " silenceS=" << a.silenceSeconds
       << " closureS=" << a.stopClosureSeconds
       << " fricS=" << a.fricativeSeconds;
    return os.str();
}
