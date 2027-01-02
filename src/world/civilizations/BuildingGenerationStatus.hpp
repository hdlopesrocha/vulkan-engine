#pragma once

// Explicit outcome of a shared building-program request. Unsupported or
// invalid requests never produce a silent generic-building substitution.
enum class BuildingGenerationStatus {
    Success = 0,
    SuccessWithWarnings,
    UnsupportedTypology,
    UnsupportedStylePeriod,
    InvalidRequest,
    GeneratorValidationFailure,
    InternalError
};

const char* buildingGenerationStatusName(BuildingGenerationStatus status);
bool buildingGenerationSucceeded(BuildingGenerationStatus status);
