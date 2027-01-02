#include "src/world/civilizations/BuildingProgram.hpp"

#include "src/world/civilizations/AgriculturalLandscapeProgram.hpp"
#include "src/world/civilizations/ReligiousBuildingProgram.hpp"
#include "src/world/civilizations/ResidentialBuildingProgram.hpp"

BuildingProgram::BuildingProgram(BuildingProgramDescriptor descriptor,
                                 GenerateFunction generateFunction)
    : descriptor_(std::move(descriptor)), generate_(std::move(generateFunction)) {}

bool BuildingProgram::valid() const {
    return descriptor_.valid() && static_cast<bool>(generate_);
}

BuildingGenerationResult BuildingProgram::generate(
    const HistoricalDatabase& db, const BuildingRequest& request) const {
    if (!generate_) {
        BuildingGenerationResult result;
        result.requestedTypologyId = request.typologyId;
        result.requestedStyleId = request.styleId;
        result.requestedRegionId = request.regionId;
        result.requestedPeriodId = request.periodId;
        result.requestedYear = request.year;
        result.seed = request.seed;
        result.programId = descriptor_.programId;
        result.generatorId = descriptor_.generatorId;
        result.status = BuildingGenerationStatus::InternalError;
        result.addDiagnostic("program-missing-callback",
                             "BuildingProgram '" + descriptor_.programId +
                                 "' has no generate callback",
                             request.typologyId, true);
        return result;
    }
    return generate_(db, request);
}

std::vector<BuildingProgram> BuildingProgram::builtinPrograms() {
    return {ResidentialBuildingProgram::program(),
            ReligiousBuildingProgram::program(),
            AgriculturalLandscapeProgram::program()};
}
