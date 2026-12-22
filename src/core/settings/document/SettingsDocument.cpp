#include "src/core/settings/document/SettingsDocument.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>

#include "src/core/io/JsonWriter.hpp"
#include "src/core/settings/document/SettingsDocumentLibrary.hpp"
#include "src/core/settings/document/SettingsSerializer.hpp"
#include "src/core/io/DocumentJson.hpp"

namespace {
std::string envValue(const char* name) {
    const char* value = std::getenv(name);
    return value ? std::string(value) : std::string();
}

uint64_t fnv(uint64_t h, const void* data, size_t size) {
    const auto* bytes = static_cast<const unsigned char*>(data);
    for (size_t i = 0; i < size; ++i) { h ^= bytes[i]; h *= 1099511628211ull; }
    return h;
}

uint64_t fnvString(uint64_t h, const std::string& text) {
    h = fnv(h, text.data(), text.size());
    const unsigned char sep = 0xffu;
    return fnv(h, &sep, 1u);
}

bool knownTopLevelKey(const std::string& key) {
    static const std::set<std::string> keys = {
        "format", "version", "metadata", "directories", "defaults",
        "graphicsMode", "settings"};
    return keys.count(key) != 0;
}

bool hasExtension(const std::string& value, const char* extension) {
    const std::string ext(extension);
    return value.size() >= ext.size() &&
           value.compare(value.size() - ext.size(), ext.size(), ext) == 0;
}
} // namespace

SettingsDocument::SettingsDocument() {
    extraFields.type = geojson::Value::Type::Object;
    settingsExtra.type = geojson::Value::Type::Object;
}

SettingsDocument SettingsDocument::makeDefaults() {
    SettingsDocument document;
    document.graphicsMode = "minimal";
    document.settings = Settings{};
    document.hasSettings = false;
    return document;
}

SettingsDocument SettingsDocument::makeGraphicsProfile(GraphicsQuality quality) {
    SettingsDocument document = makeDefaults();
    applyBuiltinGraphicsPreset(document.settings, quality);
    document.hasSettings = true;
    document.graphicsMode =
        quality == GraphicsQuality::Maximum ? "maximum" : "minimal";
    document.metadata.name = quality == GraphicsQuality::Maximum
        ? "Maximum Graphics Mode"
        : "Minimal Graphics Mode";
    document.metadata.description = quality == GraphicsQuality::Maximum
        ? "Complete Maximum graphics-mode profile: every secondary ray path, volumetric clouds, displacement/tessellation and bladed grass enabled, with reference march tiers."
        : "Complete Minimal graphics-mode profile: primary octree solid/water march on the flat base surface, secondary ray paths disabled, grass off, cheap march tiers.";
    return document;
}

SettingsDocument SettingsDocument::loadActive(std::string* error,
                                              bool* loadedFromFile) {
    if (loadedFromFile) *loadedFromFile = false;
    const bool explicitFile = !envValue("VULKAN_SETTINGS").empty() ||
                              !envValue("VULKAN_SETTINGS_FILE").empty();
    const std::string file = SettingsDocumentLibrary::findDefaultFile();
    if (!file.empty()) {
        SettingsDocument document;
        std::string loadError;
        if (document.loadFromFile(file, &loadError)) {
            if (loadedFromFile) *loadedFromFile = true;
            return document;
        }
        if (explicitFile) {
            if (error) *error = loadError;
            return makeDefaults();
        }
    }
    if (explicitFile && error)
        *error = "no .vksettings file found in " +
                 SettingsDocumentLibrary::findBuiltinDirectory();
    return makeDefaults();
}

bool SettingsDocument::loadGraphicsProfile(GraphicsQuality quality,
                                           SettingsDocument& out,
                                           std::string* error) {
    const char* mode = quality == GraphicsQuality::Maximum ? "maximum" : "minimal";
    const char* fileName = quality == GraphicsQuality::Maximum
        ? kMaximumProfileFileName : kMinimalProfileFileName;
    const std::string dir = SettingsDocumentLibrary::findBuiltinDirectory();
    std::vector<std::string> candidates;
    if (!dir.empty()) {
        const std::filesystem::path base(dir);
        candidates.push_back((base / fileName).lexically_normal().generic_string());
        candidates.push_back((base / "assets" / "settings" / fileName)
                                 .lexically_normal().generic_string());
        candidates.push_back((base / "bin" / "assets" / "settings" / fileName)
                                 .lexically_normal().generic_string());
    }
    candidates.push_back(
        (std::filesystem::path("assets") / "settings" / fileName).generic_string());
    candidates.push_back(
        (std::filesystem::path("bin") / "assets" / "settings" / fileName).generic_string());
    candidates.push_back(
        (std::filesystem::path("..") / "assets" / "settings" / fileName).generic_string());
    for (const std::string& path : candidates) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec) || ec) continue;
        SettingsDocument loaded;
        std::string loadError;
        if (!loaded.loadFromFile(path, &loadError)) {
            if (error) *error = loadError;
            return false;
        }
        out = std::move(loaded);
        return true;
    }
    if (error) *error = std::string("graphics profile '") + mode +
                        "' not found (" + fileName + ")";
    return false;
}

void SettingsDocument::applyTo(Settings& out) const {
    out = settings;
}

void SettingsDocument::captureFrom(const Settings& in, std::string mode) {
    settings = in;
    hasSettings = true;
    settingsExtra.type = geojson::Value::Type::Object;
    graphicsMode = std::move(mode);
}

bool SettingsDocument::save(std::string* error) const {
    std::string path = sourcePath;
    if (path.empty()) path = SettingsDocumentLibrary::findDefaultFile();
    if (path.empty()) {
        if (error) *error = "no settings document path to save";
        return false;
    }
    return saveToFile(path, error);
}

bool SettingsDocument::validate(std::string* error,
                                std::vector<std::string>* warnings) const {
    (void)warnings;
    if (formatVersion != kFormatVersion) {
        if (error) *error = "settings document version unsupported";
        return false;
    }
    std::string metadataError;
    if (!metadata.validate(&metadataError)) {
        if (error) *error = "metadata: " + metadataError;
        return false;
    }
    std::string pathsError;
    if (!directories.validate(&pathsError)) {
        if (error) *error = pathsError;
        return false;
    }
    std::string defaultsError;
    if (!defaults.validate(&defaultsError)) {
        if (error) *error = defaultsError;
        return false;
    }
    if (graphicsMode != "minimal" && graphicsMode != "maximum" &&
        graphicsMode != "custom") {
        if (error) *error =
            "graphicsMode must be minimal, maximum or custom";
        return false;
    }
    std::string settingsError;
    if (!validateSettings(settings, &settingsError)) {
        if (error) *error = "settings: " + settingsError;
        return false;
    }
    return true;
}

std::string SettingsDocument::serialize() const {
    JsonWriter w;
    w.beginObject();
    w.key("format"); w.string(kFormatIdentifier);
    w.key("version"); w.number(static_cast<double>(kFormatVersion));
    w.key("metadata"); documentJsonWrite(w, metadata.toJson());
    w.key("directories"); documentJsonWrite(w, directories.toJson());
    w.key("defaults"); documentJsonWrite(w, defaults.toJson());
    w.key("graphicsMode"); w.string(graphicsMode);
    geojson::Value settingsJson = serializeSettings(settings);
    if (settingsExtra.isObject()) {
        for (const auto& [key, value] : settingsExtra.object) {
            if (!documentJsonMember(settingsJson, key.c_str()))
                documentJsonSetMember(settingsJson, key, value);
        }
    }
    w.key("settings"); documentJsonWrite(w, settingsJson);
    if (extraFields.isObject()) {
        for (const auto& [key, value] : extraFields.object) {
            if (knownTopLevelKey(key)) continue;
            w.key(key); documentJsonWrite(w, value);
        }
    }
    w.endObject();
    return w.str();
}

bool SettingsDocument::deserialize(const std::string& json,
                                   std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "settings document root must be a JSON object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized settings format: " +
                            (format.empty() ? std::string("<missing>") : format);
        return false;
    }
    int sourceVersion = kFormatVersion;
    if (const geojson::Value* version = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*version) || version->number < 1.0 ||
            std::floor(version->number) != version->number) {
            if (error) *error = "settings version is invalid";
            return false;
        }
        sourceVersion = static_cast<int>(version->number);
    }
    if (sourceVersion > kFormatVersion) {
        if (error) *error = "settings version " + std::to_string(sourceVersion) +
                            " is newer than supported (max " +
                            std::to_string(kFormatVersion) + ")";
        return false;
    }
    SettingsDocument loaded;
    loaded.formatVersion = kFormatVersion;
    if (const geojson::Value* meta = documentJsonMember(root, "metadata")) {
        if (!SettingsDocumentMetadata::fromJson(*meta, loaded.metadata, error))
            return false;
    }
    if (const geojson::Value* pathsNode = documentJsonMember(root, "directories")) {
        if (!SettingsDocumentPaths::fromJson(*pathsNode, loaded.directories, error))
            return false;
    } else if (const geojson::Value* legacyPaths = documentJsonMember(root, "paths")) {
        if (!SettingsDocumentPaths::fromJson(*legacyPaths, loaded.directories, error))
            return false;
    } else {
        if (error) *error = "settings directories are missing";
        return false;
    }
    if (const geojson::Value* defaultsNode = documentJsonMember(root, "defaults")) {
        if (!SettingsDocumentDefaults::fromJson(*defaultsNode, loaded.defaults, error))
            return false;
    }
    if (const geojson::Value* modeNode = documentJsonMember(root, "graphicsMode")) {
        if (modeNode->type != geojson::Value::Type::String) {
            if (error) *error = "settings graphicsMode must be a string";
            return false;
        }
        loaded.graphicsMode = modeNode->string;
    } else if (const geojson::Value* legacyMode = documentJsonMember(root, "mode")) {
        if (legacyMode->type == geojson::Value::Type::String)
            loaded.graphicsMode = legacyMode->string;
    }
    if (const geojson::Value* settingsNode = documentJsonMember(root, "settings")) {
        Settings loadedSettings = Settings{};
        geojson::Value extras;
        std::string settingsError;
        if (!applySettingsJson(*settingsNode, loadedSettings, &settingsError,
                               &extras)) {
            if (error) *error = "settings: " + settingsError;
            return false;
        }
        loaded.settings = loadedSettings;
        loaded.hasSettings = true;
        loaded.settingsExtra = std::move(extras);
    }
    geojson::Value extras;
    extras.type = geojson::Value::Type::Object;
    for (const auto& [key, value] : root.object) {
        if (knownTopLevelKey(key)) continue;
        documentJsonSetMember(extras, key, value);
    }
    loaded.extraFields = std::move(extras);
    std::string validationError;
    if (!loaded.validate(&validationError)) {
        if (error) *error = "settings validation failed: " + validationError;
        return false;
    }
    *this = std::move(loaded);
    return true;
}

bool SettingsDocument::saveToFile(const std::string& path,
                                  std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path())
            std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        const std::string temp = path + ".tmp";
        {
            std::ofstream out(temp, std::ios::binary | std::ios::trunc);
            if (!out) {
                if (error) *error = "cannot open settings file for writing: " + path;
                return false;
            }
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
            out.put('\n');
            out.flush();
            if (!out) {
                out.close();
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed writing settings file: " + path;
                return false;
            }
        }
        std::error_code ec;
        std::filesystem::rename(temp, path, ec);
        if (ec) {
            std::filesystem::remove(path, ec);
            ec.clear();
            std::filesystem::rename(temp, path, ec);
            if (ec) {
                std::error_code cleanup;
                std::filesystem::remove(temp, cleanup);
                if (error) *error = "failed to replace settings file: " + ec.message();
                return false;
            }
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool SettingsDocument::loadFromFile(const std::string& path,
                                    std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open settings file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    SettingsDocument loaded;
    std::string parseError;
    if (!loaded.deserialize(contents.str(), &parseError)) {
        if (error) *error = parseError;
        return false;
    }
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

uint64_t SettingsDocument::contentHash() const {
    uint64_t h = 1469598103934665603ull;
    h = fnvString(h, metadata.name);
    h = fnvString(h, serialize());
    return h;
}

const std::string& SettingsDocument::rawDirectory(
    SettingsDocumentKind kind) const {
    return directories.directory(kind);
}

std::string SettingsDocument::directory(SettingsDocumentKind kind) const {
    return directories.directory(kind);
}

void SettingsDocument::setDirectory(SettingsDocumentKind kind,
                                    std::string directory) {
    directories.directory(kind) = std::move(directory);
}

std::string SettingsDocument::animationOutputDirectory() const {
    return directories.animationOutput;
}

std::vector<std::string> SettingsDocument::searchDirectories(
        SettingsDocumentKind kind) const {
    const char* overrideName = nullptr;
    if (kind == SettingsDocumentKind::Weather) overrideName = "VULKAN_WEATHER_LIBRARY";
    else if (kind == SettingsDocumentKind::Scene) overrideName = "VULKAN_SCENE_LIBRARY";
    else if (kind == SettingsDocumentKind::Animation)
        overrideName = "VULKAN_ANIMATION_PROJECTS_DIR";
    else if (kind == SettingsDocumentKind::Model)
        overrideName = "VULKAN_MODEL_LIBRARY";
    if (overrideName) {
        const std::string overrideDir = envValue(overrideName);
        if (!overrideDir.empty()) return {overrideDir};
    }
    const std::string configured = directory(kind);
    std::filesystem::path raw(configured);
    if (raw.is_absolute()) return {raw.lexically_normal().generic_string()};
    std::vector<std::string> candidates;
    auto add = [&](const std::filesystem::path& p) {
        const std::string s = p.lexically_normal().generic_string();
        if (!s.empty() && std::find(candidates.begin(), candidates.end(), s) ==
                              candidates.end())
            candidates.push_back(s);
    };
    add(raw);
    add(std::filesystem::path("bin") / raw);
    add(std::filesystem::path("..") / raw);
    add(std::filesystem::path("../..") / raw);
    return candidates;
}

std::string SettingsDocument::resolveDirectory(
        SettingsDocumentKind kind) const {
    namespace fs = std::filesystem;
    const std::vector<std::string> candidates = searchDirectories(kind);
    for (const std::string& candidate : candidates) {
        std::error_code ec;
        if (fs::is_directory(candidate, ec) && !ec) return candidate;
    }
    return candidates.empty() ? directory(kind) : candidates.front();
}

std::string SettingsDocument::defaultDocumentName(
        SettingsDocumentKind kind) const {
    const std::string& configured = defaults.document(kind);
    const std::string extension = settingsDocumentKindExtension(kind);
    if (configured.empty()) return std::string("default") + extension;
    if (hasExtension(configured, extension.c_str())) return configured;
    if (configured.find('/') != std::string::npos ||
        configured.find('\\') != std::string::npos)
        return configured;
    return configured + extension;
}

std::string SettingsDocument::defaultDocumentPath(
        SettingsDocumentKind kind) const {
    namespace fs = std::filesystem;
    const std::string name = defaultDocumentName(kind);
    fs::path p(name);
    if (p.is_absolute()) return p.lexically_normal().generic_string();
    if (p.has_parent_path()) return p.lexically_normal().generic_string();
    return (fs::path(directory(kind)) / p).lexically_normal().generic_string();
}

std::string SettingsDocument::documentPath(
        SettingsDocumentKind kind, const std::string& filename) const {
    namespace fs = std::filesystem;
    if (filename.empty()) return {};
    fs::path p(filename);
    if (p.is_absolute()) return p.lexically_normal().generic_string();
    if (p.has_parent_path()) return p.lexically_normal().generic_string();
    const char* extension = settingsDocumentKindExtension(kind);
    if (extension && *extension && p.extension() != extension)
        p += extension;
    return (fs::path(directory(kind)) / p).lexically_normal().generic_string();
}

std::string SettingsDocument::sceneRelativeWeatherPath() const {
    namespace fs = std::filesystem;
    const fs::path weatherPath(defaultDocumentPath(SettingsDocumentKind::Weather));
    const fs::path sceneDir(directory(SettingsDocumentKind::Scene));
    std::error_code ec;
    const fs::path relative = weatherPath.lexically_relative(sceneDir);
    const std::string relativeText = relative.generic_string();
    if (!ec && !relative.empty() &&
        (relativeText.rfind("..", 0) == 0 ||
         relativeText.find('/') == std::string::npos)) {
        return relativeText;
    }
    return (fs::path("..") / fs::path(settingsDocumentKindKey(SettingsDocumentKind::Weather)) /
            fs::path(defaultDocumentName(SettingsDocumentKind::Weather)))
        .lexically_normal().generic_string();
}
