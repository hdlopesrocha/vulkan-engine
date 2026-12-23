#include "src/world/trees/species/TreeSpeciesRegistry.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace tree {
namespace {

TreeAgeProfile ageProfile(float overall, float trunkHeight, float trunkRadius,
                          float crownCenter, float crownWidth,
                          float crownHeight, float crownDepth,
                          float branchLength, float branchAngle,
                          float growthIterations, float attractorCount,
                          float foliageDensity, float foliageSize,
                          float gravity, float apicalDominance,
                          int maxBranchOrderDelta) {
    TreeAgeProfile a;
    a.overallScale = overall;
    a.trunkHeightScale = trunkHeight;
    a.trunkRadiusScale = trunkRadius;
    a.crownCenterScale = crownCenter;
    a.crownWidthScale = crownWidth;
    a.crownHeightScale = crownHeight;
    a.crownDepthScale = crownDepth;
    a.branchLengthScale = branchLength;
    a.branchAngleScale = branchAngle;
    a.growthIterationScale = growthIterations;
    a.attractorCountScale = attractorCount;
    a.foliageDensityScale = foliageDensity;
    a.foliageSizeScale = foliageSize;
    a.gravityScale = gravity;
    a.apicalDominanceScale = apicalDominance;
    a.maxBranchOrderDelta = maxBranchOrderDelta;
    return a;
}

enum class AgeStyle { Broadleaf, Conifer, Shrub, Gnarled, FastTall, Tropical };

std::array<TreeAgeProfile, kTreeAgeStageCount> makeAges(AgeStyle style) {
    std::array<TreeAgeProfile, kTreeAgeStageCount> ages = {
        ageProfile(0.42f, 0.45f, 0.32f, 0.55f, 0.48f, 0.52f, 0.95f,
                   0.52f, 0.78f, 0.45f, 0.42f, 0.45f, 0.68f, 0.60f,
                   1.12f, -2),
        ageProfile(0.72f, 0.75f, 0.64f, 0.85f, 0.76f, 0.80f, 1.0f,
                   0.90f, 0.92f, 0.76f, 0.75f, 0.80f, 0.86f, 0.85f,
                   1.05f, -1),
        ageProfile(1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                   1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f,
                   1.0f, 0),
        ageProfile(1.12f, 1.03f, 1.38f, 1.02f, 1.14f, 1.05f, 1.0f,
                   1.07f, 1.04f, 1.05f, 1.15f, 1.03f, 1.06f, 1.08f,
                   0.90f, 1),
        ageProfile(1.20f, 1.04f, 1.78f, 0.98f, 1.24f, 1.10f, 1.0f,
                   1.10f, 1.08f, 1.10f, 1.22f, 1.00f, 1.08f, 1.18f,
                   0.80f, 1),
    };
    const std::array<float, kTreeAgeStageCount> flare{0.12f, 0.50f, 1.0f, 1.45f, 1.85f};
    const std::array<float, kTreeAgeStageCount> barkScale{0.35f, 0.65f, 1.0f, 1.38f, 1.80f};
    const std::array<float, kTreeAgeStageCount> exposure{0.08f, 0.35f, 1.0f, 1.65f, 2.25f};
    const std::array<float, kTreeAgeStageCount> rootSpread{0.45f, 0.74f, 1.0f, 1.22f, 1.38f};
    const std::array<float, kTreeAgeStageCount> rootDepth{0.45f, 0.74f, 1.0f, 1.12f, 1.20f};
    const std::array<float, kTreeAgeStageCount> dead{0.0f, 0.20f, 1.0f, 1.90f, 2.70f};
    const std::array<float, kTreeAgeStageCount> broken{0.0f, 0.15f, 1.0f, 1.80f, 2.55f};
    const std::array<float, kTreeAgeStageCount> hollow{0.0f, 0.0f, 1.0f, 2.0f, 2.85f};
    const std::array<float, kTreeAgeStageCount> cavity{0.0f, 0.0f, 1.0f, 2.0f, 2.80f};
    const std::array<float, kTreeAgeStageCount> irregular{0.40f, 0.72f, 1.0f, 1.36f, 1.74f};
    const std::array<float, kTreeAgeStageCount> feature{0.0f, 0.25f, 1.0f, 1.05f, 0.88f};
    const std::array<float, kTreeAgeStageCount> twist{0.35f, 0.72f, 1.0f, 1.38f, 1.88f};
    const std::array<float, kTreeAgeStageCount> ageShift{0.0f, 0.18f, 0.45f, 0.74f, 0.92f};
    for (std::size_t i = 0; i < ages.size(); ++i) {
        ages[i].trunkFlareScale = flare[i];
        ages[i].barkRugosityScale = barkScale[i];
        ages[i].rootExposureScale = exposure[i];
        ages[i].rootSpreadScale = rootSpread[i];
        ages[i].rootDepthScale = rootDepth[i];
        ages[i].deadBranchScale = dead[i];
        ages[i].brokenBranchScale = broken[i];
        ages[i].hollowScale = hollow[i];
        ages[i].cavityScale = cavity[i];
        ages[i].crownIrregularityScale = irregular[i];
        ages[i].featureScale = feature[i];
        ages[i].branchTwistScale = twist[i];
        ages[i].foliageAgeShift = ageShift[i];
    }
    switch (style) {
        case AgeStyle::Conifer:
            ages[0].overallScale = 0.46f;
            ages[0].trunkHeightScale = 0.52f;
            ages[0].trunkRadiusScale = 0.34f;
            ages[0].crownWidthScale = 0.34f;
            ages[0].crownHeightScale = 0.54f;
            ages[0].apicalDominanceScale = 1.25f;
            ages[1].crownWidthScale = 0.58f;
            ages[1].apicalDominanceScale = 1.12f;
            ages[3].trunkRadiusScale = 1.32f;
            ages[3].crownWidthScale = 1.10f;
            ages[4].trunkRadiusScale = 1.58f;
            ages[4].crownWidthScale = 1.16f;
            ages[4].crownHeightScale = 1.06f;
            ages[4].apicalDominanceScale = 0.72f;
            for (auto& a : ages) a.branchAngleScale *= 0.90f;
            break;
        case AgeStyle::Shrub:
            ages[0].overallScale = 0.48f;
            ages[0].trunkHeightScale = 0.55f;
            ages[0].trunkRadiusScale = 0.36f;
            ages[0].crownWidthScale = 0.55f;
            ages[1].overallScale = 0.75f;
            ages[1].crownWidthScale = 0.82f;
            ages[3].overallScale = 1.12f;
            ages[3].trunkHeightScale = 1.04f;
            ages[3].trunkRadiusScale = 1.35f;
            ages[3].crownWidthScale = 1.18f;
            ages[4].trunkHeightScale = 1.06f;
            ages[4].trunkRadiusScale = 1.65f;
            ages[4].crownWidthScale = 1.32f;
            break;
        case AgeStyle::Gnarled:
            ages[0].overallScale = 0.45f;
            ages[0].trunkHeightScale = 0.50f;
            ages[0].trunkRadiusScale = 0.35f;
            ages[0].crownWidthScale = 0.50f;
            ages[1].overallScale = 0.74f;
            ages[1].trunkRadiusScale = 0.64f;
            ages[1].crownWidthScale = 0.78f;
            ages[3].trunkRadiusScale = 1.50f;
            ages[3].crownWidthScale = 1.16f;
            ages[4].trunkRadiusScale = 1.95f;
            ages[4].crownWidthScale = 1.28f;
            ages[4].foliageDensityScale = 0.90f;
            for (auto& a : ages) {
                a.trunkFlareScale *= 1.18f;
                a.branchTwistScale *= 1.22f;
                a.crownIrregularityScale *= 1.12f;
            }
            ages[3].deadBranchScale = 2.10f;
            ages[4].deadBranchScale = 2.95f;
            ages[3].brokenBranchScale = 1.95f;
            ages[4].brokenBranchScale = 2.75f;
            ages[4].hollowScale = 3.10f;
            ages[4].cavityScale = 3.00f;
            ages[3].rootExposureScale = 1.80f;
            ages[4].rootExposureScale = 2.45f;
            break;
        case AgeStyle::FastTall:
            ages[0].overallScale = 0.46f;
            ages[0].trunkHeightScale = 0.56f;
            ages[0].trunkRadiusScale = 0.30f;
            ages[0].crownWidthScale = 0.34f;
            ages[0].crownHeightScale = 0.58f;
            ages[1].crownWidthScale = 0.60f;
            ages[3].trunkRadiusScale = 1.34f;
            ages[3].crownWidthScale = 1.16f;
            ages[3].crownHeightScale = 1.06f;
            ages[4].trunkRadiusScale = 1.60f;
            ages[4].crownWidthScale = 1.32f;
            ages[4].crownHeightScale = 1.10f;
            for (auto& a : ages) a.growthIterationScale *= 1.06f;
            break;
        case AgeStyle::Tropical:
            ages[0].overallScale = 0.50f;
            ages[0].trunkHeightScale = 0.56f;
            ages[0].trunkRadiusScale = 0.36f;
            ages[0].crownWidthScale = 0.42f;
            ages[0].crownHeightScale = 0.56f;
            ages[0].foliageSizeScale = 0.74f;
            ages[1].overallScale = 0.76f;
            ages[1].crownWidthScale = 0.76f;
            ages[3].trunkRadiusScale = 1.40f;
            ages[3].crownWidthScale = 1.16f;
            ages[4].trunkRadiusScale = 1.68f;
            ages[4].crownWidthScale = 1.28f;
            ages[4].foliageDensityScale = 0.94f;
            break;
        case AgeStyle::Broadleaf:
        default:
            break;
    }
    return ages;
}

FoliageParameters broadleafFoliage(glm::vec3 primary, glm::vec3 secondary,
                                   float density = 0.85f,
                                   int maxClusters = 240) {
    FoliageParameters f;
    f.enabled = true;
    f.architecture = FoliageArchitecture::Broadleaf;
    f.distribution = FoliageDistributionMode::Terminal;
    f.density = density;
    f.minDepthFraction = 0.52f;
    f.minBranchOrder = 1;
    f.size = 0.050f;
    f.sizeJitter = 0.35f;
    f.lengthScale = 1.35f;
    f.widthScale = 1.00f;
    f.thickness = 0.50f;
    f.outwardOffset = 0.035f;
    f.surfaceOnly = true;
    f.surfaceThreshold = 0.46f;
    f.maxClusters = maxClusters;
    f.shape = FoliageShape::Elliptic;
    f.bump = FoliageBump::Perlin;
    f.bumpFrequency = 6.0f;
    f.bumpAmplitude = 0.22f;
    f.primaryColor = primary;
    f.secondaryColor = secondary;
    f.colorNoiseFrequency = 2.4f;
    f.colorVariation = 0.58f;
    f.windResponse = 1.0f;
    f.youngColor = primary * 1.20f + glm::vec3(0.02f, 0.03f, 0.01f);
    f.oldColor = secondary;
    f.sunColor = secondary * 1.10f;
    f.shadowColor = primary * 0.62f;
    f.springColor = primary * 1.25f + glm::vec3(0.03f, 0.04f, 0.01f);
    f.winterColor = primary * 0.85f;
    return f;
}

FoliageParameters needleFoliage(glm::vec3 primary, glm::vec3 secondary,
                                FoliageDistributionMode distribution,
                                float density = 0.90f,
                                int maxClusters = 220) {
    FoliageParameters f = broadleafFoliage(primary, secondary, density, maxClusters);
    f.architecture = FoliageArchitecture::Needles;
    f.distribution = distribution;
    f.shape = FoliageShape::Needle;
    f.minDepthFraction = 0.34f;
    f.minBranchOrder = 1;
    f.size = 0.058f;
    f.sizeJitter = 0.28f;
    f.lengthScale = 2.05f;
    f.widthScale = 1.18f;
    f.thickness = 0.68f;
    f.outwardOffset = 0.025f;
    f.surfaceOnly = false;
    f.bump = FoliageBump::Perlin;
    f.bumpFrequency = 9.0f;
    f.bumpAmplitude = 0.26f;
    f.bumpRotationDeg = 90.0f;
    f.whorlCount = 5;
    f.whorlSpacing = 0.11f;
    f.alongBranchSpacing = 0.07f;
    f.windResponse = 0.70f;
    f.evergreen = true;
    f.tipPointedness = 0.85f;
    f.leafCurvature = 0.35f;
    return f;
}

TreeSpeciesProfile baseProfile(TreeSpeciesId id) {
    TreeSpeciesProfile p;
    p.id = id;
    p.ages = makeAges(AgeStyle::Broadleaf);
    p.foliage = broadleafFoliage(glm::vec3(0.12f, 0.36f, 0.07f),
                                 glm::vec3(0.38f, 0.60f, 0.12f));
    p.growth.strategy = TreeGrowthStrategy::SpaceColonization;
    p.growth.influenceRadius = 0.42f;
    p.growth.killRadius = 0.16f;
    p.growth.segmentLength = 0.15f;
    p.growth.upwardBias = 0.06f;
    p.growth.attractorWeight = 1.0f;
    p.branching.maxBranchOrder = 6;
    p.branching.branchingFrequency = 0.92f;
    p.branching.branchAngleDeg = 46.0f;
    p.branching.branchAngleVariationDeg = 12.0f;
    p.branching.branchCurvature = 0.12f;
    p.branching.branchLengthScale = 1.0f;
    p.branching.branchLengthVariation = 0.08f;
    p.branching.apicalDominance = 0.15f;
    p.branching.lateralBranching = 1.0f;
    p.branching.splitProbability = 0.0f;
    p.thickness.taperFunction = TaperFunction::PipeModel;
    p.thickness.rootRadius = 0.050f;
    p.thickness.minimumRadius = 0.016f;
    p.thickness.pipeExponent = 2.35f;
    p.thickness.taper = 0.968f;
    p.thickness.taperRate = 0.06f;
    p.trunk.initialRadius = p.thickness.rootRadius;
    p.trunk.taper = p.thickness.taper;
    p.trunk.initialHeight = 0.0f;
    p.variation.seed = 42;
    p.variation.individualVariation = 0.12f;
    p.variation.crownVariation = 0.22f;
    p.variation.branchVariation = 0.18f;
    p.variation.foliageVariation = 0.18f;
    p.variation.rootVariation = 0.16f;
    p.variation.barkVariation = 0.12f;
    p.variation.damageVariation = 0.10f;
    p.variation.featureVariation = 0.16f;
    p.botanical.habit = "deciduous tree";
    return p;
}

void setBotanical(TreeSpeciesProfile& p, const char* family, const char* genus,
                  const char* habit, bool evergreen, float minH, float maxH,
                  int lifespan, bool autumn, glm::vec3 autumnColor,
                  bool edible, bool wind, const char* notes) {
    p.botanical.family = family;
    p.botanical.genus = genus;
    p.botanical.habit = habit;
    p.botanical.evergreen = evergreen;
    p.botanical.matureHeightMin = minH;
    p.botanical.matureHeightMax = maxH;
    p.botanical.lifespanYears = lifespan;
    p.botanical.colourfulAutumn = autumn;
    p.botanical.autumnColor = autumnColor;
    p.botanical.edibleFruit = edible;
    p.botanical.windPollinated = wind;
    p.botanical.notes = notes;
    p.foliage.evergreen = evergreen;
    // Evergreens keep a winter canopy; deciduous profiles drop leaves in the
    // winter state (individual species may override this for marcescent or
    // tropical foliage after calling setBotanical()).
    p.foliage.winterDensityScale = evergreen ? 0.72f : 0.0f;
}

void setFeatures(TreeSpeciesProfile& p, bool flowers, bool fruits,
                 BotanicalFeatureType flowerType, BotanicalFeatureType fruitType,
                 glm::vec3 flowerColor, glm::vec3 fruitColor,
                 float flowerSize, float fruitSize,
                 float flowerDensity, float fruitDensity,
                 TreeSeason flowerSeason, TreeSeason fruitSeason,
                 float clusterRadius, float heightFraction, int maxFeatures,
                 int matureAge, bool persists, bool dioecious = false,
                 bool female = true) {
    p.features.flowersEnabled = flowers;
    p.features.fruitsEnabled = fruits;
    p.features.flowerType = flowerType;
    p.features.fruitType = fruitType;
    p.features.flowerColor = flowerColor;
    p.features.fruitColor = fruitColor;
    p.features.flowerSize = flowerSize;
    p.features.fruitSize = fruitSize;
    p.features.flowerDensity = flowerDensity;
    p.features.fruitDensity = fruitDensity;
    p.features.flowerSeason = flowerSeason;
    p.features.fruitSeason = fruitSeason;
    p.features.clusterRadius = clusterRadius;
    p.features.heightFraction = heightFraction;
    p.features.maxFeatures = maxFeatures;
    p.features.matureAgeStage = matureAge;
    p.features.fruitPersists = persists;
    p.features.dioecious = dioecious;
    p.features.female = female;
}

void setTrunk(TreeSpeciesProfile& p, float height, float curvature, float asym,
              float branchH, float irregularity, float flare, float flareH,
              float twist, float cross, int buttress, float dead, float broken,
              float hollow, float cavity, float knot) {
    p.trunk.initialHeight = height;
    p.trunk.curvature = curvature;
    p.trunk.asymmetry = asym;
    p.trunk.branchingHeight = branchH;
    p.trunk.irregularity = irregularity;
    p.trunk.baseFlare = flare;
    p.trunk.flareHeight = flareH;
    p.trunk.twist = twist;
    p.trunk.crossSectionIrregularity = cross;
    p.trunk.buttressCount = buttress;
    p.trunk.deadBranchFraction = dead;
    p.trunk.brokenBranchFraction = broken;
    p.trunk.hollowFraction = hollow;
    p.trunk.cavityFraction = cavity;
    p.trunk.knotTendency = knot;
}

void setBark(TreeSpeciesProfile& p, BarkType type, glm::vec3 first,
             glm::vec3 second, float rough, float depth, float freq, float plate,
             float cork, float peel, float twist, float knot, int base) {
    p.bark.type = type;
    p.bark.primaryColor = first;
    p.bark.secondaryColor = second;
    p.bark.roughness = rough;
    p.bark.fissureDepth = depth;
    p.bark.fissureFrequency = freq;
    p.bark.plateScale = plate;
    p.bark.corkThickness = cork;
    p.bark.peeling = peel;
    p.bark.twist = twist;
    p.bark.knotTendency = knot;
    p.bark.materialBase = base;
}

void setRoots(TreeSpeciesProfile& p, RootArchitecture arch, RootMode mode,
              float depth, float spread, float density, int primary,
              float secondary, float fine, float exposure, float buttressFlare,
              float buttressHeight, float radiusScale, float twist, float down) {
    p.roots.enabled = true;
    p.roots.architecture = arch;
    p.roots.mode = mode;
    p.roots.depth = depth;
    p.roots.spread = spread;
    p.roots.density = density;
    p.roots.primaryCount = primary;
    p.roots.secondaryDensity = secondary;
    p.roots.fineDensity = fine;
    p.roots.surfaceExposure = exposure;
    p.roots.buttressFlare = buttressFlare;
    p.roots.buttressHeight = buttressHeight;
    p.roots.radiusScale = radiusScale;
    p.roots.twist = twist;
    p.roots.downwardBias = down;
}

void setCrown(TreeSpeciesProfile& p, CrownShape shape, float cy, float width,
              float height, float depth, float ax, float az, float env,
              int attractors) {
    p.crown.shape = shape;
    p.crown.centerY = cy;
    p.crown.width = width;
    p.crown.height = height;
    p.crown.depth = depth;
    p.crown.asymmetryX = ax;
    p.crown.asymmetryZ = az;
    p.crown.envelopeVariation = env;
    p.crown.attractorCount = attractors;
}

void setGrowth(TreeSpeciesProfile& p, TreeGrowthStrategy strategy, float infl,
               float kill, float seg, float up, float gravity = 0.0f,
               float photo = 0.0f, float comp = 0.0f, float dirW = 0.0f,
               float spDirW = 0.0f, glm::vec3 dir = {0.0f, 1.0f, 0.0f}) {
    p.growth.strategy = strategy;
    p.growth.influenceRadius = infl;
    p.growth.killRadius = kill;
    p.growth.segmentLength = seg;
    p.growth.upwardBias = up;
    p.growth.gravity = gravity;
    p.growth.phototropism = photo;
    p.growth.competitionWeight = comp;
    p.growth.directionalWeight = dirW;
    p.growth.speciesDirectionWeight = spDirW;
    p.growth.direction = dir;
}

void setBranching(TreeSpeciesProfile& p, int maxOrder, float freq, float angle,
                  float variation, float curvature, float length,
                  float lengthVar, float apical, float lateral, float split) {
    p.branching.maxBranchOrder = maxOrder;
    p.branching.branchingFrequency = freq;
    p.branching.branchAngleDeg = angle;
    p.branching.branchAngleVariationDeg = variation;
    p.branching.branchCurvature = curvature;
    p.branching.branchLengthScale = length;
    p.branching.branchLengthVariation = lengthVar;
    p.branching.apicalDominance = apical;
    p.branching.lateralBranching = lateral;
    p.branching.splitProbability = split;
}

void setThickness(TreeSpeciesProfile& p, TaperFunction fn, float rootRadius,
                  float minRadius, float pipeExponent, float taper,
                  float taperRate = 0.06f) {
    p.thickness.taperFunction = fn;
    p.thickness.rootRadius = rootRadius;
    p.thickness.minimumRadius = minRadius;
    p.thickness.pipeExponent = pipeExponent;
    p.thickness.taper = taper;
    p.thickness.taperRate = taperRate;
    p.trunk.initialRadius = rootRadius;
    p.trunk.taper = taper;
}

void setFoliageMorph(TreeSpeciesProfile& p, FoliageArchitecture arch,
                     FoliageDistributionMode dist, FoliageShape shape,
                     float density, float size, int maxClusters, float minDepth,
                     int minOrder, float lengthScale, float widthScale,
                     float thickness, float serration, float tip,
                     float curvature, float midrib, float veinDensity,
                     float inner, float outer, float sun, float shadow,
                     float droop = 0.0f) {
    FoliageParameters& f = p.foliage;
    f.architecture = arch;
    f.distribution = dist;
    f.shape = shape;
    f.density = density;
    f.size = size;
    f.maxClusters = maxClusters;
    f.minDepthFraction = minDepth;
    f.minBranchOrder = minOrder;
    f.lengthScale = lengthScale;
    f.widthScale = widthScale;
    f.thickness = thickness;
    f.marginSerration = serration;
    f.tipPointedness = tip;
    f.leafCurvature = curvature;
    f.midribDepth = midrib;
    f.veinDensity = veinDensity;
    f.innerDensity = inner;
    f.outerDensity = outer;
    f.sunDensity = sun;
    f.shadowDensity = shadow;
    f.droop = droop;
}

std::array<TreeSpeciesProfile, kTreeSpeciesCount> buildProfiles() {
    std::array<TreeSpeciesProfile, kTreeSpeciesCount> profiles{};

    auto set = [&](TreeSpeciesId id, TreeSpeciesProfile p) {
        p.id = id;
        // Profile blocks assign FoliageParameters after setBotanical(); keep
        // the species' evergreen/winter behavior authoritative while
        // preserving explicit marcescent/tropical winter overrides.
        if (p.botanical.evergreen) {
            p.foliage.evergreen = true;
            if (p.foliage.winterDensityScale < 0.65f)
                p.foliage.winterDensityScale = 0.72f;
        } else {
            p.foliage.evergreen = false;
            if (std::fabs(p.foliage.winterDensityScale - 0.12f) < 1.0e-4f)
                p.foliage.winterDensityScale = 0.0f;
        }
        profiles[static_cast<std::size_t>(id)] = std::move(p);
    };

    // 1. Cork Oak (Quercus suber)
    {
        auto p = baseProfile(TreeSpeciesId::CorkOak);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Fagaceae", "Quercus", "evergreen broadleaf oak", true,
                     10.0f, 20.0f, 250, false, {0.34f, 0.30f, 0.16f}, true, true,
                     "Cork oak woodland; spongy fissured cork, leathery leaves, autumn acorns.");
        setTrunk(p, 0.86f, 0.12f, 0.04f, 0.58f, 1.1f, 0.45f, 0.22f, 0.18f, 0.35f, 6, 0.05f, 0.04f, 0.25f, 0.30f, 0.35f);
        setBark(p, BarkType::Cork, {0.42f, 0.36f, 0.30f}, {0.25f, 0.19f, 0.15f}, 0.85f, 0.72f, 3.5f, 1.4f, 0.85f, 0.15f, 0.22f, 0.35f, 30);
        setRoots(p, RootArchitecture::Buttress, RootMode::Both, 0.42f, 0.98f, 0.65f, 7, 0.85f, 0.55f, 0.45f, 0.55f, 0.30f, 0.55f, 0.35f, 0.45f);
        setCrown(p, CrownShape::Ellipsoid, 1.26f, 0.92f, 0.66f, 1.0f, 0.06f, -0.03f, 0.14f, 1100);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.46f, 0.16f, 0.060f, 0.03f);
        setBranching(p, 6, 0.90f, 52.0f, 16.0f, 0.22f, 1.05f, 0.10f, 0.10f, 1.15f, 0.10f);
        setThickness(p, TaperFunction::PipeModel, 0.105f, 0.011f, 2.40f, 0.968f);
        p.foliage = broadleafFoliage({0.10f, 0.30f, 0.06f}, {0.33f, 0.51f, 0.12f}, 0.86f, 280);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Terminal, FoliageShape::Elliptic, 0.86f, 0.048f, 280, 0.68f, 2, 1.30f, 0.95f, 0.50f, 0.15f, 0.25f, 0.25f, 0.35f, 0.40f, 0.78f, 1.18f, 1.20f, 0.72f);
        p.foliage.autumnMix = 0.22f;
        p.foliage.autumnColor = {0.36f, 0.30f, 0.12f};
        p.foliage.bumpFrequency = 7.0f;
        p.foliage.bumpAmplitude = 0.20f;
        p.foliage.seed = 11;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Acorn, {0.58f, 0.54f, 0.24f}, {0.42f, 0.29f, 0.12f}, 0.55f, 0.95f, 0.22f, 0.38f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.60f, 36, 2, false);
        set(TreeSpeciesId::CorkOak, std::move(p));
    }

    // 2. Holm Oak (Quercus ilex)
    {
        auto p = baseProfile(TreeSpeciesId::HolmOak);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Fagaceae", "Quercus", "evergreen broadleaf oak", true,
                     8.0f, 16.0f, 300, false, {0.32f, 0.27f, 0.14f}, true, true,
                     "Dense rounded Mediterranean holm oak; small dark leathery leaves, acorns.");
        setTrunk(p, 0.75f, 0.09f, 0.03f, 0.50f, 1.0f, 0.25f, 0.18f, 0.12f, 0.22f, 4, 0.04f, 0.03f, 0.18f, 0.25f, 0.22f);
        setBark(p, BarkType::Fissured, {0.25f, 0.24f, 0.22f}, {0.13f, 0.12f, 0.11f}, 0.78f, 0.62f, 4.0f, 1.0f, 0.05f, 0.10f, 0.10f, 0.22f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.50f, 0.78f, 0.55f, 5, 0.72f, 0.5f, 0.22f, 0.25f, 0.18f, 0.42f, 0.25f, 0.55f);
        setCrown(p, CrownShape::Ellipsoid, 1.18f, 0.82f, 0.70f, 0.96f, -0.03f, 0.02f, 0.12f, 1300);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.44f, 0.15f, 0.058f, 0.02f);
        setBranching(p, 6, 0.88f, 48.0f, 14.0f, 0.18f, 0.98f, 0.08f, 0.16f, 1.25f, 0.05f);
        setThickness(p, TaperFunction::PipeModel, 0.090f, 0.010f, 2.30f, 0.968f);
        p.foliage = broadleafFoliage({0.08f, 0.28f, 0.055f}, {0.28f, 0.47f, 0.10f}, 0.94f, 260);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Elliptic, 0.94f, 0.042f, 260, 0.58f, 2, 1.20f, 0.75f, 0.48f, 0.25f, 0.20f, 0.35f, 0.40f, 0.50f, 0.85f, 1.12f, 1.18f, 0.68f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.16f;
        p.foliage.autumnMix = 0.15f;
        p.foliage.autumnColor = {0.30f, 0.26f, 0.12f};
        p.foliage.seed = 13;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Acorn, {0.55f, 0.52f, 0.26f}, {0.38f, 0.26f, 0.10f}, 0.50f, 0.85f, 0.20f, 0.35f, TreeSeason::Spring, TreeSeason::Autumn, 0.11f, 0.58f, 32, 2, false);
        set(TreeSpeciesId::HolmOak, std::move(p));
    }

    // 3. English Oak / Pedunculate Oak (Quercus robur)
    {
        auto p = baseProfile(TreeSpeciesId::PedunculateOak);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Fagaceae", "Quercus", "deciduous broad spreading oak", false,
                     15.0f, 35.0f, 500, true, {0.55f, 0.34f, 0.08f}, true, true,
                     "Broad spreading lowland oak; lobed leaves, heavy limbs, autumn acorns.");
        setTrunk(p, 1.08f, 0.14f, 0.03f, 0.74f, 1.0f, 0.40f, 0.20f, 0.15f, 0.28f, 5, 0.05f, 0.04f, 0.25f, 0.30f, 0.30f);
        setBark(p, BarkType::Fissured, {0.31f, 0.26f, 0.20f}, {0.17f, 0.14f, 0.11f}, 0.82f, 0.75f, 3.6f, 1.1f, 0.05f, 0.08f, 0.14f, 0.30f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.52f, 0.95f, 0.58f, 6, 0.80f, 0.55f, 0.32f, 0.30f, 0.20f, 0.48f, 0.30f, 0.50f);
        setCrown(p, CrownShape::Ellipsoid, 1.48f, 1.04f, 0.74f, 1.0f, 0.02f, -0.02f, 0.16f, 1400);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.50f, 0.17f, 0.062f, 0.05f);
        setBranching(p, 7, 0.90f, 56.0f, 18.0f, 0.20f, 1.12f, 0.10f, 0.20f, 1.20f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.095f, 0.012f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.12f, 0.38f, 0.07f}, {0.42f, 0.64f, 0.14f}, 0.82f, 300);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Lobed, 0.82f, 0.054f, 300, 0.48f, 1, 1.45f, 1.10f, 0.50f, 0.35f, 0.20f, 0.20f, 0.50f, 0.60f, 0.80f, 1.15f, 1.20f, 0.70f, 0.10f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.17f;
        p.foliage.autumnMix = 0.78f;
        p.foliage.autumnColor = {0.58f, 0.36f, 0.08f};
        p.foliage.seed = 17;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Acorn, {0.62f, 0.58f, 0.25f}, {0.44f, 0.30f, 0.11f}, 0.55f, 1.0f, 0.22f, 0.42f, TreeSeason::Spring, TreeSeason::Autumn, 0.13f, 0.58f, 40, 2, false);
        set(TreeSpeciesId::PedunculateOak, std::move(p));
    }

    // 4. Maritime Pine (Pinus pinaster)
    {
        auto p = baseProfile(TreeSpeciesId::MaritimePine);
        p.ages = makeAges(AgeStyle::Conifer);
        setBotanical(p, "Pinaceae", "Pinus", "evergreen conifer", true,
                     15.0f, 35.0f, 200, false, {0.36f, 0.30f, 0.14f}, false, true,
                     "Tall Atlantic pine; long paired needles, scaly plate bark, persistent cones.");
        setTrunk(p, 1.25f, 0.05f, 0.02f, 0.88f, 0.9f, 0.18f, 0.16f, 0.08f, 0.18f, 2, 0.04f, 0.04f, 0.20f, 0.24f, 0.20f);
        setBark(p, BarkType::ScalyPlates, {0.42f, 0.29f, 0.21f}, {0.20f, 0.14f, 0.11f}, 0.80f, 0.70f, 2.5f, 1.3f, 0.0f, 0.12f, 0.10f, 0.18f, 31);
        setRoots(p, RootArchitecture::Taproot, RootMode::Both, 0.68f, 0.58f, 0.52f, 5, 0.62f, 0.40f, 0.10f, 0.20f, 0.14f, 0.46f, 0.18f, 0.68f);
        setCrown(p, CrownShape::Cone, 1.62f, 0.54f, 0.82f, 1.0f, 0.02f, -0.02f, 0.10f, 900);
        setGrowth(p, TreeGrowthStrategy::Phototropic, 0.38f, 0.18f, 0.065f, 0.20f, 0.05f, 0.25f);
        setBranching(p, 5, 0.78f, 42.0f, 11.0f, 0.10f, 0.90f, 0.07f, 0.55f, 0.95f, 0.04f);
        setThickness(p, TaperFunction::PipeModel, 0.070f, 0.010f, 2.40f, 0.968f);
        p.foliage = needleFoliage({0.06f, 0.24f, 0.055f}, {0.18f, 0.40f, 0.09f}, FoliageDistributionMode::Whorl, 0.88f, 220);
        setFoliageMorph(p, FoliageArchitecture::Needles, FoliageDistributionMode::Whorl, FoliageShape::Needle, 0.88f, 0.058f, 220, 0.34f, 1, 2.15f, 1.12f, 0.68f, 0.0f, 0.85f, 0.35f, 0.0f, 0.0f, 0.75f, 1.15f, 1.25f, 0.65f, 0.12f);
        p.foliage.whorlCount = 6;
        p.foliage.whorlSpacing = 0.075f;
        p.foliage.seed = 23;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::PineCone, {0.84f, 0.72f, 0.26f}, {0.44f, 0.30f, 0.16f}, 0.45f, 1.10f, 0.20f, 0.42f, TreeSeason::Spring, TreeSeason::Autumn, 0.10f, 0.55f, 30, 2, true);
        set(TreeSpeciesId::MaritimePine, std::move(p));
    }

    // 5. Stone Pine (Pinus pinea)
    {
        auto p = baseProfile(TreeSpeciesId::StonePine);
        p.ages = makeAges(AgeStyle::Conifer);
        setBotanical(p, "Pinaceae", "Pinus", "evergreen umbrella pine", true,
                     12.0f, 25.0f, 250, false, {0.38f, 0.31f, 0.15f}, true, true,
                     "Umbrella-crowned Mediterranean pine; tall bare trunk, large persistent cones.");
        setTrunk(p, 1.22f, 0.08f, 0.02f, 0.98f, 1.0f, 0.22f, 0.17f, 0.10f, 0.20f, 3, 0.05f, 0.04f, 0.22f, 0.28f, 0.24f);
        setBark(p, BarkType::ScalyPlates, {0.40f, 0.31f, 0.23f}, {0.19f, 0.15f, 0.12f}, 0.78f, 0.65f, 2.8f, 1.35f, 0.0f, 0.10f, 0.12f, 0.22f, 31);
        setRoots(p, RootArchitecture::Taproot, RootMode::Both, 0.72f, 0.85f, 0.55f, 6, 0.70f, 0.45f, 0.14f, 0.25f, 0.16f, 0.50f, 0.22f, 0.64f);
        setCrown(p, CrownShape::Umbrella, 1.72f, 1.08f, 0.44f, 1.0f, 0.03f, 0.02f, 0.12f, 1100);
        p.crown.flattening = 0.92f;
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.48f, 0.17f, 0.068f, 0.08f, 0.08f);
        setBranching(p, 5, 0.72f, 62.0f, 14.0f, 0.16f, 1.05f, 0.09f, 0.38f, 1.10f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.090f, 0.011f, 2.35f, 0.968f);
        p.foliage = needleFoliage({0.07f, 0.26f, 0.06f}, {0.20f, 0.43f, 0.10f}, FoliageDistributionMode::CrownSurface, 0.82f, 220);
        setFoliageMorph(p, FoliageArchitecture::Needles, FoliageDistributionMode::CrownSurface, FoliageShape::Needle, 0.82f, 0.052f, 220, 0.34f, 1, 2.0f, 1.10f, 0.66f, 0.0f, 0.85f, 0.32f, 0.0f, 0.0f, 0.78f, 1.12f, 1.22f, 0.68f, 0.08f);
        p.foliage.surfaceOnly = true;
        p.foliage.surfaceThreshold = 0.44f;
        p.foliage.seed = 29;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::PineCone, {0.85f, 0.74f, 0.28f}, {0.46f, 0.32f, 0.17f}, 0.45f, 1.40f, 0.20f, 0.45f, TreeSeason::Spring, TreeSeason::Autumn, 0.11f, 0.55f, 32, 2, true);
        set(TreeSpeciesId::StonePine, std::move(p));
    }

    // 6. Cypress (Cupressus sempervirens)
    {
        auto p = baseProfile(TreeSpeciesId::Cypress);
        p.ages = makeAges(AgeStyle::Conifer);
        setBotanical(p, "Cupressaceae", "Cupressus", "evergreen columnar conifer", true,
                     12.0f, 25.0f, 400, false, {0.25f, 0.24f, 0.14f}, false, true,
                     "Italian cypress; tall narrow columnar crown, scale-like foliage, fibrous bark.");
        setTrunk(p, 1.22f, 0.04f, 0.01f, 0.85f, 0.8f, 0.12f, 0.14f, 0.12f, 0.12f, 1, 0.02f, 0.02f, 0.12f, 0.16f, 0.12f);
        setBark(p, BarkType::Fibrous, {0.31f, 0.28f, 0.24f}, {0.16f, 0.14f, 0.12f}, 0.60f, 0.35f, 6.0f, 0.60f, 0.0f, 0.35f, 0.12f, 0.10f, 29);
        setRoots(p, RootArchitecture::Fibrous, RootMode::Both, 0.32f, 0.48f, 0.60f, 8, 0.75f, 1.0f, 0.15f, 0.12f, 0.10f, 0.36f, 0.20f, 0.38f);
        setCrown(p, CrownShape::Cylinder, 1.56f, 0.34f, 0.94f, 1.0f, 0.01f, 0.01f, 0.07f, 1000);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.40f, 0.16f, 0.060f, 0.16f, 0.0f, 0.25f, 0.0f, 0.10f, 0.0f, {0.0f, 1.0f, 0.0f});
        p.growth.attractorWeight = 0.90f;
        p.growth.directionalWeight = 0.35f;
        setBranching(p, 4, 0.85f, 26.0f, 9.0f, 0.08f, 0.82f, 0.06f, 0.65f, 1.05f, 0.02f);
        setThickness(p, TaperFunction::PipeModel, 0.048f, 0.008f, 2.20f, 0.968f);
        p.foliage = broadleafFoliage({0.06f, 0.23f, 0.065f}, {0.19f, 0.38f, 0.11f}, 0.96f, 230);
        setFoliageMorph(p, FoliageArchitecture::Scale, FoliageDistributionMode::AlongBranch, FoliageShape::Elliptic, 0.96f, 0.038f, 230, 0.28f, 1, 1.05f, 0.78f, 0.62f, 0.10f, 0.10f, 0.15f, 0.20f, 0.25f, 0.80f, 1.15f, 1.15f, 0.72f);
        p.foliage.surfaceOnly = true;
        p.foliage.surfaceThreshold = 0.42f;
        p.foliage.alongBranchSpacing = 0.065f;
        p.foliage.bump = FoliageBump::Sine;
        p.foliage.bumpFrequency = 5.0f;
        p.foliage.bumpAmplitude = 0.16f;
        p.foliage.windResponse = 0.85f;
        p.foliage.seed = 31;
        setFeatures(p, false, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::PineCone, {0.70f, 0.68f, 0.34f}, {0.32f, 0.30f, 0.20f}, 0.35f, 0.55f, 0.15f, 0.30f, TreeSeason::Spring, TreeSeason::Autumn, 0.08f, 0.55f, 20, 2, true);
        set(TreeSpeciesId::Cypress, std::move(p));
    }

    // 7. White Willow (Salix alba)
    {
        auto p = baseProfile(TreeSpeciesId::Willow);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Salicaceae", "Salix", "deciduous weeping riparian tree", false,
                     10.0f, 25.0f, 80, true, {0.72f, 0.62f, 0.16f}, false, true,
                     "White willow; narrow silvery leaves, pendulous branches, spring catkins, waterside roots.");
        setTrunk(p, 0.78f, 0.18f, 0.06f, 0.48f, 1.15f, 0.30f, 0.18f, 0.25f, 0.25f, 4, 0.08f, 0.07f, 0.28f, 0.34f, 0.35f);
        setBark(p, BarkType::Fissured, {0.33f, 0.30f, 0.25f}, {0.18f, 0.16f, 0.13f}, 0.70f, 0.55f, 4.2f, 0.9f, 0.0f, 0.10f, 0.32f, 0.35f, 30);
        setRoots(p, RootArchitecture::Surface, RootMode::Both, 0.32f, 1.18f, 0.72f, 9, 0.85f, 0.75f, 0.75f, 0.20f, 0.15f, 0.50f, 0.55f, 0.16f);
        setCrown(p, CrownShape::Umbrella, 1.30f, 0.96f, 0.62f, 1.0f, 0.05f, -0.04f, 0.12f, 1250);
        setGrowth(p, TreeGrowthStrategy::Gravitropic, 0.50f, 0.15f, 0.064f, -0.10f, 0.26f);
        setBranching(p, 6, 0.88f, 44.0f, 15.0f, 0.26f, 1.18f, 0.12f, 0.14f, 1.20f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.066f, 0.009f, 2.25f, 0.968f);
        p.foliage = broadleafFoliage({0.18f, 0.42f, 0.08f}, {0.48f, 0.67f, 0.17f}, 0.88f, 250);
        setFoliageMorph(p, FoliageArchitecture::NarrowLeaves, FoliageDistributionMode::AlongBranch, FoliageShape::Lanceolate, 0.88f, 0.048f, 250, 0.36f, 1, 2.15f, 0.66f, 0.40f, 0.20f, 0.60f, 0.30f, 0.25f, 0.30f, 0.80f, 1.15f, 1.20f, 0.70f, 0.38f);
        p.foliage.surfaceOnly = false;
        p.foliage.alongBranchSpacing = 0.075f;
        p.foliage.bump = FoliageBump::Decay;
        p.foliage.bumpFrequency = 2.2f;
        p.foliage.bumpAmplitude = 0.24f;
        p.foliage.bumpRotationDeg = 90.0f;
        p.foliage.autumnMix = 0.55f;
        p.foliage.autumnColor = {0.76f, 0.64f, 0.16f};
        p.foliage.windResponse = 1.35f;
        p.foliage.seed = 37;
        setFeatures(p, true, false, BotanicalFeatureType::Catkin, BotanicalFeatureType::Berry, {0.82f, 0.78f, 0.36f}, {0.35f, 0.30f, 0.16f}, 0.55f, 0.40f, 0.40f, 0.0f, TreeSeason::Spring, TreeSeason::Summer, 0.10f, 0.60f, 28, 1, false, true, true);
        set(TreeSpeciesId::Willow, std::move(p));
    }

    // 8. Silver Birch (Betula pendula)
    {
        auto p = baseProfile(TreeSpeciesId::Birch);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Betulaceae", "Betula", "deciduous slender pioneer tree", false,
                     10.0f, 25.0f, 90, true, {0.86f, 0.68f, 0.12f}, false, true,
                     "Silver birch; white peeling bark, airy drooping branches, serrated leaves, catkins.");
        setTrunk(p, 1.15f, 0.07f, 0.02f, 0.72f, 0.9f, 0.15f, 0.14f, 0.10f, 0.12f, 0, 0.05f, 0.05f, 0.12f, 0.16f, 0.25f);
        setBark(p, BarkType::Peeling, {0.82f, 0.80f, 0.75f}, {0.22f, 0.20f, 0.18f}, 0.35f, 0.25f, 5.0f, 0.70f, 0.0f, 0.80f, 0.08f, 0.25f, 30);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.30f, 0.64f, 0.55f, 7, 0.68f, 1.0f, 0.25f, 0.10f, 0.10f, 0.38f, 0.25f, 0.36f);
        setCrown(p, CrownShape::Ellipsoid, 1.50f, 0.52f, 0.80f, 1.0f, 0.03f, -0.02f, 0.14f, 850);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.40f, 0.17f, 0.062f, 0.14f);
        setBranching(p, 6, 0.82f, 38.0f, 12.0f, 0.12f, 0.92f, 0.10f, 0.42f, 1.05f, 0.05f);
        setThickness(p, TaperFunction::PipeModel, 0.042f, 0.008f, 2.20f, 0.968f);
        p.foliage = broadleafFoliage({0.22f, 0.46f, 0.10f}, {0.58f, 0.72f, 0.20f}, 0.80f, 180);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Serrated, 0.80f, 0.036f, 180, 0.54f, 2, 1.05f, 0.95f, 0.40f, 0.80f, 0.75f, 0.20f, 0.45f, 0.55f, 0.78f, 1.12f, 1.20f, 0.70f, 0.35f);
        p.foliage.clusterGroupCount = 4;
        p.foliage.clusterRadius = 0.14f;
        p.foliage.orientationTilt = 0.25f;
        p.foliage.leafAttachAngleDeg = 48.0f;
        p.foliage.autumnMix = 0.90f;
        p.foliage.autumnColor = {0.86f, 0.68f, 0.12f};
        p.foliage.seed = 41;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Samara, {0.72f, 0.66f, 0.26f}, {0.62f, 0.50f, 0.20f}, 0.50f, 0.55f, 0.42f, 0.35f, TreeSeason::Spring, TreeSeason::Autumn, 0.10f, 0.60f, 30, 1, false);
        set(TreeSpeciesId::Birch, std::move(p));
    }

    // 9. Black Poplar (Populus nigra)
    {
        auto p = baseProfile(TreeSpeciesId::Poplar);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Salicaceae", "Populus", "deciduous fast columnar tree", false,
                     15.0f, 30.0f, 120, true, {0.86f, 0.72f, 0.14f}, false, true,
                     "Black poplar; fast columnar habit, deltoid leaves, reddish spring catkins, deep fissured bark.");
        setTrunk(p, 1.20f, 0.06f, 0.01f, 0.78f, 0.95f, 0.20f, 0.16f, 0.12f, 0.18f, 2, 0.05f, 0.05f, 0.22f, 0.26f, 0.25f);
        setBark(p, BarkType::Fissured, {0.26f, 0.24f, 0.21f}, {0.13f, 0.12f, 0.11f}, 0.80f, 0.80f, 3.2f, 1.10f, 0.0f, 0.08f, 0.20f, 0.25f, 30);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.32f, 0.90f, 0.58f, 8, 0.72f, 0.6f, 0.40f, 0.15f, 0.12f, 0.42f, 0.25f, 0.28f);
        setCrown(p, CrownShape::InvertedCone, 1.58f, 0.44f, 0.92f, 1.0f, 0.02f, 0.02f, 0.09f, 950);
        setGrowth(p, TreeGrowthStrategy::Phototropic, 0.42f, 0.17f, 0.066f, 0.18f, 0.0f, 0.35f);
        setBranching(p, 5, 0.88f, 32.0f, 10.0f, 0.10f, 0.88f, 0.08f, 0.52f, 1.10f, 0.05f);
        setThickness(p, TaperFunction::PipeModel, 0.052f, 0.009f, 2.25f, 0.968f);
        p.foliage = broadleafFoliage({0.13f, 0.39f, 0.08f}, {0.42f, 0.63f, 0.15f}, 0.86f, 230);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Cordate, 0.86f, 0.050f, 230, 0.42f, 1, 1.30f, 1.15f, 0.45f, 0.45f, 0.65f, 0.25f, 0.50f, 0.55f, 0.82f, 1.12f, 1.20f, 0.70f, 0.10f);
        p.foliage.minDepthFraction = 0.42f;
        p.foliage.orientationTilt = 0.20f;
        p.foliage.autumnMix = 0.82f;
        p.foliage.autumnColor = {0.88f, 0.72f, 0.14f};
        p.foliage.seed = 43;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Samara, {0.68f, 0.30f, 0.20f}, {0.58f, 0.48f, 0.22f}, 0.50f, 0.45f, 0.38f, 0.18f, TreeSeason::Spring, TreeSeason::Summer, 0.09f, 0.60f, 24, 1, false);
        set(TreeSpeciesId::Poplar, std::move(p));
    }

    // 10. Olive (Olea europaea)
    {
        auto p = baseProfile(TreeSpeciesId::Olive);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Oleaceae", "Olea", "evergreen gnarled Mediterranean tree", true,
                     5.0f, 12.0f, 1000, false, {0.34f, 0.32f, 0.18f}, true, true,
                     "Ancient gnarled olive; twisted fluted trunk, exposed roots, silvery narrow leaves, olives.");
        setTrunk(p, 0.62f, 0.30f, 0.12f, 0.42f, 1.4f, 0.45f, 0.20f, 0.50f, 0.45f, 5, 0.12f, 0.10f, 0.35f, 0.40f, 0.65f);
        setBark(p, BarkType::Twisted, {0.42f, 0.39f, 0.33f}, {0.23f, 0.21f, 0.18f}, 0.80f, 0.60f, 3.0f, 1.0f, 0.0f, 0.10f, 0.75f, 0.65f, 30);
        setRoots(p, RootArchitecture::Surface, RootMode::Both, 0.25f, 1.00f, 0.70f, 8, 0.80f, 0.45f, 0.85f, 0.35f, 0.25f, 0.50f, 0.65f, 0.10f);
        setCrown(p, CrownShape::Ellipsoid, 1.08f, 0.90f, 0.48f, 0.92f, -0.10f, 0.07f, 0.22f, 1050);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.46f, 0.16f, 0.060f, 0.03f, 0.10f);
        setBranching(p, 5, 0.72f, 58.0f, 22.0f, 0.34f, 1.0f, 0.16f, 0.20f, 1.30f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.082f, 0.010f, 2.30f, 0.968f);
        p.foliage = broadleafFoliage({0.24f, 0.36f, 0.16f}, {0.50f, 0.58f, 0.30f}, 0.78f, 220);
        setFoliageMorph(p, FoliageArchitecture::NarrowLeaves, FoliageDistributionMode::Cluster, FoliageShape::Lanceolate, 0.78f, 0.040f, 220, 0.50f, 2, 1.70f, 0.62f, 0.45f, 0.05f, 0.40f, 0.35f, 0.30f, 0.35f, 0.78f, 1.15f, 1.20f, 0.72f, 0.05f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.15f;
        p.foliage.orientationTilt = 0.30f;
        p.foliage.autumnMix = 0.12f;
        p.foliage.seed = 47;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::OliveFruit, {0.88f, 0.86f, 0.70f}, {0.32f, 0.28f, 0.14f}, 0.35f, 0.65f, 0.22f, 0.45f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.55f, 36, 2, false);
        set(TreeSpeciesId::Olive, std::move(p));
    }

    // 11. Generic Broadleaf archetype
    {
        auto p = baseProfile(TreeSpeciesId::GenericBroadleaf);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Archetype", "Generic", "generic deciduous broadleaf", false,
                     8.0f, 20.0f, 200, true, {0.62f, 0.38f, 0.10f}, false, false,
                     "Generic broadleaf archetype for comparisons and fallbacks.");
        setTrunk(p, 0.0f, 0.10f, 0.0f, 0.0f, 1.0f, 0.18f, 0.18f, 0.08f, 0.15f, 2, 0.03f, 0.02f, 0.12f, 0.16f, 0.15f);
        setBark(p, BarkType::Fissured, {0.32f, 0.27f, 0.21f}, {0.18f, 0.15f, 0.12f}, 0.62f, 0.42f, 4.0f, 1.0f, 0.0f, 0.05f, 0.10f, 0.15f, 30);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.38f, 0.72f, 0.48f, 6, 0.65f, 0.5f, 0.25f, 0.18f, 0.15f, 0.42f, 0.22f, 0.44f);
        setCrown(p, CrownShape::Ellipsoid, 1.35f, 0.86f, 0.66f, 1.0f, 0.0f, 0.0f, 0.10f, 1000);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.42f, 0.16f, 0.070f, 0.06f);
        setBranching(p, 6, 0.92f, 46.0f, 12.0f, 0.12f, 1.0f, 0.08f, 0.15f, 1.0f, 0.0f);
        setThickness(p, TaperFunction::PipeModel, 0.052f, 0.016f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.14f, 0.40f, 0.08f}, {0.45f, 0.66f, 0.15f}, 0.80f, 200);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Terminal, FoliageShape::Elliptic, 0.80f, 0.050f, 200, 0.52f, 1, 1.35f, 1.0f, 0.50f, 0.10f, 0.35f, 0.15f, 0.25f, 0.30f, 0.85f, 1.10f, 1.12f, 0.78f, 0.0f);
        p.foliage.autumnMix = 0.55f;
        p.foliage.seed = 7;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Berry, {0.90f, 0.86f, 0.72f}, {0.62f, 0.24f, 0.10f}, 0.55f, 0.75f, 0.20f, 0.28f, TreeSeason::Spring, TreeSeason::Autumn, 0.10f, 0.55f, 24, 2, false);
        set(TreeSpeciesId::GenericBroadleaf, std::move(p));
    }

    // 12. Generic Conifer archetype
    {
        auto p = baseProfile(TreeSpeciesId::GenericConifer);
        p.ages = makeAges(AgeStyle::Conifer);
        setBotanical(p, "Archetype", "Generic", "generic evergreen conifer", true,
                     12.0f, 28.0f, 250, false, {0.34f, 0.28f, 0.14f}, false, true,
                     "Generic conifer archetype for comparisons and fallbacks.");
        setTrunk(p, 1.22f, 0.06f, 0.02f, 0.82f, 0.9f, 0.16f, 0.15f, 0.08f, 0.14f, 1, 0.03f, 0.03f, 0.15f, 0.20f, 0.18f);
        setBark(p, BarkType::ScalyPlates, {0.36f, 0.29f, 0.22f}, {0.18f, 0.14f, 0.11f}, 0.76f, 0.58f, 3.2f, 1.1f, 0.0f, 0.08f, 0.1f, 0.18f, 31);
        setRoots(p, RootArchitecture::Taproot, RootMode::Both, 0.62f, 0.62f, 0.5f, 5, 0.6f, 0.45f, 0.12f, 0.18f, 0.14f, 0.45f, 0.18f, 0.6f);
        setCrown(p, CrownShape::Cone, 1.45f, 0.60f, 0.86f, 1.0f, 0.0f, 0.0f, 0.08f, 900);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.40f, 0.17f, 0.065f, 0.15f);
        setBranching(p, 5, 0.85f, 40.0f, 11.0f, 0.10f, 0.95f, 0.07f, 0.50f, 1.0f, 0.03f);
        setThickness(p, TaperFunction::PipeModel, 0.055f, 0.010f, 2.35f, 0.968f);
        p.foliage = needleFoliage({0.07f, 0.27f, 0.07f}, {0.20f, 0.43f, 0.11f}, FoliageDistributionMode::Whorl, 0.86f, 200);
        setFoliageMorph(p, FoliageArchitecture::Needles, FoliageDistributionMode::Whorl, FoliageShape::Needle, 0.86f, 0.058f, 200, 0.34f, 1, 2.05f, 1.15f, 0.66f, 0.0f, 0.85f, 0.35f, 0.0f, 0.0f, 0.78f, 1.12f, 1.20f, 0.68f, 0.10f);
        p.foliage.seed = 53;
        setFeatures(p, false, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::PineCone, {0.78f, 0.68f, 0.30f}, {0.42f, 0.30f, 0.16f}, 0.4f, 0.9f, 0.15f, 0.35f, TreeSeason::Spring, TreeSeason::Autumn, 0.10f, 0.55f, 24, 2, true);
        set(TreeSpeciesId::GenericConifer, std::move(p));
    }

    // 13. Generic Shrub archetype
    {
        auto p = baseProfile(TreeSpeciesId::GenericShrub);
        p.ages = makeAges(AgeStyle::Shrub);
        setBotanical(p, "Archetype", "Generic", "generic deciduous shrub", false,
                     2.0f, 5.0f, 60, true, {0.60f, 0.34f, 0.10f}, false, false,
                     "Generic multi-stemmed shrub archetype for comparisons and fallbacks.");
        setTrunk(p, 0.28f, 0.12f, 0.04f, 0.20f, 1.1f, 0.20f, 0.20f, 0.12f, 0.18f, 2, 0.04f, 0.03f, 0.10f, 0.14f, 0.15f);
        setBark(p, BarkType::Smooth, {0.34f, 0.29f, 0.22f}, {0.20f, 0.17f, 0.13f}, 0.45f, 0.22f, 6.0f, 0.7f, 0.0f, 0.10f, 0.1f, 0.12f, 29);
        setRoots(p, RootArchitecture::Fibrous, RootMode::Both, 0.25f, 0.55f, 0.55f, 6, 0.7f, 0.9f, 0.25f, 0.12f, 0.1f, 0.38f, 0.2f, 0.35f);
        setCrown(p, CrownShape::Fan, 0.62f, 0.82f, 0.44f, 0.22f, 0.0f, 0.0f, 0.12f, 800);
        p.crown.flattening = 0.90f;
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.44f, 0.13f, 0.056f, 0.02f);
        setBranching(p, 4, 0.86f, 55.0f, 14.0f, 0.16f, 1.0f, 0.08f, 0.10f, 1.25f, 0.05f);
        setThickness(p, TaperFunction::PipeModel, 0.030f, 0.008f, 2.2f, 0.968f);
        p.foliage = broadleafFoliage({0.15f, 0.38f, 0.08f}, {0.46f, 0.65f, 0.16f}, 0.86f, 180);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Elliptic, 0.86f, 0.048f, 180, 0.35f, 1, 1.35f, 1.0f, 0.5f, 0.15f, 0.35f, 0.2f, 0.3f, 0.35f, 0.85f, 1.1f, 1.1f, 0.78f, 0.0f);
        p.foliage.surfaceOnly = false;
        p.foliage.seed = 59;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Berry, {0.92f, 0.84f, 0.70f}, {0.55f, 0.20f, 0.12f}, 0.55f, 0.7f, 0.3f, 0.3f, TreeSeason::Spring, TreeSeason::Autumn, 0.10f, 0.55f, 20, 1, false);
        set(TreeSpeciesId::GenericShrub, std::move(p));
    }

    // 14. Strawberry Tree (Arbutus unedo)
    {
        auto p = baseProfile(TreeSpeciesId::StrawberryTree);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Ericaceae", "Arbutus", "evergreen small Mediterranean tree", true,
                     4.0f, 10.0f, 150, false, {0.42f, 0.28f, 0.14f}, true, true,
                     "Strawberry tree; red peeling bark, glossy serrated leaves, autumn bell flowers and red winter fruit.");
        setTrunk(p, 0.62f, 0.22f, 0.08f, 0.38f, 1.3f, 0.20f, 0.18f, 0.25f, 0.25f, 2, 0.06f, 0.05f, 0.18f, 0.22f, 0.25f);
        setBark(p, BarkType::Peeling, {0.48f, 0.28f, 0.20f}, {0.26f, 0.18f, 0.14f}, 0.45f, 0.25f, 5.0f, 0.80f, 0.0f, 0.75f, 0.18f, 0.22f, 28);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.30f, 0.68f, 0.55f, 6, 0.75f, 0.9f, 0.35f, 0.16f, 0.12f, 0.42f, 0.35f, 0.35f);
        setCrown(p, CrownShape::Ellipsoid, 1.00f, 0.72f, 0.52f, 1.0f, 0.04f, -0.03f, 0.18f, 950);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.42f, 0.15f, 0.060f, 0.04f, 0.0f, 0.20f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.12f;
        setBranching(p, 5, 0.86f, 50.0f, 18.0f, 0.24f, 0.95f, 0.12f, 0.22f, 1.20f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.058f, 0.010f, 2.25f, 0.968f);
        p.foliage = broadleafFoliage({0.10f, 0.30f, 0.06f}, {0.34f, 0.52f, 0.12f}, 0.88f, 230);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Serrated, 0.88f, 0.045f, 230, 0.46f, 1, 1.35f, 0.70f, 0.50f, 0.75f, 0.45f, 0.30f, 0.45f, 0.50f, 0.78f, 1.15f, 1.20f, 0.70f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.14f;
        p.foliage.autumnMix = 0.25f;
        p.foliage.autumnColor = {0.55f, 0.24f, 0.10f};
        p.foliage.seed = 61;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::StrawberryFruit, {0.92f, 0.90f, 0.82f}, {0.78f, 0.20f, 0.12f}, 0.45f, 0.58f, 0.30f, 0.38f, TreeSeason::Autumn, TreeSeason::Winter, 0.12f, 0.55f, 30, 2, true);
        set(TreeSpeciesId::StrawberryTree, std::move(p));
    }

    // 15. Portuguese Oak (Quercus faginea)
    {
        auto p = baseProfile(TreeSpeciesId::PortugueseOak);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Fagaceae", "Quercus", "semi-deciduous Iberian oak", false,
                     10.0f, 20.0f, 350, true, {0.58f, 0.40f, 0.14f}, true, true,
                     "Portuguese oak; lobed marcescent leaves, rough fissured bark, acorns.");
        setTrunk(p, 0.82f, 0.13f, 0.04f, 0.56f, 1.05f, 0.32f, 0.20f, 0.15f, 0.25f, 4, 0.05f, 0.04f, 0.22f, 0.27f, 0.28f);
        setBark(p, BarkType::Fissured, {0.32f, 0.27f, 0.21f}, {0.17f, 0.14f, 0.11f}, 0.75f, 0.65f, 3.8f, 1.10f, 0.15f, 0.10f, 0.15f, 0.28f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.46f, 0.80f, 0.55f, 6, 0.75f, 0.5f, 0.30f, 0.30f, 0.18f, 0.46f, 0.25f, 0.50f);
        setCrown(p, CrownShape::Ellipsoid, 1.32f, 0.94f, 0.66f, 1.0f, -0.04f, 0.02f, 0.16f, 1200);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.46f, 0.16f, 0.060f, 0.04f);
        setBranching(p, 6, 0.88f, 52.0f, 16.0f, 0.22f, 1.04f, 0.10f, 0.16f, 1.12f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.088f, 0.011f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.13f, 0.34f, 0.08f}, {0.40f, 0.56f, 0.16f}, 0.84f, 260);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Lobed, 0.84f, 0.046f, 260, 0.50f, 1, 1.35f, 1.0f, 0.48f, 0.30f, 0.15f, 0.20f, 0.45f, 0.55f, 0.80f, 1.15f, 1.20f, 0.70f, 0.08f);
        p.foliage.autumnMix = 0.45f;
        p.foliage.autumnColor = {0.58f, 0.40f, 0.14f};
        p.foliage.winterDensityScale = 0.15f;
        p.foliage.seed = 67;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Acorn, {0.60f, 0.56f, 0.24f}, {0.42f, 0.29f, 0.12f}, 0.52f, 0.90f, 0.20f, 0.36f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.58f, 34, 2, false);
        set(TreeSpeciesId::PortugueseOak, std::move(p));
    }

    // 16. Chestnut (Castanea sativa)
    {
        auto p = baseProfile(TreeSpeciesId::Chestnut);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Fagaceae", "Castanea", "deciduous large nut tree", false,
                     15.0f, 30.0f, 600, true, {0.82f, 0.62f, 0.12f}, true, true,
                     "Sweet chestnut; deeply furrowed spiralling bark, long serrated leaves, spiny husks.");
        setTrunk(p, 1.05f, 0.18f, 0.05f, 0.62f, 1.15f, 0.25f, 0.18f, 0.20f, 0.28f, 3, 0.06f, 0.05f, 0.25f, 0.30f, 0.25f);
        setBark(p, BarkType::Fissured, {0.34f, 0.27f, 0.20f}, {0.18f, 0.14f, 0.11f}, 0.80f, 0.80f, 3.0f, 1.25f, 0.0f, 0.08f, 0.35f, 0.25f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.52f, 0.88f, 0.58f, 6, 0.78f, 0.55f, 0.25f, 0.20f, 0.16f, 0.48f, 0.28f, 0.55f);
        setCrown(p, CrownShape::Ellipsoid, 1.45f, 1.0f, 0.78f, 1.0f, 0.03f, -0.03f, 0.16f, 1300);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.48f, 0.17f, 0.062f, 0.05f);
        setBranching(p, 6, 0.86f, 50.0f, 16.0f, 0.22f, 1.08f, 0.10f, 0.22f, 1.15f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.100f, 0.012f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.14f, 0.40f, 0.08f}, {0.44f, 0.64f, 0.16f}, 0.88f, 260);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::AlongBranch, FoliageShape::Serrated, 0.88f, 0.050f, 260, 0.46f, 1, 1.70f, 0.72f, 0.50f, 0.80f, 0.75f, 0.30f, 0.55f, 0.65f, 0.80f, 1.15f, 1.22f, 0.68f, 0.10f);
        p.foliage.alongBranchSpacing = 0.075f;
        p.foliage.autumnMix = 0.85f;
        p.foliage.autumnColor = {0.82f, 0.62f, 0.12f};
        p.foliage.seed = 71;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::ChestnutHusk, {0.74f, 0.68f, 0.28f}, {0.48f, 0.34f, 0.16f}, 0.55f, 1.15f, 0.32f, 0.40f, TreeSeason::Spring, TreeSeason::Autumn, 0.13f, 0.55f, 36, 2, false);
        set(TreeSpeciesId::Chestnut, std::move(p));
    }

    // 17. Carob (Ceratonia siliqua)
    {
        auto p = baseProfile(TreeSpeciesId::Carob);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Fabaceae", "Ceratonia", "evergreen sclerophyllous carob tree", true,
                     5.0f, 12.0f, 200, false, {0.32f, 0.26f, 0.14f}, true, false,
                     "Carob; dense dark compound leaves, small red flowers, persistent dark pods, rough bark.");
        setTrunk(p, 0.65f, 0.22f, 0.07f, 0.42f, 1.25f, 0.30f, 0.19f, 0.25f, 0.30f, 3, 0.06f, 0.05f, 0.22f, 0.28f, 0.35f);
        setBark(p, BarkType::ScalyPlates, {0.30f, 0.25f, 0.20f}, {0.15f, 0.12f, 0.10f}, 0.80f, 0.55f, 4.0f, 0.90f, 0.0f, 0.10f, 0.25f, 0.35f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.46f, 0.82f, 0.60f, 6, 0.75f, 0.55f, 0.35f, 0.25f, 0.16f, 0.46f, 0.35f, 0.55f);
        setCrown(p, CrownShape::Ellipsoid, 1.10f, 0.82f, 0.56f, 0.95f, 0.04f, -0.03f, 0.18f, 1000);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.44f, 0.15f, 0.060f, 0.04f, 0.04f, 0.20f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 5, 0.78f, 52.0f, 18.0f, 0.28f, 1.0f, 0.12f, 0.20f, 1.2f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.072f, 0.010f, 2.3f, 0.968f);
        p.foliage = broadleafFoliage({0.10f, 0.32f, 0.06f}, {0.34f, 0.54f, 0.12f}, 0.86f, 220);
        setFoliageMorph(p, FoliageArchitecture::Compound, FoliageDistributionMode::Cluster, FoliageShape::Compound, 0.86f, 0.042f, 220, 0.42f, 1, 1.55f, 0.95f, 0.45f, 0.0f, 0.25f, 0.20f, 0.30f, 0.35f, 0.80f, 1.15f, 1.20f, 0.70f);
        p.foliage.compoundLeaflets = 6;
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.14f;
        p.foliage.autumnMix = 0.18f;
        p.foliage.seed = 73;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::CarobPod, {0.68f, 0.22f, 0.14f}, {0.24f, 0.15f, 0.08f}, 0.38f, 1.25f, 0.22f, 0.42f, TreeSeason::Autumn, TreeSeason::Autumn, 0.12f, 0.52f, 32, 2, true);
        set(TreeSpeciesId::Carob, std::move(p));
    }

    // 18. Almond (Prunus dulcis)
    {
        auto p = baseProfile(TreeSpeciesId::Almond);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Rosaceae", "Prunus", "deciduous small spring-flowering tree", false,
                     4.0f, 9.0f, 100, true, {0.76f, 0.58f, 0.12f}, true, false,
                     "Almond; early pale-pink blossom, lanceolate serrated leaves, fuzzy green almonds.");
        setTrunk(p, 0.58f, 0.18f, 0.06f, 0.36f, 1.2f, 0.18f, 0.17f, 0.12f, 0.20f, 1, 0.05f, 0.04f, 0.16f, 0.20f, 0.30f);
        setBark(p, BarkType::Fissured, {0.28f, 0.23f, 0.19f}, {0.14f, 0.12f, 0.10f}, 0.70f, 0.50f, 4.0f, 0.80f, 0.0f, 0.08f, 0.15f, 0.30f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.46f, 0.58f, 0.52f, 5, 0.72f, 0.6f, 0.22f, 0.14f, 0.12f, 0.42f, 0.25f, 0.60f);
        setCrown(p, CrownShape::Ellipsoid, 1.02f, 0.64f, 0.54f, 1.0f, 0.03f, -0.02f, 0.16f, 900);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.40f, 0.15f, 0.060f, 0.05f);
        setBranching(p, 5, 0.84f, 46.0f, 16.0f, 0.22f, 0.95f, 0.12f, 0.24f, 1.15f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.052f, 0.010f, 2.25f, 0.968f);
        p.foliage = broadleafFoliage({0.20f, 0.42f, 0.10f}, {0.48f, 0.66f, 0.20f}, 0.78f, 180);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Lanceolate, 0.78f, 0.038f, 180, 0.48f, 1, 1.55f, 0.55f, 0.40f, 0.55f, 0.65f, 0.25f, 0.35f, 0.40f, 0.78f, 1.15f, 1.20f, 0.70f);
        p.foliage.autumnMix = 0.70f;
        p.foliage.autumnColor = {0.76f, 0.58f, 0.12f};
        p.foliage.seed = 79;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Almond, {0.92f, 0.72f, 0.76f}, {0.46f, 0.48f, 0.24f}, 0.52f, 0.80f, 0.55f, 0.42f, TreeSeason::Spring, TreeSeason::Autumn, 0.13f, 0.55f, 36, 2, false);
        set(TreeSpeciesId::Almond, std::move(p));
    }

    // 19. Fig (Ficus carica)
    {
        auto p = baseProfile(TreeSpeciesId::Fig);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Moraceae", "Ficus", "deciduous spreading fig tree", false,
                     4.0f, 10.0f, 100, true, {0.60f, 0.46f, 0.14f}, true, false,
                     "Common fig; smooth pale bark, large palmate lobed leaves, syconia, shallow surface roots.");
        setTrunk(p, 0.52f, 0.24f, 0.08f, 0.28f, 1.3f, 0.30f, 0.18f, 0.25f, 0.30f, 3, 0.05f, 0.05f, 0.25f, 0.25f, 0.35f);
        setBark(p, BarkType::Smooth, {0.55f, 0.52f, 0.45f}, {0.32f, 0.30f, 0.26f}, 0.30f, 0.12f, 8.0f, 0.50f, 0.0f, 0.10f, 0.20f, 0.35f, 28);
        setRoots(p, RootArchitecture::Surface, RootMode::Both, 0.30f, 1.10f, 0.68f, 8, 0.80f, 0.75f, 0.55f, 0.35f, 0.18f, 0.48f, 0.45f, 0.25f);
        setCrown(p, CrownShape::Ellipsoid, 0.98f, 0.96f, 0.56f, 1.0f, 0.02f, -0.02f, 0.20f, 1150);
        setGrowth(p, TreeGrowthStrategy::Directional, 0.46f, 0.15f, 0.060f, 0.04f, 0.05f, 0.0f, 0.0f, 0.35f);
        p.growth.attractorWeight = 0.90f;
        p.growth.direction = {0.0f, 1.0f, 0.0f};
        setBranching(p, 5, 0.82f, 58.0f, 20.0f, 0.28f, 1.10f, 0.14f, 0.12f, 1.30f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.066f, 0.010f, 2.30f, 0.968f);
        p.foliage = broadleafFoliage({0.14f, 0.42f, 0.08f}, {0.42f, 0.64f, 0.16f}, 0.86f, 240);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Terminal, FoliageShape::Palmate, 0.86f, 0.075f, 240, 0.40f, 1, 1.35f, 1.25f, 0.45f, 0.20f, 0.10f, 0.35f, 0.60f, 0.65f, 0.82f, 1.15f, 1.22f, 0.68f, 0.05f);
        p.foliage.autumnMix = 0.40f;
        p.foliage.autumnColor = {0.62f, 0.48f, 0.14f};
        p.foliage.seed = 83;
        setFeatures(p, false, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Fig, {0.72f, 0.58f, 0.36f}, {0.38f, 0.22f, 0.26f}, 0.40f, 0.85f, 0.0f, 0.45f, TreeSeason::Spring, TreeSeason::Autumn, 0.14f, 0.48f, 30, 2, false);
        set(TreeSpeciesId::Fig, std::move(p));
    }

    // 20. Eucalyptus (Eucalyptus globulus)
    {
        auto p = baseProfile(TreeSpeciesId::Eucalyptus);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Myrtaceae", "Eucalyptus", "evergreen fast tall tree", true,
                     20.0f, 45.0f, 200, false, {0.34f, 0.32f, 0.16f}, false, false,
                     "Tasmanian blue gum naturalised in Iberia; peeling ribbon bark, sickle blue-green leaves, woody capsules.");
        setTrunk(p, 1.28f, 0.08f, 0.03f, 0.95f, 0.95f, 0.25f, 0.17f, 0.20f, 0.22f, 2, 0.06f, 0.05f, 0.28f, 0.30f, 0.25f);
        setBark(p, BarkType::Peeling, {0.60f, 0.56f, 0.49f}, {0.34f, 0.27f, 0.23f}, 0.35f, 0.30f, 5.0f, 0.90f, 0.05f, 0.80f, 0.30f, 0.25f, 28);
        setRoots(p, RootArchitecture::Taproot, RootMode::Both, 0.60f, 0.78f, 0.55f, 6, 0.72f, 0.5f, 0.12f, 0.15f, 0.12f, 0.46f, 0.25f, 0.65f);
        setCrown(p, CrownShape::Ellipsoid, 1.65f, 0.58f, 0.88f, 1.0f, 0.03f, -0.02f, 0.12f, 1000);
        setGrowth(p, TreeGrowthStrategy::Phototropic, 0.42f, 0.16f, 0.066f, 0.18f, 0.0f, 0.28f);
        setBranching(p, 5, 0.74f, 46.0f, 16.0f, 0.12f, 0.98f, 0.10f, 0.48f, 0.95f, 0.05f);
        setThickness(p, TaperFunction::PipeModel, 0.072f, 0.010f, 2.40f, 0.968f);
        p.foliage = broadleafFoliage({0.16f, 0.36f, 0.20f}, {0.42f, 0.58f, 0.38f}, 0.84f, 210);
        setFoliageMorph(p, FoliageArchitecture::NarrowLeaves, FoliageDistributionMode::AlongBranch, FoliageShape::Lanceolate, 0.84f, 0.048f, 210, 0.42f, 1, 2.05f, 0.58f, 0.38f, 0.05f, 0.55f, 0.45f, 0.25f, 0.30f, 0.76f, 1.16f, 1.22f, 0.68f, 0.30f);
        p.foliage.alongBranchSpacing = 0.07f;
        p.foliage.orientationTilt = 0.30f;
        p.foliage.autumnMix = 0.12f;
        p.foliage.windResponse = 1.30f;
        p.foliage.seed = 89;
        setFeatures(p, true, true, BotanicalFeatureType::EucalyptusFlower, BotanicalFeatureType::EucalyptusCapsule, {0.92f, 0.88f, 0.74f}, {0.36f, 0.31f, 0.24f}, 0.50f, 0.72f, 0.30f, 0.38f, TreeSeason::Summer, TreeSeason::Autumn, 0.11f, 0.60f, 32, 2, true);
        set(TreeSpeciesId::Eucalyptus, std::move(p));
    }

    // 21. European Beech (Fagus sylvatica)
    {
        auto p = baseProfile(TreeSpeciesId::Beech);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Fagaceae", "Fagus", "deciduous large smooth-barked tree", false,
                     20.0f, 40.0f, 300, true, {0.66f, 0.36f, 0.09f}, false, true,
                     "European beech; smooth grey bark, wavy margin leaves, triangular beech nuts, shallow surface roots.");
        setTrunk(p, 1.15f, 0.10f, 0.03f, 0.72f, 0.95f, 0.35f, 0.20f, 0.20f, 0.25f, 5, 0.03f, 0.03f, 0.22f, 0.30f, 0.30f);
        setBark(p, BarkType::Smooth, {0.48f, 0.47f, 0.44f}, {0.28f, 0.27f, 0.25f}, 0.25f, 0.15f, 6.0f, 0.70f, 0.0f, 0.05f, 0.30f, 0.30f, 30);
        setRoots(p, RootArchitecture::Surface, RootMode::Both, 0.28f, 1.15f, 0.68f, 8, 0.82f, 0.75f, 0.55f, 0.40f, 0.18f, 0.46f, 0.30f, 0.25f);
        setCrown(p, CrownShape::Ellipsoid, 1.52f, 1.00f, 0.82f, 1.0f, 0.02f, 0.03f, 0.16f, 1300);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.48f, 0.17f, 0.062f, 0.08f, 0.0f, 0.25f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 6, 0.88f, 50.0f, 16.0f, 0.18f, 1.05f, 0.10f, 0.28f, 1.15f, 0.07f);
        setThickness(p, TaperFunction::PipeModel, 0.095f, 0.012f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.13f, 0.38f, 0.08f}, {0.44f, 0.64f, 0.18f}, 0.90f, 300);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Terminal, FoliageShape::Serrated, 0.90f, 0.045f, 300, 0.48f, 1, 1.40f, 0.95f, 0.45f, 0.55f, 0.35f, 0.25f, 0.50f, 0.62f, 0.80f, 1.15f, 1.22f, 0.70f);
        p.foliage.autumnMix = 0.85f;
        p.foliage.autumnColor = {0.66f, 0.36f, 0.09f};
        p.foliage.seed = 97;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::BeechNut, {0.66f, 0.56f, 0.24f}, {0.42f, 0.28f, 0.12f}, 0.50f, 0.65f, 0.25f, 0.35f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.58f, 32, 2, false);
        set(TreeSpeciesId::Beech, std::move(p));
    }

    // 22. European Ash (Fraxinus excelsior)
    {
        auto p = baseProfile(TreeSpeciesId::Ash);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Oleaceae", "Fraxinus", "deciduous tall riparian tree", false,
                     20.0f, 35.0f, 200, true, {0.86f, 0.70f, 0.14f}, false, true,
                     "European ash; pinnate compound leaves, dark winter buds, winged samaras, grey fissured bark.");
        setTrunk(p, 1.22f, 0.09f, 0.02f, 0.80f, 0.95f, 0.25f, 0.18f, 0.15f, 0.22f, 3, 0.05f, 0.04f, 0.20f, 0.25f, 0.28f);
        setBark(p, BarkType::Fissured, {0.34f, 0.32f, 0.28f}, {0.19f, 0.17f, 0.15f}, 0.70f, 0.60f, 4.0f, 1.0f, 0.0f, 0.08f, 0.10f, 0.28f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.56f, 0.86f, 0.58f, 6, 0.76f, 0.6f, 0.25f, 0.20f, 0.15f, 0.46f, 0.25f, 0.55f);
        setCrown(p, CrownShape::Ellipsoid, 1.56f, 0.76f, 0.90f, 1.0f, 0.03f, -0.02f, 0.14f, 1050);
        setGrowth(p, TreeGrowthStrategy::Phototropic, 0.44f, 0.17f, 0.064f, 0.16f, 0.0f, 0.22f);
        setBranching(p, 6, 0.80f, 40.0f, 14.0f, 0.14f, 0.98f, 0.10f, 0.40f, 1.05f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.068f, 0.010f, 2.30f, 0.968f);
        p.foliage = broadleafFoliage({0.15f, 0.40f, 0.09f}, {0.44f, 0.64f, 0.18f}, 0.82f, 230);
        setFoliageMorph(p, FoliageArchitecture::Compound, FoliageDistributionMode::AlongBranch, FoliageShape::Compound, 0.82f, 0.042f, 230, 0.42f, 1, 1.70f, 0.95f, 0.40f, 0.45f, 0.55f, 0.20f, 0.40f, 0.45f, 0.80f, 1.14f, 1.20f, 0.70f, 0.08f);
        p.foliage.compoundLeaflets = 9;
        p.foliage.alongBranchSpacing = 0.075f;
        p.foliage.autumnMix = 0.80f;
        p.foliage.autumnColor = {0.86f, 0.70f, 0.14f};
        p.foliage.seed = 101;
        setFeatures(p, true, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::Samara, {0.34f, 0.24f, 0.30f}, {0.56f, 0.44f, 0.20f}, 0.48f, 0.95f, 0.25f, 0.45f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.60f, 34, 2, true);
        set(TreeSpeciesId::Ash, std::move(p));
    }

    // 23. European Sycamore (Acer pseudoplatanus)
    {
        auto p = baseProfile(TreeSpeciesId::Sycamore);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Sapindaceae", "Acer", "deciduous large maple", false,
                     20.0f, 35.0f, 400, true, {0.76f, 0.60f, 0.14f}, false, true,
                     "Sycamore maple; broad five-lobed palmate leaves, paired winged samaras, scaly peeling bark.");
        setTrunk(p, 1.18f, 0.10f, 0.03f, 0.70f, 1.0f, 0.25f, 0.18f, 0.12f, 0.22f, 3, 0.05f, 0.05f, 0.23f, 0.28f, 0.30f);
        setBark(p, BarkType::ScalyPlates, {0.38f, 0.34f, 0.29f}, {0.22f, 0.19f, 0.16f}, 0.60f, 0.45f, 3.5f, 1.20f, 0.0f, 0.45f, 0.15f, 0.30f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.56f, 0.96f, 0.60f, 7, 0.78f, 0.6f, 0.30f, 0.20f, 0.16f, 0.46f, 0.25f, 0.50f);
        setCrown(p, CrownShape::Ellipsoid, 1.50f, 0.96f, 0.82f, 1.0f, -0.03f, 0.02f, 0.16f, 1250);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.48f, 0.17f, 0.064f, 0.08f, 0.0f, 0.22f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 6, 0.86f, 52.0f, 16.0f, 0.20f, 1.05f, 0.10f, 0.25f, 1.15f, 0.07f);
        setThickness(p, TaperFunction::PipeModel, 0.085f, 0.011f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.12f, 0.37f, 0.08f}, {0.42f, 0.62f, 0.16f}, 0.88f, 270);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Palmate, 0.88f, 0.068f, 270, 0.46f, 1, 1.30f, 1.20f, 0.45f, 0.35f, 0.35f, 0.30f, 0.55f, 0.65f, 0.80f, 1.14f, 1.22f, 0.70f, 0.08f);
        p.foliage.autumnMix = 0.72f;
        p.foliage.autumnColor = {0.78f, 0.62f, 0.14f};
        p.foliage.seed = 103;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Samara, {0.76f, 0.78f, 0.42f}, {0.56f, 0.42f, 0.20f}, 0.42f, 1.0f, 0.25f, 0.45f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.58f, 34, 2, false);
        set(TreeSpeciesId::Sycamore, std::move(p));
    }

    // 24. European Linden (Tilia europaea)
    {
        auto p = baseProfile(TreeSpeciesId::Linden);
        p.ages = makeAges(AgeStyle::FastTall);
        setBotanical(p, "Malvaceae", "Tilia", "deciduous large fragrant tree", false,
                     20.0f, 40.0f, 500, true, {0.88f, 0.76f, 0.16f}, false, false,
                     "European linden; heart-shaped serrated leaves, fragrant pale-yellow summer flowers, small nutlets.");
        setTrunk(p, 1.18f, 0.11f, 0.03f, 0.68f, 1.0f, 0.28f, 0.18f, 0.15f, 0.22f, 4, 0.04f, 0.04f, 0.22f, 0.30f, 0.30f);
        setBark(p, BarkType::Fibrous, {0.36f, 0.31f, 0.25f}, {0.20f, 0.17f, 0.14f}, 0.65f, 0.50f, 4.0f, 1.0f, 0.0f, 0.10f, 0.15f, 0.30f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.50f, 0.86f, 0.60f, 6, 0.78f, 0.65f, 0.35f, 0.25f, 0.18f, 0.46f, 0.25f, 0.50f);
        setCrown(p, CrownShape::Ellipsoid, 1.48f, 0.98f, 0.86f, 1.0f, 0.02f, -0.03f, 0.16f, 1300);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.48f, 0.16f, 0.062f, 0.07f, 0.0f, 0.20f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 6, 0.86f, 48.0f, 15.0f, 0.18f, 1.03f, 0.10f, 0.25f, 1.15f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.088f, 0.011f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.14f, 0.40f, 0.08f}, {0.44f, 0.64f, 0.16f}, 0.90f, 300);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Cordate, 0.90f, 0.052f, 300, 0.46f, 1, 1.25f, 1.15f, 0.45f, 0.65f, 0.55f, 0.25f, 0.50f, 0.60f, 0.80f, 1.14f, 1.22f, 0.70f, 0.05f);
        p.foliage.autumnMix = 0.75f;
        p.foliage.autumnColor = {0.88f, 0.76f, 0.16f};
        p.foliage.seed = 107;
        setFeatures(p, true, true, BotanicalFeatureType::LindenFlower, BotanicalFeatureType::Nutlet, {0.94f, 0.88f, 0.54f}, {0.48f, 0.40f, 0.24f}, 0.50f, 0.48f, 0.45f, 0.30f, TreeSeason::Summer, TreeSeason::Autumn, 0.12f, 0.58f, 34, 2, false);
        set(TreeSpeciesId::Linden, std::move(p));
    }

    // 25. Banana Plant (Musa acuminata) -- Madeira/tropical crop profile.
    {
        auto p = baseProfile(TreeSpeciesId::Banana);
        p.ages = makeAges(AgeStyle::Tropical);
        setBotanical(p, "Musaceae", "Musa", "tropical herbaceous pseudostem plant", true,
                     2.0f, 5.0f, 15, false, {0.54f, 0.42f, 0.14f}, true, false,
                     "Banana plant; clustered pseudostems/suckers, huge paddle leaves that tear with wind, tropical inflorescence and fruit bunch.");
        setTrunk(p, 0.72f, 0.10f, 0.02f, 0.50f, 1.0f, 0.35f, 0.30f, 0.05f, 0.20f, 4, 0.03f, 0.02f, 0.08f, 0.10f, 0.08f);
        p.trunk.clusteredStems = 3;
        setBark(p, BarkType::Fibrous, {0.48f, 0.48f, 0.26f}, {0.30f, 0.32f, 0.16f}, 0.45f, 0.25f, 5.0f, 0.90f, 0.0f, 0.35f, 0.05f, 0.10f, 29);
        setRoots(p, RootArchitecture::Fibrous, RootMode::Both, 0.32f, 0.62f, 0.62f, 7, 0.80f, 1.0f, 0.25f, 0.18f, 0.18f, 0.45f, 0.20f, 0.35f);
        setCrown(p, CrownShape::Ellipsoid, 1.22f, 0.88f, 0.66f, 1.0f, 0.03f, -0.02f, 0.20f, 850);
        setGrowth(p, TreeGrowthStrategy::Phototropic, 0.48f, 0.15f, 0.068f, 0.12f, 0.0f, 0.35f);
        setBranching(p, 5, 0.82f, 56.0f, 18.0f, 0.22f, 1.05f, 0.12f, 0.20f, 1.15f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.070f, 0.012f, 2.20f, 0.968f);
        p.foliage = broadleafFoliage({0.16f, 0.46f, 0.09f}, {0.44f, 0.68f, 0.18f}, 0.92f, 200);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Terminal, FoliageShape::Paddle, 0.92f, 0.115f, 200, 0.42f, 1, 1.65f, 1.15f, 0.38f, 0.10f, 0.10f, 0.30f, 0.55f, 0.60f, 0.82f, 1.15f, 1.25f, 0.65f, 0.18f);
        p.foliage.surfaceOnly = false;
        p.foliage.orientationTilt = 0.35f;
        p.foliage.leafAttachAngleDeg = 55.0f;
        p.foliage.springDensityScale = 0.92f;
        p.foliage.winterDensityScale = 0.25f;
        p.foliage.windResponse = 1.50f;
        p.foliage.seed = 109;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Banana, {0.92f, 0.88f, 0.62f}, {0.80f, 0.74f, 0.22f}, 0.55f, 1.15f, 0.25f, 0.45f, TreeSeason::Summer, TreeSeason::Autumn, 0.16f, 0.55f, 28, 1, false);
        set(TreeSpeciesId::Banana, std::move(p));
    }

    // 26. Canary Laurel (Laurus novocanariensis)
    {
        auto p = baseProfile(TreeSpeciesId::CanaryLaurel);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Lauraceae", "Laurus", "evergreen laurisilva broadleaf tree", true,
                     8.0f, 20.0f, 250, false, {0.38f, 0.34f, 0.18f}, false, false,
                     "Canary laurel of Madeira laurissilva; glossy elliptic-lanceolate leaves, black berries, pale bark.");
        setTrunk(p, 0.86f, 0.18f, 0.05f, 0.54f, 1.10f, 0.28f, 0.19f, 0.20f, 0.25f, 3, 0.04f, 0.04f, 0.24f, 0.30f, 0.30f);
        setBark(p, BarkType::Smooth, {0.43f, 0.40f, 0.35f}, {0.24f, 0.22f, 0.19f}, 0.38f, 0.22f, 5.5f, 0.75f, 0.0f, 0.10f, 0.20f, 0.30f, 30);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.42f, 0.88f, 0.62f, 7, 0.78f, 0.65f, 0.35f, 0.25f, 0.18f, 0.46f, 0.30f, 0.42f);
        setCrown(p, CrownShape::Ellipsoid, 1.34f, 0.94f, 0.74f, 1.0f, 0.03f, -0.03f, 0.18f, 1250);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.46f, 0.16f, 0.060f, 0.06f, 0.0f, 0.22f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.12f;
        setBranching(p, 6, 0.88f, 50.0f, 16.0f, 0.22f, 1.04f, 0.10f, 0.20f, 1.18f, 0.08f);
        setThickness(p, TaperFunction::PipeModel, 0.076f, 0.011f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.09f, 0.32f, 0.07f}, {0.34f, 0.56f, 0.14f}, 0.90f, 260);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Lanceolate, 0.90f, 0.055f, 260, 0.46f, 1, 1.65f, 0.72f, 0.46f, 0.10f, 0.30f, 0.35f, 0.45f, 0.50f, 0.80f, 1.15f, 1.22f, 0.68f, 0.05f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.15f;
        p.foliage.autumnMix = 0.10f;
        p.foliage.seed = 113;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Berry, {0.86f, 0.84f, 0.46f}, {0.20f, 0.16f, 0.12f}, 0.38f, 0.58f, 0.28f, 0.40f, TreeSeason::Spring, TreeSeason::Autumn, 0.11f, 0.58f, 32, 2, false);
        set(TreeSpeciesId::CanaryLaurel, std::move(p));
    }

    // 27. Madeira Mahogany (Persea indica)
    {
        auto p = baseProfile(TreeSpeciesId::MadeiraMahogany);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Lauraceae", "Persea", "evergreen laurisilva tree", true,
                     10.0f, 25.0f, 250, false, {0.36f, 0.32f, 0.16f}, false, false,
                     "Madeira mahogany; large glossy elliptic leaves, reddish new growth, dark berries, laurissilva canopy.");
        setTrunk(p, 0.96f, 0.16f, 0.04f, 0.60f, 1.0f, 0.30f, 0.19f, 0.18f, 0.24f, 3, 0.04f, 0.03f, 0.24f, 0.30f, 0.28f);
        setBark(p, BarkType::Fissured, {0.36f, 0.29f, 0.23f}, {0.20f, 0.16f, 0.13f}, 0.65f, 0.48f, 4.2f, 1.0f, 0.0f, 0.08f, 0.15f, 0.28f, 30);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.46f, 0.92f, 0.62f, 7, 0.78f, 0.6f, 0.32f, 0.22f, 0.16f, 0.46f, 0.28f, 0.45f);
        setCrown(p, CrownShape::Ellipsoid, 1.42f, 0.98f, 0.78f, 1.0f, -0.03f, 0.02f, 0.16f, 1300);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.46f, 0.16f, 0.062f, 0.07f, 0.0f, 0.20f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 6, 0.88f, 50.0f, 15.0f, 0.20f, 1.04f, 0.10f, 0.24f, 1.15f, 0.07f);
        setThickness(p, TaperFunction::PipeModel, 0.082f, 0.011f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.10f, 0.34f, 0.07f}, {0.36f, 0.58f, 0.15f}, 0.90f, 270);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Lanceolate, 0.90f, 0.058f, 270, 0.46f, 1, 1.60f, 0.80f, 0.48f, 0.08f, 0.25f, 0.35f, 0.45f, 0.55f, 0.80f, 1.15f, 1.22f, 0.68f, 0.06f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.16f;
        p.foliage.autumnMix = 0.12f;
        p.foliage.youngColor = {0.52f, 0.30f, 0.16f};
        p.foliage.springColor = {0.46f, 0.48f, 0.18f};
        p.foliage.seed = 127;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Berry, {0.84f, 0.82f, 0.48f}, {0.18f, 0.14f, 0.12f}, 0.36f, 0.60f, 0.25f, 0.40f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.58f, 32, 2, false);
        set(TreeSpeciesId::MadeiraMahogany, std::move(p));
    }

    // 28. Madeira Til / Stink Laurel (Ocotea foetens)
    {
        auto p = baseProfile(TreeSpeciesId::MadeiraTil);
        p.ages = makeAges(AgeStyle::Broadleaf);
        setBotanical(p, "Lauraceae", "Ocotea", "evergreen laurisilva canopy tree", true,
                     12.0f, 28.0f, 300, false, {0.34f, 0.30f, 0.16f}, false, false,
                     "Madeira til / stink laurel; large glossy obovate leaves, acorn-like berries, tall humid laurissilva trunk.");
        setTrunk(p, 1.02f, 0.15f, 0.04f, 0.64f, 1.0f, 0.32f, 0.20f, 0.16f, 0.24f, 4, 0.04f, 0.03f, 0.25f, 0.30f, 0.28f);
        setBark(p, BarkType::Fissured, {0.33f, 0.29f, 0.24f}, {0.18f, 0.15f, 0.12f}, 0.68f, 0.50f, 4.0f, 1.05f, 0.0f, 0.08f, 0.16f, 0.28f, 30);
        setRoots(p, RootArchitecture::Heart, RootMode::Both, 0.48f, 0.94f, 0.62f, 7, 0.78f, 0.6f, 0.32f, 0.24f, 0.18f, 0.46f, 0.30f, 0.48f);
        setCrown(p, CrownShape::Ellipsoid, 1.48f, 1.02f, 0.82f, 1.0f, 0.03f, -0.02f, 0.16f, 1320);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.48f, 0.16f, 0.062f, 0.07f, 0.0f, 0.20f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 6, 0.88f, 50.0f, 15.0f, 0.20f, 1.05f, 0.10f, 0.24f, 1.15f, 0.07f);
        setThickness(p, TaperFunction::PipeModel, 0.086f, 0.011f, 2.35f, 0.968f);
        p.foliage = broadleafFoliage({0.09f, 0.32f, 0.07f}, {0.36f, 0.58f, 0.14f}, 0.90f, 280);
        setFoliageMorph(p, FoliageArchitecture::Broadleaf, FoliageDistributionMode::Cluster, FoliageShape::Elliptic, 0.90f, 0.060f, 280, 0.46f, 1, 1.55f, 0.88f, 0.48f, 0.10f, 0.22f, 0.35f, 0.45f, 0.52f, 0.80f, 1.15f, 1.22f, 0.68f, 0.06f);
        p.foliage.clusterGroupCount = 3;
        p.foliage.clusterRadius = 0.16f;
        p.foliage.autumnMix = 0.12f;
        p.foliage.seed = 131;
        setFeatures(p, true, true, BotanicalFeatureType::Blossom, BotanicalFeatureType::Berry, {0.86f, 0.84f, 0.50f}, {0.20f, 0.17f, 0.10f}, 0.36f, 0.62f, 0.25f, 0.42f, TreeSeason::Spring, TreeSeason::Autumn, 0.12f, 0.58f, 32, 2, false);
        set(TreeSpeciesId::MadeiraTil, std::move(p));
    }

    // 29. Madeira Heather (Erica arborea)
    {
        auto p = baseProfile(TreeSpeciesId::MadeiraHeather);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Ericaceae", "Erica", "evergreen tree-heath", true,
                     4.0f, 10.0f, 120, false, {0.40f, 0.28f, 0.14f}, false, false,
                     "Madeira tree heath; gnarled fibrous trunk, ericoid needle-like leaves, profuse white-pink bell flowers.");
        setTrunk(p, 0.55f, 0.26f, 0.10f, 0.32f, 1.4f, 0.25f, 0.18f, 0.30f, 0.35f, 3, 0.08f, 0.06f, 0.20f, 0.25f, 0.35f);
        setBark(p, BarkType::Fibrous, {0.34f, 0.27f, 0.20f}, {0.18f, 0.14f, 0.11f}, 0.72f, 0.48f, 4.0f, 0.85f, 0.0f, 0.18f, 0.35f, 0.32f, 29);
        setRoots(p, RootArchitecture::Fibrous, RootMode::Both, 0.34f, 0.62f, 0.64f, 8, 0.82f, 1.0f, 0.35f, 0.18f, 0.12f, 0.42f, 0.35f, 0.40f);
        setCrown(p, CrownShape::Ellipsoid, 0.95f, 0.72f, 0.60f, 0.95f, 0.04f, -0.03f, 0.20f, 1050);
        setGrowth(p, TreeGrowthStrategy::SpaceColonization, 0.42f, 0.14f, 0.058f, 0.04f);
        setBranching(p, 5, 0.86f, 48.0f, 18.0f, 0.28f, 0.94f, 0.12f, 0.18f, 1.25f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.050f, 0.008f, 2.25f, 0.968f);
        p.foliage = broadleafFoliage({0.08f, 0.26f, 0.07f}, {0.28f, 0.46f, 0.12f}, 0.86f, 220);
        setFoliageMorph(p, FoliageArchitecture::Needles, FoliageDistributionMode::AlongBranch, FoliageShape::Needle, 0.86f, 0.032f, 220, 0.32f, 1, 1.55f, 0.45f, 0.46f, 0.0f, 0.55f, 0.25f, 0.20f, 0.30f, 0.80f, 1.15f, 1.22f, 0.70f, 0.10f);
        p.foliage.alongBranchSpacing = 0.055f;
        p.foliage.winterDensityScale = 0.72f;
        p.foliage.seed = 137;
        setFeatures(p, true, false, BotanicalFeatureType::Blossom, BotanicalFeatureType::Berry, {0.92f, 0.88f, 0.86f}, {0.34f, 0.24f, 0.14f}, 0.42f, 0.35f, 0.50f, 0.0f, TreeSeason::Spring, TreeSeason::Summer, 0.10f, 0.60f, 36, 1, false);
        set(TreeSpeciesId::MadeiraHeather, std::move(p));
    }

    // 30. Madeira Juniper (Juniperus cedrus)
    {
        auto p = baseProfile(TreeSpeciesId::MadeiraJuniper);
        p.ages = makeAges(AgeStyle::Gnarled);
        setBotanical(p, "Cupressaceae", "Juniperus", "evergreen highland conifer", true,
                     4.0f, 12.0f, 500, false, {0.34f, 0.30f, 0.16f}, false, true,
                     "Madeira juniper; twisted fissured trunk, blue-green needle/scale foliage, persistent berry-like cones.");
        setTrunk(p, 0.70f, 0.24f, 0.08f, 0.40f, 1.3f, 0.30f, 0.18f, 0.30f, 0.32f, 3, 0.08f, 0.07f, 0.28f, 0.30f, 0.30f);
        setBark(p, BarkType::Fissured, {0.36f, 0.32f, 0.27f}, {0.19f, 0.16f, 0.13f}, 0.72f, 0.62f, 3.8f, 0.95f, 0.0f, 0.25f, 0.35f, 0.28f, 30);
        setRoots(p, RootArchitecture::Lateral, RootMode::Both, 0.46f, 0.76f, 0.58f, 6, 0.72f, 0.65f, 0.30f, 0.25f, 0.18f, 0.44f, 0.40f, 0.48f);
        setCrown(p, CrownShape::Ellipsoid, 1.18f, 0.74f, 0.72f, 1.0f, 0.04f, -0.03f, 0.20f, 1000);
        setGrowth(p, TreeGrowthStrategy::Hybrid, 0.42f, 0.16f, 0.060f, 0.10f, 0.0f, 0.20f);
        p.growth.attractorWeight = 1.0f;
        p.growth.directionalWeight = 0.10f;
        setBranching(p, 5, 0.80f, 44.0f, 16.0f, 0.20f, 0.94f, 0.10f, 0.35f, 1.10f, 0.06f);
        setThickness(p, TaperFunction::PipeModel, 0.058f, 0.009f, 2.30f, 0.968f);
        p.foliage = needleFoliage({0.08f, 0.28f, 0.12f}, {0.26f, 0.44f, 0.22f}, FoliageDistributionMode::Whorl, 0.88f, 210);
        setFoliageMorph(p, FoliageArchitecture::Scale, FoliageDistributionMode::Whorl, FoliageShape::Needle, 0.88f, 0.042f, 210, 0.32f, 1, 1.65f, 0.72f, 0.56f, 0.0f, 0.70f, 0.35f, 0.0f, 0.0f, 0.78f, 1.15f, 1.22f, 0.68f, 0.10f);
        p.foliage.whorlCount = 5;
        p.foliage.whorlSpacing = 0.085f;
        p.foliage.winterDensityScale = 0.75f;
        p.foliage.seed = 139;
        setFeatures(p, false, true, BotanicalFeatureType::Catkin, BotanicalFeatureType::PineCone, {0.72f, 0.68f, 0.32f}, {0.34f, 0.36f, 0.30f}, 0.35f, 0.62f, 0.15f, 0.38f, TreeSeason::Spring, TreeSeason::Autumn, 0.09f, 0.55f, 26, 2, true);
        set(TreeSpeciesId::MadeiraJuniper, std::move(p));
    }

    // Keep the foliage seasonal flag consistent with the botanical habit after
    // each profile has assigned its complete FoliageParameters block.
    for (TreeSpeciesProfile& p : profiles)
        p.foliage.evergreen = p.botanical.evergreen;
    return profiles;
}

} // namespace

const TreeSpeciesProfile& TreeSpeciesRegistry::profile(TreeSpeciesId id) {
    static const std::array<TreeSpeciesProfile, kTreeSpeciesCount> profiles =
        buildProfiles();
    const std::size_t index = static_cast<std::size_t>(id);
    if (index >= profiles.size())
        return profiles[static_cast<std::size_t>(TreeSpeciesId::GenericBroadleaf)];
    return profiles[index];
}

std::span<const TreeSpeciesProfile> TreeSpeciesRegistry::profiles() {
    static const std::array<TreeSpeciesProfile, kTreeSpeciesCount> built =
        buildProfiles();
    return std::span<const TreeSpeciesProfile>(built.data(), built.size());
}

bool TreeSpeciesRegistry::contains(TreeSpeciesId id) {
    return static_cast<std::size_t>(id) < kTreeSpeciesCount;
}

} // namespace tree
