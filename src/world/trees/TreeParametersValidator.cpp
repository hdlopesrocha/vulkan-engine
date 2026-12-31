#include "src/world/trees/TreeParametersValidator.hpp"

#include <algorithm>
#include <cmath>

#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/world/botanical/BotanicalMaterialCatalog.hpp"

namespace tree {
namespace {

bool finite(float v) { return std::isfinite(v); }

bool finiteVec(const glm::vec3& v) {
    return finite(v.x) && finite(v.y) && finite(v.z);
}

bool finiteVec2(const glm::vec2& v) {
    return finite(v.x) && finite(v.y);
}

} // namespace

bool TreeParametersValidator::validate(const TreeParameters& p,
                                       std::string* error) {
    auto fail = [&](const char* message) {
        if (error) *error = message;
        return false;
    };
    if (!finite(p.rootRadius) || p.rootRadius <= 0.0f || p.rootRadius > 2.0f)
        return fail("rootRadius must be finite and in (0, 2]");
    if (!finite(p.crownCenterY) || !finite(p.crownRadiusXZ) ||
        !finite(p.crownRadiusY) || !finite(p.crownFlattenZ) ||
        !finite(p.crownShellThickness) || !finite(p.crownEnvelopeVariation) ||
        !finiteVec2(p.crownAsymmetry))
        return fail("crown geometry must be finite");
    if (p.crownRadiusXZ <= 0.01f || p.crownRadiusY <= 0.01f ||
        p.crownFlattenZ <= 0.01f || p.crownFlattenZ > 4.0f)
        return fail("crown radii/flattening out of plausible range");
    if (!finite(p.segmentLength) || p.segmentLength <= 0.0f ||
        p.segmentLength > 1.0f)
        return fail("segmentLength out of range");
    if (!finite(p.influenceRadius) || p.influenceRadius < 0.01f ||
        !finite(p.killRadius) || p.killRadius < 0.001f)
        return fail("colonization radii out of range");
    if (p.maxNodes <= 0 || p.maxIterations <= 0 || p.attractorCount <= 0)
        return fail("generation budgets must be positive");
    if (!finite(p.branching.branchAngleDeg) ||
        p.branching.branchAngleDeg < 1.0f ||
        p.branching.branchAngleDeg > 89.0f)
        return fail("branch angle out of plausible range");
    if (!finite(p.branching.branchingFrequency) ||
        p.branching.branchingFrequency < 0.0f ||
        p.branching.branchingFrequency > 1.0f)
        return fail("branching frequency out of [0,1]");
    if (!finite(p.branching.splitProbability) ||
        p.branching.splitProbability < 0.0f ||
        p.branching.splitProbability > 1.0f)
        return fail("split probability out of [0,1]");
    if (!finite(p.pipeExponent) || p.pipeExponent <= 1.0f ||
        p.pipeExponent > 6.0f)
        return fail("pipe exponent out of range");
    if (!finite(p.minRadius) || p.minRadius <= 0.0f ||
        !finite(p.taper) || p.taper <= 0.0f || p.taper > 1.0f)
        return fail("taper/minRadius out of range");
    if (static_cast<int>(p.species) < 0 ||
        static_cast<int>(p.species) >= static_cast<int>(TreeSpeciesId::Count))
        return fail("species id out of range");
    if (static_cast<int>(p.ageStage) < 0 ||
        static_cast<int>(p.ageStage) >= static_cast<int>(TreeAgeStage::Count))
        return fail("age stage out of range");
    if (static_cast<int>(p.season) < 0 ||
        static_cast<int>(p.season) >= static_cast<int>(TreeSeason::Count))
        return fail("season out of range");
    if (!finite(p.trunkBaseFlare) || p.trunkBaseFlare < 0.0f ||
        p.trunkBaseFlare > 2.0f)
        return fail("trunk base flare out of [0,2]");
    if (!finite(p.trunkTwist) || p.trunkTwist < 0.0f || p.trunkTwist > 2.0f)
        return fail("trunk twist out of [0,2]");
    if (p.trunkButtressCount < 0 || p.trunkButtressCount > 16)
        return fail("buttress count out of range");
    if (p.trunkClusteredStems < 1 || p.trunkClusteredStems > 8)
        return fail("clustered stem count out of range");
    if (!finite(p.deadBranchFraction) || p.deadBranchFraction < 0.0f ||
        p.deadBranchFraction > 0.6f ||
        !finite(p.brokenBranchFraction) || p.brokenBranchFraction < 0.0f ||
        p.brokenBranchFraction > 0.6f)
        return fail("dead/broken branch fractions out of range");
    if (!finite(p.trunkHollowFraction) || p.trunkHollowFraction < 0.0f ||
        p.trunkHollowFraction > 1.0f ||
        !finite(p.trunkCavityFraction) || p.trunkCavityFraction < 0.0f ||
        p.trunkCavityFraction > 1.0f)
        return fail("hollow/cavity fractions out of [0,1]");
    if (!finite(p.barkRoughness) || p.barkRoughness < 0.0f ||
        p.barkRoughness > 1.0f || !finite(p.barkFissureDepth) ||
        p.barkFissureDepth < 0.0f || p.barkFissureDepth > 1.0f ||
        !finite(p.barkCorkThickness) || p.barkCorkThickness < 0.0f ||
        p.barkCorkThickness > 1.0f || !finite(p.barkPeeling) ||
        p.barkPeeling < 0.0f || p.barkPeeling > 1.0f)
        return fail("bark controls out of [0,1]");
    if (!finiteVec(p.barkPrimaryColor) || !finiteVec(p.barkSecondaryColor) ||
        p.barkMaterialBase < 0 ||
        p.barkMaterialBase >= static_cast<int>(kProceduralTextureBaseCount))
        return fail("bark colour/material base invalid");
    if (!p.materials.empty()) {
        std::string bindingError;
        if (!BotanicalMaterialCatalog::validateBinding(p.materials,
                                                       &bindingError)) {
            if (error) *error = "materials: " + bindingError;
            return false;
        }
    }
    if (!finite(p.rootDepth) || p.rootDepth < 0.0f || p.rootDepth > 4.0f ||
        !finite(p.rootSpread) || p.rootSpread < 0.0f ||
        p.rootSpread > 4.0f || !finite(p.rootDensity) ||
        p.rootDensity < 0.0f || p.rootDensity > 1.0f)
        return fail("root geometry controls out of range");
    if (p.rootPrimaryCount < 0 || p.rootPrimaryCount > 32)
        return fail("root primary count out of range");
    if (!finite(p.rootSurfaceExposure) || p.rootSurfaceExposure < 0.0f ||
        p.rootSurfaceExposure > 1.0f ||
        !finite(p.rootDownwardBias) || p.rootDownwardBias < 0.0f ||
        p.rootDownwardBias > 1.0f ||
        !finite(p.rootRadiusScale) || p.rootRadiusScale <= 0.0f ||
        p.rootRadiusScale > 2.0f)
        return fail("root exposure/bias/radius controls out of range");
    if (static_cast<int>(p.rootArchitecture) < 0 ||
        static_cast<int>(p.rootArchitecture) >=
            static_cast<int>(RootArchitecture::Count))
        return fail("root architecture out of range");
    if (static_cast<int>(p.rootMode) < 0 ||
        static_cast<int>(p.rootMode) >= static_cast<int>(RootMode::Count))
        return fail("root mode out of range");
    if (!finiteVec(p.flowerColor) || !finiteVec(p.fruitColor) ||
        !finite(p.flowerSize) || p.flowerSize < 0.0f ||
        !finite(p.fruitSize) || p.fruitSize < 0.0f ||
        !finite(p.flowerDensity) || p.flowerDensity < 0.0f ||
        p.flowerDensity > 1.0f || !finite(p.fruitDensity) ||
        p.fruitDensity < 0.0f || p.fruitDensity > 1.0f)
        return fail("flower/fruit colour/size/density invalid");
    if (p.maxFeatures < 0 || p.maxFeatures > 512 ||
        p.featureMatureStage < 0 ||
        p.featureMatureStage >= static_cast<int>(TreeAgeStage::Count))
        return fail("feature budget/stage out of range");
    if (static_cast<int>(p.flowerType) < 0 ||
        static_cast<int>(p.flowerType) >=
            static_cast<int>(BotanicalFeatureType::Count) ||
        static_cast<int>(p.fruitType) < 0 ||
        static_cast<int>(p.fruitType) >=
            static_cast<int>(BotanicalFeatureType::Count))
        return fail("feature type out of range");
    const FoliageParameters& f = p.foliage;
    if (!finite(f.density) || f.density < 0.0f || f.density > 1.0f ||
        !finite(f.size) || f.size <= 0.0f ||
        !finite(f.sizeJitter) || f.sizeJitter < 0.0f ||
        f.sizeJitter > 1.0f || f.maxClusters < 1)
        return fail("foliage placement controls invalid");
    if (!finite(f.marginSerration) || f.marginSerration < 0.0f ||
        f.marginSerration > 1.0f || !finite(f.tipPointedness) ||
        f.tipPointedness < 0.0f || f.tipPointedness > 1.0f ||
        !finite(f.leafCurvature) || f.leafCurvature < 0.0f ||
        f.leafCurvature > 1.0f || !finite(f.midribDepth) ||
        f.midribDepth < 0.0f || f.midribDepth > 1.0f ||
        !finite(f.veinDensity) || f.veinDensity < 0.0f ||
        f.compoundLeaflets < 1 || f.compoundLeaflets > 32)
        return fail("foliage morphology controls invalid");
    if (!finite(f.innerDensity) || f.innerDensity < 0.0f ||
        f.innerDensity > 2.0f || !finite(f.outerDensity) ||
        f.outerDensity < 0.0f || f.outerDensity > 2.0f ||
        !finite(f.springDensityScale) || f.springDensityScale < 0.0f ||
        f.springDensityScale > 1.5f || !finite(f.winterDensityScale) ||
        f.winterDensityScale < 0.0f || f.winterDensityScale > 1.0f)
        return fail("foliage density/tone controls invalid");
    if (!finite(p.variationIntensity) || p.variationIntensity < 0.0f ||
        p.variationIntensity > 2.0f)
        return fail("variationIntensity out of [0,2]");
    return true;
}

bool TreeParametersValidator::sanitize(TreeParameters& p, std::string* error) {
    if (!std::isfinite(p.rootRadius) || p.rootRadius <= 0.0f ||
        !std::isfinite(p.crownRadiusXZ) || p.crownRadiusXZ <= 0.0f ||
        !std::isfinite(p.crownRadiusY) || p.crownRadiusY <= 0.0f) {
        if (error) *error = "trunk/crown geometry is non-finite or non-positive";
        return false;
    }
    p.crownCenterY = std::clamp(p.crownCenterY, 0.1f, 8.0f);
    p.crownRadiusXZ = std::clamp(p.crownRadiusXZ, 0.05f, 6.0f);
    p.crownRadiusY = std::clamp(p.crownRadiusY, 0.05f, 6.0f);
    p.crownFlattenZ = std::clamp(p.crownFlattenZ, 0.05f, 4.0f);
    p.crownShellThickness = std::clamp(p.crownShellThickness, 0.02f, 0.95f);
    p.crownEnvelopeVariation = std::clamp(p.crownEnvelopeVariation, 0.0f, 1.0f);
    p.crownAsymmetry = glm::clamp(p.crownAsymmetry, glm::vec2(-1.0f),
                                  glm::vec2(1.0f));
    p.segmentLength = std::clamp(p.segmentLength, 0.01f, 0.5f);
    p.influenceRadius = std::clamp(p.influenceRadius, 0.05f, 12.0f);
    p.killRadius = std::clamp(p.killRadius, 0.02f, p.influenceRadius);
    p.attractorCount = std::clamp(p.attractorCount, 1, 20000);
    p.maxIterations = std::clamp(p.maxIterations, 1, 3000);
    p.maxNodes = std::clamp(p.maxNodes, 2, 12000);
    p.branching.branchAngleDeg = std::clamp(p.branching.branchAngleDeg, 5.0f, 88.0f);
    p.branching.branchAngleVariationDeg =
        std::clamp(p.branching.branchAngleVariationDeg, 0.0f, 40.0f);
    p.branching.branchingFrequency =
        std::clamp(p.branching.branchingFrequency, 0.0f, 1.0f);
    p.branching.splitProbability =
        std::clamp(p.branching.splitProbability, 0.0f, 1.0f);
    p.branching.orderDistributionBias =
        std::clamp(p.branching.orderDistributionBias, -0.5f, 0.5f);
    p.pipeExponent = std::clamp(p.pipeExponent, 1.05f, 5.0f);
    p.minRadius = std::clamp(p.minRadius, 0.0005f, p.rootRadius);
    p.taper = std::clamp(p.taper, 0.5f, 0.999f);
    p.taperRate = std::clamp(p.taperRate, 0.001f, 0.4f);
    p.radiusVariation = std::clamp(p.radiusVariation, 0.0f, 1.0f);
    p.trunkBaseFlare = std::clamp(p.trunkBaseFlare, 0.0f, 1.5f);
    p.trunkFlareHeight = std::clamp(p.trunkFlareHeight, 0.01f, 0.8f);
    p.trunkTwist = std::clamp(p.trunkTwist, 0.0f, 1.5f);
    p.trunkCrossSectionIrregularity =
        std::clamp(p.trunkCrossSectionIrregularity, 0.0f, 1.0f);
    p.trunkButtressCount = std::clamp(p.trunkButtressCount, 0, 12);
    p.trunkClusteredStems = std::clamp(p.trunkClusteredStems, 1, 6);
    p.trunkHollowFraction = std::clamp(p.trunkHollowFraction, 0.0f, 0.85f);
    p.trunkCavityFraction = std::clamp(p.trunkCavityFraction, 0.0f, 0.75f);
    p.trunkKnotTendency = std::clamp(p.trunkKnotTendency, 0.0f, 1.0f);
    p.deadBranchFraction = std::clamp(p.deadBranchFraction, 0.0f, 0.5f);
    p.brokenBranchFraction = std::clamp(p.brokenBranchFraction, 0.0f, 0.5f);
    p.barkRoughness = std::clamp(p.barkRoughness, 0.0f, 1.0f);
    p.barkFissureDepth = std::clamp(p.barkFissureDepth, 0.0f, 1.0f);
    p.barkFissureFrequency = std::clamp(p.barkFissureFrequency, 0.5f, 24.0f);
    p.barkCorkThickness = std::clamp(p.barkCorkThickness, 0.0f, 1.0f);
    p.barkPeeling = std::clamp(p.barkPeeling, 0.0f, 1.0f);
    p.barkPlateScale = std::clamp(p.barkPlateScale, 0.1f, 4.0f);
    p.rootDepth = std::clamp(p.rootDepth, 0.0f, 3.0f);
    p.rootSpread = std::clamp(p.rootSpread, 0.0f, 3.0f);
    p.rootDensity = std::clamp(p.rootDensity, 0.0f, 1.0f);
    p.rootPrimaryCount = std::clamp(p.rootPrimaryCount, 0, 24);
    p.rootSecondaryDensity = std::clamp(p.rootSecondaryDensity, 0.0f, 2.0f);
    p.rootFineDensity = std::clamp(p.rootFineDensity, 0.0f, 2.0f);
    p.rootSurfaceExposure = std::clamp(p.rootSurfaceExposure, 0.0f, 1.0f);
    p.rootButtressFlare = std::clamp(p.rootButtressFlare, 0.0f, 1.5f);
    p.rootButtressHeight = std::clamp(p.rootButtressHeight, 0.0f, 1.0f);
    p.rootRadiusScale = std::clamp(p.rootRadiusScale, 0.1f, 1.5f);
    p.rootTwist = std::clamp(p.rootTwist, 0.0f, 1.5f);
    p.rootDownwardBias = std::clamp(p.rootDownwardBias, 0.0f, 1.0f);
    p.flowerSize = std::clamp(p.flowerSize, 0.0f, 4.0f);
    p.fruitSize = std::clamp(p.fruitSize, 0.0f, 4.0f);
    p.flowerDensity = std::clamp(p.flowerDensity, 0.0f, 1.0f);
    p.fruitDensity = std::clamp(p.fruitDensity, 0.0f, 1.0f);
    p.maxFeatures = std::clamp(p.maxFeatures, 0, 256);
    p.featureClusterRadius = std::clamp(p.featureClusterRadius, 0.0f, 1.0f);
    p.featureHeightFraction = std::clamp(p.featureHeightFraction, 0.0f, 1.0f);
    p.featureMatureStage = std::clamp(p.featureMatureStage, 0,
                                      static_cast<int>(TreeAgeStage::Count) - 1);
    FoliageParameters& f = p.foliage;
    f.density = std::clamp(f.density, 0.0f, 1.0f);
    f.size = std::clamp(f.size, 0.002f, 0.8f);
    f.sizeJitter = std::clamp(f.sizeJitter, 0.0f, 1.0f);
    f.maxClusters = std::clamp(f.maxClusters, 1, 4000);
    f.marginSerration = std::clamp(f.marginSerration, 0.0f, 1.0f);
    f.tipPointedness = std::clamp(f.tipPointedness, 0.0f, 1.0f);
    f.leafCurvature = std::clamp(f.leafCurvature, 0.0f, 1.0f);
    f.midribDepth = std::clamp(f.midribDepth, 0.0f, 1.0f);
    f.veinDensity = std::clamp(f.veinDensity, 0.0f, 1.0f);
    f.compoundLeaflets = std::clamp(f.compoundLeaflets, 1, 32);
    f.innerDensity = std::clamp(f.innerDensity, 0.0f, 2.0f);
    f.outerDensity = std::clamp(f.outerDensity, 0.0f, 2.0f);
    f.sunDensity = std::clamp(f.sunDensity, 0.0f, 2.0f);
    f.shadowDensity = std::clamp(f.shadowDensity, 0.0f, 2.0f);
    f.orientationTilt = std::clamp(f.orientationTilt, -1.5f, 1.5f);
    f.clusterOverlap = std::clamp(f.clusterOverlap, 0.0f, 1.0f);
    f.leafAttachAngleDeg = std::clamp(f.leafAttachAngleDeg, 0.0f, 89.0f);
    f.springDensityScale = std::clamp(f.springDensityScale, 0.0f, 1.0f);
    f.autumnDensityScale = std::clamp(f.autumnDensityScale, 0.0f, 1.0f);
    f.winterDensityScale = std::clamp(f.winterDensityScale, 0.0f, 1.0f);
    p.variationIntensity = std::clamp(p.variationIntensity, 0.0f, 2.0f);
    p.season = static_cast<TreeSeason>(
        std::clamp(static_cast<int>(p.season), 0,
                   static_cast<int>(TreeSeason::Count) - 1));
    p.ageStage = static_cast<TreeAgeStage>(
        std::clamp(static_cast<int>(p.ageStage), 0,
                   static_cast<int>(TreeAgeStage::Count) - 1));
    std::string ignored;
    return validate(p, error ? error : &ignored);
}

} // namespace tree
