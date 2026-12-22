# `src/core/settings/document/` API

Public header contracts for `.vksettings`. Include the owning header directly.

## `SettingsDocument` (`SettingsDocument.hpp`)

- `static constexpr int kFormatVersion = 1`; `kFormatIdentifier = "vulkan-settings"`; `kDefaultFileName = "default.vksettings"`; `kMinimalProfileFileName = "minimal.vksettings"`; `kMaximumProfileFileName = "maximum.vksettings"`.
- Fields: `formatVersion`, `SettingsDocumentMetadata metadata`, `SettingsDocumentPaths directories`, `SettingsDocumentDefaults defaults`, `std::string graphicsMode` (`minimal|maximum|custom`), `Settings settings`, `bool hasSettings`, `geojson::Value settingsExtra`, `geojson::Value extraFields`, `std::string sourcePath`.
- `SettingsDocument()`; `static SettingsDocument makeDefaults()`; `static SettingsDocument makeGraphicsProfile(GraphicsQuality quality)`; `static SettingsDocument loadActive(std::string* error = nullptr, bool* loadedFromFile = nullptr)`; `static bool loadGraphicsProfile(GraphicsQuality quality, SettingsDocument& out, std::string* error = nullptr)`.
- `void applyTo(Settings& out) const`; `void captureFrom(const Settings& in, std::string mode = "custom")`; `bool save(std::string* error = nullptr) const`.
- `bool validate(std::string* error = nullptr, std::vector<std::string>* warnings = nullptr) const`; `std::string serialize() const`; `bool deserialize(const std::string& json, std::string* error = nullptr)`; `bool saveToFile(const std::string& path, std::string* error = nullptr) const`; `bool loadFromFile(const std::string& path, std::string* error = nullptr)`; `uint64_t contentHash() const`.
- Path helpers: `rawDirectory()`, `configuredDirectory()`, `directory()`, `setDirectory()`, `animationOutputDirectory()`, `searchDirectories()`, `resolveDirectory()`, `defaultDocumentName()`, `defaultDocumentPath()`, `documentPath(SettingsDocumentKind, filename)`, `sceneRelativeWeatherPath()`.

## `SettingsSerializer` (`SettingsSerializer.hpp`)

- `geojson::Value serializeSettings(const Settings&)` — canonical object containing every `Settings` field.
- `bool applySettingsJson(const geojson::Value&, Settings&, std::string* error = nullptr, geojson::Value* extraFields = nullptr)` — partial/per-key typed application with range checks; unknown keys captured.
- `bool validateSettings(const Settings&, std::string* error = nullptr)`.
- `void applyBuiltinGraphicsPreset(Settings&, GraphicsQuality)`.

## `SettingsDocumentKind` (`SettingsDocumentKind.hpp`)

- `enum class SettingsDocumentKind { Weather, Scene, Animation, Model, Count }`; `kSettingsDocumentKindCount`.
- `settingsDocumentKindKey/Extension/DefaultDirectory(kind)`, `settingsDocumentKindFromKey(key, out)`.

## `SettingsDocumentMetadata` (`SettingsDocumentMetadata.hpp`)

Fields `name`, `description`, `engineVersion`, `createdUtc`, `extraFields`; `validate()`, `toJson()`, `fromJson()`.

## `SettingsDocumentPaths` (`SettingsDocumentPaths.hpp`)

Fields `weather`, `scenes`, `animations`, `models`, `animationOutput`, `extraFields`; `directory(kind)` const/mutable; `validate()`, `toJson()`, `fromJson()`.

## `SettingsDocumentDefaults` (`SettingsDocumentDefaults.hpp`)

Fields `weatherProfile`, `scene`, `animation`, `model`, `extraFields`; `document(kind)` const/mutable; `validate()`, `toJson()`, `fromJson()`.

## `SettingsDocumentLibrary` (`SettingsDocumentLibrary.hpp`)

- `bool loadDirectory(directory, error)`, `bool loadDefault(error)`, `void clear()`, `bool empty()`, `documents()`, `filenames()`, `findByName()`, `findByFilename()`.
- `static std::string findDefaultFile()`, `findBuiltinDirectory()`, `makeAbsoluteGuide()`.
