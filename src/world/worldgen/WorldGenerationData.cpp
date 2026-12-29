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
    if (ecologicalWorld)
        bytes += ecologicalWorld->memoryBytes();
    if (ecologicalRenderSnapshot)
        bytes += ecologicalRenderSnapshot->memoryBytes();
    if (wildlifeWorld)
        bytes += wildlifeWorld->memoryBytes();
    if (wildlifeRenderSnapshot)
        bytes += wildlifeRenderSnapshot->memoryBytes();
    if (insectEcologyWorld)
        bytes += insectEcologyWorld->memoryBytes();
    if (insectRenderSnapshot)
        bytes += insectRenderSnapshot->memoryBytes();
    if (vegetationDensityField)
        bytes += vegetationDensityField->memoryBytes();
    if (linearFeatures)
        bytes += linearFeatures->memoryBytes();
    if (geologicalEvolution) {
        if (geologicalEvolution->initialState)
            bytes += geologicalEvolution->initialState->memoryBytes();
        if (geologicalEvolution->finalState)
            bytes += geologicalEvolution->finalState->memoryBytes();
        for (const GeologicalCheckpoint& checkpoint :
             geologicalEvolution->checkpoints) {
            bytes += checkpoint.state.memoryBytes();
        }
    }
    if (geologicalEvolvedSurface)
        bytes += geologicalEvolvedSurface->memoryBytes();
    if (hydrologicalEvolution && hydrologicalEvolution->field)
        bytes += hydrologicalEvolution->field->memoryBytes();
    if (hydrologicalEvolvedSurface)
        bytes += hydrologicalEvolvedSurface->memoryBytes();
    return bytes;
}
