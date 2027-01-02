#include "src/world/civilizations/AgriculturalLandscapeProgram.hpp"

#include "src/world/civilizations/AgricultureGenerator.hpp"

namespace {
void initializeResult(BuildingGenerationResult& result,
                      const BuildingRequest& request) {
    result.requestedTypologyId = request.typologyId;
    result.requestedStyleId = request.styleId;
    result.requestedRegionId = request.regionId;
    result.requestedPeriodId = request.periodId;
    result.requestedYear = request.year;
    result.seed = request.seed;
    result.programId = "agricultural-landscape";
    result.generatorId = "AgricultureGenerator";
    result.capabilityState = BuildingCapabilityState::Partial;
}
}  // namespace

BuildingProgramDescriptor AgriculturalLandscapeProgram::descriptor() {
    BuildingProgramDescriptor d;
    d.programId = "agricultural-landscape";
    d.generatorId = "AgricultureGenerator";
    d.displayName = "Agricultural landscape program";
    d.description =
        "Complete farm/estate landscape generator wrapper emitting the "
        "existing ArchitecturalPlan/.vkmodel; individual farm buildings are "
        "generated inside this programme, not as standalone buildings.";
    return d;
}

BuildingProgram AgriculturalLandscapeProgram::program() {
    return BuildingProgram(descriptor(), &AgriculturalLandscapeProgram::generate);
}

BuildingGenerationResult AgriculturalLandscapeProgram::generate(
    const HistoricalDatabase& db, const BuildingRequest& request) {
    BuildingGenerationResult result;
    initializeResult(result, request);
    if (request.typologyId.empty() || request.styleId.empty() ||
        request.regionId.empty()) {
        result.status = BuildingGenerationStatus::InvalidRequest;
        result.addDiagnostic("invalid-request",
                             "Agricultural program requires typologyId, styleId and regionId",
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
    const AgriculturalLandscapeConfig cfg = request.toAgriculturalConfig();
    std::string error;
    AgriculturalLandscapeDesign design =
        AgricultureGenerator::generate(db, cfg, &error);
    result.plan = std::move(design.plan);
    result.validation = design.validation;
    result.resolvedTypologyId = result.plan.typologyId;
    result.resolvedStyleId = design.profile.systemId;
    result.resolvedRegionId = design.resolvedRegionId;
    result.resolvedPeriodId = design.resolvedPeriodId;
    result.resolvedYear = design.resolvedYear;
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
                             error.empty() ? "Agricultural generator emitted no primitives"
                                           : error,
                             request.typologyId, true);
        return result;
    }
    if (!result.validation.valid()) {
        result.status = BuildingGenerationStatus::GeneratorValidationFailure;
        result.addDiagnostic("generator-validation",
                             error.empty() ? "Agricultural landscape failed validation"
                                           : error,
                             request.typologyId, true);
        return result;
    }
    result.status = result.warnings.empty()
                        ? BuildingGenerationStatus::Success
                        : BuildingGenerationStatus::SuccessWithWarnings;
    return result;
}
