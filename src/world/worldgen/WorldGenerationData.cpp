#include "src/world/worldgen/WorldGenerationData.hpp"

#include <cstddef>

std::size_t WorldGenerationData::memoryBytes() const {
    std::size_t bytes = sizeof(*this);
    if (environmentField)
        bytes += environmentField->memoryBytes();
    if (climateField)
        bytes += climateField->memoryBytes();
    if (hydrologyField)
        bytes += hydrologyField->memoryBytes();
    if (preErosionHydrology && preErosionHydrology != hydrologyField)
        bytes += preErosionHydrology->memoryBytes();
    if (erosionField)
        bytes += erosionField->memoryBytes();
    if (erodedSurface)
        bytes += erodedSurface->memoryBytes();
    if (geologicalSurface)
        bytes += geologicalSurface->memoryBytes();
    if (roadSurface)
        bytes += roadSurface->memoryBytes();
    if (surfaceFormationField)
        bytes += surfaceFormationField->memoryBytes();
    if (ecosystemField)
        bytes += ecosystemField->memoryBytes();
    if (vegetationDensityField)
        bytes += vegetationDensityField->memoryBytes();
    if (linearFeatures)
        bytes += linearFeatures->memoryBytes();
    return bytes;
}
