#pragma once

#include "src/world/trees/AttractorDistribution.hpp"
#include "src/world/trees/CrownShape.hpp"
#include "src/world/trees/FoliageBump.hpp"
#include "src/world/trees/FoliageParameters.hpp"
#include "src/world/trees/FoliageShape.hpp"
#include "src/world/trees/TaperFunction.hpp"
#include "src/world/trees/TreeParameters.hpp"

namespace tree {

// Tree archetypes from Runions, Lane & Prusinkiewicz, "Modeling Trees with a
// Space Colonization Algorithm" (NPH 2007), Figures 3-9 and 12. The presets
// adapt the paper's N/dk/di proportions to this engine's normalized tree space
// (crown roughly 1.5 units across) and to the 2-unit octree leaves.
//
// The cork oak (Quercus suber) age series extends the same generator with a
// botanical rather than paper-derived archetype: a narrow sapling, a widening
// middle-aged crown and a broad, low old tree.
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
    CorkYoung,      // young cork oak: narrow crown
    CorkMiddleAged, // cork oak with a widening crown
    CorkOld,        // old cork oak: broad, low, heavy limbs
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
        case TreePreset::CorkYoung:      return "Cork Oak - Young";
        case TreePreset::CorkMiddleAged: return "Cork Oak - Middle-Aged";
        case TreePreset::CorkOld:        return "Cork Oak - Old & Wide";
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
        case TreePreset::CorkYoung:      return "young cork oak: narrow crown, tip leaves";
        case TreePreset::CorkMiddleAged: return "middle-aged cork oak: widening crown, tip leaves";
        case TreePreset::CorkOld:        return "old cork oak: broad low crown, tip leaves";
        default:                  return "custom parameters";
    }
}

// Foliage configuration of one paper archetype. Every preset carries its own
// complete FoliageParameters: shape, deformation, placement and palette are
// tuned to the branch architecture rather than copied from a single default.
// The Generic entry intentionally returns the historical defaults unchanged.
inline FoliageParameters treePresetFoliage(TreePreset preset) {
    FoliageParameters f;
    f.enabled = true;
    f.materialIndex = 3;

    switch (preset) {
        case TreePreset::Generic:
            break;

        case TreePreset::Paper3a:
            // Dense, fine-branched crown: small rounded clusters, kept in the
            // outer shell so the branch structure still reads through them.
            f.density = 0.55f;
            f.minDepthFraction = 0.45f;
            f.minBranchOrder = 1;
            f.size = 0.042f;
            f.sizeJitter = 0.30f;
            f.lengthScale = 1.15f;
            f.widthScale = 1.05f;
            f.thickness = 0.58f;
            f.outwardOffset = 0.030f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.48f;
            f.maxClusters = 200;
            f.shape = FoliageShape::Round;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 6.0f;
            f.bumpAmplitude = 0.30f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.09f, 0.30f, 0.05f);
            f.secondaryColor = glm::vec3(0.30f, 0.55f, 0.09f);
            f.colorNoiseFrequency = 2.5f;
            f.colorVariation = 0.55f;
            break;

        case TreePreset::Paper3b:
            // Open irregular crown: fewer, larger elliptical clusters with a
            // sine ripple so the canopy is broken into distinct masses.
            f.density = 0.40f;
            f.minDepthFraction = 0.50f;
            f.minBranchOrder = 1;
            f.size = 0.058f;
            f.sizeJitter = 0.50f;
            f.lengthScale = 1.45f;
            f.widthScale = 1.10f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.050f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.50f;
            f.maxClusters = 120;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Sine;
            f.bumpFrequency = 3.0f;
            f.bumpAmplitude = 0.34f;
            f.bumpRotationDeg = 25.0f;
            f.primaryColor = glm::vec3(0.18f, 0.44f, 0.08f);
            f.secondaryColor = glm::vec3(0.50f, 0.72f, 0.16f);
            f.colorNoiseFrequency = 1.8f;
            f.colorVariation = 0.65f;
            break;

        case TreePreset::Paper3c:
            // Long smooth limbs, sparse canopy: long lanceolate leaves follow
            // the limbs and leave the inner crown open.
            f.density = 0.35f;
            f.minDepthFraction = 0.52f;
            f.minBranchOrder = 1;
            f.size = 0.055f;
            f.sizeJitter = 0.55f;
            f.lengthScale = 1.85f;
            f.widthScale = 1.20f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.060f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.52f;
            f.maxClusters = 110;
            f.shape = FoliageShape::Lanceolate;
            f.bump = FoliageBump::Sine;
            f.bumpFrequency = 2.2f;
            f.bumpAmplitude = 0.28f;
            f.bumpRotationDeg = 90.0f;
            f.primaryColor = glm::vec3(0.22f, 0.48f, 0.12f);
            f.secondaryColor = glm::vec3(0.58f, 0.76f, 0.22f);
            f.colorNoiseFrequency = 2.2f;
            f.colorVariation = 0.60f;
            break;

        case TreePreset::Paper3d:
            // Very sparse: a handful of large, soft clusters; no deformation
            // so the few leaves keep a clean silhouette.
            f.density = 0.28f;
            f.minDepthFraction = 0.50f;
            f.minBranchOrder = 1;
            f.size = 0.065f;
            f.sizeJitter = 0.45f;
            f.lengthScale = 1.30f;
            f.widthScale = 1.15f;
            f.thickness = 0.60f;
            f.outwardOffset = 0.070f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 70;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::None;
            f.bumpFrequency = 4.0f;
            f.bumpAmplitude = 0.0f;
            f.primaryColor = glm::vec3(0.26f, 0.48f, 0.14f);
            f.secondaryColor = glm::vec3(0.62f, 0.72f, 0.24f);
            f.colorNoiseFrequency = 2.8f;
            f.colorVariation = 0.65f;
            break;

        case TreePreset::Paper4a:
            // Fan shrub: broad lobed leaves fill the flat fan; spikes break up
            // the wide silhouette without hiding the radial stems.
            f.density = 0.62f;
            f.minDepthFraction = 0.35f;
            f.minBranchOrder = 1;
            f.size = 0.050f;
            f.sizeJitter = 0.35f;
            f.lengthScale = 1.10f;
            f.widthScale = 1.10f;
            f.thickness = 0.60f;
            f.outwardOffset = 0.020f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 150;
            f.shape = FoliageShape::Lobed;
            f.bump = FoliageBump::Spikes;
            f.bumpFrequency = 6.0f;
            f.bumpAmplitude = 0.30f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.14f, 0.40f, 0.06f);
            f.secondaryColor = glm::vec3(0.55f, 0.76f, 0.14f);
            f.colorNoiseFrequency = 3.5f;
            f.colorVariation = 0.70f;
            break;

        case TreePreset::Paper4b:
            // Same fan, meandering tips: a regular saw ripple makes the
            // clusters read as wind-rumpled.
            f.density = 0.50f;
            f.minDepthFraction = 0.40f;
            f.minBranchOrder = 1;
            f.size = 0.052f;
            f.sizeJitter = 0.55f;
            f.lengthScale = 1.30f;
            f.widthScale = 1.05f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.030f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.45f;
            f.maxClusters = 130;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Saw;
            f.bumpFrequency = 8.0f;
            f.bumpAmplitude = 0.20f;
            f.bumpRotationDeg = 45.0f;
            f.primaryColor = glm::vec3(0.17f, 0.38f, 0.07f);
            f.secondaryColor = glm::vec3(0.48f, 0.68f, 0.11f);
            f.colorNoiseFrequency = 3.0f;
            f.colorVariation = 0.65f;
            break;

        case TreePreset::Paper5a:
            // Wide spreading crown: rounded clusters concentrated in the outer
            // canopy; the perlin amplitude is low to avoid inflating it.
            f.density = 0.55f;
            f.minDepthFraction = 0.45f;
            f.minBranchOrder = 1;
            f.size = 0.052f;
            f.sizeJitter = 0.40f;
            f.lengthScale = 1.20f;
            f.widthScale = 1.10f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.040f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.48f;
            f.maxClusters = 200;
            f.shape = FoliageShape::Round;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 5.0f;
            f.bumpAmplitude = 0.26f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.12f, 0.36f, 0.06f);
            f.secondaryColor = glm::vec3(0.40f, 0.62f, 0.10f);
            f.colorNoiseFrequency = 2.4f;
            f.colorVariation = 0.60f;
            break;

        case TreePreset::Paper5b:
            // Spreading with gnarly tips: elliptical leaves and a sine ripple
            // follow the irregular outer branches.
            f.density = 0.48f;
            f.minDepthFraction = 0.48f;
            f.minBranchOrder = 1;
            f.size = 0.054f;
            f.sizeJitter = 0.50f;
            f.lengthScale = 1.35f;
            f.widthScale = 1.10f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.050f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.50f;
            f.maxClusters = 170;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Sine;
            f.bumpFrequency = 3.6f;
            f.bumpAmplitude = 0.30f;
            f.bumpRotationDeg = 20.0f;
            f.primaryColor = glm::vec3(0.15f, 0.40f, 0.08f);
            f.secondaryColor = glm::vec3(0.52f, 0.70f, 0.14f);
            f.colorNoiseFrequency = 2.8f;
            f.colorVariation = 0.68f;
            break;

        case TreePreset::Paper6a:
            // Columnar crown: narrow needle volumes packed along the upright
            // laterals, keeping the vertical silhouette continuous.
            f.density = 0.58f;
            f.minDepthFraction = 0.38f;
            f.minBranchOrder = 1;
            f.size = 0.060f;
            f.sizeJitter = 0.30f;
            f.lengthScale = 2.20f;
            f.widthScale = 1.50f;
            f.thickness = 0.80f;
            f.outwardOffset = 0.020f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 200;
            f.shape = FoliageShape::Needle;
            f.bump = FoliageBump::None;
            f.bumpFrequency = 6.0f;
            f.bumpAmplitude = 0.0f;
            f.primaryColor = glm::vec3(0.10f, 0.33f, 0.07f);
            f.secondaryColor = glm::vec3(0.28f, 0.52f, 0.10f);
            f.colorNoiseFrequency = 3.5f;
            f.colorVariation = 0.58f;
            break;

        case TreePreset::Paper6b:
            // Conical crown: long needles with a fine perlin jitter, filling
            // the cone from the lower skirt to the leader.
            f.density = 0.62f;
            f.minDepthFraction = 0.35f;
            f.minBranchOrder = 1;
            f.size = 0.058f;
            f.sizeJitter = 0.30f;
            f.lengthScale = 2.00f;
            f.widthScale = 1.35f;
            f.thickness = 0.75f;
            f.outwardOffset = 0.030f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 220;
            f.shape = FoliageShape::Needle;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 9.0f;
            f.bumpAmplitude = 0.35f;
            f.bumpRotationDeg = 90.0f;
            f.primaryColor = glm::vec3(0.08f, 0.30f, 0.06f);
            f.secondaryColor = glm::vec3(0.22f, 0.46f, 0.08f);
            f.colorNoiseFrequency = 3.2f;
            f.colorVariation = 0.55f;
            break;

        case TreePreset::Paper7:
            // Envelope shrub / flowers: the existing purple round clusters,
            // spread along the shell only.
            f.density = 0.55f;
            f.minDepthFraction = 0.55f;
            f.minBranchOrder = 1;
            f.size = 0.050f;
            f.sizeJitter = 0.45f;
            f.lengthScale = 1.25f;
            f.widthScale = 1.00f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.050f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.42f;
            f.maxClusters = 140;
            f.shape = FoliageShape::Round;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 4.5f;
            f.bumpAmplitude = 0.14f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.52f, 0.10f, 0.62f);
            f.secondaryColor = glm::vec3(0.82f, 0.34f, 0.78f);
            f.colorNoiseFrequency = 4.0f;
            f.colorVariation = 0.70f;
            break;

        case TreePreset::Paper8:
            // Mature tree: many fine twigs, full elliptical canopy. The bell
            // bump gives a soft directional swell to otherwise small leaves.
            f.density = 0.55f;
            f.minDepthFraction = 0.46f;
            f.minBranchOrder = 1;
            f.size = 0.050f;
            f.sizeJitter = 0.38f;
            f.lengthScale = 1.35f;
            f.widthScale = 1.10f;
            f.thickness = 0.55f;
            f.outwardOffset = 0.035f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 240;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Bell;
            f.bumpFrequency = 1.6f;
            f.bumpAmplitude = 0.24f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.13f, 0.38f, 0.07f);
            f.secondaryColor = glm::vec3(0.44f, 0.66f, 0.12f);
            f.colorNoiseFrequency = 2.0f;
            f.colorVariation = 0.62f;
            break;

        case TreePreset::Paper9:
            // Pendulous crown: long lanceolate leaves hang along the weeping
            // branches; the decay bump biases the surface toward the tips.
            f.density = 0.50f;
            f.minDepthFraction = 0.35f;
            f.minBranchOrder = 1;
            f.size = 0.055f;
            f.sizeJitter = 0.45f;
            f.lengthScale = 2.00f;
            f.widthScale = 1.25f;
            f.thickness = 0.50f;
            f.outwardOffset = 0.050f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 200;
            f.shape = FoliageShape::Lanceolate;
            f.bump = FoliageBump::Decay;
            f.bumpFrequency = 2.0f;
            f.bumpAmplitude = 0.32f;
            f.bumpRotationDeg = 90.0f;
            f.primaryColor = glm::vec3(0.24f, 0.50f, 0.10f);
            f.secondaryColor = glm::vec3(0.62f, 0.78f, 0.20f);
            f.colorNoiseFrequency = 2.2f;
            f.colorVariation = 0.70f;
            break;

        case TreePreset::Paper12:
            // Leafy tree: the established green elliptic canopy.
            f.density = 0.55f;
            f.minDepthFraction = 0.50f;
            f.minBranchOrder = 1;
            f.size = 0.060f;
            f.sizeJitter = 0.45f;
            f.lengthScale = 1.60f;
            f.widthScale = 1.00f;
            f.thickness = 0.45f;
            f.outwardOffset = 0.050f;
            f.surfaceOnly = true;
            f.surfaceThreshold = 0.45f;
            f.maxClusters = 170;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 5.0f;
            f.bumpAmplitude = 0.50f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.10f, 0.35f, 0.06f);
            f.secondaryColor = glm::vec3(0.38f, 0.62f, 0.10f);
            f.colorNoiseFrequency = 3.0f;
            f.colorVariation = 0.70f;
            break;

        case TreePreset::CorkYoung:
            // Quercus suber sapling: small leathery elliptic leaves in whorls
            // at the ends of the outer twigs. A high depth fraction keeps the
            // inner stems bare, like a real cork oak.
            f.density = 0.90f;
            f.minDepthFraction = 0.68f;
            f.minBranchOrder = 2;
            f.size = 0.040f;
            f.sizeJitter = 0.35f;
            f.lengthScale = 1.30f;
            f.widthScale = 0.95f;
            f.thickness = 0.50f;
            f.outwardOffset = 0.030f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 200;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 7.0f;
            f.bumpAmplitude = 0.20f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.11f, 0.31f, 0.07f);
            f.secondaryColor = glm::vec3(0.32f, 0.50f, 0.12f);
            f.colorNoiseFrequency = 3.0f;
            f.colorVariation = 0.55f;
            break;

        case TreePreset::CorkMiddleAged:
            // The crown has widened but the leaves still sit on the fine outer
            // twigs only; the heavy inner limbs stay visible through the
            // canopy.
            f.density = 0.85f;
            f.minDepthFraction = 0.72f;
            f.minBranchOrder = 2;
            f.size = 0.046f;
            f.sizeJitter = 0.35f;
            f.lengthScale = 1.30f;
            f.widthScale = 0.95f;
            f.thickness = 0.50f;
            f.outwardOffset = 0.030f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 290;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 7.0f;
            f.bumpAmplitude = 0.20f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.10f, 0.29f, 0.06f);
            f.secondaryColor = glm::vec3(0.30f, 0.48f, 0.11f);
            f.colorNoiseFrequency = 2.8f;
            f.colorVariation = 0.55f;
            break;

        case TreePreset::CorkOld:
            // Broad old cork oak: the same tip-leaf whorls, spread over a much
            // larger canopy. 0.76 of the maximum branch depth keeps foliage on
            // the terminal twigs of the wide crown.
            f.density = 0.88f;
            f.minDepthFraction = 0.76f;
            f.minBranchOrder = 2;
            f.size = 0.052f;
            f.sizeJitter = 0.35f;
            f.lengthScale = 1.30f;
            f.widthScale = 0.95f;
            f.thickness = 0.50f;
            f.outwardOffset = 0.030f;
            f.surfaceOnly = false;
            f.surfaceThreshold = 0.55f;
            f.maxClusters = 320;
            f.shape = FoliageShape::Elliptic;
            f.bump = FoliageBump::Perlin;
            f.bumpFrequency = 7.0f;
            f.bumpAmplitude = 0.20f;
            f.bumpRotationDeg = 0.0f;
            f.primaryColor = glm::vec3(0.09f, 0.27f, 0.055f);
            f.secondaryColor = glm::vec3(0.28f, 0.45f, 0.10f);
            f.colorNoiseFrequency = 2.4f;
            f.colorVariation = 0.55f;
            break;

        default:
            break;
    }
    return f;
}

inline TreeParameters treePresetParameters(TreePreset preset) {
    TreeParameters p;
    p.foliage = treePresetFoliage(preset);

    switch (preset) {
        case TreePreset::Generic:
            // The interactive default from the previous iteration: a compact
            // tree with green leaf clusters.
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
            break;

        case TreePreset::CorkYoung:
            // A young Quercus suber: a slim trunk with a narrow, upright
            // ellipsoid crown. The positive upward bias keeps the sapling
            // leader dominant while the lower limbs still spread.
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.05f;
            p.crownRadiusXZ = 0.50f;
            p.crownRadiusY = 0.58f;
            p.attractorCount = 900;
            p.segmentLength = 0.060f;
            p.killRadius = 0.15f;
            p.influenceRadius = 0.42f;
            p.upwardBias = 0.14f;
            p.maxIterations = 500;
            p.taperFunction = TaperFunction::Exponential;
            p.rootRadius = 0.038f;
            p.taper = 0.968f;
            p.minRadius = 0.014f;
            break;

        case TreePreset::CorkMiddleAged:
            // Transitional cork oak: the trunk is thickening (pipe model) and
            // the crown has started to spread, but it is still taller than the
            // old tree and keeps a visible leader.
            p.crownShape = CrownShape::Ellipsoid;
            p.crownCenterY = 1.20f;
            p.crownRadiusXZ = 0.80f;
            p.crownRadiusY = 0.55f;
            p.attractorCount = 1300;
            p.segmentLength = 0.060f;
            p.killRadius = 0.17f;
            p.influenceRadius = 0.48f;
            p.upwardBias = 0.08f;
            p.maxIterations = 550;
            p.taperFunction = TaperFunction::PipeModel;
            p.pipeExponent = 2.4f;
            p.rootRadius = 0.072f;
            p.minRadius = 0.013f;
            break;

        case TreePreset::CorkOld:
            // Old, broad cork oak: a short heavy trunk (low fork), wide
            // spreading limbs and a low teardrop crown. The tight segment
            // length and influence radius produce many fine terminal twigs;
            // the pipe model carries the trunk's mass into the heavy limbs.
            p.crownShape = CrownShape::Teardrop;
            p.crownCenterY = 1.18f;
            p.crownRadiusXZ = 1.12f;
            p.crownRadiusY = 0.68f;
            p.attractorCount = 2300;
            p.segmentLength = 0.058f;
            p.killRadius = 0.16f;
            p.influenceRadius = 0.46f;
            p.upwardBias = 0.012f;
            p.maxIterations = 750;
            p.maxNodes = 1500;
            p.taperFunction = TaperFunction::PipeModel;
            p.pipeExponent = 2.4f;
            p.rootRadius = 0.115f;
            p.minRadius = 0.011f;
            break;

        default:
            break;
    }
    // Preserve the authored paper/Cork parameter snapshots while tagging the
    // Cork age series with the species/lifecycle metadata of the framework.
    if (preset == TreePreset::CorkYoung) {
        p.species = TreeSpeciesId::CorkOak;
        p.ageStage = TreeAgeStage::Young;
    } else if (preset == TreePreset::CorkMiddleAged) {
        p.species = TreeSpeciesId::CorkOak;
        p.ageStage = TreeAgeStage::Mature;
    } else if (preset == TreePreset::CorkOld) {
        p.species = TreeSpeciesId::CorkOak;
        p.ageStage = TreeAgeStage::Old;
    }
    return p;
}

} // namespace tree
