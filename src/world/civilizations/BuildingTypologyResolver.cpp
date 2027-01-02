#include "src/world/civilizations/BuildingTypologyResolver.hpp"

#include <algorithm>

namespace {

void initializeResult(BuildingGenerationResult& result,
                      const BuildingRequest& request) {
    result.requestedTypologyId = request.typologyId;
    result.requestedStyleId = request.styleId;
    result.requestedRegionId = request.regionId;
    result.requestedPeriodId = request.periodId;
    result.requestedYear = request.year;
    result.seed = request.seed;
}

int resolveContextYear(const HistoricalDatabase& db,
                       const BuildingRequest& request,
                       const HistoricalStyle* style) {
    if (request.year > -1000000) return request.year;
    auto periodYear = [&](const std::string& periodId) {
        const HistoricalPeriod* period = db.findPeriod(periodId);
        if (!period) return -1000000;
        if (period->dateRange.openEnded) return period->dateRange.fromYear;
        return (period->dateRange.fromYear + period->dateRange.toYear) / 2;
    };
    if (!request.periodId.empty()) return periodYear(request.periodId);
    if (style) {
        if (!style->applicability.empty()) {
            const auto& range = style->applicability.front().dateRange;
            if (range.openEnded) return std::max(range.fromYear, 1850);
            return (range.fromYear + range.toYear) / 2;
        }
        for (const auto& id : style->periodIds) {
            const int y = periodYear(id);
            if (y > -1000000) return y;
        }
    }
    return -1000000;
}

}  // namespace

BuildingTypologyResolver::BuildingTypologyResolver(
    const HistoricalDatabase& db, const BuildingTypologyRegistry& registry)
    : db_(&db), registry_(&registry) {}

BuildingGenerationResult BuildingTypologyResolver::resolve(
    const HistoricalDatabase& db, const BuildingTypologyRegistry& registry,
    const BuildingRequest& request) {
    BuildingTypologyResolver resolver(db, registry);
    return resolver.resolve(request);
}

BuildingGenerationResult BuildingTypologyResolver::resolve(
    const BuildingRequest& request) const {
    BuildingGenerationResult result;
    initializeResult(result, request);
    const auto fail = [&](BuildingGenerationStatus status, std::string code,
                          std::string message, std::string subject) {
        result.status = status;
        result.addDiagnostic(code, std::move(message), std::move(subject), true);
        return result;
    };

    if (!db_ || !registry_) {
        return fail(BuildingGenerationStatus::InternalError, "missing-context",
                    "Resolver has no database/registry", request.typologyId);
    }
    if (request.typologyId.empty()) {
        return fail(BuildingGenerationStatus::InvalidRequest, "invalid-request",
                    "BuildingRequest.typologyId is empty", "typologyId");
    }
    if (request.styleId.empty()) {
        return fail(BuildingGenerationStatus::InvalidRequest, "invalid-request",
                    "BuildingRequest.styleId is empty", request.typologyId);
    }
    if (request.regionId.empty()) {
        return fail(BuildingGenerationStatus::InvalidRequest, "invalid-request",
                    "BuildingRequest.regionId is empty", request.typologyId);
    }
    if (request.detailLevel < -1 || request.detailLevel > 2) {
        return fail(BuildingGenerationStatus::InvalidRequest, "invalid-request",
                    "BuildingRequest.detailLevel must be -1, 0, 1 or 2",
                    request.typologyId);
    }

    const BuildingTypologyCapability* capability =
        registry_->findTypology(request.typologyId);
    if (!capability) {
        return fail(BuildingGenerationStatus::UnsupportedTypology,
                    "unknown-typology",
                    "Typology '" + request.typologyId +
                        "' has no capability record in the registry",
                    request.typologyId);
    }
    result.capabilityState = capability->state;
    result.programId = capability->programId;
    result.generatorId = capability->generatorId;
    if (!capability->dispatchable ||
        capability->state == BuildingCapabilityState::Unsupported) {
        result.warnings = capability->limitations;
        return fail(
            BuildingGenerationStatus::UnsupportedTypology,
            capability->state == BuildingCapabilityState::Unsupported
                ? "unsupported-typology"
                : "partial-not-standalone",
            capability->diagnostic.empty()
                ? ("Typology '" + request.typologyId +
                   "' is not dispatchable as a building programme")
                : capability->diagnostic,
            request.typologyId);
    }

    const HistoricalStyle* style = db_->findStyle(request.styleId);
    if (!style) {
        result.capabilityState = capability->state;
        return fail(BuildingGenerationStatus::InvalidRequest, "unknown-style",
                    "Style '" + request.styleId +
                        "' is not present in the historical database",
                    request.styleId);
    }
    if (!db_->findRegion(request.regionId)) {
        return fail(BuildingGenerationStatus::InvalidRequest, "unknown-region",
                    "Region '" + request.regionId +
                        "' is not present in the historical database",
                    request.regionId);
    }
    if (!request.periodId.empty() && !db_->findPeriod(request.periodId)) {
        return fail(BuildingGenerationStatus::InvalidRequest, "unknown-period",
                    "Period '" + request.periodId +
                        "' is not present in the historical database",
                    request.periodId);
    }
    for (const auto& cultureId : request.cultureIds) {
        if (!db_->findCulture(cultureId)) {
            return fail(BuildingGenerationStatus::InvalidRequest, "unknown-culture",
                        "Culture '" + cultureId +
                            "' is not present in the historical database",
                        request.typologyId);
        }
    }

    const HistoricalPeriod* period =
        request.periodId.empty() ? nullptr : db_->findPeriod(request.periodId);
    if (period && request.year > -1000000 &&
        !period->dateRange.contains(request.year)) {
        return fail(
            BuildingGenerationStatus::UnsupportedStylePeriod,
            "year-outside-period",
            "Year " + std::to_string(request.year) + " is outside period '" +
                request.periodId + "'",
            request.typologyId);
    }

    const int contextYear = resolveContextYear(*db_, request, style);
    HistoricalQueryContext ctx;
    ctx.regionId = request.regionId;
    ctx.periodId = request.periodId;
    ctx.year = contextYear;
    ctx.cultureIds = request.cultureIds;
    ctx.styleId = request.styleId;
    ctx.typologyId = request.typologyId;
    bool styleAccepted = false;
    std::string styleRejection;
    for (const auto& compat : db_->stylesFor(ctx)) {
        if (compat.id != request.styleId) continue;
        styleAccepted = !compat.hardRejected;
        styleRejection = compat.reason;
        break;
    }
    if (!styleAccepted) {
        return fail(BuildingGenerationStatus::UnsupportedStylePeriod,
                    "style-period-incompatible",
                    "Style '" + request.styleId + "' is not compatible with " +
                        request.regionId + "/" + request.periodId + " (" +
                        styleRejection + ")",
                    request.typologyId);
    }
    if (!capability->compatibleStyleIds.empty() &&
        std::find(capability->compatibleStyleIds.begin(),
                  capability->compatibleStyleIds.end(),
                  request.styleId) == capability->compatibleStyleIds.end()) {
        result.addWarning(
            "Style '" + request.styleId +
            "' is not listed in the typology's documented compatible styles; "
            "generation proceeds with an explicit compatibility warning.");
        result.addDiagnostic("style-not-documented-for-typology",
                             "Style not listed in BuildingTypology.compatibleStyleIds",
                             request.typologyId, false);
    }

    const BuildingProgram* program = registry_->findProgram(capability->programId);
    if (!program) {
        return fail(BuildingGenerationStatus::InternalError, "dangling-program",
                    "Capability record references missing programme '" +
                        capability->programId + "'",
                    request.typologyId);
    }

    BuildingGenerationResult generated = program->generate(*db_, request);
    result = std::move(generated);
    // Preserve the shared request/identity fields regardless of adapter code.
    result.requestedTypologyId = request.typologyId;
    result.requestedStyleId = request.styleId;
    result.requestedRegionId = request.regionId;
    result.requestedPeriodId = request.periodId;
    result.requestedYear = request.year;
    result.seed = request.seed;
    result.programId = capability->programId;
    result.generatorId = capability->generatorId;
    result.capabilityState = capability->state;

    if (result.status == BuildingGenerationStatus::GeneratorValidationFailure ||
        result.status == BuildingGenerationStatus::InternalError ||
        result.status == BuildingGenerationStatus::UnsupportedTypology ||
        result.status == BuildingGenerationStatus::UnsupportedStylePeriod ||
        result.status == BuildingGenerationStatus::InvalidRequest) {
        return result;
    }
    if (!result.plan.primitives.empty() && !result.validation.valid()) {
        result.status = BuildingGenerationStatus::GeneratorValidationFailure;
        result.addDiagnostic("generator-validation",
                             "Generated plan failed validation with " +
                                 std::to_string(result.validation.errorCount()) +
                                 " error(s)",
                             request.typologyId, true);
        return result;
    }
    if (result.plan.primitives.empty()) {
        result.status = BuildingGenerationStatus::InternalError;
        result.addDiagnostic("empty-plan",
                             "Programme returned an empty ArchitecturalPlan",
                             request.typologyId, true);
        return result;
    }
    if (capability->state == BuildingCapabilityState::Partial) {
        for (const auto& limitation : capability->limitations) {
            result.addWarning(limitation);
            result.addDiagnostic("partial-capability", limitation,
                                 request.typologyId, false);
        }
        if (!capability->standaloneBuilding) {
            result.addWarning(
                "Partial programme emits a complete landscape plan, not a "
                "standalone building plan.");
        }
    }
    result.status = result.warnings.empty()
                        ? BuildingGenerationStatus::Success
                        : BuildingGenerationStatus::SuccessWithWarnings;
    return result;
}
