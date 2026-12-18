#include "src/geometry/sdf/composition/BrushSdfFunctionBundle.hpp"

#include "src/geometry/sdf/effects/PerlinCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/PerlinDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RidgedNoiseCarveDistanceEffect.hpp"
#include "src/geometry/sdf/effects/RidgedNoiseDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/SineDistortDistanceEffect.hpp"
#include "src/geometry/sdf/effects/VoronoiCarveDistanceEffect.hpp"

BrushSdfFunctionBundle::BrushSdfFunctionBundle(const CompositePrimitive& primitive,
                                               const Transformation& model, float minSize,
                                               SvgShapeLoader loader) {
    forEachBrushSdfPrimitive(primitive, model, primitive.previousTranslate, minSize,
                             loader, [&](std::unique_ptr<SignedDistanceFunction> fn) {
                                 base_ = std::move(fn);
                             });
    if (!base_) return;

    function_ = base_.get();
    if (!primitive.useEffect) return;
    switch (primitive.effectType) {
        case 0:
            effect_ = std::make_unique<PerlinDistortDistanceEffect>(
                *base_, primitive.effectAmplitude, primitive.effectFrequency, glm::vec3(0),
                primitive.effectBrightness, primitive.effectContrast, model, minSize);
            break;
        case 1: {
            auto carve = std::make_unique<PerlinCarveDistanceEffect>(
                *base_, primitive.effectAmplitude, primitive.effectFrequency, glm::vec3(0),
                primitive.effectBrightness, primitive.effectContrast, model, minSize);
            carve->threshold = primitive.effectThreshold;
            effect_ = std::move(carve);
            break;
        }
        case 2:
            effect_ = std::make_unique<SineDistortDistanceEffect>(
                *base_, primitive.effectAmplitude, primitive.effectFrequency, glm::vec3(0),
                model, minSize);
            break;
        case 3:
            effect_ = std::make_unique<VoronoiCarveDistanceEffect>(
                *base_, primitive.effectAmplitude, primitive.effectCellSize, glm::vec3(0),
                primitive.effectBrightness, primitive.effectContrast, model, minSize);
            break;
        case 4:
            effect_ = std::make_unique<RidgedNoiseDistortDistanceEffect>(
                *base_, primitive.effectAmplitude, primitive.effectFrequency, glm::vec3(0),
                primitive.effectBrightness, primitive.effectContrast, model, minSize);
            break;
        case 5: {
            auto carve = std::make_unique<RidgedNoiseCarveDistanceEffect>(
                *base_, primitive.effectAmplitude, primitive.effectFrequency, glm::vec3(0),
                primitive.effectBrightness, primitive.effectContrast, model, minSize);
            carve->threshold = primitive.effectThreshold;
            effect_ = std::move(carve);
            break;
        }
        default: break;
    }
    if (effect_) function_ = effect_.get();
}
