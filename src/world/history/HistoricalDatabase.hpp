#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/history/AgriculturalPractice.hpp"
#include "src/world/history/AgriculturalSystem.hpp"
#include "src/world/history/BuildingTypology.hpp"
#include "src/world/history/ConstructionTechnique.hpp"
#include "src/world/history/Crop.hpp"
#include "src/world/history/GardenPlant.hpp"
#include "src/world/history/GardenTradition.hpp"
#include "src/world/history/GeographicRegion.hpp"
#include "src/world/history/HistoricalCompatibility.hpp"
#include "src/world/history/HistoricalCulture.hpp"
#include "src/world/history/HistoricalExample.hpp"
#include "src/world/history/HistoricalMaterial.hpp"
#include "src/world/history/HistoricalPeriod.hpp"
#include "src/world/history/HistoricalQueryContext.hpp"
#include "src/world/history/HistoricalSource.hpp"
#include "src/world/history/HistoricalStyle.hpp"

// Vulkan-independent historical knowledge base for European (and future
// non-European) civilizations, architecture, gardens and agriculture.
// Owns validated records and deterministic weighted compatibility queries.
// Contains no rendering or procedural-geometry code.
class HistoricalDatabase {
public:
    static constexpr const char* kFormatIdentifier = "vulkan-history";
    static constexpr int kFormatVersion = 1;

    std::string databaseId = "europe-core-v1";
    int formatVersion = kFormatVersion;

    std::vector<GeographicRegion> regions;
    std::vector<HistoricalPeriod> periods;
    std::vector<HistoricalCulture> cultures;
    std::vector<HistoricalStyle> styles;
    std::vector<HistoricalMaterial> materials;
    std::vector<ConstructionTechnique> techniques;
    std::vector<BuildingTypology> typologies;
    std::vector<GardenTradition> gardenTraditions;
    std::vector<GardenPlant> gardenPlants;
    std::vector<Crop> crops;
    std::vector<AgriculturalPractice> agriculturalPractices;
    std::vector<AgriculturalSystem> agriculturalSystems;
    std::vector<HistoricalExample> examples;
    std::vector<HistoricalSource> sources;

    // Lookup (nullptr when missing).
    const GeographicRegion* findRegion(const std::string& id) const;
    const HistoricalPeriod* findPeriod(const std::string& id) const;
    const HistoricalCulture* findCulture(const std::string& id) const;
    const HistoricalStyle* findStyle(const std::string& id) const;
    const HistoricalMaterial* findMaterial(const std::string& id) const;
    const ConstructionTechnique* findTechnique(const std::string& id) const;
    const BuildingTypology* findTypology(const std::string& id) const;
    const GardenTradition* findGardenTradition(const std::string& id) const;
    const GardenPlant* findGardenPlant(const std::string& id) const;
    const Crop* findCrop(const std::string& id) const;
    const AgriculturalPractice* findPractice(const std::string& id) const;
    const AgriculturalSystem* findAgriculturalSystem(const std::string& id) const;
    const HistoricalExample* findExample(const std::string& id) const;
    const HistoricalSource* findSource(const std::string& id) const;

    // Region hierarchy (nested cultural/geographic regions).
    std::vector<std::string> regionAncestors(const std::string& id) const;
    bool regionMatches(const std::string& recordRegionId,
                       const std::string& queryRegionId) const;
    bool regionListMatches(const std::vector<std::string>& recordRegions,
                           const std::string& queryRegionId) const;

    // Serialization / persistence (format "vulkan-history" v1).
    bool validate(std::string* error = nullptr,
                  std::vector<std::string>* warnings = nullptr) const;
    bool fromJson(const geojson::Value& value, std::string* error = nullptr);
    geojson::Value toJson() const;
    std::string serialize() const;
    bool loadFromFile(const std::string& path, std::string* error = nullptr);
    bool saveToFile(const std::string& path, std::string* error = nullptr) const;
    static std::string resolveBuiltinPath();
    static bool loadBuiltin(HistoricalDatabase& out,
                            std::string* error = nullptr);
    uint64_t contentHash() const;

    // Weighted compatibility queries. Results include hard-rejected entries
    // (hardRejected=true, reason set) sorted with the best matches first.
    std::vector<HistoricalCompatibility> stylesFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> culturesFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> influencesFor(
        const std::string& cultureId,
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> materialsFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> techniquesFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> typologiesFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> gardenTraditionsFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> gardenPlantsFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> cropsFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> agriculturalSystemsFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> practicesFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> examplesFor(
        const HistoricalQueryContext& context) const;
    std::vector<HistoricalCompatibility> transitionsAt(
        const std::string& regionId, int year) const;

    // Convenience predicates used by generators and tests.
    bool cropAvailableIn(const std::string& cropId,
                         const std::string& regionId, int year) const;
    bool stylePresentIn(const std::string& styleId,
                        const std::string& regionId, int year) const;
    bool materialAvailableIn(const std::string& materialId,
                             const std::string& regionId, int year) const;

private:
    double applicabilityScore(const std::vector<RegionDateApplicability>& entries,
                              const HistoricalQueryContext& context,
                              const std::vector<std::string>& fallbackRegions,
                              const std::vector<std::string>& fallbackPeriods,
                              EvidenceLevel baseEvidence, float confidence,
                              const std::string& id, bool isCropLike,
                              bool& matched, HistoricalCompatibility& out) const;
    int resolveYear(const HistoricalQueryContext& context) const;
    std::string describeContext(const HistoricalQueryContext& context) const;
};
