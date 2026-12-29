#pragma once

#include <string>

#include "src/core/character/CharacterSkeleton.hpp"
#include "src/core/character/BodyProportions.hpp"
#include "src/core/clothing/GarmentBodyMeasurements.hpp"
#include "src/core/clothing/GarmentDefinition.hpp"
#include "src/core/clothing/GarmentDetailLod.hpp"
#include "src/core/clothing/GarmentFitParameters.hpp"
#include "src/geometry/clothing/GarmentGeometryTemplate.hpp"

// Compiles a reusable garment definition into an immutable garment geometry
// template composed of reusable procedural SDF components. Geometry is built
// in character rest-space metres relative to the supplied skeleton/proportions
// and fit parameters; it never owns a skeleton or character instance.
class GarmentGeometryBuilder {
public:
    // Known component parameter names accepted by the builder and by
    // per-instance geometry/detail overrides.
    static bool supportsParameter(const std::string& key);
    static GarmentGeometryTemplate build(
        const GarmentDefinition& definition, const CharacterSkeleton& skeleton,
        const BodyProportions& proportions, const GarmentFitParameters& fit,
        std::string* error = nullptr);
    static GarmentGeometryTemplate build(
        const GarmentDefinition& definition,
        const GarmentBodyMeasurements& measurements,
        const GarmentFitParameters& fit, std::string* error = nullptr);
    static GarmentGeometryTemplate buildAtDetailLod(
        const GarmentDefinition& definition,
        const GarmentBodyMeasurements& measurements,
        const GarmentFitParameters& fit, GarmentDetailLod lod,
        std::string* error = nullptr);
    static GarmentGeometryTemplate buildDefault(
        const GarmentDefinition& definition, const CharacterSkeleton& skeleton,
        const BodyProportions& proportions, std::string* error = nullptr);
    static bool validateDefinition(const GarmentDefinition& definition,
                                   std::string* error = nullptr);
};
