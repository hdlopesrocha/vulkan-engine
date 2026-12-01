#pragma once

#include "TreeParameters.hpp"

namespace tree {

// Tree archetypes from Runions, Lane & Prusinkiewicz, "Modeling Trees with a
// Space Colonization Algorithm" (NPH 2007), Figures 3-9 and 12. The presets
// adapt the paper's N/dk/di proportions to this engine's normalized tree space
// (crown roughly 1.5 units across) and to the 2-unit octree leaves.
enum class TreePreset {
    Generic = 0,
    Paper3a, // dense, tall crown (N=12000, dk=2D)
    Paper3b, // sparser, irregular (N=1500, dk=2D)
    Paper3c, // smooth, sparse (N=12000, dk=20D)
    Paper3d, // very sparse (N=375, dk=20D)
    Paper4a, // fan shrub, di=inf
    Paper4b, // fan shrub, di=17D
    Paper5a, // spreading tree, infinite envelope, di=inf
    Paper5b, // spreading tree, di=8D
    Paper6a, // columnar crown
    Paper6b, // conical crown
    Paper7,  // envelope-only shrub (flowers)
    Paper8,  // mature tree with filled twigs
    Paper9,  // pendulous branches
    Paper12, // tree with leaves
    Count
};

inline const char* treePresetName(TreePreset preset) {
    switch (preset) {
        case TreePreset::Generic: return "Custom / Generic";
        case TreePreset::Paper3a: return "Paper 3a - Dense";
        case TreePreset::Paper3b: return "Paper 3b - Open";
        case TreePreset::Paper3c: return "Paper 3c - Smooth Sparse";
        case TreePreset::Paper3d: return "Paper 3d - Very Sparse";
        case TreePreset::Paper4a: return "Paper 4a - Fan Shrub";
        case TreePreset::Paper4b: return "Paper 4b - Fan, Wiggly";
        case TreePreset::Paper5a: return "Paper 5a - Spreading";
        case TreePreset::Paper5b: return "Paper 5b - Spreading, Wiggly";
        case TreePreset::Paper6a: return "Paper 6a - Columnar";
        case TreePreset::Paper6b: return "Paper 6b - Conical";
        case TreePreset::Paper7:  return "Paper 7 - Envelope Shrub (flowers)";
        case TreePreset::Paper8:  return "Paper 8 - Mature Tree";
        case TreePreset::Paper9:  return "Paper 9 - Pendulous";
        case TreePreset::Paper12: return "Paper 12 - Leafy Tree";
        default: return "?";
    }
}

// Paper values for the selected archetype, shown by the editor. The stored
// parameters are scaled to this engine's normalized tree space; these are the
// original N/dk/di (and envelope) combinations from the figures.
inline const char* treePresetSourceParams(TreePreset preset) {
    switch (preset) {
        case TreePreset::Paper3a: return "N=12000, dk=2D";
        case TreePreset::Paper3b: return "N=1500, dk=2D";
        case TreePreset::Paper3c: return "N=12000, dk=20D";
        case TreePreset::Paper3d: return "N=375, dk=20D";
        case TreePreset::Paper4a: return "fan envelope, di=inf";
        case TreePreset::Paper4b: return "fan envelope, di=17D";
        case TreePreset::Paper5a: return "infinite envelope, di=inf";
        case TreePreset::Paper5b: return "infinite envelope, di=8D";
        case TreePreset::Paper6a: return "columnar envelope";
        case TreePreset::Paper6b: return "conical envelope";
        case TreePreset::Paper7:  return "shell attractors near the envelope";
        case TreePreset::Paper8:  return "continuously added attractors";
        case TreePreset::Paper9:  return "downward tropism (pendulous)";
        case TreePreset::Paper12: return "leaves around the branches";
        default:                  return "custom parameters";
    }
}

inline TreeParameters treePresetParameters(TreePreset preset) {
    TreeParameters p;
    p.foliage.enabled = false; // bare-skeleton presets by default

    switch (preset) {
        case TreePreset::Generic:
            // The interactive default from the previous iteration: a compact
            // tree with green leaf clusters.
            p.foliage.enabled = true;
            break;

        case TreePreset::Paper3a:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.45f;
            p.crownRadiusXZ = 0.62f;
            p.crownRadiusY = 0.70f;
            p.attractorCount = 1200;
            p.segmentLength = 0.060f;
            p.killRadius = 0.15f;
            p.influenceRadius = 0.35f;
            p.upwardBias = 0.08f;
            p.maxIterations = 500;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.050f;
            p.taper = 0.970f;
            p.minRadius = 0.016f;
            break;

        case TreePreset::Paper3b:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.35f;
            p.crownRadiusXZ = 0.72f;
            p.crownRadiusY = 0.65f;
            p.attractorCount = 800;
            p.segmentLength = 0.075f;
            p.killRadius = 0.18f;
            p.influenceRadius = 0.32f;
            p.upwardBias = 0.05f;
            p.maxIterations = 400;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.045f;
            p.taper = 0.965f;
            p.minRadius = 0.020f;
            break;

        case TreePreset::Paper3c:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.35f;
            p.crownRadiusXZ = 0.70f;
            p.crownRadiusY = 0.65f;
            p.attractorCount = 1000;
            p.segmentLength = 0.080f;
            p.killRadius = 0.32f;
            p.influenceRadius = 0.50f;
            p.upwardBias = 0.05f;
            p.maxIterations = 400;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.050f;
            p.taper = 0.970f;
            p.minRadius = 0.020f;
            break;

        case TreePreset::Paper3d:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.35f;
            p.crownRadiusXZ = 0.75f;
            p.crownRadiusY = 0.65f;
            p.attractorCount = 250;
            p.segmentLength = 0.090f;
            p.killRadius = 0.38f;
            p.influenceRadius = 0.45f;
            p.upwardBias = 0.04f;
            p.maxIterations = 400;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.050f;
            p.taper = 0.970f;
            p.minRadius = 0.020f;
            break;

        case TreePreset::Paper4a:
        case TreePreset::Paper4b:
            p.crownShape = CrownShape::Fan;
            p.crownCenterY = 0.75f;
            p.crownRadiusXZ = 0.95f;
            p.crownRadiusY = 0.55f;
            p.crownFlattenZ = 0.12f;
            p.attractorCount = 1600;
            p.segmentLength = 0.050f;
            p.killRadius = 0.10f;
            // 4a approximates di = infinity, 4b uses the paper's di = 17D.
            p.influenceRadius = preset == TreePreset::Paper4a ? 10.0f : 0.85f;
            p.upwardBias = 0.02f;
            p.maxIterations = 600;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.035f;
            p.taper = 0.975f;
            p.minRadius = 0.012f;
            break;

        case TreePreset::Paper5a:
        case TreePreset::Paper5b:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.35f;
            p.crownRadiusXZ = 1.00f;
            p.crownRadiusY = 0.60f;
            p.attractorCount = preset == TreePreset::Paper5a ? 2200 : 1200;
            p.segmentLength = 0.070f;
            p.killRadius = preset == TreePreset::Paper5a ? 0.18f : 0.26f;
            p.influenceRadius = preset == TreePreset::Paper5a ? 10.0f : 0.56f;
            p.upwardBias = 0.04f;
            p.maxIterations = 600;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.055f;
            p.taper = 0.970f;
            p.minRadius = 0.018f;
            break;

        case TreePreset::Paper6a:
            p.crownShape = CrownShape::Cylinder;
            p.crownCenterY = 1.20f;
            p.crownRadiusXZ = 0.42f;
            p.crownRadiusY = 0.95f;
            p.attractorCount = 1400;
            p.segmentLength = 0.060f;
            p.killRadius = 0.16f;
            p.influenceRadius = 0.40f;
            p.upwardBias = 0.14f;
            p.maxIterations = 600;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.045f;
            p.taper = 0.972f;
            p.minRadius = 0.016f;
            break;

        case TreePreset::Paper6b:
            p.crownShape = CrownShape::Cone;
            p.crownCenterY = 1.15f;
            p.crownRadiusXZ = 0.85f;
            p.crownRadiusY = 0.95f;
            p.attractorCount = 1400;
            p.segmentLength = 0.060f;
            p.killRadius = 0.16f;
            p.influenceRadius = 0.40f;
            p.upwardBias = 0.10f;
            p.maxIterations = 600;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.050f;
            p.taper = 0.972f;
            p.minRadius = 0.016f;
            break;

        case TreePreset::Paper7:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownDistribution = AttractorDistribution::Shell;
            p.crownShellThickness = 0.28f;
            p.crownCenterY = 1.00f;
            p.crownRadiusXZ = 0.95f;
            p.crownRadiusY = 0.55f;
            p.attractorCount = 1300;
            p.segmentLength = 0.070f;
            p.killRadius = 0.20f;
            p.influenceRadius = 0.40f;
            p.upwardBias = 0.03f;
            p.maxIterations = 500;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.035f;
            p.taper = 0.975f;
            p.minRadius = 0.014f;

            p.foliage.enabled = true;
            p.foliage.density = 0.50f;
            p.foliage.minDepthFraction = 0.55f;
            p.foliage.size = 0.050f;
            p.foliage.lengthScale = 1.25f;
            p.foliage.widthScale = 1.0f;
            p.foliage.thickness = 0.55f;
            p.foliage.maxClusters = 140;
            p.foliage.shape = FoliageShape::Round;
            p.foliage.bump = FoliageBump::Perlin;
            p.foliage.bumpFrequency = 4.5f;
            p.foliage.bumpAmplitude = 0.14f;
            p.foliage.primaryColor = glm::vec3(0.52f, 0.10f, 0.62f);
            p.foliage.secondaryColor = glm::vec3(0.82f, 0.34f, 0.78f);
            p.foliage.colorNoiseFrequency = 4.0f;
            p.foliage.colorVariation = 0.7f;
            break;

        case TreePreset::Paper8:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.35f;
            p.crownRadiusXZ = 1.05f;
            p.crownRadiusY = 0.75f;
            p.attractorCount = 1000;
            p.segmentLength = 0.050f;
            p.killRadius = 0.17f;
            p.influenceRadius = 0.40f;
            p.upwardBias = 0.08f;
            p.maxIterations = 600;
            p.maxNodes = 800;
            p.taperFunction = TaperFunction::PipeModel;
            p.pipeExponent = 2.5f;
            p.rootRadius = 0.090f;
            p.minRadius = 0.014f;
            break;

        case TreePreset::Paper9:
            p.crownShape = CrownShape::Umbrella;
            p.crownCenterY = 1.25f;
            p.crownRadiusXZ = 1.05f;
            p.crownRadiusY = 0.45f;
            p.attractorCount = 1800;
            p.segmentLength = 0.065f;
            p.killRadius = 0.16f;
            p.influenceRadius = 0.50f;
            p.upwardBias = -0.14f; // pendulous branches
            p.maxIterations = 500;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.048f;
            p.taper = 0.972f;
            p.minRadius = 0.018f;
            break;

        case TreePreset::Paper12:
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.35f;
            p.crownRadiusXZ = 1.00f;
            p.crownRadiusY = 0.65f;
            p.attractorCount = 1000;
            p.segmentLength = 0.060f;
            p.killRadius = 0.24f;
            p.influenceRadius = 0.45f;
            p.upwardBias = 0.05f;
            p.maxIterations = 500;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.060f;
            p.taper = 0.972f;
            p.minRadius = 0.016f;

            p.foliage.enabled = true;
            p.foliage.density = 0.50f;
            p.foliage.minDepthFraction = 0.50f;
            p.foliage.size = 0.060f;
            p.foliage.lengthScale = 1.6f;
            p.foliage.widthScale = 1.0f;
            p.foliage.thickness = 0.45f;
            p.foliage.maxClusters = 150;
            p.foliage.shape = FoliageShape::Elliptic;
            p.foliage.bump = FoliageBump::Perlin;
            p.foliage.bumpFrequency = 5.0f;
            p.foliage.bumpAmplitude = 0.50f;
            p.foliage.primaryColor = glm::vec3(0.10f, 0.35f, 0.06f);
            p.foliage.secondaryColor = glm::vec3(0.38f, 0.62f, 0.10f);
            p.foliage.colorNoiseFrequency = 3.0f;
            p.foliage.colorVariation = 0.7f;
            break;

        default:
            break;
    }
    return p;
}

} // namespace tree
