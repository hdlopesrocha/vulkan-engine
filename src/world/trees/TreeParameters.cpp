#include "src/world/trees/TreeParameters.hpp"

namespace tree {
namespace {

// Foliage fields that affect cluster placement, axes, half extents, leaf
// silhouette geometry or seasonal pruning. Keep this list in lockstep with
// mixGeometryFoliage() in TreeGenerationConfig.cpp.
bool sameGeometryFoliage(const FoliageParameters& a,
                         const FoliageParameters& b) {
    return a.enabled == b.enabled &&
           a.density == b.density &&
           a.minDepthFraction == b.minDepthFraction &&
           a.minBranchOrder == b.minBranchOrder &&
           a.size == b.size &&
           a.sizeJitter == b.sizeJitter &&
           a.lengthScale == b.lengthScale &&
           a.widthScale == b.widthScale &&
           a.thickness == b.thickness &&
           a.outwardOffset == b.outwardOffset &&
           a.surfaceOnly == b.surfaceOnly &&
           a.surfaceThreshold == b.surfaceThreshold &&
           a.maxClusters == b.maxClusters &&
           a.seed == b.seed &&
           a.architecture == b.architecture &&
           a.distribution == b.distribution &&
           a.whorlCount == b.whorlCount &&
           a.whorlSpacing == b.whorlSpacing &&
           a.alongBranchSpacing == b.alongBranchSpacing &&
           a.clusterRadius == b.clusterRadius &&
           a.clusterGroupCount == b.clusterGroupCount &&
           a.orientationVariation == b.orientationVariation &&
           a.droop == b.droop &&
           a.seasonalDrop == b.seasonalDrop &&
           a.shape == b.shape &&
           a.innerDensity == b.innerDensity &&
           a.outerDensity == b.outerDensity &&
           a.sunDensity == b.sunDensity &&
           a.shadowDensity == b.shadowDensity &&
           a.orientationTilt == b.orientationTilt &&
           a.clusterOverlap == b.clusterOverlap &&
           a.springDensityScale == b.springDensityScale &&
           a.autumnDensityScale == b.autumnDensityScale &&
           a.winterDensityScale == b.winterDensityScale &&
           a.evergreen == b.evergreen;
}

// Foliage material/presentation fields (excluding the geometry-only placement
// and seasonal-pruning fields above). Keep in lockstep with
// mixMaterialFoliage() in TreeGenerationConfig.cpp.
bool sameMaterialFoliage(const FoliageParameters& a,
                         const FoliageParameters& b) {
    return a.materialIndex == b.materialIndex &&
           a.windResponse == b.windResponse &&
           a.autumnColor == b.autumnColor &&
           a.autumnMix == b.autumnMix &&
           a.bump == b.bump &&
           a.bumpFrequency == b.bumpFrequency &&
           a.bumpAmplitude == b.bumpAmplitude &&
           a.bumpRotationDeg == b.bumpRotationDeg &&
           a.primaryColor == b.primaryColor &&
           a.secondaryColor == b.secondaryColor &&
           a.colorNoiseFrequency == b.colorNoiseFrequency &&
           a.colorVariation == b.colorVariation &&
           a.marginSerration == b.marginSerration &&
           a.tipPointedness == b.tipPointedness &&
           a.leafCurvature == b.leafCurvature &&
           a.midribDepth == b.midribDepth &&
           a.veinDensity == b.veinDensity &&
           a.compoundLeaflets == b.compoundLeaflets &&
           a.leafAttachAngleDeg == b.leafAttachAngleDeg &&
           a.youngColor == b.youngColor &&
           a.oldColor == b.oldColor &&
           a.sunColor == b.sunColor &&
           a.shadowColor == b.shadowColor &&
           a.springColor == b.springColor &&
           a.winterColor == b.winterColor;
}

} // namespace

bool TreeParameters::sameGeometry(const TreeParameters& other) const {
    // Identity / lifecycle context that seeds geometry and feature RNG.
    if (species != other.species ||
        ageStage != other.ageStage ||
        generationLod != other.generationLod ||
        season != other.season)
        return false;

    // Crown, attractor distribution and growth configuration.
    if (crownShape != other.crownShape ||
        crownDistribution != other.crownDistribution ||
        !(distributionParams == other.distributionParams) ||
        crownCenterY != other.crownCenterY ||
        crownRadiusXZ != other.crownRadiusXZ ||
        crownRadiusY != other.crownRadiusY ||
        crownFlattenZ != other.crownFlattenZ ||
        crownShellThickness != other.crownShellThickness ||
        crownAsymmetry != other.crownAsymmetry ||
        crownEnvelopeVariation != other.crownEnvelopeVariation ||
        crownDensityDistribution != other.crownDensityDistribution ||
        attractorCount != other.attractorCount ||
        seed != other.seed ||
        influenceRadius != other.influenceRadius ||
        killRadius != other.killRadius ||
        segmentLength != other.segmentLength ||
        upwardBias != other.upwardBias ||
        maxIterations != other.maxIterations ||
        maxNodes != other.maxNodes ||
        !(growth == other.growth) ||
        !(environment == other.environment) ||
        !(branching == other.branching))
        return false;

    // Trunk shape, damage and stem clustering.
    if (trunkInitialHeight != other.trunkInitialHeight ||
        trunkCurvature != other.trunkCurvature ||
        trunkAsymmetry != other.trunkAsymmetry ||
        trunkBranchingHeight != other.trunkBranchingHeight ||
        trunkIrregularity != other.trunkIrregularity ||
        trunkBaseFlare != other.trunkBaseFlare ||
        trunkFlareHeight != other.trunkFlareHeight ||
        trunkTwist != other.trunkTwist ||
        trunkCrossSectionIrregularity != other.trunkCrossSectionIrregularity ||
        trunkButtressCount != other.trunkButtressCount ||
        trunkHollowFraction != other.trunkHollowFraction ||
        trunkCavityFraction != other.trunkCavityFraction ||
        trunkKnotTendency != other.trunkKnotTendency ||
        deadBranchFraction != other.deadBranchFraction ||
        brokenBranchFraction != other.brokenBranchFraction ||
        trunkClusteredStems != other.trunkClusteredStems)
        return false;

    // Roots.
    if (rootsEnabled != other.rootsEnabled ||
        rootArchitecture != other.rootArchitecture ||
        rootMode != other.rootMode ||
        rootDepth != other.rootDepth ||
        rootSpread != other.rootSpread ||
        rootDensity != other.rootDensity ||
        rootPrimaryCount != other.rootPrimaryCount ||
        rootSecondaryDensity != other.rootSecondaryDensity ||
        rootFineDensity != other.rootFineDensity ||
        rootSurfaceExposure != other.rootSurfaceExposure ||
        rootButtressFlare != other.rootButtressFlare ||
        rootButtressHeight != other.rootButtressHeight ||
        rootRadiusScale != other.rootRadiusScale ||
        rootTwist != other.rootTwist ||
        rootDownwardBias != other.rootDownwardBias)
        return false;

    // Reproductive feature presence, placement and geometry. Colours are
    // presentation-only; type/size/season/persistence are dual geometry and
    // material inputs and therefore remain in this comparison.
    if (flowersEnabled != other.flowersEnabled ||
        fruitsEnabled != other.fruitsEnabled ||
        flowerType != other.flowerType ||
        fruitType != other.fruitType ||
        flowerSize != other.flowerSize ||
        fruitSize != other.fruitSize ||
        flowerDensity != other.flowerDensity ||
        fruitDensity != other.fruitDensity ||
        maxFeatures != other.maxFeatures ||
        featureClusterRadius != other.featureClusterRadius ||
        featureHeightFraction != other.featureHeightFraction ||
        flowerSeason != other.flowerSeason ||
        fruitSeason != other.fruitSeason ||
        fruitPersists != other.fruitPersists ||
        featureMatureStage != other.featureMatureStage)
        return false;

    // Branch thickness/taper and geometry-affecting variation.
    if (taperFunction != other.taperFunction ||
        rootRadius != other.rootRadius ||
        taper != other.taper ||
        taperRate != other.taperRate ||
        pipeExponent != other.pipeExponent ||
        minRadius != other.minRadius ||
        branchOrderRadiusScale != other.branchOrderRadiusScale ||
        radiusVariation != other.radiusVariation ||
        individualVariation != other.individualVariation ||
        crownVariation != other.crownVariation ||
        branchVariation != other.branchVariation ||
        foliageVariation != other.foliageVariation ||
        variationIntensity != other.variationIntensity)
        return false;

    // Foliage placement, silhouette and seasonal-pruning geometry.
    if (!sameGeometryFoliage(foliage, other.foliage)) return false;

    // Octree stamping resolution.
    return meshMinSize == other.meshMinSize;
}

bool TreeParameters::sameMaterial(const TreeParameters& other) const {
    // Identity/presentation context plus semantic material identity.
    if (species != other.species ||
        ageStage != other.ageStage ||
        season != other.season ||
        !(materials == other.materials))
        return false;

    // Legacy bark identity and appearance.
    if (barkType != other.barkType ||
        barkRoughness != other.barkRoughness ||
        barkFissureDepth != other.barkFissureDepth ||
        barkFissureFrequency != other.barkFissureFrequency ||
        barkCorkThickness != other.barkCorkThickness ||
        barkPeeling != other.barkPeeling ||
        barkPlateScale != other.barkPlateScale ||
        barkPrimaryColor != other.barkPrimaryColor ||
        barkSecondaryColor != other.barkSecondaryColor ||
        barkMaterialBase != other.barkMaterialBase)
        return false;

    if (!sameMaterialFoliage(foliage, other.foliage)) return false;

    // Feature presentation, including dual geometry/material properties.
    return flowersEnabled == other.flowersEnabled &&
           fruitsEnabled == other.fruitsEnabled &&
           flowerType == other.flowerType &&
           fruitType == other.fruitType &&
           flowerColor == other.flowerColor &&
           fruitColor == other.fruitColor &&
           flowerSize == other.flowerSize &&
           fruitSize == other.fruitSize &&
           flowerSeason == other.flowerSeason &&
           fruitSeason == other.fruitSeason &&
           fruitPersists == other.fruitPersists;
}

bool TreeParameters::sameLight(const TreeParameters& other) const {
    return emitLight == other.emitLight &&
           lightColor == other.lightColor &&
           lightIntensity == other.lightIntensity &&
           lightRange == other.lightRange &&
           lightGlow == other.lightGlow;
}

} // namespace tree
