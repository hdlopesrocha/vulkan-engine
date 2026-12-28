#include "src/world/hydrology/HydrologyField.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/linear/LinearFeatureNetwork.hpp"

HydrologyRoadImpact HydrologyField::analyzeLinearFeatures(
    const LinearFeatureNetwork& network) const {
    HydrologyRoadImpact impact;
    if (!valid_ || !network.valid()) return impact;
    const float sampleStep =
        std::max(4.0f, std::min(cellStepMeters() * 0.5f, 16.0f));
    for (std::size_t featureIndex = 0;
         featureIndex < network.featureCount(); ++featureIndex) {
        const LinearFeature* feature = network.featureAt(featureIndex);
        const LinearFeatureCurve* curve = network.curveAt(featureIndex);
        if (!feature || !curve || !curve->valid()) continue;
        const float length = curve->lengthMeters();
        if (!(length > 1.0e-4f)) continue;
        const int count = std::max(
            2, static_cast<int>(std::ceil(length / sampleStep)) + 1);
        bool previousChannel = false;
        bool previousLake = false;
        glm::vec2 previousPosition(0.0f);
        bool hasPrevious = false;
        for (int i = 0; i < count; ++i) {
            const float s = length * static_cast<float>(i) /
                            static_cast<float>(count - 1);
            LinearFeatureSample sample;
            if (!network.sampleFeature(featureIndex, s, sample)) continue;
            HydrologySample hydrology;
            if (!this->sample(sample.position.x, sample.position.z,
                              hydrology)) {
                continue;
            }
            const glm::vec2 position(sample.position.x, sample.position.z);
            const float stepLength =
                hasPrevious ? glm::distance(previousPosition, position)
                            : 0.0f;
            if (hasPrevious) {
                impact.totalLengthMeters += stepLength;
                if (hydrology.floodSusceptibility >= 0.55f)
                    impact.floodProneLengthMeters += stepLength;
                if (hydrology.wetlandSuitability >= 0.60f)
                    impact.wetlandLengthMeters += stepLength;
                if (hydrology.channelMember)
                    impact.channelLengthMeters += stepLength;
            }
            const bool channel = hydrology.channelMember;
            const bool lake = hydrology.lake;
            if (channel && !previousChannel) ++impact.channelCrossings;
            if (lake && !previousLake) ++impact.lakeCrossings;
            previousChannel = channel;
            previousLake = lake;
            previousPosition = position;
            hasPrevious = true;
            ++impact.sampledPoints;
        }
    }
    return impact;
}
