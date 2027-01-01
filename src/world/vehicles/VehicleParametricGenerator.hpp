#pragma once

#include <string>
#include <vector>

#include "src/world/vehicles/VehicleDocument.hpp"
#include "src/world/vehicles/VehicleParametricRecipe.hpp"

// Deterministic parametric geometry regenerator. Rebuilds an actual vehicle
// component assembly from a pristine template document and a validated recipe:
// axles, wheel corners, suspension/steering, body panels, glazing, doors,
// bumpers, interior/engine bay and sockets are recalculated with
// dependency-zone maps (never a uniform whole-car scale). Materials and
// installed-part components present in `referenceTemplate` are preserved.
class VehicleParametricGenerator {
public:
    struct Result {
        bool ok = false;
        std::string error;
        std::vector<std::string> warnings;
    };

    // Regenerates `out` from `referenceTemplate` + `recipe`. The template is
    // not modified. `out` keeps metadata/id/name/materials from the template;
    // configuration.parametric and configuration.dimensions are rewritten.
    static Result regenerate(const VehicleDocument& referenceTemplate,
                             const VehicleParametricRecipe& recipe,
                             VehicleDocument& out);

    // Deterministic structural fingerprint used by tests and caches.
    static uint64_t assemblyFingerprint(const VehicleDocument& document);
};
