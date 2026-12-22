#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/core/settings/document/SettingsDocumentDefaults.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"
#include "src/core/settings/document/SettingsDocumentMetadata.hpp"
#include "src/core/settings/document/SettingsDocumentPaths.hpp"
#include "src/core/types/GraphicsQuality.hpp"

// Standalone versioned `.vksettings` application document. It centralizes the
// filesystem directories and default document names for `.vkweather`,
// `.vkscene`, `.vkanim` and `.vkmodel` documents, the complete runtime
// `Settings` aggregate and the selected Minimal/Maximum graphics mode.
class SettingsDocument {
public:
    static constexpr int kFormatVersion = 1;
    static constexpr const char* kFormatIdentifier = "vulkan-settings";
    static constexpr const char* kDefaultFileName = "default.vksettings";
    static constexpr const char* kMinimalProfileFileName = "minimal.vksettings";
    static constexpr const char* kMaximumProfileFileName = "maximum.vksettings";

    int formatVersion = kFormatVersion;
    SettingsDocumentMetadata metadata;
    SettingsDocumentPaths directories;
    SettingsDocumentDefaults defaults;
    // "minimal", "maximum" or "custom".
    std::string graphicsMode = "minimal";
    // Complete runtime Settings state serialized in the document.
    Settings settings;
    // True when a `settings` block was authored/loaded (distinguishes a full
    // profile from the path-only legacy document).
    bool hasSettings = false;
    geojson::Value settingsExtra;
    geojson::Value extraFields;
    // Filesystem path this document was loaded from (not serialized).
    std::string sourcePath;

    SettingsDocument();

    // Built-in defaults when no .vksettings file is available (matches the
    // historical assets/weather, assets/scenes and assets/animations layout).
    static SettingsDocument makeDefaults();
    // Built-in complete profile for Minimal or Maximum graphics mode.
    static SettingsDocument makeGraphicsProfile(GraphicsQuality quality);
    // Loads VULKAN_SETTINGS / VULKAN_SETTINGS_FILE or the default .vksettings
    // from the settings library; falls back to makeDefaults() if none exists.
    static SettingsDocument loadActive(std::string* error = nullptr,
                                       bool* loadedFromFile = nullptr);
    // Loads minimal.vksettings / maximum.vksettings from the settings library;
    // returns false when the profile file cannot be loaded or is invalid.
    static bool loadGraphicsProfile(GraphicsQuality quality,
                                    SettingsDocument& out,
                                    std::string* error = nullptr);
    // Applies the document's complete `settings` block.
    void applyTo(Settings& out) const;
    // Captures the full runtime Settings into this document.
    void captureFrom(const Settings& in, std::string mode = "custom");
    // Saves to sourcePath (or default's active path when empty).
    bool save(std::string* error = nullptr) const;

    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    std::string serialize() const;
    bool deserialize(const std::string& json, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    uint64_t contentHash() const;

    const std::string& rawDirectory(SettingsDocumentKind kind) const;
    const std::string& configuredDirectory(SettingsDocumentKind kind) const {
        return rawDirectory(kind);
    }
    std::string directory(SettingsDocumentKind kind) const;
    void setDirectory(SettingsDocumentKind kind, std::string directory);
    std::string animationOutputDirectory() const;

    // Candidate filesystem directories honoring domain environment overrides
    // (VULKAN_WEATHER_LIBRARY / VULKAN_SCENE_LIBRARY /
    // VULKAN_ANIMATION_PROJECTS_DIR), configured directory and staged/source
    // CWD-relative variants.
    std::vector<std::string> searchDirectories(SettingsDocumentKind kind) const;
    std::string resolveDirectory(SettingsDocumentKind kind) const;

    std::string defaultDocumentName(SettingsDocumentKind kind) const;
    std::string defaultDocumentPath(SettingsDocumentKind kind) const;
    std::string documentPath(SettingsDocumentKind kind,
                             const std::string& filename) const;
    std::string sceneRelativeWeatherPath() const;
};
