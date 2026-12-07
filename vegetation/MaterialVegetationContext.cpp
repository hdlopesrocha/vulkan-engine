#include "MaterialVegetationContext.hpp"

VegetationDistribution::Sample MaterialVegetationContext::sampleAt(
    uint32_t brush, const glm::vec3& position, const glm::vec3& normal) const {
    return distribution_.sample(evaluator_.evaluate(brush, position, normal),
                                position, normal);
}
