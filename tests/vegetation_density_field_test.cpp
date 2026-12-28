// Phase 3 CPU acceptance tests: environmental vegetation density fields,
// profiles, deterministic spatial sampling, chunk-boundary ownership, cache
// invalidation and scene-local settings codec.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "src/core/math/HeightFunction.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/world/environment/EnvironmentFieldConfig.hpp"
#include "src/world/environment/EnvironmentalField.hpp"
#include "src/world/scenes/OpenWorldTerrainSettings.hpp"
#include "src/world/vegetation/VegetationDensityConfig.hpp"
#include "src/world/vegetation/VegetationDensityField.hpp"
#include "src/world/vegetation/VegetationProfileCatalog.hpp"
#include "src/world/vegetation/VegetationSpatialSampler.hpp"

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const std::string& name) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << name << std::endl;
    }
}

class FlatHeightFunction : public HeightFunction {
public:
    explicit FlatHeightFunction(float height) : height_(height) {}
    float getHeightAt(float, float) const override { return height_; }

private:
    float height_;
};

class RampHeightFunction : public HeightFunction {
public:
    RampHeightFunction(float intercept, float slopeX)
        : intercept_(intercept), slopeX_(slopeX) {}
    float getHeightAt(float x, float) const override {
        return intercept_ + slopeX_ * x;
    }

private:
    float intercept_;
    float slopeX_;
};

std::shared_ptr<EnvironmentalField> makeField(
    const std::shared_ptr<const HeightFunction>& height, float waterLevel,
    const EnvironmentFieldConfig& rawConfig, float halfExtent = 256.0f) {
    EnvironmentFieldConfig config = rawConfig;
    config.sanitize();
    const BoundingBox bounds(glm::vec3(-halfExtent, -128.0f, -halfExtent),
                             glm::vec3(halfExtent, 1024.0f, halfExtent));
    return std::make_shared<EnvironmentalField>(height, bounds, config,
                                                waterLevel);
}

std::shared_ptr<VegetationDensityField> makeDensityField(
    const std::shared_ptr<const EnvironmentalField>& field,
    VegetationDensityConfig config = {},
    std::vector<VegetationProfile> profiles = defaultVegetationProfiles()) {
    config.enabled = true;
    return std::make_shared<VegetationDensityField>(field, config,
                                                    std::move(profiles));
}

float densityOf(const VegetationDensityField& field, float x, float z,
                const char* id) {
    const std::size_t index = vegetationProfileIndexById(id);
    if (index >= field.profileCount()) return -1.0f;
    VegetationDensitySample sample;
    if (!field.sampleProfile(x, z, index, sample)) return -1.0f;
    return sample.density;
}

} // namespace

int main() {
    // ── Config sanitize, JSON codec and scene-local isolation ─────────────
    {
        VegetationDensityConfig config;
        check(!config.enabled, "default vegetation density config disabled");
        config.globalDensity = 7.0f;
        config.forestDensity = -2.0f;
        config.grassDensity = 5.0f;
        config.clustering = -1.0f;
        config.forestPatchScaleMeters = 0.0f;
        config.environmentalInfluence = 3.0f;
        config.geologicalInfluence = -3.0f;
        config.slopeInfluence = 9.0f;
        config.moistureInfluence = 9.0f;
        config.elevationInfluence = 9.0f;
        config.minimumSpacingMeters = -4.0f;
        config.lodDistanceMeters = -10.0f;
        config.sanitize();
        check(config.globalDensity == 2.0f &&
                  config.forestDensity == 0.0f &&
                  config.grassDensity == 2.0f &&
                  config.clustering == 0.0f &&
                  config.forestPatchScaleMeters == 16.0f &&
                  config.environmentalInfluence == 1.0f &&
                  config.geologicalInfluence == 0.0f &&
                  config.slopeInfluence == 1.0f &&
                  config.moistureInfluence == 1.0f &&
                  config.elevationInfluence == 1.0f &&
                  config.minimumSpacingMeters == 0.0f &&
                  config.lodDistanceMeters == 0.0f,
              "config sanitize clamps every numeric field");

        VegetationDensityConfig enabled;
        enabled.enabled = true;
        enabled.seed = 123456u;
        enabled.globalDensity = 1.35f;
        enabled.forestDensity = 0.85f;
        enabled.grassDensity = 1.20f;
        enabled.clustering = 0.72f;
        enabled.forestPatchScaleMeters = 384.0f;
        enabled.environmentalInfluence = 0.80f;
        enabled.geologicalInfluence = 0.65f;
        enabled.slopeInfluence = 0.70f;
        enabled.moistureInfluence = 0.55f;
        enabled.elevationInfluence = 0.90f;
        enabled.minimumSpacingMeters = 12.5f;
        enabled.lodDistanceMeters = 777.0f;
        enabled.enabledProfileMask = 0x15u;
        const geojson::Value json = enabled.toJson();
        VegetationDensityConfig decoded;
        decoded.fromJson(json);
        check(decoded.enabled && decoded.seed == enabled.seed &&
                  std::fabs(decoded.globalDensity - enabled.globalDensity) <
                      1.0e-5f &&
                  std::fabs(decoded.forestPatchScaleMeters - 384.0f) <
                      1.0e-4f &&
                  std::fabs(decoded.minimumSpacingMeters - 12.5f) <
                      1.0e-4f &&
                  decoded.lodDistanceMeters == enabled.lodDistanceMeters &&
                  decoded.enabledProfileMask == 0x15u,
              "config JSON round-trip preserves all fields");

        geojson::Value oldJson;
        oldJson.type = geojson::Value::Type::Object;
        VegetationDensityConfig oldDecoded;
        oldDecoded.enabled = true;
        oldDecoded.fromJson(oldJson);
        check(oldDecoded.enabled && oldDecoded.globalDensity == 1.0f &&
                  oldDecoded.enabledProfileMask == 0xFFFFFFFFu,
              "old/empty JSON only sanitizes without changing defaults");

        OpenWorldTerrainSettings a;
        OpenWorldTerrainSettings b;
        check(!a.vegetationDensity.enabled && a.vegetationDensity.globalDensity == 1.0f,
              "OpenWorldTerrainSettings defaults keep vegetation disabled");
        a.vegetationDensity.enabled = true;
        a.vegetationDensity.clustering = 0.9f;
        a.vegetationDensity.forestPatchScaleMeters = 640.0f;
        a.sanitize();
        b.sanitize();
        check(!b.vegetationDensity.enabled &&
                  b.vegetationDensity.clustering == 0.55f &&
                  b.vegetationDensity.forestPatchScaleMeters == 256.0f,
              "scene-local settings isolation keeps another instance clean");
        const geojson::Value terrainJson = a.writeConfiguration();
        check(terrainJson.find("vegetationDensity") != nullptr,
              "terrainConfiguration writes vegetationDensity block");
        OpenWorldTerrainSettings restored;
        restored.readConfiguration(terrainJson);
        restored.sanitize();
        check(restored.vegetationDensity.enabled &&
                  std::fabs(restored.vegetationDensity.clustering - 0.9f) <
                      1.0e-5f &&
                  std::fabs(restored.vegetationDensity.forestPatchScaleMeters -
                            640.0f) < 1.0e-4f,
              "terrainConfiguration round-trip restores vegetation controls");
    }

    // ── Profile catalog model ──────────────────────────────────────────────
    {
        const auto& profiles = defaultVegetationProfiles();
        check(profiles.size() >= 7,
              "built-in catalog provides multiple vegetation profiles");
        std::set<std::string> ids;
        bool hasTree = false, hasSmallTree = false, hasShrub = false;
        bool hasGrass = false, hasGround = false, hasRock = false;
        bool treeFamilies[3] = {false, false, false};
        for (const VegetationProfile& profile : profiles) {
            ids.insert(profile.id);
            check(!profile.id.empty() && !profile.displayName.empty(),
                  "profile has id and display name");
            check(profile.baseDensity >= 0.0f &&
                      profile.maxDensity >= 0.0f &&
                      profile.minSpacing > 0.0f &&
                      profile.preferredScaleMeters > 0.0f,
                  "profile numeric ranges valid");
            switch (profile.layer) {
                case VegetationLayer::Tree:
                    hasTree = true;
                    if (profile.treeFamily >= 0 && profile.treeFamily < 3)
                        treeFamilies[profile.treeFamily] = true;
                    break;
                case VegetationLayer::SmallTree: hasSmallTree = true; break;
                case VegetationLayer::Shrub: hasShrub = true; break;
                case VegetationLayer::Grass: hasGrass = true; break;
                case VegetationLayer::GroundCover: hasGround = true; break;
                case VegetationLayer::Rock: hasRock = true; break;
                default: break;
            }
        }
        check(ids.size() == profiles.size(),
              "built-in profile ids are unique");
        check(hasTree && hasShrub && hasGrass && hasGround && hasRock,
              "built-in catalog covers tree/shrub/grass/ground/rock layers");
        check(treeFamilies[0] && treeFamilies[1] && treeFamilies[2],
              "built-in tree profiles cover all three tree families");
        (void)hasSmallTree;

        VegetationProfile bad;
        bad.id = "";
        bad.displayName = "";
        bad.minElevationMeters = 100.0f;
        bad.maxElevationMeters = -500.0f;
        bad.preferredMinElevationMeters = 400.0f;
        bad.preferredMaxElevationMeters = -200.0f;
        bad.slopeTolerance = -1.0f;
        bad.baseDensity = 4.0f;
        bad.maxDensity = -2.0f;
        bad.minSpacing = 0.0f;
        bad.geologicalClassWeights[1] = 5.0f;
        bad.sanitize();
        check(!bad.id.empty() && bad.maxElevationMeters > bad.minElevationMeters &&
                  bad.preferredMinElevationMeters >= bad.minElevationMeters &&
                  bad.preferredMaxElevationMeters <= bad.maxElevationMeters &&
                  bad.preferredMaxElevationMeters >=
                      bad.preferredMinElevationMeters &&
                  bad.slopeTolerance > 0.0f && bad.baseDensity == 1.0f &&
                  bad.maxDensity == 0.0f && bad.minSpacing > 0.0f &&
                  bad.geologicalClassWeights[1] == 1.0f,
              "profile sanitize clamps and orders all fields");
    }

    EnvironmentFieldConfig fieldConfig;
    fieldConfig.enabled = true;
    fieldConfig.seed = 0x5F1B0A21u;
    fieldConfig.sampleStepMeters = 16.0f;
    fieldConfig.cacheCapacity = 4096u;
    const auto flat80 = std::make_shared<FlatHeightFunction>(80.0f);
    const auto flatField = makeField(flat80, 0.0f, fieldConfig);
    check(flatField && flatField->valid(), "synthetic flat field valid");
    const auto field = makeDensityField(flatField);
    check(field && field->valid() && field->profileCount() >= 7,
          "density field valid with built-in profiles");

    // ── Invalid input and profile selection semantics ──────────────────────
    {
        VegetationDensityField invalid;
        VegetationDensitySample sample;
        check(!invalid.valid() && !invalid.sampleProfile(0, 0, 0, sample),
              "default density field invalid and rejects samples");
        check(!field->sampleProfile(std::nanf(""), 0.0f, 0, sample),
              "non-finite X rejected");
        check(!field->sampleProfile(0.0f, 0.0f, field->profileCount(), sample),
              "out-of-range profile rejected");

        VegetationDensityConfig config;
        config.enabled = true;
        config.enabledProfileMask = 1u << vegetationProfileIndexById("grass_meadow");
        const auto masked = makeDensityField(flatField, config);
        check(masked->enabledProfileCount() == 1,
              "enabled profile mask counts selected profiles only");
        check(densityOf(*masked, 0.0f, 0.0f, "grass_meadow") > 0.0f &&
                  densityOf(*masked, 0.0f, 0.0f, "pine") == 0.0f,
              "profile mask disables other profiles independently");
        check(masked->sampleProfile(0.0f, 0.0f,
                                    vegetationProfileIndexById("pine"), sample) &&
                  sample.valid && !sample.enabled && sample.density == 0.0f,
              "disabled profile returns valid zero-density sample");
    }

    // ── Profile independence and environmental suitability ────────────────
    {
        VegetationDensitySample meadow;
        VegetationDensitySample lichen;
        VegetationDensitySample pine;
        meadow.valid = field->sampleProfile(
            0.0f, 0.0f, vegetationProfileIndexById("grass_meadow"), meadow);
        lichen.valid = field->sampleProfile(
            0.0f, 0.0f, vegetationProfileIndexById("rock_lichen"), lichen);
        pine.valid = field->sampleProfile(
            0.0f, 0.0f, vegetationProfileIndexById("pine"), pine);
        check(meadow.valid && lichen.valid && pine.valid,
              "multiple profiles coexist at one point");
        check(meadow.density > lichen.density,
              "meadow profile outranks exposed-rock lichen on flat lowland");
        check(meadow.geologicalSuitability != lichen.geologicalSuitability,
              "profiles evaluate geological compatibility independently");

        check(densityOf(*field, 0.0f, 0.0f, "grass_meadow") >
                  densityOf(*field, 0.0f, 0.0f, "pine"),
              "lowland grass exceeds high-elevation pine profile");

        const auto flat900 = std::make_shared<FlatHeightFunction>(900.0f);
        const auto field900 = makeDensityField(makeField(flat900, 0.0f, fieldConfig));
        check(densityOf(*field900, 0.0f, 0.0f, "grass_meadow") == 0.0f,
              "grass profile vanishes above its maximum elevation");
        const auto flat300 = std::make_shared<FlatHeightFunction>(300.0f);
        const auto field300 = makeDensityField(makeField(flat300, 0.0f, fieldConfig));
        VegetationDensitySample pine300;
        field300->sampleProfile(0.0f, 0.0f,
                                vegetationProfileIndexById("pine"), pine300);
        check(pine300.elevationSuitability > pine.elevationSuitability &&
                  std::fabs(pine300.elevationSuitability - 1.0f) < 1.0e-5f &&
                  pine300.density > 0.0f,
              "pine elevation suitability increases into its preferred range");

        const auto wet3 = std::make_shared<FlatHeightFunction>(3.0f);
        const auto fieldWet = makeDensityField(makeField(wet3, 0.0f, fieldConfig));
        VegetationDensitySample wetSedge;
        fieldWet->sampleProfile(0.0f, 0.0f,
                                vegetationProfileIndexById("wetland_sedge"),
                                wetSedge);
        check(wetSedge.moistureSuitability > 0.6f &&
                  densityOf(*fieldWet, 0.0f, 0.0f, "wetland_sedge") > 0.0f,
              "wetland sedge responds to low elevation moisture/water proximity");

        const auto belowWater =
            std::make_shared<FlatHeightFunction>(-2.0f);
        const auto fieldBelow =
            makeDensityField(makeField(belowWater, 0.0f, fieldConfig));
        check(densityOf(*fieldBelow, 0.0f, 0.0f, "cork_oak") == 0.0f,
              "tree profile rejected below water/outside elevation range");

        const auto ramp = std::make_shared<RampHeightFunction>(80.0f, 0.8f);
        const auto fieldSteep = makeDensityField(makeField(ramp, 0.0f, fieldConfig));
        VegetationDensitySample steepMeadow;
        fieldSteep->sampleProfile(0.0f, 0.0f,
                                  vegetationProfileIndexById("grass_meadow"),
                                  steepMeadow);
        check(steepMeadow.slope > 0.5f &&
                  steepMeadow.slopeSuitability < meadow.slopeSuitability &&
                  steepMeadow.rockExposure > meadow.rockExposure,
              "steep slope raises rock exposure and lowers slope suitability");
        check(densityOf(*fieldSteep, 0.0f, 0.0f, "grass_meadow") <
                  densityOf(*field, 0.0f, 0.0f, "grass_meadow"),
              "steep rocky slope reduces grass density");

        VegetationDensityConfig noGeo;
        noGeo.enabled = true;
        noGeo.geologicalInfluence = 0.0f;
        const auto fieldNoGeo = makeDensityField(flatField, noGeo);
        VegetationDensitySample noGeoMeadow;
        fieldNoGeo->sampleProfile(0.0f, 0.0f,
                                  vegetationProfileIndexById("grass_meadow"),
                                  noGeoMeadow);
        check(std::fabs(noGeoMeadow.geologicalSuitability - 1.0f) < 1.0e-6f &&
                  meadow.geologicalSuitability != 1.0f,
              "geological influence 0 neutralizes geological suitability");

        VegetationDensityConfig noEnv;
        noEnv.enabled = true;
        noEnv.environmentalInfluence = 0.0f;
        noEnv.slopeInfluence = 0.0f;
        noEnv.moistureInfluence = 0.0f;
        noEnv.elevationInfluence = 0.0f;
        const auto fieldNeutralEnv = makeDensityField(flatField, noEnv);
        VegetationDensitySample neutral;
        fieldNeutralEnv->sampleProfile(
            0.0f, 0.0f, vegetationProfileIndexById("grass_meadow"), neutral);
        check(neutral.environmentalSuitability == 1.0f &&
                  neutral.elevationSuitability == 1.0f &&
                  neutral.slopeSuitability == 1.0f &&
                  neutral.moistureSuitability == 1.0f,
              "environmental influence 0 neutralizes environmental factors");

        VegetationDensityConfig noMoisture;
        noMoisture.enabled = true;
        noMoisture.moistureInfluence = 0.0f;
        const auto fieldNoMoisture = makeDensityField(flatField, noMoisture);
        VegetationDensitySample dryMeadow;
        fieldNoMoisture->sampleProfile(
            0.0f, 0.0f, vegetationProfileIndexById("grass_meadow"), dryMeadow);
        check(std::fabs(dryMeadow.moistureSuitability - 1.0f) < 1.0e-6f,
              "moisture influence 0 neutralizes moisture suitability");

        VegetationDensityConfig doubleDensity;
        doubleDensity.enabled = true;
        doubleDensity.globalDensity = 2.0f;
        const auto fieldDouble = makeDensityField(flatField, doubleDensity);
        check(densityOf(*fieldDouble, 0.0f, 0.0f, "grass_meadow") >=
                  densityOf(*field, 0.0f, 0.0f, "grass_meadow"),
              "global density scale increases density monotonically");
        VegetationDensityConfig zeroDensity;
        zeroDensity.enabled = true;
        zeroDensity.globalDensity = 0.0f;
        const auto fieldZero = makeDensityField(flatField, zeroDensity);
        check(densityOf(*fieldZero, 0.0f, 0.0f, "grass_meadow") == 0.0f,
              "global density 0 disables all densities");
    }

    // ── Geological formation integration ──────────────────────────────────
    {
        EnvironmentFieldConfig withFormation = fieldConfig;
        withFormation.formation.enabled = true;
        withFormation.formation.refinementLevel = 2;
        const auto formationField =
            makeDensityField(makeField(flat80, 0.0f, withFormation));
        VegetationDensitySample a;
        VegetationDensitySample b;
        bool formationSeen = false;
        for (int i = -3; i <= 3; ++i) {
            formationField->sampleProfile(
                i * 37.0f, i * 19.0f,
                vegetationProfileIndexById("pine"), a);
            if (a.formationInfluence > 0.0f) formationSeen = true;
            formationField->sampleProfile(
                i * 37.0f, i * 19.0f,
                vegetationProfileIndexById("rock_lichen"), b);
        }
        check(formationField->environmentField()
                  ->geologicalFormationEnabled(),
              "density field shares formation-enabled environment field");
        check(formationSeen,
              "formation influence reaches density profile samples");
    }

    // ── Spatial coherence, multi-scale variation and determinism ──────────
    {
        const auto fieldCopy = makeDensityField(flatField);
        const float profileIndex =
            static_cast<float>(vegetationProfileIndexById("pine"));
        bool identical = true;
        for (int i = 0; i < 24; ++i) {
            const float x = -180.0f + i * 17.3f;
            const float z = 110.0f - i * 9.7f;
            VegetationDensitySample sa, sb;
            field->sampleProfile(x, z,
                                 static_cast<std::size_t>(profileIndex), sa);
            fieldCopy->sampleProfile(x, z,
                                     static_cast<std::size_t>(profileIndex), sb);
            if (sa.density != sb.density ||
                sa.spatialVariation != sb.spatialVariation ||
                sa.environmentalSuitability != sb.environmentalSuitability) {
                identical = false;
                break;
            }
        }
        check(identical,
              "deterministic density evaluation matches across instances");

        VegetationDensityConfig otherSeed;
        otherSeed.enabled = true;
        otherSeed.seed = 0x11223344u;
        const auto different = makeDensityField(flatField, otherSeed);
        bool seedChangesSpatial = false;
        for (int i = 0; i < 16 && !seedChangesSpatial; ++i) {
            const float x = -120.0f + i * 23.0f;
            const float z = 80.0f - i * 13.0f;
            if (field->spatialVariationAt(
                    x, z, static_cast<std::size_t>(profileIndex)) !=
                different->spatialVariationAt(
                    x, z, static_cast<std::size_t>(profileIndex))) {
                seedChangesSpatial = true;
            }
        }
        check(seedChangesSpatial,
              "different seeds change coherent spatial variation");

        // Continuity along a 1 m transect plus coexistence of dense patches
        // and clearings over a broad area.
        const std::size_t idx =
            static_cast<std::size_t>(profileIndex);
        float maxStep = 0.0f;
        float minVariation = 1.0f;
        float maxVariation = 0.0f;
        float previous = field->spatialVariationAt(-100.0f, 0.0f, idx);
        for (int i = 1; i <= 200; ++i) {
            const float value =
                field->spatialVariationAt(-100.0f + i * 1.0f, 0.0f, idx);
            maxStep = std::max(maxStep, std::fabs(value - previous));
            previous = value;
        }
        for (int iz = 0; iz < 48; ++iz) {
            for (int ix = 0; ix < 48; ++ix) {
                const float x = -768.0f + ix * 32.0f;
                const float z = -768.0f + iz * 32.0f;
                const float v = field->spatialVariationAt(x, z, idx);
                minVariation = std::min(minVariation, v);
                maxVariation = std::max(maxVariation, v);
            }
        }
        check(maxStep < 0.08f,
              "spatial variation is continuous along a metre transect");
        check(minVariation < 0.08f && maxVariation > 0.85f,
              "multi-scale field contains clearings and dense interiors");
        const float densityA =
            densityOf(*field, -40.0f, 30.0f, "pine");
        const float densityB =
            densityOf(*field, -39.0f, 30.0f, "pine");
        check(std::fabs(densityA - densityB) < 0.08f,
              "density is spatially coherent over one metre");

        VegetationDensityConfig patchA;
        patchA.enabled = true;
        patchA.forestPatchScaleMeters = 64.0f;
        VegetationDensityConfig patchB;
        patchB.enabled = true;
        patchB.forestPatchScaleMeters = 1024.0f;
        const auto coarse = makeDensityField(flatField, patchA);
        const auto broad = makeDensityField(flatField, patchB);
        bool scaleDiffers = false;
        for (int i = 0; i < 16 && !scaleDiffers; ++i) {
            const float x = -200.0f + i * 27.0f;
            const float z = 150.0f - i * 21.0f;
            if (std::fabs(coarse->spatialVariationAt(x, z, idx) -
                          broad->spatialVariationAt(x, z, idx)) > 0.05f) {
                scaleDiffers = true;
            }
        }
        check(scaleDiffers,
              "forest patch scale changes the spatial distribution");

        // Cache is a result-neutral optimization; invalidation refreshes.
        VegetationDensitySample before, cached, afterInvalidate;
        const auto cacheField = makeDensityField(flatField);
        const std::size_t pid = vegetationProfileIndexById("grass_meadow");
        cacheField->sampleProfile(12.0f, 18.0f, pid, before);
        const std::uint64_t missesBefore =
            cacheField->environmentField()->cacheMisses();
        cacheField->sampleProfile(12.0f, 18.0f, pid, cached);
        const std::uint64_t hitsAfter =
            cacheField->environmentField()->cacheHits();
        check(hitsAfter > 0 && before.density == cached.density,
              "exact-point environmental cache hits preserve density");
        cacheField->environmentField()->invalidateRegion(0.0f, 0.0f, 32.0f,
                                                         32.0f);
        cacheField->sampleProfile(12.0f, 18.0f, pid, afterInvalidate);
        check(cacheField->environmentField()->cacheMisses() > missesBefore &&
                  afterInvalidate.density == before.density,
              "cache invalidateRegion recomputes identical density");
    }

    // ── Deterministic spatial sampler, boundaries and negative coordinates ─
    {
        VegetationDensityConfig config;
        config.enabled = true;
        config.seed = 0xABCDEF01u;
        config.clustering = 0.65f;
        config.forestPatchScaleMeters = 256.0f;
        VegetationProfile testProfile = defaultVegetationProfiles()[2];
        testProfile.id = "test_ridge_pine";
        testProfile.minSpacing = 12.0f;
        testProfile.baseDensity = 0.9f;
        testProfile.maxDensity = 1.0f;
        testProfile.sanitize();
        std::vector<VegetationProfile> profiles{testProfile};
        const auto sampledField =
            makeDensityField(flatField, config, profiles);
        const float cellSize =
            VegetationSpatialSampler::cellSizeFor(*sampledField, 0);
        const float spacing =
            VegetationSpatialSampler::spacingFor(*sampledField, 0);
        check(spacing >= 12.0f && cellSize > 0.0f,
              "sampler derives cell size and spacing from profile");

        check(VegetationSpatialSampler::ownerCell(glm::vec2(-0.01f, -0.01f),
                                                  10.0f) ==
                  glm::ivec2(-1, -1),
              "floor ownership cell is correct at negative coordinates");

        const glm::vec2 fullMin(-96.0f, -96.0f);
        const glm::vec2 fullMax(96.0f, 96.0f);
        const auto full = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, fullMin, fullMax);
        const auto fullAgain = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, fullMin, fullMax);
        check(!full.empty(), "deterministic sampler produces instances");
        check(full.size() == fullAgain.size(),
              "sampler instance count deterministic across runs");
        bool sameRepeat = full.size() == fullAgain.size();
        for (std::size_t i = 0; i < full.size() && sameRepeat; ++i) {
            sameRepeat = full[i].id == fullAgain[i].id &&
                         full[i].position == fullAgain[i].position &&
                         full[i].density == fullAgain[i].density;
        }
        check(sameRepeat, "sampler ids/positions/densities repeat exactly");

        // No duplicate identities/positions and no excessive overlap.
        std::set<std::uint64_t> ids;
        double minDistance = 1.0e30;
        bool atLeastSpacing = true;
        for (std::size_t i = 0; i < full.size(); ++i) {
            ids.insert(full[i].id);
            if (full[i].position.x < fullMin.x ||
                full[i].position.x >= fullMax.x ||
                full[i].position.y < fullMin.y ||
                full[i].position.y >= fullMax.y) {
                atLeastSpacing = false;
            }
            const std::uint64_t expectedId =
                (static_cast<std::uint64_t>(
                     static_cast<std::uint32_t>(full[i].cellX))
                 << 32) |
                static_cast<std::uint64_t>(
                    static_cast<std::uint32_t>(full[i].cellZ));
            if (full[i].id != expectedId) atLeastSpacing = false;
            for (std::size_t j = i + 1; j < full.size(); ++j) {
                const glm::vec2 d = full[i].position - full[j].position;
                const double dist = std::sqrt(
                    static_cast<double>(d.x) * d.x +
                    static_cast<double>(d.y) * d.y);
                minDistance = std::min(minDistance, dist);
                if (dist < static_cast<double>(spacing) - 1.0e-4) {
                    atLeastSpacing = false;
                }
            }
        }
        check(ids.size() == full.size(),
              "sampler instance ids are unique");
        check(atLeastSpacing && minDistance >= spacing - 1.0e-4,
              "sampler respects minimum spacing without overlap");

        // Partition the same region into arbitrarily sized tiles: concatenated
        // independent results must equal the full-region placement exactly.
        std::vector<VegetationPlacementPoint> tiled;
        const std::array<float, 4> cuts{-96.0f, -37.0f, 21.0f, 96.0f};
        for (int iz = 0; iz < 3; ++iz) {
            for (int ix = 0; ix < 3; ++ix) {
                const auto tile = VegetationSpatialSampler::generateRegion(
                    *sampledField, 0,
                    glm::vec2(cuts[ix], cuts[iz]),
                    glm::vec2(cuts[ix + 1], cuts[iz + 1]));
                tiled.insert(tiled.end(), tile.begin(), tile.end());
            }
        }
        std::sort(tiled.begin(), tiled.end(),
                  [](const VegetationPlacementPoint& a,
                     const VegetationPlacementPoint& b) {
                      return a.id < b.id;
                  });
        std::vector<VegetationPlacementPoint> sortedFull = full;
        std::sort(sortedFull.begin(), sortedFull.end(),
                  [](const VegetationPlacementPoint& a,
                     const VegetationPlacementPoint& b) {
                      return a.id < b.id;
                  });
        bool partitionsEqual = tiled.size() == sortedFull.size();
        for (std::size_t i = 0; i < tiled.size() && partitionsEqual; ++i) {
            partitionsEqual = tiled[i].id == sortedFull[i].id &&
                              tiled[i].position == sortedFull[i].position &&
                              tiled[i].density == sortedFull[i].density;
        }
        check(partitionsEqual,
              "independent tile placement equals full placement without gaps/duplicates");

        // Negative and large world coordinates.
        const auto negative = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, glm::vec2(-2048.0f, -1800.0f),
            glm::vec2(-1900.0f, -1650.0f));
        const auto negativeAgain = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, glm::vec2(-2048.0f, -1800.0f),
            glm::vec2(-1900.0f, -1650.0f));
        bool negativeValid = !negative.empty() &&
                             negative.size() == negativeAgain.size();
        bool allNegativeCells = true;
        for (std::size_t i = 0; i < negative.size(); ++i) {
            if (negative[i].position.x >= 0.0f ||
                negative[i].position.y >= 0.0f ||
                negative[i].cellX >= 0 || negative[i].cellZ >= 0) {
                allNegativeCells = false;
            }
            if (i < negativeAgain.size() &&
                (negative[i].position != negativeAgain[i].position ||
                 negative[i].id != negativeAgain[i].id)) {
                negativeValid = false;
            }
        }
        check(negativeValid && allNegativeCells,
              "negative coordinates place deterministically with owned cells");

        const auto large = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, glm::vec2(120000.0f, -90000.0f),
            glm::vec2(120120.0f, -89880.0f));
        const auto largeAgain = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, glm::vec2(120000.0f, -90000.0f),
            glm::vec2(120120.0f, -89880.0f));
        bool largeStable = large.size() == largeAgain.size();
        for (std::size_t i = 0; i < large.size() && largeStable; ++i) {
            largeStable = large[i].id == largeAgain[i].id &&
                          large[i].position == largeAgain[i].position;
            if (!std::isfinite(large[i].position.x) ||
                !std::isfinite(large[i].position.y)) {
                largeStable = false;
            }
        }
        check(largeStable,
              "large world coordinates are finite and deterministic");

        // LOD distance is renderer-side and must not disturb placement.
        VegetationDensityConfig otherLod = config;
        otherLod.lodDistanceMeters = 200.0f;
        const auto lodField = makeDensityField(flatField, otherLod, profiles);
        const auto lodPoints = VegetationSpatialSampler::generateRegion(
            *lodField, 0, fullMin, fullMax);
        bool lodStable = lodPoints.size() == full.size();
        for (std::size_t i = 0; i < lodPoints.size() && lodStable; ++i) {
            lodStable = lodPoints[i].id == full[i].id &&
                        lodPoints[i].position == full[i].position &&
                        lodPoints[i].density == full[i].density;
        }
        check(lodStable,
              "changing vegetation LOD distance leaves placement stable");

        // Density scales instance count monotonically.
        VegetationDensityConfig lower = config;
        lower.globalDensity = 0.35f;
        const auto lowerField = makeDensityField(flatField, lower, profiles);
        const auto lowerPoints = VegetationSpatialSampler::generateRegion(
            *lowerField, 0, fullMin, fullMax);
        check(lowerPoints.size() < full.size(),
              "lower global density produces fewer placed instances");

        // Terrain intersection validity on the synthetic surface.
        bool terrainValid = true;
        for (const VegetationPlacementPoint& point : full) {
            const float h = flat80->getHeightAt(point.position.x,
                                                point.position.y);
            if (!std::isfinite(h) || h <= 0.0f) terrainValid = false;
        }
        check(terrainValid,
              "placed points query valid dry terrain heights");

        // Profile independence: a second profile produces a distinct layout.
        VegetationProfile grassProfile = defaultVegetationProfiles()[4];
        grassProfile.id = "test_grass";
        grassProfile.minSpacing = 6.0f;
        grassProfile.sanitize();
        const auto otherProfileField = makeDensityField(
            flatField, config,
            std::vector<VegetationProfile>{grassProfile});
        const auto grassPoints = VegetationSpatialSampler::generateRegion(
            *otherProfileField, 0, glm::vec2(-48.0f, -48.0f),
            glm::vec2(48.0f, 48.0f));
        const auto pinePoints = VegetationSpatialSampler::generateRegion(
            *sampledField, 0, glm::vec2(-48.0f, -48.0f),
            glm::vec2(48.0f, 48.0f));
        check(!grassPoints.empty() && !pinePoints.empty() &&
                  grassPoints.front().position != pinePoints.front().position,
              "different profiles use independent spatial distributions");
    }

    std::cout << (failures == 0 ? "PASS" : "FAIL") << ": " << checks
              << " checks, " << failures << " failures" << std::endl;
    return failures == 0 ? 0 : 1;
}
