#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "src/world/linear/LinearFeatureControlPoint.hpp"
#include "src/world/linear/LinearFeatureStyle.hpp"
#include "src/world/linear/LinearFeatureType.hpp"

// One authored or procedurally generated linear landscape feature. Geometry,
// profile and terrain adaptation are derived from the control points and style;
// the feature itself carries no cached renderer state.
struct LinearFeature {
    std::uint64_t id = 0;
    std::string name;
    LinearFeatureType type = LinearFeatureType::SecondaryRoad;
    std::vector<LinearFeatureControlPoint> controlPoints;
    LinearFeatureStyle style = defaultLinearFeatureStyle(LinearFeatureType::SecondaryRoad);
    // Optional stable surface/orientation hints are carried by control points;
    // this flag distinguishes a user-modified feature from a generated request.
    bool generated = false;

    // Clamps/repairs feature fields and removes degenerate control points.
    void sanitize();
};
