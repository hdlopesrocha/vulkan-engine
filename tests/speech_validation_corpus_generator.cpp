// Deterministic diagnostic listening-corpus generator for the procedural
// speech engine. Uses only original project code and assets: English phoneme
// frontend, prosody, coarticulation, vocal-tract mapping, expressive delivery,
// voice identity presets, formant synthesizer, streaming engine and the
// built-in offline speech synthesis service. No external TTS or recordings.
#include <algorithm>
#include <array>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "src/core/voice/BuiltinFormantSpeechProvider.hpp"
#include "src/core/voice/CharacterVoiceProfile.hpp"
#include "src/core/voice/SpeechSynthesisRequest.hpp"
#include "src/core/voice/SpeechSynthesisResult.hpp"
#include "src/core/voice/SpeechSynthesisService.hpp"
#include "src/core/voice/WavCodec.hpp"
#include "src/core/voice/coarticulation/CoarticulationModel.hpp"
#include "src/core/voice/expressive/DeliveryStyle.hpp"
#include "src/core/voice/expressive/ExpressiveConfig.hpp"
#include "src/core/voice/expressive/ExpressiveEmotion.hpp"
#include "src/core/voice/formant/EnglishFormantTable.hpp"
#include "src/core/voice/formant/FormantSynthesizer.hpp"
#include "src/core/voice/identity/VoiceIdentityPresets.hpp"
#include "src/core/voice/identity/VoiceIdentityProfile.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeEngine.hpp"
#include "src/core/voice/phoneme/EnglishPhonemeTraits.hpp"
#include "src/core/voice/prosody/ProsodyEngine.hpp"
#include "src/core/voice/prosody/ProsodyStyle.hpp"
#include "src/core/voice/streaming/SpeechStreamingEngine.hpp"
#include "src/core/voice/tract/VocalTractModel.hpp"

namespace {

struct Entry {
    std::string id;
    std::string category;
    std::string description;
    std::string pipeline;
    std::string text;
    std::string phonemes;
    std::string voice;
    std::string expression;
    std::string style;
    double rate = 1.0;
    double pitch = 1.0;
    std::string notes;
    double durationSeconds = 0.0;
    size_t samples = 0;
    std::string file;
};

std::string jsonEscape(const std::string& text) {
    std::string out;
    for (const char c : text) {
        switch (c) {
            case '\\': out += "\\\\"; break;
            case '"': out += "\\\""; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default: out += c; break;
        }
    }
    return out;
}

uint64_t fnv1a(const std::string& text) {
    uint64_t h = 1469598103934665603ull;
    for (const unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

struct TextRun {
    EnglishPronunciationPlan phonemes;
    FormantSynthesisPlan plan;
    FormantVoice voice;
    FormantSynthConfig config;
    std::vector<float> pcm;
};

bool buildTextPlan(const std::string& text,
                   const VoiceIdentityProfile& profile,
                   const ProsodyConfig& prosodyConfig,
                   TextRun& out, std::string* error) {
    out = TextRun{};
    out.voice = profile.toFormantVoice();
    if (!EnglishPhonemeEngine::analyze(text, out.phonemes, error))
        return false;
    if (!ProsodyEngine::buildSynthesisPlan(out.phonemes, out.voice,
                                           out.config, prosodyConfig,
                                           out.plan, error))
        return false;
    return true;
}

bool renderPlan(const FormantSynthesisPlan& plan, const FormantVoice& voice,
                const FormantSynthConfig& config, std::vector<float>& out,
                std::string* error) {
    out.clear();
    FormantSynthesizer synth;
    if (!synth.prepare(plan, voice, config, error)) return false;
    out.reserve(static_cast<size_t>(plan.totalFrames));
    std::vector<float> block(480, 0.0f);
    while (true) {
        const size_t n = synth.renderBlock(block.data(), block.size());
        if (n == 0u) break;
        out.insert(out.end(), block.begin(), block.begin() + n);
        if (out.size() > plan.totalFrames + 4096u) break;
    }
    if (out.size() != plan.totalFrames) {
        if (error) *error = "rendered frame count differs from plan";
        return false;
    }
    return true;
}

bool renderText(const std::string& text, const VoiceIdentityProfile& profile,
                const ProsodyConfig& prosodyConfig, TextRun& out,
                std::string* error) {
    if (!buildTextPlan(text, profile, prosodyConfig, out, error))
        return false;
    return renderPlan(out.plan, out.voice, out.config, out.pcm, error);
}

FormantSegment silenceSegment(double seconds, int sampleRate,
                              bool sentenceEnd = false) {
    FormantSegment seg;
    seg.frameCount = static_cast<uint32_t>(
        std::max<double>(1.0, std::llround(seconds * sampleRate)));
    seg.target = FormantPhonemeParams{};
    seg.target.f1 = 500.0f;
    seg.target.f2 = 1500.0f;
    seg.target.f3 = 2500.0f;
    seg.target.f4 = 3500.0f;
    seg.target.voiced = 0.0f;
    seg.target.noise = 0.0f;
    seg.target.amplitude = 0.0f;
    seg.amplitude = 0.0f;
    seg.isSilence = true;
    seg.sentenceEnd = sentenceEnd;
    return seg;
}

FormantSynthesisPlan buildPhonesPlan(
    const std::vector<EnglishPhoneme>& phones, uint64_t seed) {
    FormantSynthesisPlan plan;
    plan.sampleRate = 48000;
    plan.seed = static_cast<uint32_t>(seed == 0u ? 1u : seed);
    plan.segments.push_back(silenceSegment(0.030, plan.sampleRate));
    uint64_t cursor = plan.segments.front().frameCount;
    for (size_t i = 0; i < phones.size(); ++i) {
        const EnglishPhoneme ph = phones[i];
        FormantSegment seg;
        seg.symbolId = static_cast<uint16_t>(ph);
        seg.startFrame = cursor;
        const bool vowel = englishPhonemeIsVowel(ph);
        const double seconds = vowel ? 0.16 : 0.105;
        seg.frameCount = static_cast<uint32_t>(
            std::max<double>(1.0, std::llround(seconds * plan.sampleRate)));
        seg.target = EnglishFormantTable::params(ph);
        seg.amplitude = 1.0f;
        seg.wordStart = i == 0u;
        seg.sentenceEnd = i + 1u == phones.size();
        if (vowel) {
            seg.stress = 1.0f;
            seg.target.amplitude = 1.0f;
        }
        cursor += seg.frameCount;
        plan.segments.push_back(seg);
    }
    FormantSegment tail = silenceSegment(0.045, plan.sampleRate, true);
    tail.startFrame = cursor;
    cursor += tail.frameCount;
    plan.segments.push_back(tail);
    plan.totalFrames = cursor;
    plan.expression = ExpressiveParams::neutral();
    return plan;
}

bool renderPhones(const std::vector<EnglishPhoneme>& phones,
                  const VoiceIdentityProfile& profile, uint64_t seed,
                  TextRun& out, std::string* error) {
    out = TextRun{};
    out.voice = profile.toFormantVoice();
    out.plan = buildPhonesPlan(phones, seed);
    VocalTractModel::apply(out.plan);
    CoarticulationModel::apply(out.plan);
    if (!out.plan.valid()) {
        if (error) *error = "phone plan invalid";
        return false;
    }
    return renderPlan(out.plan, out.voice, out.config, out.pcm, error);
}

void writeWavFile(const std::filesystem::path& path,
                  const std::vector<float>& pcm, std::string* error) {
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    std::string writeError;
    if (!WavCodec::writeMono16(path.string(), pcm, 48000, &writeError)) {
        if (error) *error = writeError;
    }
}

bool addEntry(std::vector<Entry>& entries,
              const std::filesystem::path& root, const std::string& category,
              const std::string& id, const std::string& description,
              const std::string& pipeline, const std::string& text,
              const std::string& phonemes, const std::string& voice,
              const std::string& expression, const std::string& style,
              double rate, double pitch, const std::string& notes,
              const std::vector<float>& pcm) {
    if (pcm.empty()) {
        std::cerr << "empty corpus audio: " << id << "\n";
        return false;
    }
    const std::string relative = "audio/" + category + "/" + id + ".wav";
    std::string writeError;
    writeWavFile(root / relative, pcm, &writeError);
    if (!writeError.empty()) {
        std::cerr << "write failed for " << id << ": " << writeError << "\n";
        return false;
    }
    Entry e;
    e.id = id;
    e.category = category;
    e.description = description;
    e.pipeline = pipeline;
    e.text = text;
    e.phonemes = phonemes;
    e.voice = voice;
    e.expression = expression;
    e.style = style;
    e.rate = rate;
    e.pitch = pitch;
    e.notes = notes;
    e.durationSeconds = static_cast<double>(pcm.size()) / 48000.0;
    e.samples = pcm.size();
    e.file = relative;
    entries.push_back(std::move(e));
    return true;
}

std::string phoneList(const std::vector<EnglishPhoneme>& phones) {
    std::string out;
    for (size_t i = 0; i < phones.size(); ++i) {
        if (i) out.push_back(' ');
        out += englishPhonemeKey(phones[i]);
    }
    return out;
}

std::vector<float> stereoToMono(const std::vector<float>& interleaved) {
    std::vector<float> mono;
    mono.reserve(interleaved.size() / 2u);
    for (size_t i = 0; i + 1u < interleaved.size(); i += 2u)
        mono.push_back(0.5f * (interleaved[i] + interleaved[i + 1u]));
    return mono;
}

std::vector<float> renderStreamVoices(SpeechStreamingEngine& engine,
                                      const std::vector<uint32_t>& voices,
                                      uint32_t maxFrames = 480000u,
                                      uint32_t blockFrames = 480u) {
    std::vector<float> out;
    std::vector<float> block(static_cast<size_t>(blockFrames) * 2u, 0.0f);
    uint32_t rendered = 0u;
    const auto start = std::chrono::steady_clock::now();
    while (rendered < maxFrames) {
        bool anyActive = false;
        bool anyQueued = false;
        bool allActiveQueued = true;
        for (const uint32_t v : voices) {
            const SpeechStreamVoiceDiagnostics d = engine.voiceDiagnostics(v);
            anyActive = anyActive || d.active;
            anyQueued = anyQueued || d.queueOccupancyBlocks > 0u;
            if (d.active && d.queueOccupancyBlocks == 0u)
                allActiveQueued = false;
        }
        if (!anyActive && !anyQueued) break;
        if (anyActive && !allActiveQueued) {
            if (std::chrono::duration_cast<std::chrono::milliseconds>(
                    std::chrono::steady_clock::now() - start)
                    .count() > 5000) {
                break;
            }
            std::this_thread::sleep_for(std::chrono::microseconds(100));
            continue;
        }
        engine.render(block.data(), blockFrames);
        out.insert(out.end(), block.begin(), block.end());
        rendered += blockFrames;
    }
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::filesystem::path root = "logs/speech-engine-validation";
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--out-dir") root = argv[i + 1];
    }
    std::error_code ec;
    std::filesystem::create_directories(root / "audio", ec);
    std::filesystem::create_directories(root / "manifests", ec);
    std::vector<Entry> entries;
    std::string error;
    bool ok = true;

    const VoiceIdentityProfile mid = VoiceIdentityPresets::midRange();
    const VoiceIdentityProfile low = VoiceIdentityPresets::lowerPitched();
    const VoiceIdentityProfile high = VoiceIdentityPresets::higherPitched();
    const VoiceIdentityProfile pitchLow = [] {
        VoiceIdentityProfile p = VoiceIdentityPresets::midRange();
        p.id = "voice.corpus.pitch.low";
        p.name = "Corpus pitch low";
        p.baseF0Hz = 90.0f;
        p.sanitize();
        return p;
    }();
    const VoiceIdentityProfile pitchHigh = [] {
        VoiceIdentityProfile p = VoiceIdentityPresets::midRange();
        p.id = "voice.corpus.pitch.high";
        p.name = "Corpus pitch high";
        p.baseF0Hz = 195.0f;
        p.sanitize();
        return p;
    }();

    // 1. Vowels: every English vowel target in isolation.
    {
        const EnglishPhoneme vowels[] = {
            EnglishPhoneme::AA, EnglishPhoneme::AE, EnglishPhoneme::AH,
            EnglishPhoneme::AO, EnglishPhoneme::AW, EnglishPhoneme::AY,
            EnglishPhoneme::EH, EnglishPhoneme::ER, EnglishPhoneme::EY,
            EnglishPhoneme::IH, EnglishPhoneme::IY, EnglishPhoneme::OW,
            EnglishPhoneme::OY, EnglishPhoneme::UH, EnglishPhoneme::UW};
        size_t n = 0u;
        for (const EnglishPhoneme ph : vowels) {
            TextRun run;
            if (!renderPhones({ph}, mid,
                              fnv1a(std::string("vowel_") +
                                    englishPhonemeKey(ph)), run, &error)) {
                std::cerr << "vowel render failed: " << error << "\n";
                ok = false;
                continue;
            }
            std::string id = "vowel_";
            for (const char* p = englishPhonemeKey(ph); *p; ++p)
                id.push_back(static_cast<char>(std::tolower(
                    static_cast<unsigned char>(*p))));
            ok &= addEntry(entries, root, "vowels", id,
                           "Isolated English vowel " +
                               std::string(englishPhonemeKey(ph)),
                           "EnglishFormantTable -> VocalTractModel -> "
                           "CoarticulationModel -> FormantSynthesizer",
                           "", phoneList({ph}), mid.id, "neutral",
                           "conversational", 1.0, 1.0,
                           "single vowel target with silence pad", run.pcm);
            ++n;
        }
        std::cout << "corpus vowels=" << n << "\n";
    }

    // 2. Plosives and fricatives/affricates in CV frames.
    {
        const std::array<std::pair<EnglishPhoneme, const char*>, 6> plosives{{
            {EnglishPhoneme::P, "pa"}, {EnglishPhoneme::B, "ba"},
            {EnglishPhoneme::T, "ta"}, {EnglishPhoneme::D, "da"},
            {EnglishPhoneme::K, "ka"}, {EnglishPhoneme::G, "ga"}}};
        for (const auto& [ph, name] : plosives) {
            TextRun run;
            const std::vector<EnglishPhoneme> phones{ph, EnglishPhoneme::AA};
            if (!renderPhones(phones, mid, fnv1a(std::string("plosive_") + name),
                              run, &error)) {
                std::cerr << "plosive render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "plosives",
                           std::string("plosive_") + name,
                           std::string("Plosive CV frame ") + name,
                           "EnglishFormantTable closure/burst -> "
                           "VocalTractModel -> CoarticulationModel -> "
                           "FormantSynthesizer",
                           "", phoneList(phones), mid.id, "neutral",
                           "conversational", 1.0, 1.0,
                           "closure/burst plus vowel transition", run.pcm);
        }
        const std::array<std::pair<EnglishPhoneme, const char*>, 11> fricatives{{
            {EnglishPhoneme::F, "fa"}, {EnglishPhoneme::V, "va"},
            {EnglishPhoneme::TH, "tha"}, {EnglishPhoneme::DH, "dha"},
            {EnglishPhoneme::S, "sa"}, {EnglishPhoneme::Z, "za"},
            {EnglishPhoneme::SH, "sha"}, {EnglishPhoneme::ZH, "zha"},
            {EnglishPhoneme::HH, "ha"}, {EnglishPhoneme::CH, "cha"},
            {EnglishPhoneme::JH, "jha"}}};
        for (const auto& [ph, name] : fricatives) {
            TextRun run;
            const std::vector<EnglishPhoneme> phones{ph, EnglishPhoneme::AA};
            if (!renderPhones(phones, mid,
                              fnv1a(std::string("fricative_") + name), run,
                              &error)) {
                std::cerr << "fricative render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "fricatives",
                           std::string("fricative_") + name,
                           std::string("Fricative/affricate CV frame ") + name,
                           "EnglishFormantTable noise source -> "
                           "VocalTractModel -> CoarticulationModel -> "
                           "FormantSynthesizer",
                           "", phoneList(phones), mid.id, "neutral",
                           "conversational", 1.0, 1.0,
                           "noise source plus vowel transition", run.pcm);
        }
    }

    // 3. Coarticulation minimal pairs and sentences.
    {
        struct PairItem {
            const char* id;
            const char* description;
            std::vector<EnglishPhoneme> phones;
        };
        const std::vector<PairItem> pairs = {
            {"coart_pi", "Coarticulation pair pi", {EnglishPhoneme::P, EnglishPhoneme::IY}},
            {"coart_ti", "Coarticulation pair ti", {EnglishPhoneme::T, EnglishPhoneme::IY}},
            {"coart_ki", "Coarticulation pair ki", {EnglishPhoneme::K, EnglishPhoneme::IY}},
            {"coart_ama", "Coarticulation pair ama", {EnglishPhoneme::AA, EnglishPhoneme::M, EnglishPhoneme::AA}},
            {"coart_asa", "Coarticulation pair asa", {EnglishPhoneme::AA, EnglishPhoneme::S, EnglishPhoneme::AA}}};
        for (const PairItem& item : pairs) {
            TextRun run;
            if (!renderPhones(item.phones, mid, fnv1a(item.id), run, &error)) {
                std::cerr << "coarticulation render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "coarticulation", item.id,
                           item.description,
                           "EnglishFormantTable -> VocalTractModel -> "
                           "CoarticulationModel -> FormantSynthesizer",
                           "", phoneList(item.phones), mid.id, "neutral",
                           "conversational", 1.0, 1.0,
                           "minimal-pair transition corpus item", run.pcm);
        }
        const std::array<std::pair<const char*, const char*>, 2> sentences{{
            {"coart_vowels", "See, say, cat, father, boot, book."},
            {"coart_pangram",
             "The quick brown fox jumps over the lazy dog."}}};
        for (const auto& [id, text] : sentences) {
            TextRun run;
            if (!renderText(text, mid, ProsodyConfig{}, run, &error)) {
                std::cerr << "coarticulation sentence failed: " << error
                          << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "coarticulation", id,
                           "Connected speech coarticulation corpus item",
                           "EnglishPhonemeEngine -> ProsodyEngine -> "
                           "VocalTractModel -> CoarticulationModel -> "
                           "FormantSynthesizer",
                           text, "", mid.id, "neutral", "conversational",
                           1.0, 1.0, "connected speech", run.pcm);
        }
    }

    // 4. Prosody styles/questions.
    {
        struct ProsodyItem {
            const char* id;
            const char* text;
            ProsodyStyle style;
            const char* description;
        };
        const std::array<ProsodyItem, 6> items{{
            {"statement", "You are ready.", ProsodyStyle::Neutral,
             "Neutral statement prosody"},
            {"yes_no_question", "Are you ready?", ProsodyStyle::Neutral,
             "Yes/no question prosody"},
            {"wh_question", "What are you doing?", ProsodyStyle::Neutral,
             "Wh-question prosody"},
            {"emphatic", "The quick brown fox jumps.", ProsodyStyle::Emphatic,
             "Emphatic prosody"},
            {"calm", "The quick brown fox jumps.", ProsodyStyle::Calm,
             "Calm prosody"},
            {"excited", "The quick brown fox jumps.", ProsodyStyle::Excited,
             "Excited prosody"}}};
        for (const ProsodyItem& item : items) {
            ProsodyConfig pc;
            pc.style = item.style;
            TextRun run;
            if (!renderText(item.text, mid, pc, run, &error)) {
                std::cerr << "prosody render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "prosody", item.id,
                           item.description,
                           "EnglishPhonemeEngine -> ProsodyEngine -> "
                           "FormantSynthesizer",
                           item.text, "", mid.id, "neutral",
                           prosodyStyleKey(item.style), 1.0, 1.0,
                           "prosody comparison item", run.pcm);
        }
    }

    // 5. Emotional delivery presets.
    {
        const std::array<ExpressiveEmotion, 7> emotions = {
            ExpressiveEmotion::Happy, ExpressiveEmotion::Sad,
            ExpressiveEmotion::Angry, ExpressiveEmotion::Curious,
            ExpressiveEmotion::Surprised, ExpressiveEmotion::Confident,
            ExpressiveEmotion::Worried};
        for (const ExpressiveEmotion emotion : emotions) {
            ProsodyConfig pc;
            pc.expressive.emotion = emotion;
            TextRun run;
            const std::string text =
                "The quick brown fox jumps over the lazy dog.";
            if (!renderText(text, mid, pc, run, &error)) {
                std::cerr << "emotion render failed: " << error << "\n";
                ok = false;
                continue;
            }
            const std::string key = expressiveEmotionKey(emotion);
            ok &= addEntry(entries, root, "emotion",
                           std::string("emotion_") + key,
                           std::string("Expressive emotion preset ") + key,
                           "EnglishPhonemeEngine -> ProsodyEngine -> "
                           "ExpressiveDeliveryModel -> FormantSynthesizer",
                           text, "", mid.id, key, "conversational", 1.0,
                           1.0, "project-authored emotion preset", run.pcm);
        }
    }

    // 6. Speaking-rate comparison at fixed pitch/text.
    {
        const std::string text =
            "The quick brown fox jumps over the lazy dog.";
        const std::array<std::pair<const char*, double>, 3> rates{{
            {"rate_slow", 0.70}, {"rate_normal", 1.0}, {"rate_fast", 1.40}}};
        for (const auto& [id, rate] : rates) {
            ProsodyConfig pc;
            pc.speakingRate = static_cast<float>(rate);
            TextRun run;
            if (!renderText(text, mid, pc, run, &error)) {
                std::cerr << "rate render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "rate", id,
                           "Speaking-rate comparison item",
                           "EnglishPhonemeEngine -> ProsodyEngine(rate) -> "
                           "FormantSynthesizer",
                           text, "", mid.id, "neutral", "conversational",
                           rate, 1.0, "duration comparison item", run.pcm);
        }
    }

    // 7. Pitch comparison at fixed text and timbre.
    {
        const std::string text = "Hello, this is my voice.";
        struct PitchItem {
            const char* id;
            const VoiceIdentityProfile* profile;
            double pitch;
        };
        const std::array<PitchItem, 3> items{{
            {"pitch_low", &pitchLow, 0.75},
            {"pitch_mid", &mid, 1.0},
            {"pitch_high", &pitchHigh, 1.625}}};
        for (const PitchItem& item : items) {
            TextRun run;
            if (!renderText(text, *item.profile, ProsodyConfig{}, run,
                            &error)) {
                std::cerr << "pitch render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "pitch", item.id,
                           "Pitch comparison item",
                           "EnglishPhonemeEngine -> ProsodyEngine -> "
                           "FormantSynthesizer",
                           text, "", item.profile->id, "neutral",
                           "conversational", 1.0, item.pitch,
                           "base F0 identity control", run.pcm);
        }
    }

    // 8. Voice identity presets at fixed text.
    {
        const std::string text = "Hello, world! This is my voice.";
        struct IdentityItem {
            const char* id;
            const VoiceIdentityProfile* profile;
        };
        const std::array<IdentityItem, 3> items{{
            {"identity_lower", &low},
            {"identity_mid", &mid},
            {"identity_higher", &high}}};
        for (const IdentityItem& item : items) {
            TextRun run;
            if (!renderText(text, *item.profile, ProsodyConfig{}, run,
                            &error)) {
                std::cerr << "identity render failed: " << error << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "voice_identity", item.id,
                           "Voice identity preset comparison item",
                           "VoiceIdentityProfile -> ProsodyEngine -> "
                           "FormantSynthesizer",
                           text, "", item.profile->id, "neutral",
                           "conversational", 1.0, 1.0,
                           "neutral multi-trait identity preset", run.pcm);
        }
    }

    // 9. Expressive delivery styles.
    {
        const std::array<DeliveryStyle, 5> styles = {
            DeliveryStyle::Soft, DeliveryStyle::WhisperLike,
            DeliveryStyle::Narration, DeliveryStyle::Shouting,
            DeliveryStyle::RoboticFlat};
        const std::string text =
            "The quick brown fox jumps over the lazy dog.";
        for (const DeliveryStyle style : styles) {
            ProsodyConfig pc;
            pc.expressive.style = style;
            TextRun run;
            if (!renderText(text, mid, pc, run, &error)) {
                std::cerr << "style render failed: " << error << "\n";
                ok = false;
                continue;
            }
            const std::string key = deliveryStyleKey(style);
            ok &= addEntry(entries, root, "expressive",
                           std::string("expressive_style_") + key,
                           std::string("Expressive delivery style ") + key,
                           "EnglishPhonemeEngine -> ProsodyEngine -> "
                           "ExpressiveDeliveryModel -> FormantSynthesizer",
                           text, "", mid.id, "neutral", key, 1.0, 1.0,
                           "project-authored delivery style preset", run.pcm);
        }
    }

    // 10. English phoneme + prosody + formant sentence pipeline.
    {
        const std::array<std::pair<const char*, const char*>, 4> items{{
            {"hello_clarity", "Hello, I am speaking clearly."},
            {"pangram", "The quick brown fox jumps over the lazy dog."},
            {"question", "How are you doing today?"},
            {"sea_shells", "She sells sea shells by the sea shore."}}};
        for (const auto& [id, text] : items) {
            TextRun run;
            if (!renderText(text, mid, ProsodyConfig{}, run, &error)) {
                std::cerr << "english formant render failed: " << error
                          << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(entries, root, "english_phoneme_formant", id,
                           "English text-to-phoneme-to-formant pipeline item",
                           "EnglishPhonemeEngine -> ProsodyEngine -> "
                           "VocalTractModel -> CoarticulationModel -> "
                           "FormantSynthesizer",
                           text, "", mid.id, "neutral", "conversational",
                           1.0, 1.0,
                           "end-to-end English pipeline item", run.pcm);
        }
    }

    // 11. Built-in offline speech synthesis provider/cache pipeline.
    {
        const std::filesystem::path cacheDir = root / "corpus_cache";
        std::filesystem::remove_all(cacheDir, ec);
        std::filesystem::create_directories(cacheDir, ec);
        SpeechSynthesisService service;
        service.setCacheDirectory(cacheDir.string());
        service.setDefaultProvider("builtin");
        CharacterVoiceProfile voice;
        voice.id = "voice.corpus.service";
        voice.name = "Corpus Service Voice";
        voice.voiceIdentity = "corpus-service";
        voice.language = "en";
        voice.accent = "neutral";
        voice.basePitchHz = 128.0f;
        voice.speakingRate = 1.0f;
        voice.provider = "builtin";
        voice.sanitize();
        const std::array<std::pair<const char*, const char*>, 2> items{{
            {"hello_service", "Hello, I am speaking clearly."},
            {"offline_provider",
             "This is the built-in offline formant provider."}}};
        for (const auto& [id, text] : items) {
            SpeechSynthesisRequest request;
            request.text = text;
            request.voice = voice;
            request.expression = VoiceExpression::Neutral;
            SpeechSynthesisResult result;
            std::string synthError;
            if (!service.synthesizeSync(request, result, &synthError)) {
                std::cerr << "service render failed: " << synthError << "\n";
                ok = false;
                continue;
            }
            ok &= addEntry(
                entries, root, "formant_service", id,
                "Built-in offline formant synthesis service item",
                "BuiltinFormantSpeechProvider/SpeechSynthesisService -> "
                "WavCodec",
                text, "", voice.id, "neutral", "conversational", 1.0, 1.0,
                "runtime offline provider and cache path", result.pcm);
        }
    }

    // 12. Real-time streaming engine renders.
    {
        const std::string text = "Streaming speech validation.";
        TextRun planRun;
        if (!buildTextPlan(text, mid, ProsodyConfig{}, planRun, &error)) {
            std::cerr << "streaming plan failed: " << error << "\n";
            ok = false;
        } else {
            const auto renderSingle = [&](const std::string& id,
                                          const std::string& description,
                                          bool expressiveUpdate) {
                SpeechStreamingEngine engine;
                SpeechStreamConfig cfg;
                cfg.maxVoices = 2;
                cfg.blocksPerVoice = 16;
                cfg.workerCount = 1;
                std::string streamError;
                if (!engine.configure(cfg, &streamError) ||
                    !engine.submitPlan(0, planRun.plan, planRun.voice, 1.0f,
                                       0.0f, &streamError)) {
                    std::cerr << "streaming configure failed: "
                              << streamError << "\n";
                    ok = false;
                    return;
                }
                std::vector<float> stereo;
                std::vector<float> block(960, 0.0f);
                if (expressiveUpdate) {
                    // Fill the ring before queueing the update: all queued
                    // pre-update blocks are then consumed first and the update
                    // deterministically takes effect on the next produced
                    // block after the 16-block prebuffer (0.16 s).
                    const auto prebufferStart = std::chrono::steady_clock::now();
                    while (engine.voiceDiagnostics(0).queueOccupancyBlocks <
                               cfg.blocksPerVoice) {
                        if (std::chrono::duration_cast<std::chrono::milliseconds>(
                                std::chrono::steady_clock::now() - prebufferStart)
                                .count() > 3000) {
                            break;
                        }
                        std::this_thread::sleep_for(
                            std::chrono::microseconds(100));
                    }
                    ExpressiveConfig ec;
                    ec.emotion = ExpressiveEmotion::Happy;
                    ec.emotionStrength = 1.0f;
                    if (!engine.updateExpressive(0, ec, 0.08f, &streamError)) {
                        std::cerr << "streaming expressive update failed: "
                                  << streamError << "\n";
                        ok = false;
                    }
                    for (uint32_t i = 0; i < cfg.blocksPerVoice; ++i) {
                        engine.render(block.data(), 480);
                        stereo.insert(stereo.end(), block.begin(), block.end());
                    }
                }
                const std::vector<float> tail =
                    renderStreamVoices(engine, {0u});
                stereo.insert(stereo.end(), tail.begin(), tail.end());
                const SpeechStreamDiagnostics d = engine.diagnostics();
                engine.shutdown();
                const std::vector<float> mono = stereoToMono(stereo);
                if (mono.empty() || d.producedBlocks == 0u ||
                    d.failedJobs != 0u) {
                    std::cerr << "streaming render empty: " << id << "\n";
                    ok = false;
                    return;
                }
                std::ostringstream notes;
                notes << "streaming engine producedBlocks=" << d.producedBlocks
                      << " consumedBlocks=" << d.consumedBlocks
                      << " underrunBlocks=" << d.underrunBlocks
                      << " renderedFrames=" << d.renderedFrames;
                ok &= addEntry(entries, root, "streaming", id, description,
                               "SpeechStreamingEngine worker pool -> lock-free "
                               "stereo ring mixer -> mono downmix",
                               text, "", mid.id, "neutral",
                               expressiveUpdate ? "happy" : "conversational",
                               1.0, 1.0, notes.str(), mono);
            };
            renderSingle("streaming_single",
                         "Single-voice real-time streaming render", false);
            renderSingle("streaming_expressive_update",
                         "Streaming render with mid-utterance expressive update",
                         true);

            // Two simultaneous streaming voices hard-panned left/right.
            SpeechStreamingEngine engine;
            SpeechStreamConfig cfg;
            cfg.maxVoices = 2;
            cfg.blocksPerVoice = 16;
            cfg.workerCount = 1;
            std::string streamError;
            TextRun secondRun;
            if (!buildTextPlan("Second streaming voice.", high, ProsodyConfig{},
                               secondRun, &streamError)) {
                std::cerr << "second streaming plan failed: " << streamError
                          << "\n";
                ok = false;
            } else if (!engine.configure(cfg, &streamError) ||
                       !engine.submitPlan(0, planRun.plan, planRun.voice, 0.8f,
                                          -0.7f, &streamError) ||
                       !engine.submitPlan(1, secondRun.plan, secondRun.voice,
                                          0.8f, 0.7f, &streamError)) {
                std::cerr << "two-voice streaming submit failed: "
                          << streamError << "\n";
                ok = false;
            } else {
                const std::vector<float> stereo =
                    renderStreamVoices(engine, {0u, 1u});
                const SpeechStreamDiagnostics d = engine.diagnostics();
                engine.shutdown();
                const std::vector<float> mono = stereoToMono(stereo);
                if (mono.empty() || d.producedBlocks == 0u ||
                    d.failedJobs != 0u) {
                    std::cerr << "two-voice streaming render empty\n";
                    ok = false;
                } else {
                    std::ostringstream notes;
                    notes << "two stacked voices producedBlocks="
                          << d.producedBlocks
                          << " consumedBlocks=" << d.consumedBlocks;
                    ok &= addEntry(
                        entries, root, "streaming", "streaming_two_voices",
                        "Two simultaneous streaming voices",
                        "SpeechStreamingEngine 2-voice stereo mix -> mono "
                        "downmix",
                        "Streaming speech validation. / Second streaming voice.",
                        "", mid.id + "+" + high.id, "neutral",
                        "conversational", 1.0, 1.0, notes.str(), mono);
                }
            }
        }
    }

    // Write manifest JSON.
    std::ofstream manifest(root / "manifests" / "corpus_manifest.json");
    manifest << "{\n"
             << "  \"schema\": \"speech-engine-validation-corpus-v1\",\n"
             << "  \"generator\": \"tests/speech_validation_corpus_generator.cpp\",\n"
             << "  \"reproduce\": \"scripts/generate_speech_validation_corpus.sh\",\n"
             << "  \"sampleRate\": 48000,\n"
             << "  \"notes\": \"Original procedural synthesis only; no external TTS, pretrained voices or recordings. Objective metrics are in metrics/corpus_metrics.json; no perceptual or intelligibility scores are claimed.\",\n"
             << "  \"items\": [\n";
    for (size_t i = 0; i < entries.size(); ++i) {
        const Entry& e = entries[i];
        manifest << "    {\n"
                 << "      \"id\": \"" << jsonEscape(e.id) << "\",\n"
                 << "      \"category\": \"" << jsonEscape(e.category)
                 << "\",\n"
                 << "      \"description\": \"" << jsonEscape(e.description)
                 << "\",\n"
                 << "      \"pipeline\": \"" << jsonEscape(e.pipeline)
                 << "\",\n"
                 << "      \"text\": \"" << jsonEscape(e.text) << "\",\n"
                 << "      \"phonemes\": \"" << jsonEscape(e.phonemes)
                 << "\",\n"
                 << "      \"voice\": \"" << jsonEscape(e.voice) << "\",\n"
                 << "      \"expression\": \"" << jsonEscape(e.expression)
                 << "\",\n"
                 << "      \"style\": \"" << jsonEscape(e.style) << "\",\n"
                 << "      \"rate\": " << std::setprecision(6) << e.rate
                 << ",\n"
                 << "      \"pitch\": " << e.pitch << ",\n"
                 << "      \"notes\": \"" << jsonEscape(e.notes) << "\",\n"
                 << "      \"durationSeconds\": " << e.durationSeconds
                 << ",\n"
                 << "      \"samples\": " << e.samples << ",\n"
                 << "      \"file\": \"" << jsonEscape(e.file) << "\"\n"
                 << "    }" << (i + 1u < entries.size() ? "," : "") << "\n";
    }
    manifest << "  ]\n}\n";

    std::cout << (ok ? "PASS" : "FAIL")
              << " corpus items=" << entries.size() << "\n";
    return ok ? 0 : 1;
}
