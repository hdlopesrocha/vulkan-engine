// Generates the Brush Showcase narration using the engine's existing
// anatomical built-in formant speech simulator. This is a CPU-only offline
// tool: it calls SpeechSynthesisService with the "builtin" provider, writes
// named WAV assets + full phoneme/word/viseme timing JSON, and writes the
// narration manifest consumed by BrushShowcaseProject.
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"
#include "src/core/voice/CharacterVoiceProfile.hpp"
#include "src/core/voice/SpeechSynthesisRequest.hpp"
#include "src/core/voice/SpeechSynthesisResult.hpp"
#include "src/core/voice/SpeechSynthesisService.hpp"
#include "src/core/voice/SpeechTimingJson.hpp"
#include "src/core/voice/VoiceExpression.hpp"
#include "src/core/voice/WavCodec.hpp"

namespace {

struct NarrationSegment {
    const char* id;
    const char* section;
    const char* caption;
    const char* captionLine2;
    const char* text;
    VoiceExpression expression;
    const char* expressionKey;
};

constexpr NarrationSegment kNarrationSegments[] = {
    {"01_valley", "Arrival", "A QUIET VALLEY", "One touch begins a world",
     "A quiet valley waits.", VoiceExpression::Calm, "calm"},
    {"02_sculpt", "Sculpting", "SCULPTING NEW LAND", "Soft round brush  |  Add",
     "A soft brush raises land.", VoiceExpression::Curious, "curious"},
    {"03_weather", "Weathering", "WEATHERING ROCK", "Noise and falloff",
     "Shape and noise weather stone.", VoiceExpression::Curious, "curious"},
    {"04_carve", "Carving", "CARVING A CHANNEL", "Capsule brush  |  Remove",
     "A capsule carves a channel.", VoiceExpression::Curious, "curious"},
    {"05_paint", "Painting", "PAINTING THE BANKS", "Sand, moss and fresh stone",
     "Paint adds sand and moss.", VoiceExpression::Happy, "happy"},
    {"06_arch", "Composite", "COMPOSITE ARCH", "Several forms, one brush",
     "Linked forms build a stone arch.", VoiceExpression::Excited, "excited"},
    {"07_reveal", "Reveal", "THE FINISHED WORLD", "Real strokes, ready to replay",
     "Every change is a real stroke.", VoiceExpression::Calm, "calm"},
};

std::string hex64(std::uint64_t value) {
    std::ostringstream out;
    out << std::hex << std::setw(16) << std::setfill('0') << value;
    return out.str();
}

geojson::Value stringValue(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}

geojson::Value numberValue(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}

geojson::Value boolValue(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}

CharacterVoiceProfile narrationVoice() {
    CharacterVoiceProfile voice;
    voice.id = "voice.brush_showcase_narrator";
    voice.name = "Brush Showcase Narrator";
    voice.voiceIdentity = "clear-warm-narrator";
    voice.language = "en";
    voice.accent = "neutral";
    voice.basePitchHz = 136.0f;
    voice.pitchRangeSemitones = 8.5f;
    voice.pitchVariation = 0.55f;
    voice.speakingRate = 0.98f;
    voice.resonance = 0.55f;
    voice.breathiness = 0.12f;
    voice.roughness = 0.05f;
    voice.intensity = 0.86f;
    voice.expressiveness = 0.70f;
    voice.pauseDuration = 0.32f;
    voice.provider = "builtin";
    voice.sanitize();
    return voice;
}

double pcmEnergy(const std::vector<float>& pcm) {
    double sum = 0.0;
    for (float s : pcm) sum += static_cast<double>(s) * s;
    return pcm.empty() ? 0.0 : sum / static_cast<double>(pcm.size());
}

float pcmPeak(const std::vector<float>& pcm) {
    float peak = 0.0f;
    for (float s : pcm) peak = std::max(peak, std::fabs(s));
    return peak;
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path outputDir =
        "assets/animations/brush_showcase/voice";
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--output-dir" && i + 1 < argc) {
            outputDir = argv[++i];
        } else {
            std::cerr << "usage: brush_showcase_voice_generator "
                         "[--output-dir DIR]\n";
            return 2;
        }
    }
    std::error_code ec;
    std::filesystem::create_directories(outputDir, ec);
    if (ec) {
        std::cerr << "cannot create output directory '" << outputDir.string()
                  << "': " << ec.message() << "\n";
        return 1;
    }

    const CharacterVoiceProfile voice = narrationVoice();
    if (!voice.valid()) {
        std::cerr << "internal error: invalid narration voice profile\n";
        return 1;
    }
    const std::filesystem::path voicePath = outputDir / "narrator.vkvoice";
    std::string error;
    if (!voice.saveToFile(voicePath.string(), &error)) {
        std::cerr << "cannot save voice profile: " << error << "\n";
        return 1;
    }

    SpeechSynthesisService service;
    if (service.provider("builtin") == nullptr) {
        std::cerr << "builtin anatomical speech provider is not registered\n";
        return 1;
    }

    geojson::Value manifest;
    manifest.type = geojson::Value::Type::Object;
    documentJsonSetMember(manifest, "format",
                          stringValue("vulkan-brush-showcase-voice"));
    documentJsonSetMember(manifest, "version", numberValue(1));
    documentJsonSetMember(manifest, "generator",
                          stringValue("tests/brush_showcase_voice_generator.cpp"));
    documentJsonSetMember(manifest, "provider", stringValue("builtin"));
    documentJsonSetMember(manifest, "providerDescription",
                          stringValue("BuiltinFormantSpeechProvider (anatomical Klatt-style source-filter formant simulator)"));
    documentJsonSetMember(manifest, "voiceProfileId", stringValue(voice.id));
    documentJsonSetMember(manifest, "voiceProfilePath",
                          stringValue(voicePath.string()));
    documentJsonSetMember(manifest, "voice", voice.toJson());
    geojson::Value segments;
    segments.type = geojson::Value::Type::Array;

    double totalDuration = 0.0;
    std::cout << "Brush Showcase narration generation (provider=builtin, "
              << "voice=" << voice.id << ", pitch=" << voice.basePitchHz
              << " Hz, rate=" << voice.speakingRate << ")\n";
    for (const NarrationSegment& segment : kNarrationSegments) {
        SpeechSynthesisRequest request;
        request.text = segment.text;
        request.voice = voice;
        request.expression = segment.expression;
        request.rateScale = 1.0f;
        request.pitchScale = 1.0f;
        request.volume = 1.0f;
        request.provider = "builtin";
        request.useCache = false;
        request.cacheTag = "brush-showcase-v1";
        SpeechSynthesisResult result;
        std::string synthError;
        if (!service.synthesizeSync(request, result, &synthError)) {
            std::cerr << "synthesis failed for " << segment.id << ": "
                      << synthError << "\n";
            return 1;
        }
        if (!result.success || result.provider != "builtin" ||
            result.sampleRate != 48000 || result.pcm.empty() ||
            !result.timing.valid() ||
            result.timing.alignmentSource != SpeechAlignmentSource::PhonemeTiming) {
            std::cerr << "unexpected synthesis result for " << segment.id
                      << " (provider=" << result.provider
                      << ", rate=" << result.sampleRate
                      << ", timing=" << result.timing.valid() << ")\n";
            return 1;
        }
        const double measuredDuration =
            static_cast<double>(result.pcm.size()) /
            static_cast<double>(result.sampleRate);
        const std::filesystem::path wavPath =
            outputDir / (std::string(segment.id) + ".wav");
        const std::filesystem::path timingPath =
            outputDir / (std::string(segment.id) + ".timing.json");
        if (!WavCodec::writeMono16(wavPath.string(), result.pcm,
                                   result.sampleRate, &synthError)) {
            std::cerr << "WAV write failed for " << segment.id << ": "
                      << synthError << "\n";
            return 1;
        }
        {
            std::ofstream timingOut(timingPath, std::ios::binary | std::ios::trunc);
            if (!timingOut) {
                std::cerr << "cannot write timing JSON '" << timingPath.string()
                          << "'\n";
                return 1;
            }
            timingOut << documentJsonString(
                             speechTimingToJson(result.timing))
                      << "\n";
        }
        geojson::Value entry;
        entry.type = geojson::Value::Type::Object;
        documentJsonSetMember(entry, "id", stringValue(segment.id));
        documentJsonSetMember(entry, "section", stringValue(segment.section));
        documentJsonSetMember(entry, "caption", stringValue(segment.caption));
        documentJsonSetMember(entry, "captionLine2",
                              stringValue(segment.captionLine2));
        documentJsonSetMember(entry, "text", stringValue(segment.text));
        documentJsonSetMember(entry, "expression",
                              stringValue(segment.expressionKey));
        documentJsonSetMember(entry, "wav", stringValue(wavPath.string()));
        documentJsonSetMember(entry, "timing", stringValue(timingPath.string()));
        documentJsonSetMember(entry, "durationSeconds",
                              numberValue(measuredDuration));
        documentJsonSetMember(entry, "sampleRate",
                              numberValue(result.sampleRate));
        documentJsonSetMember(entry, "pcmSamples",
                              numberValue(static_cast<double>(result.pcm.size())));
        documentJsonSetMember(entry, "provider", stringValue(result.provider));
        documentJsonSetMember(entry, "audioHash", stringValue(hex64(result.audioHash)));
        documentJsonSetMember(entry, "cacheKey", stringValue(result.cacheKey));
        documentJsonSetMember(entry, "cached", boolValue(result.cached));
        documentJsonSetMember(entry, "synthesisMs",
                              numberValue(result.synthesisMs));
        documentJsonSetMember(entry, "energy", numberValue(pcmEnergy(result.pcm)));
        documentJsonSetMember(entry, "peak",
                              numberValue(pcmPeak(result.pcm)));
        documentJsonSetMember(entry, "phonemeCount",
                              numberValue(static_cast<double>(result.timing.phonemes.size())));
        documentJsonSetMember(entry, "wordCount",
                              numberValue(static_cast<double>(result.timing.words.size())));
        segments.array.push_back(std::move(entry));
        totalDuration += measuredDuration;
        std::cout << "  " << std::setw(15) << std::left << segment.id
                  << std::fixed << std::setprecision(3)
                  << measuredDuration << " s  peak=" << pcmPeak(result.pcm)
                  << "  phonemes=" << result.timing.phonemes.size()
                  << "  words=" << result.timing.words.size() << "\n";
    }
    documentJsonSetMember(manifest, "segmentCount",
                          numberValue(static_cast<double>(segments.array.size())));
    documentJsonSetMember(manifest, "totalSpeechSeconds",
                          numberValue(totalDuration));
    documentJsonSetMember(manifest, "segments", std::move(segments));
    const std::filesystem::path manifestPath =
        outputDir / "narration_manifest.json";
    {
        std::ofstream out(manifestPath, std::ios::binary | std::ios::trunc);
        if (!out) {
            std::cerr << "cannot write narration manifest\n";
            return 1;
        }
        out << documentJsonString(manifest) << "\n";
    }
    std::cout << "Wrote " << manifestPath.string() << " ("
              << kNarrationSegments[0].id << " ... "
              << kNarrationSegments[std::size(kNarrationSegments) - 1].id
              << ", total speech " << std::fixed << std::setprecision(3)
              << totalDuration << " s)\n";
    return 0;
}
