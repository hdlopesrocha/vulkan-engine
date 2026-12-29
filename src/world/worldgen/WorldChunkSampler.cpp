#include "src/world/worldgen/WorldChunkSampler.hpp"

#include <algorithm>
#include <cmath>

#include "src/world/climate/ClimateSample.hpp"
#include "src/world/ecosystem/EcosystemSample.hpp"
#include "src/world/environment/EnvironmentFieldSample.hpp"
#include "src/world/environment/SurfaceFormationSample.hpp"
#include "src/world/erosion/ErosionSample.hpp"
#include "src/world/hydrology/HydrologySample.hpp"

bool WorldChunkSampler::sampleChunk(
    const WorldGenerationData& data, const WorldGenerationChunkGrid& grid,
    int chunkX, int chunkZ, int samplesX, int samplesZ,
    std::vector<WorldGenerationChunkSample>& out) {
    out.clear();
    if (!data.valid || !grid.valid()) return false;
    WorldGenerationRegion region;
    if (!grid.chunkBounds(chunkX, chunkZ, region)) return false;
    samplesX = std::clamp(samplesX, 2, 128);
    samplesZ = std::clamp(samplesZ, 2, 128);
    out.reserve(static_cast<std::size_t>(samplesX) *
                static_cast<std::size_t>(samplesZ));
    for (int iz = 0; iz < samplesZ; ++iz) {
        const float tz = static_cast<float>(iz) /
                         static_cast<float>(samplesZ - 1);
        const float z = region.minZ + (region.maxZ - region.minZ) * tz;
        for (int ix = 0; ix < samplesX; ++ix) {
            const float tx = static_cast<float>(ix) /
                             static_cast<float>(samplesX - 1);
            const float x = region.minX + (region.maxX - region.minX) * tx;
            WorldGenerationChunkSample sample;
            sample.x = x;
            sample.z = z;
            if (data.finalHeightSurface)
                sample.elevationMeters = data.finalHeightSurface->getHeightAt(x, z);
            EnvironmentFieldSample env;
            if (data.environmentField && data.environmentField->valid() &&
                data.environmentField->sample(x, z, env)) {
                if (!data.finalHeightSurface)
                    sample.elevationMeters = env.elevationMeters;
                sample.slope = env.slope;
                sample.soilMoisture = env.moisture;
            }
            ClimateSample climate;
            if (data.climateField && data.climateField->valid() &&
                data.climateField->sample(x, z, climate)) {
                sample.temperatureC = climate.temperatureC;
                sample.precipitationMmPerYear =
                    climate.precipitationMmPerYear;
            }
            HydrologySample hydro;
            if (data.hydrologyField && data.hydrologyField->valid() &&
                data.hydrologyField->sample(x, z, hydro)) {
                sample.waterProximity = hydro.waterProximity;
                sample.wetland = hydro.wetlandSuitability;
                sample.watershedId = hydro.watershedId;
                sample.waterBody = hydro.waterBody;
            }
            ErosionSample erosion;
            if (data.erosionField && data.erosionField->valid() &&
                data.erosionField->sample(x, z, erosion)) {
                sample.erosionDeltaMeters = erosion.netHeightChangeMeters;
            }
            SurfaceFormationSample surface;
            if (data.surfaceFormationField &&
                data.surfaceFormationField->valid() &&
                data.surfaceFormationField->sample(x, z, surface)) {
                sample.soilMoisture = surface.moisture;
                sample.organicMatter = surface.organicMatter;
                sample.forestSoilPotential = surface.forestSoilPotential;
                sample.substrate = static_cast<std::uint8_t>(surface.substrate);
            }
            EcosystemSample ecosystem;
            if (data.ecosystemField && data.ecosystemField->valid() &&
                data.ecosystemField->sample(x, z, ecosystem)) {
                sample.canopyCoverage = ecosystem.canopyCoverage;
                sample.grassCoverage = ecosystem.grassCoverage;
                sample.dominantBiome = ecosystem.dominantBiome;
            }
            out.push_back(sample);
        }
    }
    return true;
}
