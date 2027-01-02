#include "src/world/civilizations/BuildingGenerationStatus.hpp"

const char* buildingGenerationStatusName(BuildingGenerationStatus status) {
    switch (status) {
        case BuildingGenerationStatus::Success: return "success";
        case BuildingGenerationStatus::SuccessWithWarnings: return "success-with-warnings";
        case BuildingGenerationStatus::UnsupportedTypology: return "unsupported-typology";
        case BuildingGenerationStatus::UnsupportedStylePeriod:
            return "unsupported-style-period";
        case BuildingGenerationStatus::InvalidRequest: return "invalid-request";
        case BuildingGenerationStatus::GeneratorValidationFailure:
            return "generator-validation-failure";
        case BuildingGenerationStatus::InternalError: return "internal-error";
    }
    return "internal-error";
}

bool buildingGenerationSucceeded(BuildingGenerationStatus status) {
    return status == BuildingGenerationStatus::Success ||
           status == BuildingGenerationStatus::SuccessWithWarnings;
}
