#include "src/app/controllers/CivilizationLabController.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/civilizations/AgricultureGenerator.hpp"
#include "src/world/civilizations/GardenGenerator.hpp"
#include "src/world/civilizations/ReligiousBuildingGenerator.hpp"
#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"

namespace {

const char* labKeyFor(CivilizationLabController::Kind kind) {
    switch (kind) {
        case CivilizationLabController::Kind::Architecture: return "architectureLab";
        case CivilizationLabController::Kind::Religious: return "religiousLab";
        case CivilizationLabController::Kind::Gardens: return "gardenLab";
        case CivilizationLabController::Kind::Agriculture: return "agricultureLab";
        default: return nullptr;
    }
}

void expandBounds(glm::vec3& lo, glm::vec3& hi, const glm::vec3& a,
                  const glm::vec3& b) {
    lo = glm::min(lo, a);
    hi = glm::max(hi, b);
}

void updateLineLayoutBounds(const glm::vec3& lo, const glm::vec3& hi,
                            float spacing, float& cursorX,
                            glm::vec3& sceneMin, glm::vec3& sceneMax,
                            glm::vec3& combinedMin, glm::vec3& combinedMax,
                            bool& hasBounds) {
    const float width = hi.x - lo.x;
    const glm::vec3 offset(cursorX - lo.x, 0.0f, -0.5f * (lo.z + hi.z));
    sceneMin = lo + offset;
    sceneMax = hi + offset;
    if (!hasBounds) {
        combinedMin = sceneMin;
        combinedMax = sceneMax;
        hasBounds = true;
    } else {
        expandBounds(combinedMin, combinedMax, sceneMin, sceneMax);
    }
    cursorX += width + spacing;
}

}  // namespace

CivilizationLabController::CivilizationLabController() = default;

const char* CivilizationLabController::kindName() const {
    switch (kind_) {
        case Kind::Architecture: return "architecture";
        case Kind::Religious: return "religious";
        case Kind::Gardens: return "gardens";
        case Kind::Agriculture: return "agriculture";
        default: return "none";
    }
}

void CivilizationLabController::clear() {
    kind_ = Kind::None;
    architecture_ = ArchitectureLabRecipe{};
    religious_ = ReligiousLabRecipe{};
    gardens_ = GardenLabRecipe{};
    agriculture_ = AgricultureLabRecipe{};
    initialArchitecture_ = ArchitectureLabRecipe{};
    initialReligious_ = ReligiousLabRecipe{};
    initialGardens_ = GardenLabRecipe{};
    initialAgriculture_ = AgricultureLabRecipe{};
    diagnostics_.clear();
    combinedMin_ = combinedMax_ = glm::vec3(0.0f);
    selected_ = 0;
    editRevision_ = 1;
    appliedRevision_ = 1;
}

bool CivilizationLabController::configure(const geojson::Value& sceneConfiguration) {
    clear();
    if (!sceneConfiguration.isObject()) return false;
    if (!databaseLoaded_) {
        std::string dbError;
        databaseLoaded_ = HistoricalDatabase::loadBuiltin(database_, &dbError);
    }
    const geojson::Value* architecture =
        documentJsonMember(sceneConfiguration, "architectureLab");
    const geojson::Value* religious =
        documentJsonMember(sceneConfiguration, "religiousLab");
    const geojson::Value* garden =
        documentJsonMember(sceneConfiguration, "gardenLab");
    const geojson::Value* agriculture =
        documentJsonMember(sceneConfiguration, "agricultureLab");
    const geojson::Value* chosen = nullptr;
    if (architecture && architecture->isObject()) {
        kind_ = Kind::Architecture;
        chosen = architecture;
    } else if (religious && religious->isObject()) {
        kind_ = Kind::Religious;
        chosen = religious;
    } else if (garden && garden->isObject()) {
        kind_ = Kind::Gardens;
        chosen = garden;
    } else if (agriculture && agriculture->isObject()) {
        kind_ = Kind::Agriculture;
        chosen = agriculture;
    }
    if (!chosen) {
        clear();
        return false;
    }
    parseRecipe(*chosen);
    if (entryCount() == 0) {
        clear();
        return false;
    }
    initialArchitecture_ = architecture_;
    initialReligious_ = religious_;
    initialGardens_ = gardens_;
    initialAgriculture_ = agriculture_;
    selected_ = 0;
    editRevision_ = 1;
    appliedRevision_ = 1;
    refreshDiagnostics();
    return true;
}

void CivilizationLabController::parseRecipe(const geojson::Value& config) {
    switch (kind_) {
        case Kind::Architecture: architecture_.fromJson(config); break;
        case Kind::Religious: religious_.fromJson(config); break;
        case Kind::Gardens: gardens_.fromJson(config); break;
        case Kind::Agriculture: agriculture_.fromJson(config); break;
        default: break;
    }
}

size_t CivilizationLabController::entryCount() const {
    switch (kind_) {
        case Kind::Architecture: return architecture_.entries.size();
        case Kind::Religious: return religious_.entries.size();
        case Kind::Gardens: return gardens_.entries.size();
        case Kind::Agriculture: return agriculture_.entries.size();
        default: return 0;
    }
}

bool CivilizationLabController::setSelectedIndex(size_t index) {
    if (index >= entryCount()) return false;
    selected_ = index;
    return true;
}

bool CivilizationLabController::addComparisonEntry() {
    if (!configured() || entryCount() == 0) return false;
    const size_t limit = kind_ == Kind::Architecture ? 16u
                       : kind_ == Kind::Religious ? 12u
                       : 12u;
    if (entryCount() >= limit) return false;
    const size_t source = std::min(selected_, entryCount() - 1);
    switch (kind_) {
        case Kind::Architecture: {
            ResidentialBuildingConfig copy = architecture_.entries[source];
            copy.seed += 1;
            architecture_.entries.push_back(copy);
            break;
        }
        case Kind::Religious: {
            ReligiousBuildingConfig copy = religious_.entries[source];
            copy.seed += 1;
            religious_.entries.push_back(copy);
            break;
        }
        case Kind::Gardens: {
            GardenConfig copy = gardens_.entries[source];
            copy.seed += 1;
            gardens_.entries.push_back(copy);
            break;
        }
        case Kind::Agriculture: {
            AgriculturalLandscapeConfig copy = agriculture_.entries[source];
            copy.seed += 1;
            agriculture_.entries.push_back(copy);
            break;
        }
        default: return false;
    }
    selected_ = entryCount() - 1;
    markChanged();
    refreshDiagnostics();
    return true;
}

bool CivilizationLabController::removeSelectedEntry() {
    if (!configured() || entryCount() <= 1) return false;
    const size_t index = std::min(selected_, entryCount() - 1);
    switch (kind_) {
        case Kind::Architecture: architecture_.entries.erase(architecture_.entries.begin() + static_cast<std::ptrdiff_t>(index)); break;
        case Kind::Religious: religious_.entries.erase(religious_.entries.begin() + static_cast<std::ptrdiff_t>(index)); break;
        case Kind::Gardens: gardens_.entries.erase(gardens_.entries.begin() + static_cast<std::ptrdiff_t>(index)); break;
        case Kind::Agriculture: agriculture_.entries.erase(agriculture_.entries.begin() + static_cast<std::ptrdiff_t>(index)); break;
        default: return false;
    }
    selected_ = std::min(index, entryCount() - 1);
    markChanged();
    refreshDiagnostics();
    return true;
}

bool CivilizationLabController::resetToInitial() {
    if (!configured()) return false;
    switch (kind_) {
        case Kind::Architecture: architecture_ = initialArchitecture_; break;
        case Kind::Religious: religious_ = initialReligious_; break;
        case Kind::Gardens: gardens_ = initialGardens_; break;
        case Kind::Agriculture: agriculture_ = initialAgriculture_; break;
        default: return false;
    }
    selected_ = 0;
    markChanged();
    refreshDiagnostics();
    return true;
}

void CivilizationLabController::markChanged() {
    ++editRevision_;
}

void CivilizationLabController::markApplied() {
    appliedRevision_ = editRevision_;
}

const CivilizationLabController::EntryDiagnostics* CivilizationLabController::diagnostic(
    size_t index) const {
    return index < diagnostics_.size() ? &diagnostics_[index] : nullptr;
}

const CivilizationLabController::EntryDiagnostics*
CivilizationLabController::selectedDiagnostic() const {
    return diagnostic(std::min(selected_, diagnostics_.empty() ? size_t{0} : diagnostics_.size() - 1));
}

bool CivilizationLabController::combinedBounds(glm::vec3& outMin, glm::vec3& outMax) const {
    if (diagnostics_.empty()) return false;
    outMin = combinedMin_;
    outMax = combinedMax_;
    return true;
}

bool CivilizationLabController::selectedBounds(glm::vec3& outMin, glm::vec3& outMax) const {
    const EntryDiagnostics* diag = selectedDiagnostic();
    if (!diag) return false;
    outMin = diag->sceneMin;
    outMax = diag->sceneMax;
    return true;
}

void CivilizationLabController::refreshDiagnostics() {
    diagnostics_.clear();
    combinedMin_ = combinedMax_ = glm::vec3(0.0f);
    if (!configured()) return;
    diagnostics_.reserve(entryCount());
    float cursorX = 0.0f;
    bool hasBounds = false;
    auto pushDiagnostic = [&](const ArchitecturalPlan& plan,
                              const ArchitecturalValidationReport& validation,
                              const std::string& title,
                              const std::string& styleId,
                              const std::string& regionId,
                              const std::string& periodId, int year,
                              float spacing) {
        EntryDiagnostics diag;
        diag.valid = validation.valid() && !plan.primitives.empty();
        diag.errors = validation.errorCount();
        diag.warnings = validation.warningCount();
        diag.primitives = plan.primitiveCount();
        diag.title = title;
        diag.resolvedStyleId = styleId;
        diag.resolvedRegionId = regionId;
        diag.resolvedPeriodId = periodId;
        diag.resolvedYear = year;
        diag.materialIds = plan.materialIds;
        const glm::vec3 lo = plan.boundsMin();
        const glm::vec3 hi = plan.boundsMax();
        updateLineLayoutBounds(lo, hi, spacing, cursorX, diag.sceneMin,
                               diag.sceneMax, combinedMin_, combinedMax_,
                               hasBounds);
        diagnostics_.push_back(std::move(diag));
    };
    auto guardDiagnostic = [&](const ArchitecturalPlan& plan,
                               const ArchitecturalValidationReport& validation,
                               const std::string& title,
                               const std::string& styleId,
                               const std::string& regionId,
                               const std::string& periodId, int year,
                               float spacing) {
        if (!hasBounds) {
            combinedMin_ = combinedMax_ = glm::vec3(0.0f);
        }
        pushDiagnostic(plan, validation, title, styleId, regionId, periodId,
                       year, spacing);
        if (diagnostics_.back().sceneMin == glm::vec3(0.0f) &&
            diagnostics_.back().sceneMax == glm::vec3(0.0f)) {
            // Keep deterministic bounds even for an invalid/empty plan.
        }
    };
    switch (kind_) {
        case Kind::Architecture: {
            for (const auto& cfg : architecture_.entries) {
                ResidentialBuilding b =
                    ResidentialBuildingGenerator::generate(database_, cfg, nullptr);
                guardDiagnostic(b.plan, b.validation, b.plan.title,
                                b.resolvedStyleId, b.resolvedRegionId,
                                b.resolvedPeriodId, b.resolvedYear,
                                architecture_.spacingMeters);
            }
            break;
        }
        case Kind::Religious: {
            for (const auto& cfg : religious_.entries) {
                ReligiousBuilding b =
                    ReligiousBuildingGenerator::generate(database_, cfg, nullptr);
                guardDiagnostic(b.plan, b.validation, b.plan.title,
                                b.resolvedStyleId, b.resolvedRegionId,
                                b.resolvedPeriodId, b.resolvedYear,
                                religious_.spacingMeters);
            }
            break;
        }
        case Kind::Gardens: {
            for (const auto& cfg : gardens_.entries) {
                GardenDesign d = GardenGenerator::generate(database_, cfg, nullptr);
                guardDiagnostic(d.plan, d.validation, d.plan.title,
                                d.resolvedTraditionId, d.resolvedRegionId,
                                d.resolvedPeriodId, d.resolvedYear,
                                gardens_.spacingMeters);
            }
            break;
        }
        case Kind::Agriculture: {
            for (const auto& cfg : agriculture_.entries) {
                AgriculturalLandscapeDesign d =
                    AgricultureGenerator::generate(database_, cfg, nullptr);
                guardDiagnostic(d.plan, d.validation, d.plan.title,
                                d.resolvedSystemId, d.resolvedRegionId,
                                d.resolvedPeriodId, d.resolvedYear,
                                agriculture_.spacingMeters);
            }
            break;
        }
        default: break;
    }
    if (diagnostics_.empty()) {
        combinedMin_ = combinedMax_ = glm::vec3(0.0f);
    }
}

void CivilizationLabController::writeConfiguration(
    geojson::Value& sceneConfiguration) const {
    if (!configured()) return;
    if (!sceneConfiguration.isObject()) {
        sceneConfiguration = geojson::Value{};
        sceneConfiguration.type = geojson::Value::Type::Object;
    }
    geojson::Value value;
    switch (kind_) {
        case Kind::Architecture: value = architecture_.toJson(); break;
        case Kind::Religious: value = religious_.toJson(); break;
        case Kind::Gardens: value = gardens_.toJson(); break;
        case Kind::Agriculture: value = agriculture_.toJson(); break;
        default: return;
    }
    documentJsonSetMember(sceneConfiguration, labKeyFor(kind_), std::move(value));
}
