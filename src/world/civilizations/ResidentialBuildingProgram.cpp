#include "src/world/civilizations/ResidentialBuildingProgram.hpp"

#include "src/world/civilizations/ResidentialBuildingGenerator.hpp"

namespace {
void initializeResult(BuildingGenerationResult& result,
                      const BuildingRequest& request) {
    result.requestedTypologyId = request.typologyId;
    result.requestedStyleId = request.styleId;
    result.requestedRegionId = request.regionId;
    result.requestedPeriodId = request.periodId;
    result.requestedYear = request.year;
    result.seed = request.seed;
    result.programId = "residential";
    result.generatorId = "ResidentialBuildingGenerator";
    result.capabilityState = BuildingCapabilityState::Supported;
}
}  // namespace

BuildingProgramDescriptor ResidentialBuildingProgram::descriptor() {
    BuildingProgramDescriptor d;
    d.programId = "residential";
    d.generatorId = "ResidentialBuildingGenerator";
    d.displayName = "Residential building program";
    d.description =
        "Deterministic residential building generator wrapper emitting "
        "ArchitecturalPlan/.vkmodel.";
    return d;
}

BuildingProgram ResidentialBuildingProgram::program() {
    return BuildingProgram(descriptor(), &ResidentialBuildingProgram::generate);
}

BuildingGenerationResult ResidentialBuildingProgram::generate(
    const HistoricalDatabase& db, const BuildingRequest& request) {
    BuildingGenerationResult result;
    initializeResult(result, request);
    if (request.typologyId.empty() || request.styleId.empty() ||
        request.regionId.empty()) {
        result.status = BuildingGenerationStatus::InvalidRequest;
        result.addDiagnostic("invalid-request",
                             "Residential program requires typologyId, styleId and regionId",
                             request.typologyId, true);
        return result;
    }
    if (!db.findTypology(request.typologyId)) {
        result.status = BuildingGenerationStatus::UnsupportedTypology;
        result.addDiagnostic("unknown-typology",
                             "Typology '" + request.typologyId +
                                 "' is not present in the historical database",
                             request.typologyId, true);
        return result;
    }
    if (!db.findStyle(request.styleId)) {
        result.status = BuildingGenerationStatus::InvalidRequest;
        result.addDiagnostic("unknown-style",
                             "Style '" + request.styleId +
                                 "' is not present in the historical database",
                             request.styleId, true);
        return result;
    }
    const ResidentialBuildingConfig cfg = request.toResidentialConfig();
    std::string error;
    ResidentialBuilding building =
        ResidentialBuildingGenerator::generate(db, cfg, &error);
    result.plan = std::move(building.plan);
    result.validation = building.validation;
    result.resolvedTypologyId = result.plan.typologyId;
    result.resolvedStyleId = building.resolvedStyleId;
    result.resolvedRegionId = building.resolvedRegionId;
    result.resolvedPeriodId = building.resolvedPeriodId;
    result.resolvedYear = building.resolvedYear;
    for (const auto& warning : result.plan.warnings) result.addWarning(warning);
    for (const auto& issue : result.validation.issues) {
        if (issue.severity == ArchitecturalValidationIssue::Severity::Warning)
            result.addWarning(issue.code + ": " + issue.message);
    }
    if (result.plan.primitives.empty()) {
        result.status = error.empty()
                            ? BuildingGenerationStatus::InternalError
                            : BuildingGenerationStatus::GeneratorValidationFailure;
        result.addDiagnostic("empty-plan",
                             error.empty() ? "Residential generator emitted no primitives"
                                           : error,
                             request.typologyId, true);
        return result;
    }
    if (!result.validation.valid()) {
        result.status = BuildingGenerationStatus::GeneratorValidationFailure;
        result.addDiagnostic("generator-validation",
                             error.empty() ? "Residential plan failed validation"
                                           : error,
                             request.typologyId, true);
        return result;
    }
    result.status = result.warnings.empty()
                        ? BuildingGenerationStatus::Success
                        : BuildingGenerationStatus::SuccessWithWarnings;
    return result;
}
