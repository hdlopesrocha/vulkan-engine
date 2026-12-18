#pragma once

#include <memory>
#include <string>
#include <utility>

#include <glm/glm.hpp>

#include "src/geometry/sdf/core/SignedDistanceFunction.hpp"
#include "src/geometry/sdf/operations/SweepSignedDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/ConeDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/CylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCapsuleDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TaperedCylinderDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/OctahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PyramidDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/PrismDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SvgPolygonDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TetrahedronDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/TorusDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"
#include "src/core/math/geometry/Transformation.hpp"

#include "src/geometry/sdf/composition/CompositePrimitive.hpp"

// Loader injected by the owner (MyApp caches parsed SVG files by path). Passing
// it explicitly keeps the composition layer independent of application state.
using SvgShapeLoader = std::shared_ptr<const SvgShape> (*)(const std::string&, std::string*);

namespace brush_factory_detail {

template <typename T, typename Fn, typename... Args>
void applyPrimitive(const CompositePrimitive& primitive, const Transformation& model,
                    const glm::vec3& sweepStart, float minSize,
                    Fn&& callback, const Args&... args) {
    auto current = std::make_unique<T>(args..., model, minSize);
    if (primitive.sweepMode) {
        const Transformation previous(primitive.scale, sweepStart, primitive.rot);
        T start(args..., previous, minSize);
        auto sweep = std::make_unique<SweepSignedDistanceFunction<T>>(start, *current, model, minSize);
        callback(std::move(sweep));
    } else {
        callback(std::move(current));
    }
}

} // namespace brush_factory_detail

// Constructs the existing signed-distance class for one primitive brush and
// passes ownership to callback. No SDF math is duplicated here: only the type
// dispatch and the sweep wrapper.
template <typename Fn>
void forEachBrushSdfPrimitive(const CompositePrimitive& primitive,
                              const Transformation& model,
                              const glm::vec3& sweepStart, float minSize,
                              SvgShapeLoader loader, Fn&& callback) {
    switch (primitive.sdfType) {
        case 0: brush_factory_detail::applyPrimitive<SphereDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 1: brush_factory_detail::applyPrimitive<BoxDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 2: brush_factory_detail::applyPrimitive<CapsuleDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback,
                    primitive.capsuleA, primitive.capsuleB, primitive.capsuleRadius); break;
        case 3: brush_factory_detail::applyPrimitive<OctahedronDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 4: brush_factory_detail::applyPrimitive<PyramidDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 5: brush_factory_detail::applyPrimitive<TorusDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback, primitive.torusRadii); break;
        case 6: brush_factory_detail::applyPrimitive<ConeDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 7: brush_factory_detail::applyPrimitive<CylinderDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 8: brush_factory_detail::applyPrimitive<TaperedCylinderDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback,
                    primitive.taperedCylinderRadii.x, primitive.taperedCylinderRadii.y); break;
        case 9: brush_factory_detail::applyPrimitive<TaperedCapsuleDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback,
                    primitive.capsuleA, primitive.capsuleB,
                    primitive.taperedCapsuleRadii.x, primitive.taperedCapsuleRadii.y); break;
        case 10: {
            if (!loader) break;
            std::string error;
            std::shared_ptr<const SvgShape> shape = loader(primitive.svgPath, &error);
            if (!shape) break;
            brush_factory_detail::applyPrimitive<SvgPolygonDistanceFunction>(
                primitive, model, sweepStart, minSize, callback, shape);
            break;
        }
        case 11: brush_factory_detail::applyPrimitive<TetrahedronDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback); break;
        case 12: brush_factory_detail::applyPrimitive<PrismDistanceFunction>(
                    primitive, model, sweepStart, minSize, callback,
                    primitive.prismSides, primitive.prismRadius,
                    primitive.prismHalfDepth); break;
        default: break;
    }
}
