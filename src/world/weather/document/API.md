# `src/world/weather/document/` API

Public header contracts for `.vkweather` documents. Include the owning header
directly; all headers are Vulkan-free (GLM + core JSON/GeoJSON only).

## `WeatherDocument` (`WeatherDocument.hpp`)

- `static constexpr int kFormatVersion = 1`, `kFormatIdentifier = "vulkan-weather"`.
- Fields: `formatVersion`, `metadata`, `std::array<MonthlyClimateSample,12> monthly`, calendar defaults `defaultYear/defaultMonth/defaultDay/defaultHour`, `std::vector<WeatherSeasonalPhase> seasonalPhases`, `std::map<std::string, weather::State> seasonalPalettes`, `WeatherDistribution weatherDistribution`, `std::vector<WeatherEventDefinition> weatherEvents`, `std::vector<DailyCycleSample> dailyCycle`, `WeatherAstronomyConfig astronomy`, `WeatherAuroraConfig aurora`, `WeatherSimulationProfile simulation`, `geojson::Value extraFields`.
- `bool validate(std::string* error = nullptr, std::vector<std::string>* warnings = nullptr) const` — full schema/range/consistency validation.
- `std::string serialize() const` — canonical pretty JSON.
- `bool deserialize(const std::string& json, std::string* error = nullptr)` — accepts `vulkan-weather` versions 1..kFormatVersion, rejects future versions/malformed/invalid documents, preserves unknown top-level fields.
- `bool saveToFile(path, error) const` / `bool loadFromFile(path, error)` — temp+rename atomic save and validated load.
- `uint64_t contentHash() const` — FNV-1a over id + canonical serialization.
- `const WeatherSeasonalPhase* findPhase(int month, int day) const` / `findPhaseByName(name)` / `const weather::State* findPalette(name)` / `const WeatherDistribution& distributionFor(const WeatherSeasonalPhase&) const`.

## Document component types

- **`WeatherDocumentMetadata`** (`WeatherDocumentMetadata.hpp`): `id`, `name`, `description`, `classificationSystem`, `classificationCodes`, `regions`, optional `latitudeDeg/longitudeDeg/elevationMeters`, `hemisphere`, `annualTemperatureMinC/MaxC`, `annualPrecipitationMinMm/MaxMm`, `humidityCharacteristics`, `characteristics`, `extraFields`; `validate`, `toJson`, `fromJson`.
- **`ClimateHemisphere`** (`ClimateHemisphere.hpp`): `Northern`, `Southern`, `Equatorial`; `kClimateHemisphereNames`, `climateHemisphereName`, `climateHemisphereFromName`.
- **`MonthlyClimateSample`** (`MonthlyClimateSample.hpp`): `month`, `averageTemperatureC`, `minTemperatureC`, `maxTemperatureC`, `precipitationMm`, `rainyDays`, `relativeHumidity`, `cloudCoverage`, `windSpeedMps`, `windDirectionDeg`, `stormProbability`, `snowProbability`, `frostProbability`, `visibilityKm`; `validate`, `toJson`, `fromJson`.
- **`DailyCyclePhase`** (`DailyCyclePhase.hpp`): `Night`, `Dawn`, `EarlyMorning`, `Morning`, `Noon`, `Afternoon`, `Sunset`, `Evening`; names/parser.
- **`DailyCycleSample`** (`DailyCycleSample.hpp`): `phase`, `hour`, `temperatureOffsetC`, `humidityOffset`, `windSpeedScale`, `cloudOffset`, `precipitationScale`; `validate`, `toJson`, `fromJson`.
- **`WeatherDistribution`** (`WeatherDistribution.hpp`): `std::array<float,7> presetProbabilities` indexed by `weather::Preset`, `minDurationMinutes`, `maxDurationMinutes`, `changeProbability`, `transitionSeconds`, `min/maxRainIntensity`, `min/maxSnowIntensity`, `windGustStrength`, `humidityChange`, `temperatureVariationC`; `validate`, `probability(preset)`, `probabilitySum()`, `toJson`, `fromJson`.
- **`WeatherEventType`** (`WeatherEventType.hpp`): `Heatwave`, `ColdWave`, `Drought`, `MonsoonRainfall`, `Thunderstorm`, `Lightning`, `DustStorm`, `Sandstorm`, `Blizzard`, `Hail`, `HeavyFog`, `Frost`, `Sleet`; names/parser.
- **`WeatherEventDefinition`** (`WeatherEventDefinition.hpp`): `type`, `enabled`, `probability`, `min/maxDurationHours`, `temperatureOffsetC`, `humidityOffset`, `windScale`, `precipitationScale`, `cloudOffset`, `dustAmount`, `snowScale`, `lightning`, `description`; `validate`, `toJson`, `fromJson`.
- **`WeatherSeasonPhaseType`** (`WeatherSeasonPhaseType.hpp`): `Wet`, `Dry`, `Monsoon`, `PreMonsoon`, `PostMonsoon`, `Transition`, `Snow`, `Cold`, `Hot`; names/parser.
- **`WeatherSeasonalPhase`** (`WeatherSeasonalPhase.hpp`): `name`, `type`, `startMonth/startDay`, `endMonth/endDay`, `paletteName`, `temperatureOffsetC`, `precipitationMultiplier`, `humidityOffset`, `cloudOffset`, `windScale`, `phaseTransitionDays`, `hasWeatherDistribution`, `weatherDistribution`, `eventProbabilityScale`; `validate`, `containsDate(month,day)`, `toJson`, `fromJson`.
- **`WeatherAstronomyConfig`** (`WeatherAstronomyConfig.hpp`): `latitudeDeg`, `longitudeDeg`, `elevationMeters`, `hemisphere`, `atmosphericRefractionDeg`, `civilTwilightDeg`, `nauticalTwilightDeg`, `astronomicalTwilightDeg`, `artisticOverride`, `artificialDaylightHours`; `effectiveLatitudeDeg()`, `validate`, `toJson`, `fromJson`.
- **`WeatherAuroraConfig`** (`WeatherAuroraConfig.hpp`): `enabled`, `propensity`, `geomagneticLatitudeDeg`, `minimumSunElevationDeg`; nested `Activity { baseLevel, maximumLevel, eventProbability, min/maxDurationMinutes }`, `Visibility { cloudAttenuation, atmosphericAttenuation, minimumDarkness }`, `Appearance { type, intensity, speed, coverage, height, twist, iterations, glow, colorLow, colorHigh }`; `validate`, `toJson`, `fromJson`.
- **`WeatherSimulationProfile`** (`WeatherSimulationProfile.hpp`): `fixedStepSeconds`, `transitionSeconds`, `defaultSeed`, `weatherAuto`, `astronomyAuto`; `validate`, `toJson`, `fromJson`.
- **`WeatherSimulationConfig`** (`WeatherSimulationConfig.hpp`): constants `kDefaultDayDurationMinutes = 24.0f`, `kMinDayDurationMinutes = 1.0f`, `kMaxDayDurationMinutes = 1440.0f`, `kDefaultSimulationSpeed = 1.0f`, `kDefaultSeed = 12345ull`; fields `dayDurationMinutes`, `simulationSpeed`, `seed`, `startYear/startMonth/startDay`, `startHour`; static `isLeapYear`, `daysInMonth`, `daysInYear`; `validDate()`, `clamp()`, `validate(error)`, `simulatedSecondsPerRealSecond()`, `toJson()`, `fromJson()`.
- **`WeatherProfileReference`** (`WeatherProfileReference.hpp`): `path` (default `../weather/mediterranean.vkweather`), `profileId` (`mediterranean`), `enabled`, `autoAdvance`; `static mediterraneanDefault()`, `validate`, `toJson`, `fromJson`.
- **`weatherStateToJson(const weather::State&)` / `weatherStateFromJson(node, out, error)` / `weatherStateValidate(state, error)`** (`WeatherStateJson.hpp`): complete State JSON codec (all sun/sky/night/stars/moon/aurora/cloud/fog/water/wind/foliage/snow/dust fields) and `weatherAuroraTypeSlug`/`weatherAuroraTypeFromString`.

## `WeatherDocumentLibrary` (`WeatherDocumentLibrary.hpp`)

- `bool loadDirectory(directory, error)` — sorted `*.vkweather` load and validation; rejects duplicate metadata IDs.
- `bool loadBuiltins(error)` — resolves `VULKAN_WEATHER_LIBRARY` or staged/source `assets/weather`; requires non-empty library.
- `clear()`, `empty()`, `documents()`, `filenames()`.
- `findById(id)`, `findByFilename(filename)` (exact filename, filename without extension, stem or ID), `findByPath(path)`, `filenameFor(document)`.
- `bool resolveReference(reference, sceneDirectory, WeatherDocument& out, std::string* resolvedPath = nullptr, std::string* error = nullptr) const` — resolves file/ID, validates loaded profile ID equals reference ID.
- `static std::string findBuiltinDirectory()` — honours `VULKAN_WEATHER_LIBRARY`, then `assets/weather`, `bin/assets/weather`, `../assets/weather`, `../../assets/weather`.
- `static std::string resolveReferencePath(reference, sceneDirectory = {})` — returns first existing candidate or empty.
