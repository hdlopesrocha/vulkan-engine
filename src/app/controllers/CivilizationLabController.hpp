#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/civilizations/AgriculturalLandscapeConfig.hpp"
#include "src/world/civilizations/AgricultureLabRecipe.hpp"
#include "src/world/civilizations/ArchitectureLabRecipe.hpp"
#include "src/world/civilizations/GardenLabRecipe.hpp"
#include "src/world/civilizations/ReligiousLabRecipe.hpp"
#include "src/world/history/HistoricalDatabase.hpp"

// Vulkan-free owner of the four European Civilization lab recipes. Parses a
// `.vkscene` sceneConfiguration (architectureLab / religiousLab / gardenLab /
// agricultureLab), exposes editable recipe entries for the lab widgets,
// resolves deterministic CPU diagnostics (validation, primitive counts,
// resolved materials and scene-space bounds) and writes the edited recipe back
// into a copy of the scene configuration for live tab regeneration.
class CivilizationLabController {
public:
    enum class Kind {
        None = 0,
        Architecture,
        Religious,
        Gardens,
        Agriculture,
    };

    struct EntryDiagnostics {
        bool valid = false;
        int errors = 0;
        int warnings = 0;
        int primitives = 0;
        std::string title;
        std::string resolvedStyleId;
        std::string resolvedRegionId;
        std::string resolvedPeriodId;
        int resolvedYear = -1000000;
        std::vector<std::string> materialIds;
        glm::vec3 sceneMin{0.0f};
        glm::vec3 sceneMax{0.0f};
    };

    CivilizationLabController();

    // Parses the active scene configuration and selects the lab kind. Returns
    // false (clearing state) for documents without one of the four recipes.
    bool configure(const geojson::Value& sceneConfiguration);
    void clear();
    bool configured() const { return kind_ != Kind::None; }
    Kind kind() const { return kind_; }
    const char* kindName() const;
    bool hasDatabase() const { return databaseLoaded_; }
    const HistoricalDatabase& database() const { return database_; }

    ArchitectureLabRecipe* architecture() {
        return kind_ == Kind::Architecture ? &architecture_ : nullptr;
    }
    const ArchitectureLabRecipe* architecture() const {
        return kind_ == Kind::Architecture ? &architecture_ : nullptr;
    }
    ReligiousLabRecipe* religious() {
        return kind_ == Kind::Religious ? &religious_ : nullptr;
    }
    const ReligiousLabRecipe* religious() const {
        return kind_ == Kind::Religious ? &religious_ : nullptr;
    }
    GardenLabRecipe* gardens() {
        return kind_ == Kind::Gardens ? &gardens_ : nullptr;
    }
    const GardenLabRecipe* gardens() const {
        return kind_ == Kind::Gardens ? &gardens_ : nullptr;
    }
    AgricultureLabRecipe* agriculture() {
        return kind_ == Kind::Agriculture ? &agriculture_ : nullptr;
    }
    const AgricultureLabRecipe* agriculture() const {
        return kind_ == Kind::Agriculture ? &agriculture_ : nullptr;
    }

    size_t entryCount() const;
    size_t selectedIndex() const { return selected_; }
    bool setSelectedIndex(size_t index);
    // Duplicates the selected entry with seed+1 (side-by-side comparison).
    bool addComparisonEntry();
    // Removes the selected entry while keeping at least one.
    bool removeSelectedEntry();
    // Restores the recipe to the values captured by the last configure().
    bool resetToInitial();

    // Incremented by every recipe edit; markApplied() records that the scene
    // was regenerated from the current recipe.
    uint64_t editRevision() const { return editRevision_; }
    uint64_t appliedRevision() const { return appliedRevision_; }
    bool hasPendingEdits() const { return editRevision_ != appliedRevision_; }
    void markChanged();
    void markApplied();

    void refreshDiagnostics();
    size_t diagnosticCount() const { return diagnostics_.size(); }
    const EntryDiagnostics* diagnostic(size_t index) const;
    const EntryDiagnostics* selectedDiagnostic() const;
    bool combinedBounds(glm::vec3& outMin, glm::vec3& outMax) const;
    bool selectedBounds(glm::vec3& outMin, glm::vec3& outMax) const;

    // Writes the current recipe to sceneConfiguration.<labKey>, preserving all
    // unrelated scene configuration keys.
    void writeConfiguration(geojson::Value& sceneConfiguration) const;

private:
    void parseRecipe(const geojson::Value& config);
    void rebuildDiagnostics();

    Kind kind_ = Kind::None;
    HistoricalDatabase database_;
    bool databaseLoaded_ = false;
    ArchitectureLabRecipe architecture_;
    ReligiousLabRecipe religious_;
    GardenLabRecipe gardens_;
    AgricultureLabRecipe agriculture_;
    ArchitectureLabRecipe initialArchitecture_;
    ReligiousLabRecipe initialReligious_;
    GardenLabRecipe initialGardens_;
    AgricultureLabRecipe initialAgriculture_;
    std::vector<EntryDiagnostics> diagnostics_;
    glm::vec3 combinedMin_{0.0f};
    glm::vec3 combinedMax_{0.0f};
    size_t selected_ = 0;
    uint64_t editRevision_ = 1;
    uint64_t appliedRevision_ = 1;
};
