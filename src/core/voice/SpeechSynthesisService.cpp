#include "src/core/voice/SpeechSynthesisService.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <sstream>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/voice/BuiltinFormantSpeechProvider.hpp"
#include "src/core/voice/ExternalCommandSpeechProvider.hpp"
#include "src/core/voice/MockSpeechSynthesisProvider.hpp"
#include "src/core/voice/WavCodec.hpp"

namespace {

uint64_t fnv1a(const std::string& text) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

std::string hex64(uint64_t value) {
    std::ostringstream ss;
    ss << std::hex << std::setfill('0') << std::setw(16) << value;
    return ss.str();
}

geojson::Value strValue(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value numValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value timingToJson(const SpeechTiming& timing) {
    geojson::Value out;
    out.type = geojson::Value::Type::Object;
    documentJsonSetMember(out, "durationSeconds",
                          numValue(timing.durationSeconds));
    documentJsonSetMember(out, "sampleRate", numValue(timing.sampleRate));
    documentJsonSetMember(out, "language", strValue(timing.language));
    documentJsonSetMember(out, "alignmentSource",
                          strValue(speechAlignmentSourceKey(
                              timing.alignmentSource)));
    documentJsonSetMember(out, "confidence", numValue(timing.confidence));
    geojson::Value phonemes;
    phonemes.type = geojson::Value::Type::Array;
    for (const PhonemeEvent& p : timing.phonemes) {
        geojson::Value e;
        e.type = geojson::Value::Type::Object;
        documentJsonSetMember(e, "phoneme", strValue(phonemeKey(p.phoneme)));
        documentJsonSetMember(e, "startTime", numValue(p.startTime));
        documentJsonSetMember(e, "duration", numValue(p.duration));
        documentJsonSetMember(e, "stress", numValue(p.stress));
        documentJsonSetMember(e, "language", strValue(p.language));
        phonemes.array.push_back(std::move(e));
    }
    documentJsonSetMember(out, "phonemes", std::move(phonemes));
    geojson::Value visemes;
    visemes.type = geojson::Value::Type::Array;
    for (const VisemeEvent& v : timing.visemes) {
        geojson::Value e;
        e.type = geojson::Value::Type::Object;
        documentJsonSetMember(e, "viseme", strValue(visemeKey(v.viseme)));
        documentJsonSetMember(e, "startTime", numValue(v.startTime));
        documentJsonSetMember(e, "duration", numValue(v.duration));
        documentJsonSetMember(e, "weight", numValue(v.weight));
        documentJsonSetMember(e, "coarticulation",
                              numValue(v.coarticulation));
        visemes.array.push_back(std::move(e));
    }
    documentJsonSetMember(out, "visemes", std::move(visemes));
    geojson::Value words;
    words.type = geojson::Value::Type::Array;
    for (const WordTiming& w : timing.words) {
        geojson::Value e;
        e.type = geojson::Value::Type::Object;
        documentJsonSetMember(e, "word", strValue(w.word));
        documentJsonSetMember(e, "startTime", numValue(w.startTime));
        documentJsonSetMember(e, "duration", numValue(w.duration));
        documentJsonSetMember(e, "phonemeStart",
                              numValue(w.phonemeStart));
        documentJsonSetMember(e, "phonemeCount",
                              numValue(w.phonemeCount));
        words.array.push_back(std::move(e));
    }
    documentJsonSetMember(out, "words", std::move(words));
    return out;
}

bool timingFromJson(const geojson::Value& node, SpeechTiming& out) {
    if (!node.isObject()) return false;
    SpeechTiming t;
    documentJsonReadNumber(node, "durationSeconds", t.durationSeconds);
    double sampleRate = 48000.0;
    if (documentJsonReadNumber(node, "sampleRate", sampleRate))
        t.sampleRate = static_cast<int>(sampleRate);
    documentJsonReadString(node, "language", t.language);
    std::string alignment;
    if (documentJsonReadString(node, "alignmentSource", alignment))
        speechAlignmentSourceFromKey(alignment.c_str(), t.alignmentSource);
    double confidence = 0.0;
    if (documentJsonReadNumber(node, "confidence", confidence))
        t.confidence = static_cast<float>(confidence);
    if (const geojson::Value* arr = documentJsonMember(node, "phonemes");
        arr && arr->isArray()) {
        for (const geojson::Value& e : arr->array) {
            if (!e.isObject()) continue;
            PhonemeEvent p;
            std::string key;
            if (documentJsonReadString(e, "phoneme", key))
                phonemeFromKey(key.c_str(), p.phoneme);
            documentJsonReadNumber(e, "startTime", p.startTime);
            documentJsonReadNumber(e, "duration", p.duration);
            double stress = 0.0;
            if (documentJsonReadNumber(e, "stress", stress))
                p.stress = static_cast<int>(stress);
            documentJsonReadString(e, "language", p.language);
            t.phonemes.push_back(std::move(p));
        }
    }
    if (const geojson::Value* arr = documentJsonMember(node, "visemes");
        arr && arr->isArray()) {
        for (const geojson::Value& e : arr->array) {
            if (!e.isObject()) continue;
            VisemeEvent v;
            std::string key;
            if (documentJsonReadString(e, "viseme", key))
                visemeFromKey(key.c_str(), v.viseme);
            documentJsonReadNumber(e, "startTime", v.startTime);
            documentJsonReadNumber(e, "duration", v.duration);
            double weight = 1.0;
            if (documentJsonReadNumber(e, "weight", weight))
                v.weight = static_cast<float>(weight);
            double coart = 0.35;
            if (documentJsonReadNumber(e, "coarticulation", coart))
                v.coarticulation = static_cast<float>(coart);
            t.visemes.push_back(std::move(v));
        }
    }
    if (const geojson::Value* arr = documentJsonMember(node, "words");
        arr && arr->isArray()) {
        for (const geojson::Value& e : arr->array) {
            if (!e.isObject()) continue;
            WordTiming w;
            documentJsonReadString(e, "word", w.word);
            documentJsonReadNumber(e, "startTime", w.startTime);
            documentJsonReadNumber(e, "duration", w.duration);
            double ps = 0.0, pc = 0.0;
            if (documentJsonReadNumber(e, "phonemeStart", ps))
                w.phonemeStart = static_cast<uint32_t>(ps);
            if (documentJsonReadNumber(e, "phonemeCount", pc))
                w.phonemeCount = static_cast<uint32_t>(pc);
            t.words.push_back(std::move(w));
        }
    }
    out = std::move(t);
    return out.valid();
}

}  // namespace

SpeechSynthesisService::SpeechSynthesisService() {
    registerProvider(std::make_shared<BuiltinFormantSpeechProvider>());
    registerProvider(std::make_shared<MockSpeechSynthesisProvider>());
    registerProvider(std::make_shared<ExternalCommandSpeechProvider>());
}

SpeechSynthesisService::~SpeechSynthesisService() {
    cancelAll();
    std::map<uint64_t, std::shared_ptr<Job>> jobs;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobs.swap(jobs_);
    }
    for (auto& [id, job] : jobs) {
        (void)id;
        if (job && job->future.valid()) {
            try { job->future.wait(); } catch (...) {}
        }
    }
}

void SpeechSynthesisService::registerProvider(
    std::shared_ptr<SpeechSynthesisProvider> provider) {
    if (!provider) return;
    std::lock_guard<std::mutex> lock(mutex_);
    providers_[provider->name()] = std::move(provider);
}

void SpeechSynthesisService::setDefaultProvider(const std::string& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (providers_.find(name) != providers_.end()) defaultProvider_ = name;
}

std::string SpeechSynthesisService::defaultProvider() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return defaultProvider_;
}

std::vector<std::string> SpeechSynthesisService::providerNames() const {
    std::lock_guard<std::mutex> lock(mutex_);
    std::vector<std::string> names;
    for (const auto& [name, provider] : providers_) {
        if (provider && provider->available()) names.push_back(name);
    }
    return names;
}

std::shared_ptr<SpeechSynthesisProvider> SpeechSynthesisService::provider(
    const std::string& name) const {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = providers_.find(name);
    return it == providers_.end() ? nullptr : it->second;
}

void SpeechSynthesisService::setCacheDirectory(const std::string& directory) {
    std::lock_guard<std::mutex> lock(mutex_);
    cacheDirectory_ = directory;
}

std::string SpeechSynthesisService::cacheKey(
    const SpeechSynthesisRequest& request) const {
    SpeechSynthesisRequest req = request;
    req.sanitize();
    std::string providerName = req.provider;
    if (providerName.empty()) {
        std::lock_guard<std::mutex> lock(mutex_);
        providerName = defaultProvider_;
    }
    std::ostringstream ss;
    ss << "v2|" << providerName << "|" << req.text << "|"
       << req.voice.contentHash() << "|" << voiceExpressionKey(req.expression)
       << "|" << std::fixed << std::setprecision(4) << req.rateScale << "|"
       << req.pitchScale << "|" << req.volume << "|" << req.cacheTag;
    return hex64(fnv1a(ss.str()));
}

size_t SpeechSynthesisService::cacheEntryCount() const {
    std::string dir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        dir = cacheDirectory_;
    }
    if (dir.empty()) return 0;
    std::error_code ec;
    size_t count = 0;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() &&
            entry.path().extension() == ".wav")
            ++count;
    }
    return count;
}

void SpeechSynthesisService::clearCache() {
    std::string dir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        dir = cacheDirectory_;
    }
    if (dir.empty()) return;
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() &&
            (entry.path().extension() == ".wav" ||
             entry.path().extension() == ".json"))
            std::filesystem::remove(entry.path(), ec);
    }
}

bool SpeechSynthesisService::synthesizeSync(
    const SpeechSynthesisRequest& request, SpeechSynthesisResult& result,
    std::string* error) {
    SpeechSynthesisRequest req = request;
    req.sanitize();
    if (req.text.empty()) {
        if (error) *error = "speech text is empty";
        result = SpeechSynthesisResult{};
        result.error = "speech text is empty";
        return false;
    }
    std::string providerName = req.provider;
    if (providerName.empty()) providerName = defaultProvider();
    std::shared_ptr<SpeechSynthesisProvider> synth = provider(providerName);
    if (!synth || !synth->available()) {
        if (error) *error = "speech synthesis provider unavailable: " +
                            providerName;
        result = SpeechSynthesisResult{};
        result.error = "provider unavailable";
        return false;
    }
    std::string cacheDir;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cacheDir = cacheDirectory_;
    }
    const std::string key = cacheKey(req);
    if (req.useCache && !cacheDir.empty()) {
        std::lock_guard<std::mutex> cacheLock(cacheMutex_);
        const std::filesystem::path wavPath =
            std::filesystem::path(cacheDir) / (key + ".wav");
        const std::filesystem::path metaPath =
            std::filesystem::path(cacheDir) / (key + ".json");
        std::error_code ec;
        if (std::filesystem::exists(wavPath, ec) &&
            std::filesystem::exists(metaPath, ec)) {
            std::ifstream metaIn(metaPath, std::ios::binary);
            std::ostringstream ss;
            ss << metaIn.rdbuf();
            geojson::Value meta;
            std::string parseError;
            if (geojson::parse(ss.str(), meta, parseError) &&
                meta.isObject()) {
                SpeechSynthesisResult cached;
                cached.success = true;
                cached.provider = providerName;
                cached.audioPath = wavPath.string();
                cached.cacheKey = key;
                cached.cached = true;
                bool cacheValid = true;
                std::string providerStored;
                if (documentJsonReadString(meta, "provider", providerStored) &&
                    !providerStored.empty()) {
                    if (providerStored != providerName) cacheValid = false;
                    cached.provider = providerStored;
                }
                double duration = 0.0;
                if (documentJsonReadNumber(meta, "durationSeconds", duration))
                    cached.durationSeconds = duration;
                const geojson::Value* timingNode =
                    documentJsonMember(meta, "timing");
                if (!timingNode || !timingFromJson(*timingNode, cached.timing))
                    cacheValid = false;
                std::string storedHashText;
                uint64_t storedHash = 0u;
                bool hasStoredHash = false;
                if (documentJsonReadString(meta, "audioHash", storedHashText) &&
                    !storedHashText.empty()) {
                    try {
                        storedHash = std::stoull(storedHashText, nullptr, 16);
                        hasStoredHash = storedHash != 0u;
                    } catch (...) {
                        hasStoredHash = false;
                    }
                }
                std::string storedWavHashText;
                uint64_t storedWavHash = 0u;
                bool hasStoredWavHash = false;
                if (documentJsonReadString(meta, "wavHash", storedWavHashText) &&
                    !storedWavHashText.empty()) {
                    try {
                        storedWavHash = std::stoull(storedWavHashText, nullptr, 16);
                        hasStoredWavHash = storedWavHash != 0u;
                    } catch (...) {
                        hasStoredWavHash = false;
                    }
                }
                std::ifstream wavIn(wavPath, std::ios::binary);
                const std::string wavBytes{
                    std::istreambuf_iterator<char>(wavIn),
                    std::istreambuf_iterator<char>()};
                const uint64_t actualWavHash =
                    fnv1a(std::string(wavBytes.data(), wavBytes.size()));
                std::string wavError;
                if (cacheValid && hasStoredHash && hasStoredWavHash &&
                    storedWavHash == actualWavHash &&
                    WavCodec::readMono(wavPath.string(), cached.pcm,
                                       cached.sampleRate, &wavError) &&
                    !cached.pcm.empty()) {
                    cached.audioHash = storedHash;
                } else {
                    cacheValid = false;
                }
                if (cacheValid) {
                    if (cached.durationSeconds <= 0.0)
                        cached.durationSeconds =
                            static_cast<double>(cached.pcm.size()) /
                            std::max(1, cached.sampleRate);
                    if (cached.timing.durationSeconds <= 0.0)
                        cached.timing.durationSeconds = cached.durationSeconds;
                    result = std::move(cached);
                    cacheHits_.fetch_add(1);
                    return true;
                }
            }
        }
    }
    cacheMisses_.fetch_add(1);
    SpeechSynthesisResult fresh;
    std::string synthError;
    if (!synth->synthesize(req, fresh, &synthError)) {
        if (error) *error = synthError.empty() ? "synthesis failed" : synthError;
        result = std::move(fresh);
        result.success = false;
        result.error = synthError;
        return false;
    }
    fresh.cacheKey = key;
    fresh.provider = synth->name();
    if (fresh.durationSeconds <= 0.0 && !fresh.pcm.empty())
        fresh.durationSeconds = static_cast<double>(fresh.pcm.size()) /
                                std::max(1, fresh.sampleRate);
    if (fresh.timing.durationSeconds <= 0.0)
        fresh.timing.durationSeconds = fresh.durationSeconds;
    fresh.audioHash = fnv1a(std::string(
        reinterpret_cast<const char*>(fresh.pcm.data()),
        fresh.pcm.size() * sizeof(float)));
    if (req.useCache && !cacheDir.empty() && !fresh.pcm.empty()) {
        std::lock_guard<std::mutex> cacheLock(cacheMutex_);
        std::error_code ec;
        std::filesystem::create_directories(cacheDir, ec);
        const std::filesystem::path wavPath =
            std::filesystem::path(cacheDir) / (key + ".wav");
        const std::filesystem::path metaPath =
            std::filesystem::path(cacheDir) / (key + ".json");
        std::string wavError;
        if (WavCodec::writeMono16(wavPath.string(), fresh.pcm,
                                  fresh.sampleRate, &wavError)) {
            fresh.audioPath = wavPath.string();
            std::ifstream wavIn(wavPath, std::ios::binary);
            const std::string wavBytes{
                std::istreambuf_iterator<char>(wavIn),
                std::istreambuf_iterator<char>()};
            const uint64_t wavHash =
                fnv1a(std::string(wavBytes.data(), wavBytes.size()));
            geojson::Value meta;
            meta.type = geojson::Value::Type::Object;
            documentJsonSetMember(meta, "provider",
                                  strValue(fresh.provider));
            documentJsonSetMember(meta, "durationSeconds",
                                  numValue(fresh.durationSeconds));
            documentJsonSetMember(meta, "sampleRate",
                                  numValue(fresh.sampleRate));
            documentJsonSetMember(meta, "audioHash",
                                  strValue(hex64(fresh.audioHash)));
            documentJsonSetMember(meta, "wavHash",
                                  strValue(hex64(wavHash)));
            documentJsonSetMember(meta, "timing",
                                  timingToJson(fresh.timing));
            std::ofstream out(metaPath, std::ios::binary | std::ios::trunc);
            if (out) out << documentJsonString(meta) << "\n";
        }
    }
    synthesisCount_.fetch_add(1);
    result = std::move(fresh);
    return result.success;
}

uint64_t SpeechSynthesisService::submit(
    const SpeechSynthesisRequest& request) {
    auto job = std::make_shared<Job>();
    uint64_t id = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        id = nextJobId_++;
        jobs_[id] = job;
    }
    job->future = std::async(std::launch::async, [this, request, job]() {
        SpeechSynthesisResult result;
        std::string error;
        if (job->cancelled.load()) {
            result.success = false;
            result.error = "cancelled";
            job->error = "cancelled";
        } else {
            const bool ok = synthesizeSync(request, result, &error);
            if (!ok && result.error.empty()) result.error = error;
            job->error = error;
        }
        job->done.store(true);
        return result;
    });
    return id;
}

bool SpeechSynthesisService::poll(uint64_t jobId,
                                  SpeechSynthesisResult& result,
                                  std::string& error, bool& finished) {
    std::shared_ptr<Job> job;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = jobs_.find(jobId);
        if (it == jobs_.end()) {
            finished = true;
            error = "unknown synthesis job";
            return false;
        }
        job = it->second;
    }
    if (!job->future.valid()) {
        finished = true;
        error = "invalid synthesis job";
        return false;
    }
    if (job->future.wait_for(std::chrono::seconds(0)) !=
        std::future_status::ready) {
        finished = false;
        return false;
    }
    finished = true;
    result = job->future.get();
    error = job->error;
    if (job->cancelled.load()) {
        result.success = false;
        result.error = "cancelled";
        error = "cancelled";
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobs_.erase(jobId);
    }
    return result.success;
}

bool SpeechSynthesisService::wait(uint64_t jobId,
                                  SpeechSynthesisResult& result,
                                  std::string& error) {
    std::shared_ptr<Job> job;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = jobs_.find(jobId);
        if (it == jobs_.end()) {
            error = "unknown synthesis job";
            return false;
        }
        job = it->second;
    }
    if (!job->future.valid()) {
        error = "invalid synthesis job";
        return false;
    }
    result = job->future.get();
    error = job->error;
    if (job->cancelled.load()) {
        result.success = false;
        result.error = "cancelled";
        error = "cancelled";
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobs_.erase(jobId);
    }
    return result.success;
}

void SpeechSynthesisService::cancel(uint64_t jobId) {
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = jobs_.find(jobId);
    if (it != jobs_.end() && it->second) it->second->cancelled.store(true);
}

void SpeechSynthesisService::cancelAll() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& [id, job] : jobs_) {
        (void)id;
        if (job) job->cancelled.store(true);
    }
}

size_t SpeechSynthesisService::pendingJobCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return jobs_.size();
}
