#pragma once

#include <string>
#include <vector>

#include "src/world/civilizations/BuildingProgram.hpp"
#include "src/world/civilizations/BuildingTypologyCapability.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Data-driven capability registry for every BuildingTypology in a
// HistoricalDatabase. Typology identity/name/category/style links/availability
// are read from the database; this class owns only the explicit capability
// classification and registered programme adapters. Lookups are deterministic
// binary searches over sorted vectors (no global mutable state).
class BuildingTypologyRegistry {
public:
    BuildingTypologyRegistry() = default;

    static BuildingTypologyRegistry fromDatabase(const HistoricalDatabase& db);
    static BuildingTypologyRegistry fromDatabase(
        const HistoricalDatabase& db, std::vector<BuildingProgram> programs);

    // Registration path for future generators (commerce/industrial/civic/
    // education/health/cultural). Returns false for invalid or duplicate IDs
    // unless replaceExisting is true.
    bool registerProgram(const BuildingProgram& program,
                         bool replaceExisting = false);

    const BuildingProgram* findProgram(const std::string& programId) const;
    const std::vector<BuildingProgram>& programs() const { return programs_; }

    const BuildingTypologyCapability* findTypology(
        const std::string& typologyId) const;
    const std::vector<BuildingTypologyCapability>& capabilities() const {
        return capabilities_;
    }
    size_t size() const { return capabilities_.size(); }
    std::vector<std::string> unclassifiedTypologyIds() const;

    // Checks one record per database typology, no duplicates, no dangling
    // program/generator references and no unclassified database additions.
    bool validate(const HistoricalDatabase& db, std::string* error = nullptr) const;

private:
    std::vector<BuildingTypologyCapability> capabilities_;
    std::vector<BuildingProgram> programs_;
    std::vector<std::string> unclassified_;
    std::string databaseId_;
};
