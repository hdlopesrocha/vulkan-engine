#include "src/geometry/procedural/ProceduralTextureSettings.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>

#include "src/geometry/procedural/ProceduralSdfBounds.hpp"
#include "src/geometry/procedural/ProceduralDisplacementEncoding.hpp"
#include "src/geometry/procedural/ProceduralTextureDocument.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/StadiumMaterialProfiles.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"

namespace {

using F = ProceduralTextureFamily;

bool hasToken(const char* name, const char* token) {
    return std::strstr(name, token) != nullptr;
}

void setColors(ProceduralTextureSettings& s,
               glm::vec3 primary, glm::vec3 secondary,
               glm::vec3 joint, glm::vec3 accent) {
    s.primaryColor = primary;
    s.secondaryColor = secondary;
    s.jointColor = joint;
    s.accentColor = accent;
}

// Authored per-texture refinements matched against the staged source pack.
// These adjust the generic family/subtype template to each loaded texture's
// palette, pattern scale and surface response while leaving every field fully
// editable in the Procedural Materials widget.
void applyAuthoredTextureOverrides(ProceduralTextureSettings& s,
                                   const char* name) {
    // ── Masonry / paving ────────────────────────────────────────────────
    if (std::strcmp(name, "Wall_Stone_010") == 0) {
        setColors(s, {0.42f, 0.25f, 0.14f}, {0.62f, 0.42f, 0.26f},
                  {0.09f, 0.075f, 0.06f}, {0.28f, 0.20f, 0.12f});
        s.patternScale = 4.5f; s.patternAspect = 1.7f;
        s.jointWidth = 0.05f; s.jointDepth = 0.55f;
        s.colorVariation = 0.45f; s.hueJitter = 0.60f;
        s.erosion = 0.35f; s.bevel = 0.20f; s.mossAmount = 0.05f;
        s.roughness = 0.82f;
    } else if (std::strcmp(name, "Wall_Stone_027") == 0) {
        setColors(s, {0.55f, 0.48f, 0.36f}, {0.70f, 0.64f, 0.50f},
                  {0.45f, 0.42f, 0.35f}, {0.47f, 0.47f, 0.42f});
        s.patternScale = 5.5f; s.patternAspect = 1.3f;
        s.cellJitter = 0.65f; s.jointWidth = 0.045f; s.jointDepth = 0.35f;
        s.colorVariation = 0.35f; s.hueJitter = 0.45f;
        s.erosion = 0.25f; s.bevel = 0.22f; s.mossAmount = 0.05f;
        s.roughness = 0.72f;
    } else if (std::strcmp(name, "Wall_Stone_031") == 0) {
        setColors(s, {0.34f, 0.34f, 0.33f}, {0.58f, 0.57f, 0.54f},
                  {0.055f, 0.055f, 0.055f}, {0.20f, 0.25f, 0.18f});
        s.patternScale = 4.2f; s.patternAspect = 1.1f;
        s.cellJitter = 0.75f; s.jointWidth = 0.06f; s.jointDepth = 0.50f;
        s.hueJitter = 0.35f; s.mossAmount = 0.08f; s.roughness = 0.85f;
    } else if (std::strcmp(name, "Pavement_Brick_001") == 0) {
        setColors(s, {0.46f, 0.36f, 0.21f}, {0.60f, 0.48f, 0.28f},
                  {0.075f, 0.065f, 0.04f}, {0.22f, 0.25f, 0.08f});
        s.patternScale = 6.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.085f; s.jointDepth = 0.62f;
        s.bevel = 0.24f; s.erosion = 0.42f; s.mossAmount = 0.30f;
        s.roughness = 0.85f; s.hueJitter = 0.38f;
    } else if (std::strcmp(name, "Concrete_Blocks_013") == 0) {
        setColors(s, {0.38f, 0.40f, 0.36f}, {0.54f, 0.55f, 0.49f},
                  {0.17f, 0.18f, 0.16f}, {0.32f, 0.35f, 0.25f});
        s.patternScale = 6.5f; s.patternAspect = 1.0f;
        s.jointWidth = 0.045f; s.jointDepth = 0.55f;
        s.bevel = 0.35f; s.erosion = 0.35f; s.roughness = 0.82f;
        s.hueJitter = 0.20f; s.colorVariation = 0.30f; s.relief = 0.95f;
    } else if (std::strcmp(name, "Portuguese_Floor_001") == 0) {
        setColors(s, {0.78f, 0.77f, 0.70f}, {0.68f, 0.67f, 0.60f},
                  {0.32f, 0.32f, 0.28f}, {0.55f, 0.55f, 0.48f});
        s.patternScale = 12.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.09f; s.jointDepth = 0.40f;
        s.bevel = 0.18f; s.erosion = 0.15f; s.mossAmount = 0.03f;
        s.roughness = 0.65f; s.hueJitter = 0.18f;
        s.colorVariation = 0.25f; s.glaze = 0.20f;
    } else if (std::strcmp(name, "Pavement_005") == 0) {
        setColors(s, {0.25f, 0.28f, 0.28f}, {0.45f, 0.48f, 0.47f},
                  {0.08f, 0.09f, 0.085f}, {0.20f, 0.28f, 0.15f});
        s.patternScale = 6.5f; s.jointWidth = 0.09f;
        s.jointDepth = 0.55f; s.bevel = 0.35f; s.roughness = 0.82f;
    } else if (std::strcmp(name, "Pavement_006") == 0) {
        setColors(s, {0.32f, 0.32f, 0.30f}, {0.50f, 0.50f, 0.46f},
                  {0.27f, 0.38f, 0.12f}, {0.38f, 0.50f, 0.16f});
        s.patternScale = 4.8f; s.patternAspect = 1.4f;
        s.jointWidth = 0.10f; s.jointDepth = 0.50f; s.jointTint = 0.90f;
        s.mossAmount = 0.55f; s.accentAmount = 0.60f;
        s.bevel = 0.20f; s.hueJitter = 0.30f; s.roughness = 0.88f;
    } else if (std::strcmp(name, "Stone_Floor_002") == 0) {
        setColors(s, {0.42f, 0.31f, 0.24f}, {0.60f, 0.50f, 0.39f},
                  {0.22f, 0.31f, 0.14f}, {0.32f, 0.42f, 0.18f});
        s.patternScale = 4.5f; s.patternAspect = 1.35f;
        s.cellJitter = 0.75f; s.jointWidth = 0.08f; s.jointDepth = 0.45f;
        s.mossAmount = 0.45f; s.jointTint = 0.80f;
        s.hueJitter = 0.50f; s.roughness = 0.88f;
    } else if (std::strcmp(name, "Stone_Tiles_003") == 0) {
        setColors(s, {0.52f, 0.52f, 0.50f}, {0.72f, 0.72f, 0.69f},
                  {0.28f, 0.28f, 0.27f}, {0.60f, 0.60f, 0.58f});
        s.patternScale = 7.5f; s.patternAspect = 1.5f;
        s.cellJitter = 0.80f; s.jointWidth = 0.035f; s.jointDepth = 0.30f;
        s.hueJitter = 0.30f; s.erosion = 0.20f; s.mossAmount = 0.03f;
        s.roughness = 0.62f; s.glaze = 0.20f;
    } else if (std::strcmp(name, "Stone_Floor_003") == 0) {
        setColors(s, {0.40f, 0.37f, 0.31f}, {0.58f, 0.55f, 0.47f},
                  {0.25f, 0.32f, 0.15f}, {0.35f, 0.45f, 0.17f});
        s.patternScale = 4.8f; s.cellJitter = 0.75f;
        s.jointWidth = 0.07f; s.mossAmount = 0.45f; s.jointTint = 0.70f;
        s.hueJitter = 0.40f; s.roughness = 0.88f;
    } else if (std::strcmp(name, "Stone_Path_001") == 0) {
        setColors(s, {0.20f, 0.17f, 0.13f}, {0.36f, 0.30f, 0.22f},
                  {0.06f, 0.05f, 0.04f}, {0.18f, 0.26f, 0.10f});
        s.patternScale = 4.5f; s.cellJitter = 0.75f;
        s.jointWidth = 0.09f; s.jointDepth = 0.55f;
        s.erosion = 0.50f; s.mossAmount = 0.12f; s.hueJitter = 0.50f;
        s.roughness = 0.86f;
    } else if (std::strcmp(name, "Stone_Path_002") == 0) {
        setColors(s, {0.25f, 0.25f, 0.22f}, {0.40f, 0.39f, 0.34f},
                  {0.20f, 0.27f, 0.12f}, {0.28f, 0.38f, 0.15f});
        s.patternScale = 8.5f; s.jointWidth = 0.10f;
        s.mossAmount = 0.50f; s.jointTint = 0.70f;
        s.hueJitter = 0.45f; s.roughness = 0.86f;
    } else if (std::strcmp(name, "Stone_Path_003") == 0) {
        setColors(s, {0.34f, 0.34f, 0.34f}, {0.55f, 0.55f, 0.54f},
                  {0.16f, 0.18f, 0.17f}, {0.20f, 0.28f, 0.16f});
        s.patternScale = 5.5f; s.patternAspect = 1.2f; s.cellJitter = 0.80f;
        s.jointWidth = 0.07f; s.jointDepth = 0.50f;
        s.hueJitter = 0.35f; s.roughness = 0.86f;
    } else if (std::strcmp(name, "Terracotta_Tiles_007") == 0) {
        setColors(s, {0.42f, 0.21f, 0.12f}, {0.58f, 0.35f, 0.21f},
                  {0.17f, 0.16f, 0.13f}, {0.22f, 0.35f, 0.12f});
        s.patternScale = 5.5f; s.patternAspect = 1.2f; s.cellJitter = 0.75f;
        s.jointWidth = 0.075f; s.jointDepth = 0.50f;
        s.mossAmount = 0.22f; s.hueJitter = 0.45f; s.roughness = 0.84f;
    } else if (std::strcmp(name, "Stone_Tiles_004") == 0) {
        setColors(s, {0.55f, 0.44f, 0.32f}, {0.70f, 0.58f, 0.44f},
                  {0.35f, 0.31f, 0.26f}, {0.55f, 0.45f, 0.34f});
        s.patternScale = 5.0f; s.patternAspect = 1.7f;
        s.jointWidth = 0.035f; s.jointDepth = 0.35f;
        s.colorVariation = 0.35f; s.hueJitter = 0.35f;
        s.erosion = 0.35f; s.roughness = 0.78f;
    // ── Wood ────────────────────────────────────────────────────────────
    } else if (std::strcmp(name, "Wood_007") == 0) {
        setColors(s, {0.48f, 0.29f, 0.13f}, {0.68f, 0.45f, 0.22f},
                  {0.20f, 0.10f, 0.045f}, {0.35f, 0.22f, 0.10f});
        s.patternScale = 3.0f; s.patternAspect = 0.35f;
        s.detailScale = 7.0f; s.grainScale = 24.0f; s.fiberScale = 10.0f;
        s.warp = 0.60f; s.roughness = 0.72f; s.shininess = 0.20f;
        s.crackAmount = 0.15f; s.hueJitter = 0.35f; s.mossAmount = 0.02f;
    } else if (std::strcmp(name, "Wood_015") == 0) {
        setColors(s, {0.10f, 0.075f, 0.06f}, {0.24f, 0.20f, 0.17f},
                  {0.025f, 0.02f, 0.018f}, {0.18f, 0.16f, 0.14f});
        s.patternScale = 3.5f; s.patternAspect = 0.30f;
        s.detailScale = 7.0f; s.grainScale = 22.0f; s.fiberScale = 10.0f;
        s.warp = 0.80f; s.roughness = 0.90f; s.shininess = 0.05f;
        s.crackAmount = 0.45f; s.hueJitter = 0.30f; s.mossAmount = 0.03f;
    } else if (std::strcmp(name, "Wood_012_Tiles") == 0) {
        setColors(s, {0.28f, 0.17f, 0.09f}, {0.42f, 0.28f, 0.16f},
                  {0.09f, 0.06f, 0.035f}, {0.30f, 0.24f, 0.13f});
        s.patternScale = 6.0f; s.jointWidth = 0.05f; s.jointDepth = 0.40f;
        s.roughness = 0.68f; s.bevel = 0.25f; s.hueJitter = 0.30f;
        s.fiberScale = 10.0f; s.grainScale = 18.0f; s.crackAmount = 0.12f;
    } else if (std::strcmp(name, "Wood_Planks_008") == 0) {
        setColors(s, {0.055f, 0.055f, 0.05f}, {0.15f, 0.14f, 0.12f},
                  {0.02f, 0.018f, 0.015f}, {0.10f, 0.12f, 0.08f});
        s.patternScale = 5.0f; s.patternAspect = 0.25f;
        s.jointWidth = 0.025f; s.jointDepth = 0.40f;
        s.detailScale = 5.0f; s.grainScale = 18.0f; s.fiberScale = 10.0f;
        s.roughness = 0.85f; s.erosion = 0.50f; s.crackAmount = 0.30f;
        s.hueJitter = 0.35f; s.mossAmount = 0.04f;
    } else if (std::strcmp(name, "Wood_Planks_009") == 0) {
        setColors(s, {0.10f, 0.06f, 0.03f}, {0.24f, 0.14f, 0.075f},
                  {0.03f, 0.018f, 0.01f}, {0.22f, 0.16f, 0.08f});
        s.patternScale = 7.0f; s.patternAspect = 0.32f;
        s.roughness = 0.76f; s.hueJitter = 0.30f;
    } else if (std::strcmp(name, "Wood_Planks_010") == 0) {
        setColors(s, {0.58f, 0.42f, 0.27f}, {0.78f, 0.62f, 0.44f},
                  {0.25f, 0.15f, 0.08f}, {0.55f, 0.42f, 0.25f});
        s.patternScale = 7.0f; s.patternAspect = 0.32f;
        s.roughness = 0.65f; s.shininess = 0.25f; s.hueJitter = 0.25f;
    } else if (std::strcmp(name, "Wood_floor_004") == 0) {
        setColors(s, {0.36f, 0.16f, 0.06f}, {0.56f, 0.30f, 0.14f},
                  {0.10f, 0.06f, 0.035f}, {0.30f, 0.18f, 0.08f});
        s.patternScale = 5.5f; s.patternAspect = 0.28f;
        s.roughness = 0.62f; s.shininess = 0.35f; s.hueJitter = 0.35f;
    } else if (std::strcmp(name, "Wood_floor_002") == 0) {
        setColors(s, {0.44f, 0.34f, 0.23f}, {0.62f, 0.50f, 0.35f},
                  {0.22f, 0.17f, 0.11f}, {0.38f, 0.30f, 0.20f});
        s.patternScale = 8.0f; s.patternAspect = 0.35f;
        s.roughness = 0.68f; s.shininess = 0.25f; s.hueJitter = 0.25f;
    // ── Tile / roof / ceramic ───────────────────────────────────────────
    } else if (std::strcmp(name, "Terracotta_Floor_Tiles_005") == 0) {
        setColors(s, {0.28f, 0.10f, 0.045f}, {0.48f, 0.19f, 0.08f},
                  {0.12f, 0.09f, 0.07f}, {0.25f, 0.14f, 0.08f});
        s.patternScale = 4.5f; s.patternAspect = 1.8f;
        s.jointWidth = 0.045f; s.roughness = 0.62f; s.glaze = 0.35f;
        s.hueJitter = 0.30f; s.mossAmount = 0.04f;
    } else if (std::strcmp(name, "Terracota_floor_tiles_001") == 0) {
        setColors(s, {0.28f, 0.085f, 0.035f}, {0.48f, 0.18f, 0.08f},
                  {0.45f, 0.42f, 0.38f}, {0.36f, 0.22f, 0.14f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.04f; s.roughness = 0.60f; s.glaze = 0.25f;
        s.hueJitter = 0.30f; s.mossAmount = 0.03f;
    } else if (std::strcmp(name, "Tiles_002") == 0) {
        setColors(s, {0.72f, 0.74f, 0.74f}, {0.86f, 0.87f, 0.86f},
                  {0.10f, 0.10f, 0.10f}, {0.65f, 0.67f, 0.66f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.035f; s.jointDepth = 0.40f;
        s.roughness = 0.55f; s.glaze = 0.35f; s.bevel = 0.15f;
        s.hueJitter = 0.15f; s.mossAmount = 0.0f;
    } else if (std::strcmp(name, "Tiles_Stone_006") == 0) {
        setColors(s, {0.54f, 0.48f, 0.37f}, {0.68f, 0.62f, 0.49f},
                  {0.48f, 0.43f, 0.34f}, {0.60f, 0.55f, 0.44f});
        s.patternScale = 3.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.02f; s.jointDepth = 0.20f;
        s.bevel = 0.08f; s.roughness = 0.72f; s.glaze = 0.05f;
        s.hueJitter = 0.15f; s.erosion = 0.20f;
    } else if (std::strcmp(name, "Tiles_028") == 0) {
        setColors(s, {0.72f, 0.73f, 0.74f}, {0.82f, 0.83f, 0.84f},
                  {0.55f, 0.56f, 0.58f}, {0.35f, 0.42f, 0.20f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f;
        s.accentAmount = 0.28f; s.jointWidth = 0.025f; s.jointDepth = 0.25f;
        s.roughness = 0.42f; s.glaze = 0.55f; s.bevel = 0.12f;
        s.hueJitter = 0.65f; s.mossAmount = 0.0f;
    } else if (std::strcmp(name, "Tiles_027") == 0) {
        setColors(s, {0.72f, 0.73f, 0.73f}, {0.82f, 0.83f, 0.82f},
                  {0.64f, 0.65f, 0.64f}, {0.46f, 0.48f, 0.47f});
        s.patternScale = 5.0f; s.patternAspect = 1.0f;
        s.accentAmount = 0.22f; s.jointWidth = 0.03f; s.jointDepth = 0.25f;
        s.roughness = 0.45f; s.glaze = 0.50f; s.hueJitter = 0.15f;
        s.mossAmount = 0.0f;
    } else if (std::strcmp(name, "Stylized_Roof_Tiles_001") == 0) {
        setColors(s, {0.24f, 0.28f, 0.18f}, {0.36f, 0.38f, 0.24f},
                  {0.14f, 0.12f, 0.06f}, {0.55f, 0.34f, 0.14f});
        s.patternScale = 5.5f; s.patternAspect = 0.9f;
        s.hueJitter = 0.55f; s.mossAmount = 0.25f;
        s.roughness = 0.72f; s.glaze = 0.20f;
    } else if (std::strcmp(name, "Roof_Tiles_Terracotta_002") == 0) {
        setColors(s, {0.50f, 0.15f, 0.055f}, {0.66f, 0.25f, 0.10f},
                  {0.16f, 0.07f, 0.04f}, {0.22f, 0.20f, 0.10f});
        s.patternScale = 7.5f; s.patternAspect = 0.8f;
        s.hueJitter = 0.22f; s.roughness = 0.55f; s.glaze = 0.45f;
        s.mossAmount = 0.02f;
    } else if (std::strcmp(name, "Roof_Tiles_Terracotta_003") == 0) {
        setColors(s, {0.34f, 0.12f, 0.05f}, {0.52f, 0.20f, 0.08f},
                  {0.13f, 0.09f, 0.06f}, {0.24f, 0.34f, 0.12f});
        s.patternScale = 6.0f; s.patternAspect = 0.8f;
        s.mossAmount = 0.35f; s.accentAmount = 0.55f;
        s.roughness = 0.72f; s.glaze = 0.20f;
    } else if (std::strcmp(name, "Roof_Tiles_Terracotta_005") == 0) {
        setColors(s, {0.32f, 0.10f, 0.05f}, {0.48f, 0.18f, 0.08f},
                  {0.13f, 0.10f, 0.08f}, {0.20f, 0.34f, 0.10f});
        s.patternScale = 11.0f; s.patternAspect = 0.8f;
        s.jointWidth = 0.05f; s.mossAmount = 0.40f; s.accentAmount = 0.60f;
        s.roughness = 0.72f; s.glaze = 0.20f;
    } else if (std::strcmp(name, "Roof_Tiles_Terracotta_004") == 0) {
        setColors(s, {0.46f, 0.14f, 0.055f}, {0.62f, 0.24f, 0.095f},
                  {0.17f, 0.08f, 0.045f}, {0.25f, 0.20f, 0.10f});
        s.patternScale = 13.0f; s.patternAspect = 0.35f;
        s.jointWidth = 0.045f; s.jointDepth = 0.40f;
        s.roughness = 0.65f; s.glaze = 0.30f; s.mossAmount = 0.06f;
    } else if (std::strcmp(name, "Roof_Tiles_Terracotta_007") == 0) {
        setColors(s, {0.12f, 0.10f, 0.075f}, {0.25f, 0.21f, 0.15f},
                  {0.035f, 0.03f, 0.025f}, {0.20f, 0.32f, 0.10f});
        s.patternScale = 15.0f; s.patternAspect = 0.7f;
        s.jointWidth = 0.06f; s.jointDepth = 0.55f;
        s.mossAmount = 0.35f; s.hueJitter = 0.35f; s.roughness = 0.82f;
    } else if (std::strcmp(name, "Stylized_Roof_Tiles_002") == 0) {
        setColors(s, {0.07f, 0.16f, 0.30f}, {0.18f, 0.35f, 0.56f},
                  {0.035f, 0.06f, 0.12f}, {0.30f, 0.45f, 0.60f});
        s.patternScale = 5.0f; s.patternAspect = 0.8f;
        s.hueJitter = 0.30f; s.roughness = 0.45f; s.glaze = 0.50f;
        s.relief = 1.0f; s.bevel = 0.30f;
    } else if (std::strcmp(name, "Roof_Tiles_Japanese_001") == 0 ||
               std::strcmp(name, "Roof_Tiles_Japanese_002") == 0) {
        setColors(s, {0.12f, 0.28f, 0.26f}, {0.24f, 0.44f, 0.40f},
                  {0.05f, 0.10f, 0.095f}, {0.35f, 0.30f, 0.17f});
        s.patternScale = 8.0f; s.patternAspect = 2.6f;
        s.roughness = 0.45f; s.glaze = 0.55f; s.mossAmount = 0.08f;
    } else if (std::strcmp(name, "Wood_Roof_Tiles_001") == 0) {
        setColors(s, {0.12f, 0.105f, 0.09f}, {0.28f, 0.25f, 0.21f},
                  {0.035f, 0.03f, 0.025f}, {0.20f, 0.23f, 0.12f});
        s.patternScale = 7.5f; s.patternAspect = 1.2f;
        s.roughness = 0.82f; s.glaze = 0.0f;
    } else if (std::strcmp(name, "Terracotta_Tiles_002") == 0) {
        setColors(s, {0.34f, 0.10f, 0.04f}, {0.52f, 0.19f, 0.075f},
                  {0.18f, 0.15f, 0.13f}, {0.20f, 0.26f, 0.10f});
        s.patternScale = 5.0f; s.patternAspect = 1.6f;
        s.jointWidth = 0.05f; s.roughness = 0.68f; s.glaze = 0.22f;
        s.mossAmount = 0.05f;
    } else if (std::strcmp(name, "Portuguese_Tiles_006") == 0) {
        setColors(s, {0.76f, 0.82f, 0.88f}, {0.10f, 0.30f, 0.62f},
                  {0.25f, 0.35f, 0.48f}, {0.20f, 0.42f, 0.72f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f;
        s.glaze = 0.70f; s.roughness = 0.35f; s.accentAmount = 0.60f;
        s.secondaryMix = 0.70f; s.colorVariation = 0.15f; s.hueJitter = 0.10f;
    } else if (std::strcmp(name, "Azulejos_005") == 0) {
        setColors(s, {0.78f, 0.83f, 0.88f}, {0.06f, 0.14f, 0.38f},
                  {0.20f, 0.25f, 0.35f}, {0.08f, 0.20f, 0.50f});
        s.patternScale = 5.5f; s.roughness = 0.32f; s.glaze = 0.75f;
        s.accentAmount = 0.70f; s.secondaryMix = 0.75f;
    } else if (std::strcmp(name, "Tiles_Azulejos_004") == 0) {
        setColors(s, {0.80f, 0.74f, 0.58f}, {0.12f, 0.32f, 0.42f},
                  {0.35f, 0.30f, 0.20f}, {0.65f, 0.52f, 0.18f});
        s.patternScale = 4.5f; s.roughness = 0.35f; s.glaze = 0.65f;
        s.accentAmount = 0.55f; s.secondaryMix = 0.65f;
    } else if (std::strcmp(name, "Tiles_Azulejos_004a") == 0) {
        setColors(s, {0.78f, 0.33f, 0.22f}, {0.85f, 0.72f, 0.60f},
                  {0.35f, 0.15f, 0.10f}, {0.90f, 0.86f, 0.78f});
        s.patternScale = 5.0f; s.roughness = 0.38f; s.glaze = 0.60f;
        s.accentAmount = 0.65f; s.secondaryMix = 0.70f;
    } else if (std::strcmp(name, "Tiles_015") == 0) {
        setColors(s, {0.82f, 0.78f, 0.60f}, {0.10f, 0.22f, 0.38f},
                  {0.22f, 0.22f, 0.18f}, {0.72f, 0.55f, 0.12f});
        s.patternScale = 4.0f; s.roughness = 0.35f; s.glaze = 0.65f;
        s.accentAmount = 0.70f; s.secondaryMix = 0.70f;
    } else if (std::strcmp(name, "Azulejos_002") == 0) {
        setColors(s, {0.82f, 0.72f, 0.55f}, {0.12f, 0.25f, 0.48f},
                  {0.25f, 0.12f, 0.08f}, {0.75f, 0.28f, 0.08f});
        s.patternScale = 4.0f; s.roughness = 0.40f; s.glaze = 0.55f;
        s.accentAmount = 0.75f; s.secondaryMix = 0.75f;
    } else if (std::strcmp(name, "Azulejos_003") == 0) {
        setColors(s, {0.80f, 0.84f, 0.88f}, {0.08f, 0.20f, 0.48f},
                  {0.25f, 0.35f, 0.50f}, {0.10f, 0.28f, 0.58f});
        s.patternScale = 4.0f; s.roughness = 0.30f; s.glaze = 0.75f;
        s.accentAmount = 0.65f; s.secondaryMix = 0.75f;
    } else if (std::strcmp(name, "Azulejos_001") == 0) {
        setColors(s, {0.78f, 0.80f, 0.80f}, {0.10f, 0.22f, 0.42f},
                  {0.22f, 0.27f, 0.34f}, {0.16f, 0.30f, 0.52f});
        s.patternScale = 3.5f; s.roughness = 0.32f; s.glaze = 0.72f;
        s.accentAmount = 0.65f; s.secondaryMix = 0.75f;
    // ── Coating / plaster / floor ───────────────────────────────────────
    } else if (std::strcmp(name, "Linoleum_Floor_001") == 0) {
        setColors(s, {0.015f, 0.015f, 0.015f}, {0.62f, 0.61f, 0.58f},
                  {0.05f, 0.05f, 0.05f}, {0.25f, 0.25f, 0.24f});
        s.patternScale = 8.0f; s.roughness = 0.34f; s.shininess = 0.55f;
        s.glaze = 0.35f; s.relief = 0.25f; s.colorVariation = 0.05f;
        s.hueJitter = 0.08f; s.mossAmount = 0.0f;
    } else if (std::strcmp(name, "Wall_Plaster_001") == 0) {
        setColors(s, {0.20f, 0.23f, 0.28f}, {0.35f, 0.38f, 0.43f},
                  {0.08f, 0.09f, 0.11f}, {0.15f, 0.17f, 0.21f});
        s.patternScale = 3.5f; s.detailScale = 5.0f;
        s.roughness = 0.82f; s.relief = 0.50f; s.erosion = 0.35f;
        s.porosity = 0.15f; s.crackAmount = 0.08f; s.mossAmount = 0.0f;
    } else if (std::strcmp(name, "Plaster_Rough_001") == 0) {
        setColors(s, {0.82f, 0.82f, 0.72f}, {0.98f, 0.98f, 0.90f},
                  {0.60f, 0.58f, 0.48f}, {0.85f, 0.82f, 0.70f});
        s.patternScale = 4.0f; s.detailScale = 9.0f;
        s.roughness = 0.93f; s.relief = 0.80f;
        s.porosity = 0.35f; s.erosion = 0.40f;
    } else if (std::strcmp(name, "Plaster_002") == 0) {
        setColors(s, {0.56f, 0.44f, 0.33f}, {0.72f, 0.60f, 0.47f},
                  {0.30f, 0.23f, 0.17f}, {0.62f, 0.50f, 0.38f});
        s.detailScale = 8.0f; s.roughness = 0.90f; s.relief = 0.75f;
    } else if (std::strcmp(name, "Plaster_001") == 0) {
        setColors(s, {0.82f, 0.82f, 0.80f}, {0.94f, 0.94f, 0.92f},
                  {0.42f, 0.42f, 0.42f}, {0.72f, 0.72f, 0.70f});
        s.patternScale = 6.0f; s.crackAmount = 0.55f;
        s.relief = 0.65f; s.roughness = 0.78f;
    // ── Organic / abstract ──────────────────────────────────────────────
    } else if (std::strcmp(name, "Abstract_Organic_004") == 0) {
        setColors(s, {0.07f, 0.23f, 0.01f}, {0.25f, 0.48f, 0.04f},
                  {0.02f, 0.08f, 0.0f}, {0.48f, 0.65f, 0.10f});
        s.patternScale = 7.5f; s.patternAspect = 1.3f; s.cellJitter = 0.55f;
        s.roughness = 0.45f; s.glaze = 0.35f; s.relief = 1.0f;
        s.jointWidth = 0.04f; s.hueJitter = 0.35f; s.accentAmount = 0.45f;
    } else if (std::strcmp(name, "Abstract_Organic_005") == 0) {
        setColors(s, {0.14f, 0.40f, 0.70f}, {0.60f, 0.82f, 0.95f},
                  {0.08f, 0.25f, 0.48f}, {0.75f, 0.90f, 1.0f});
        s.patternScale = 4.0f; s.patternAspect = 2.0f; s.warp = 0.80f;
        s.roughness = 0.50f; s.glaze = 0.30f; s.hueJitter = 0.20f;
        s.accentAmount = 0.20f; s.crackAmount = 0.30f; s.relief = 1.0f;
    } else if (std::strcmp(name, "Abstract_005") == 0) {
        setColors(s, {0.18f, 0.18f, 0.18f}, {0.65f, 0.65f, 0.65f},
                  {0.06f, 0.06f, 0.06f}, {0.85f, 0.85f, 0.85f});
        s.patternScale = 3.5f; s.patternAspect = 1.5f; s.warp = 0.70f;
        s.hueJitter = 0.10f; s.accentAmount = 0.45f;
        s.roughness = 0.50f; s.glaze = 0.25f;
    } else if (std::strcmp(name, "Abstract_006") == 0) {
        setColors(s, {0.27f, 0.27f, 0.27f}, {0.45f, 0.45f, 0.45f},
                  {0.14f, 0.14f, 0.14f}, {0.58f, 0.58f, 0.58f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.warp = 0.25f;
        s.hueJitter = 0.10f; s.accentAmount = 0.35f;
        s.roughness = 0.62f; s.glaze = 0.15f;
    } else if (std::strcmp(name, "Abstract_004") == 0) {
        setColors(s, {0.02f, 0.12f, 0.42f}, {0.06f, 0.32f, 0.68f},
                  {0.01f, 0.05f, 0.20f}, {0.12f, 0.45f, 0.82f});
        s.patternScale = 3.5f; s.patternAspect = 1.0f; s.warp = 0.0f;
        s.hueJitter = 0.15f; s.accentAmount = 0.35f;
        s.roughness = 0.35f; s.glaze = 0.45f;
    } else if (std::strcmp(name, "Crystal_Metal_001") == 0) {
        setColors(s, {0.55f, 0.12f, 0.14f}, {0.85f, 0.32f, 0.34f},
                  {0.08f, 0.05f, 0.06f}, {0.75f, 0.70f, 0.72f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.cellJitter = 0.70f;
        s.roughness = 0.28f; s.shininess = 0.70f; s.metallic = 0.55f;
        s.glaze = 0.50f; s.relief = 1.0f; s.accentAmount = 0.45f;
    } else if (std::strcmp(name, "Alien_Flesh_002") == 0) {
        setColors(s, {0.02f, 0.13f, 0.02f}, {0.07f, 0.35f, 0.07f},
                  {0.0f, 0.04f, 0.0f}, {0.16f, 0.55f, 0.14f});
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.detailScale = 8.0f;
        s.hueJitter = 0.35f; s.roughness = 0.55f; s.glaze = 0.15f;
        s.crackAmount = 0.25f;
    } else if (std::strcmp(name, "Metal_Alien_001") == 0) {
        setColors(s, {0.06f, 0.06f, 0.06f}, {0.72f, 0.72f, 0.70f},
                  {0.015f, 0.015f, 0.015f}, {0.92f, 0.92f, 0.88f});
        s.patternScale = 4.5f; s.patternAspect = 1.0f; s.cellJitter = 0.80f;
        s.detailScale = 7.0f; s.hueJitter = 0.05f; s.colorVariation = 0.25f;
        s.roughness = 0.45f; s.metallic = 0.50f; s.glaze = 0.25f;
        s.accentAmount = 0.50f;
    // ── Ground / grass ──────────────────────────────────────────────────
    } else if (std::strcmp(name, "Ground_Dirt_008") == 0) {
        setColors(s, {0.26f, 0.19f, 0.13f}, {0.48f, 0.38f, 0.27f},
                  {0.09f, 0.07f, 0.05f}, {0.36f, 0.30f, 0.22f});
        s.patternScale = 4.0f; s.detailScale = 6.0f; s.grainScale = 20.0f;
        s.porosity = 0.45f; s.crackAmount = 0.22f;
        s.roughness = 0.93f; s.relief = 0.90f; s.accentAmount = 0.35f;
    } else if (std::strcmp(name, "Dirt_006") == 0) {
        setColors(s, {0.40f, 0.36f, 0.32f}, {0.60f, 0.55f, 0.49f},
                  {0.24f, 0.21f, 0.18f}, {0.52f, 0.47f, 0.41f});
        s.detailScale = 5.0f; s.grainScale = 24.0f;
        s.porosity = 0.30f; s.roughness = 0.92f; s.relief = 0.75f;
    } else if (std::strcmp(name, "Dead_leaves_001") == 0) {
        setColors(s, {0.34f, 0.22f, 0.10f}, {0.56f, 0.40f, 0.22f},
                  {0.12f, 0.075f, 0.035f}, {0.60f, 0.45f, 0.25f});
        s.patternScale = 7.0f; s.cellJitter = 0.85f;
        s.hueJitter = 0.60f; s.roughness = 0.88f; s.relief = 0.95f;
        s.mossAmount = 0.02f;
    } else if (std::strcmp(name, "Forest_Floor_004") == 0) {
        setColors(s, {0.28f, 0.34f, 0.40f}, {0.52f, 0.56f, 0.58f},
                  {0.07f, 0.09f, 0.10f}, {0.34f, 0.44f, 0.42f});
        s.patternScale = 10.0f; s.cellJitter = 0.90f;
        s.hueJitter = 0.50f; s.roughness = 0.84f; s.relief = 0.85f;
        s.accentAmount = 0.45f; s.detailScale = 6.0f;
        s.colorVariation = 0.40f;
    } else if (std::strcmp(name, "Ground_Forest_002") == 0) {
        setColors(s, {0.38f, 0.27f, 0.10f}, {0.62f, 0.48f, 0.21f},
                  {0.16f, 0.11f, 0.04f}, {0.75f, 0.62f, 0.32f});
        s.patternScale = 5.0f; s.detailScale = 7.0f; s.grainScale = 26.0f;
        s.hueJitter = 0.50f; s.roughness = 0.92f; s.relief = 0.80f;
        s.mossAmount = 0.05f; s.fiberScale = 14.0f;
    } else if (std::strcmp(name, "Ground_Forest_003") == 0) {
        setColors(s, {0.11f, 0.10f, 0.06f}, {0.24f, 0.21f, 0.12f},
                  {0.03f, 0.03f, 0.02f}, {0.22f, 0.34f, 0.10f});
        s.patternScale = 4.5f; s.detailScale = 6.0f; s.grainScale = 22.0f;
        s.hueJitter = 0.45f; s.mossAmount = 0.45f; s.accentAmount = 0.55f;
        s.roughness = 0.94f; s.relief = 0.90f;
    } else if (std::strcmp(name, "Grass_001") == 0) {
        setColors(s, {0.09f, 0.17f, 0.035f}, {0.20f, 0.30f, 0.07f},
                  {0.03f, 0.06f, 0.02f}, {0.38f, 0.36f, 0.15f});
        s.roughness = 0.92f; s.relief = 0.85f; s.mossAmount = 0.15f;
    } else if (std::strcmp(name, "Ground_Grass_001") == 0) {
        setColors(s, {0.26f, 0.26f, 0.11f}, {0.44f, 0.38f, 0.18f},
                  {0.12f, 0.09f, 0.05f}, {0.58f, 0.50f, 0.28f});
        s.patternScale = 7.0f; s.detailScale = 7.0f; s.fiberScale = 14.0f;
        s.hueJitter = 0.55f; s.mossAmount = 0.15f;
        s.roughness = 0.90f; s.relief = 0.75f; s.accentAmount = 0.40f;
    } else if (std::strcmp(name, "Grass_003") == 0) {
        setColors(s, {0.10f, 0.20f, 0.035f}, {0.24f, 0.34f, 0.075f},
                  {0.04f, 0.08f, 0.02f}, {0.78f, 0.80f, 0.72f});
        s.patternScale = 7.0f; s.detailScale = 8.0f; s.grainScale = 26.0f;
        s.fiberScale = 16.0f; s.accentAmount = 0.35f; s.hueJitter = 0.40f;
        s.roughness = 0.90f; s.relief = 0.80f; s.mossAmount = 0.10f;
    } else if (std::strcmp(name, "Grass_004") == 0) {
        setColors(s, {0.22f, 0.26f, 0.10f}, {0.42f, 0.40f, 0.18f},
                  {0.10f, 0.08f, 0.04f}, {0.68f, 0.58f, 0.32f});
        s.patternScale = 6.5f; s.detailScale = 8.0f; s.fiberScale = 18.0f;
        s.hueJitter = 0.55f; s.mossAmount = 0.08f;
        s.roughness = 0.92f; s.relief = 1.0f; s.accentAmount = 0.55f;
    } else if (std::strcmp(name, "Grass_005") == 0) {
        setColors(s, {0.07f, 0.15f, 0.045f}, {0.18f, 0.26f, 0.085f},
                  {0.035f, 0.06f, 0.02f}, {0.30f, 0.18f, 0.10f});
        s.patternScale = 7.0f; s.hueJitter = 0.45f;
        s.roughness = 0.92f; s.mossAmount = 0.25f;
    // ── Sand / mud / gravel ─────────────────────────────────────────────
    } else if (std::strcmp(name, "Sand_007") == 0) {
        setColors(s, {0.58f, 0.52f, 0.45f}, {0.78f, 0.72f, 0.65f},
                  {0.38f, 0.33f, 0.27f}, {0.68f, 0.62f, 0.55f});
        s.patternScale = 4.0f; s.patternAspect = 1.6f;
        s.roughness = 0.90f; s.hueJitter = 0.15f;
        s.accentAmount = 0.20f; s.relief = 0.55f;
    } else if (std::strcmp(name, "Sand_002") == 0) {
        setColors(s, {0.36f, 0.24f, 0.12f}, {0.56f, 0.40f, 0.22f},
                  {0.16f, 0.10f, 0.05f}, {0.62f, 0.46f, 0.26f});
        s.patternScale = 6.0f; s.patternAspect = 1.2f;
        s.grainScale = 22.0f; s.porosity = 0.35f;
        s.hueJitter = 0.35f; s.roughness = 0.92f; s.relief = 0.75f;
    } else if (std::strcmp(name, "Mud_001") == 0) {
        setColors(s, {0.24f, 0.18f, 0.13f}, {0.42f, 0.33f, 0.25f},
                  {0.055f, 0.038f, 0.028f}, {0.35f, 0.28f, 0.22f});
        s.patternScale = 5.5f; s.patternAspect = 1.0f;
        s.jointWidth = 0.06f; s.jointDepth = 0.75f;
        s.crackAmount = 0.75f; s.wetness = 0.60f; s.roughness = 0.55f;
        s.relief = 0.90f; s.cellJitter = 0.55f; s.hueJitter = 0.25f;
        s.porosity = 0.28f;
    } else if (std::strcmp(name, "Mud_Rocks_001") == 0) {
        setColors(s, {0.20f, 0.17f, 0.13f}, {0.38f, 0.33f, 0.26f},
                  {0.06f, 0.05f, 0.04f}, {0.48f, 0.43f, 0.36f});
        s.patternScale = 5.0f; s.jointWidth = 0.08f; s.jointDepth = 0.65f;
        s.roughness = 0.42f; s.relief = 1.0f; s.hueJitter = 0.35f;
        s.wetness = 0.72f; s.porosity = 0.22f;
    } else if (std::strcmp(name, "Pebbles_005") == 0) {
        setColors(s, {0.22f, 0.26f, 0.32f}, {0.48f, 0.53f, 0.60f},
                  {0.035f, 0.04f, 0.05f}, {0.72f, 0.66f, 0.55f});
        s.patternScale = 7.5f; s.patternAspect = 1.0f;
        s.jointWidth = 0.10f; s.jointDepth = 0.65f; s.bevel = 0.55f;
        s.hueJitter = 0.65f; s.colorVariation = 0.55f;
        s.roughness = 0.55f; s.relief = 1.05f; s.accentAmount = 0.55f;
        s.cellJitter = 0.80f; s.wetness = 0.45f; s.glaze = 0.10f;
    } else if (std::strcmp(name, "Pebbles_006") == 0) {
        setColors(s, {0.38f, 0.40f, 0.40f}, {0.68f, 0.69f, 0.69f},
                  {0.10f, 0.11f, 0.11f}, {0.52f, 0.54f, 0.53f});
        s.patternScale = 10.0f; s.jointWidth = 0.10f;
        s.jointDepth = 0.55f; s.bevel = 0.20f; s.cellJitter = 0.80f;
        s.hueJitter = 0.35f; s.roughness = 0.62f; s.wetness = 0.30f;
        s.relief = 1.0f; s.accentAmount = 0.50f;
    } else if (std::strcmp(name, "Ground_Wet_Pebbles_001") == 0) {
        setColors(s, {0.10f, 0.12f, 0.12f}, {0.28f, 0.31f, 0.31f},
                  {0.025f, 0.03f, 0.03f}, {0.35f, 0.38f, 0.38f});
        s.patternScale = 9.0f; s.wetness = 0.85f;
        s.roughness = 0.32f; s.glaze = 0.30f;
        s.relief = 0.85f; s.hueJitter = 0.50f;
    // ── Bark ────────────────────────────────────────────────────────────
    } else if (std::strcmp(name, "Bark_001") == 0) {
        setColors(s, {0.13f, 0.085f, 0.05f}, {0.28f, 0.19f, 0.115f},
                  {0.03f, 0.02f, 0.014f}, {0.18f, 0.25f, 0.09f});
        s.patternScale = 4.5f; s.fiberScale = 14.0f; s.roughness = 0.93f;
    } else if (std::strcmp(name, "Bark_003") == 0) {
        setColors(s, {0.20f, 0.22f, 0.13f}, {0.36f, 0.38f, 0.25f},
                  {0.045f, 0.05f, 0.03f}, {0.22f, 0.34f, 0.12f});
        s.patternScale = 5.5f; s.fiberScale = 13.0f;
        s.roughness = 0.92f; s.mossAmount = 0.35f;
        s.accentAmount = 0.40f; s.hueJitter = 0.35f;
    } else if (std::strcmp(name, "Bark_004") == 0) {
        setColors(s, {0.42f, 0.27f, 0.14f}, {0.62f, 0.44f, 0.26f},
                  {0.10f, 0.06f, 0.035f}, {0.35f, 0.24f, 0.13f});
        s.patternScale = 4.5f; s.fiberScale = 12.0f;
        s.roughness = 0.78f; s.relief = 0.65f;
        s.crackAmount = 0.25f; s.hueJitter = 0.30f;
    } else if (std::strcmp(name, "Bark_005") == 0) {
        setColors(s, {0.40f, 0.10f, 0.085f}, {0.68f, 0.25f, 0.18f},
                  {0.07f, 0.015f, 0.02f}, {0.72f, 0.48f, 0.38f});
        s.patternScale = 4.5f; s.fiberScale = 10.0f;
        s.roughness = 0.85f; s.relief = 1.0f;
        s.crackAmount = 0.35f; s.accentAmount = 0.55f; s.hueJitter = 0.45f;
    } else if (std::strcmp(name, "Bark_006") == 0) {
        setColors(s, {0.17f, 0.12f, 0.07f}, {0.32f, 0.23f, 0.14f},
                  {0.035f, 0.025f, 0.018f}, {0.22f, 0.30f, 0.10f});
        s.patternScale = 4.0f; s.fiberScale = 12.0f;
        s.mossAmount = 0.20f; s.roughness = 0.94f;
    } else if (std::strcmp(name, "Bark_006_Grey") == 0) {
        setColors(s, {0.18f, 0.18f, 0.17f}, {0.34f, 0.33f, 0.31f},
                  {0.04f, 0.04f, 0.038f}, {0.24f, 0.30f, 0.15f});
        s.patternScale = 4.5f; s.fiberScale = 13.0f;
        s.roughness = 0.93f; s.mossAmount = 0.15f;
    } else if (std::strcmp(name, "Bark_Pine_003") == 0) {
        setColors(s, {0.23f, 0.25f, 0.18f}, {0.40f, 0.41f, 0.31f},
                  {0.055f, 0.06f, 0.04f}, {0.20f, 0.30f, 0.12f});
        s.patternScale = 6.0f; s.fiberScale = 7.0f; s.jointWidth = 0.12f;
        s.roughness = 0.94f; s.hueJitter = 0.35f; s.mossAmount = 0.20f;
    } else if (std::strcmp(name, "Bark_Pine_002") == 0) {
        setColors(s, {0.30f, 0.20f, 0.13f}, {0.50f, 0.37f, 0.26f},
                  {0.07f, 0.045f, 0.03f}, {0.30f, 0.26f, 0.14f});
        s.patternScale = 5.5f; s.fiberScale = 7.0f;
        s.roughness = 0.93f; s.hueJitter = 0.35f;
    } else if (std::strcmp(name, "Bark_Pine_001") == 0) {
        setColors(s, {0.30f, 0.28f, 0.22f}, {0.52f, 0.49f, 0.40f},
                  {0.08f, 0.075f, 0.06f}, {0.25f, 0.30f, 0.16f});
        s.patternScale = 6.0f; s.fiberScale = 7.0f;
        s.roughness = 0.94f; s.hueJitter = 0.35f;
    // ── Rock ────────────────────────────────────────────────────────────
    } else if (std::strcmp(name, "Rough_rock_021") == 0) {
        setColors(s, {0.26f, 0.24f, 0.19f}, {0.46f, 0.43f, 0.35f},
                  {0.08f, 0.075f, 0.06f}, {0.35f, 0.33f, 0.26f});
        s.patternScale = 4.0f; s.patternAspect = 1.4f;
        s.strataScale = 7.0f; s.jointWidth = 0.045f; s.jointDepth = 0.45f;
        s.crackAmount = 0.25f; s.erosion = 0.40f;
        s.roughness = 0.85f; s.relief = 0.90f;
        s.hueJitter = 0.25f; s.porosity = 0.25f; s.accentAmount = 0.25f;
    } else if (std::strcmp(name, "Rough_rock_006") == 0) {
        setColors(s, {0.34f, 0.25f, 0.21f}, {0.58f, 0.46f, 0.38f},
                  {0.10f, 0.075f, 0.065f}, {0.48f, 0.38f, 0.31f});
        s.patternScale = 4.5f; s.grainScale = 26.0f;
        s.roughness = 0.86f; s.relief = 1.0f;
        s.hueJitter = 0.40f; s.porosity = 0.25f;
    } else if (std::strcmp(name, "Canyon_Rock_001") == 0) {
        setColors(s, {0.22f, 0.18f, 0.13f}, {0.42f, 0.35f, 0.25f},
                  {0.06f, 0.045f, 0.035f}, {0.50f, 0.43f, 0.32f});
        s.strataScale = 14.0f; s.patternScale = 4.0f; s.patternAspect = 1.4f;
        s.jointWidth = 0.04f; s.crackAmount = 0.35f;
        s.roughness = 0.86f; s.hueJitter = 0.30f; s.relief = 1.0f;
    } else if (std::strcmp(name, "Rough_rock_018") == 0) {
        setColors(s, {0.52f, 0.47f, 0.37f}, {0.72f, 0.66f, 0.54f},
                  {0.22f, 0.19f, 0.14f}, {0.58f, 0.53f, 0.42f});
        s.patternScale = 4.0f; s.porosity = 0.50f; s.crackAmount = 0.35f;
        s.roughness = 0.82f; s.hueJitter = 0.25f; s.relief = 0.90f;
    } else if (std::strcmp(name, "Rough_rock_001") == 0) {
        setColors(s, {0.32f, 0.27f, 0.22f}, {0.54f, 0.47f, 0.40f},
                  {0.08f, 0.06f, 0.05f}, {0.42f, 0.36f, 0.30f});
        s.patternScale = 4.5f; s.crackAmount = 0.55f;
        s.jointWidth = 0.06f; s.erosion = 0.70f;
        s.roughness = 0.86f; s.relief = 1.0f; s.hueJitter = 0.30f;
    } else if (std::strcmp(name, "Ground_Wet_Rocks_001") == 0) {
        setColors(s, {0.28f, 0.15f, 0.06f}, {0.52f, 0.30f, 0.13f},
                  {0.05f, 0.03f, 0.015f}, {0.60f, 0.38f, 0.18f});
        s.patternScale = 4.5f; s.wetness = 0.85f;
        s.roughness = 0.35f; s.relief = 1.0f;
        s.hueJitter = 0.40f; s.accentAmount = 0.35f;
        s.glaze = 0.30f; s.crackAmount = 0.35f;
    } else if (std::strcmp(name, "Rock_Moss_001") == 0) {
        setColors(s, {0.26f, 0.25f, 0.20f}, {0.44f, 0.42f, 0.34f},
                  {0.05f, 0.05f, 0.035f}, {0.20f, 0.34f, 0.08f});
        s.mossAmount = 0.65f; s.roughness = 0.90f; s.relief = 0.90f;
    // ── Metal / tech ────────────────────────────────────────────────────
    } else if (std::strcmp(name, "Metal_Pattern_008") == 0) {
        setColors(s, {0.26f, 0.33f, 0.41f}, {0.48f, 0.57f, 0.66f},
                  {0.065f, 0.08f, 0.095f}, {0.58f, 0.66f, 0.74f});
        s.patternScale = 4.5f; s.roughness = 0.42f; s.metallic = 0.65f;
        s.accentAmount = 0.20f; s.jointWidth = 0.06f;
        s.relief = 0.90f; s.hueJitter = 0.20f;
    } else if (std::strcmp(name, "Greeble_Techno_002") == 0) {
        setColors(s, {0.52f, 0.20f, 0.05f}, {0.90f, 0.43f, 0.12f},
                  {0.02f, 0.018f, 0.015f}, {0.98f, 0.62f, 0.22f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f;
        s.accentAmount = 0.85f; s.hueJitter = 0.45f;
        s.roughness = 0.58f; s.metallic = 0.35f;
        s.glaze = 0.25f; s.relief = 1.0f;
    } else if (std::strcmp(name, "Metal_Plate_Sci-fi_002") == 0) {
        setColors(s, {0.00f, 0.28f, 0.52f}, {0.02f, 0.58f, 0.82f},
                  {0.01f, 0.10f, 0.22f}, {0.04f, 0.72f, 0.92f});
        s.patternScale = 4.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.05f; s.jointDepth = 0.55f;
        s.roughness = 0.32f; s.metallic = 0.55f;
        s.shininess = 0.70f; s.glaze = 0.40f;
        s.accentAmount = 0.50f; s.hueJitter = 0.10f;
    } else if (std::strcmp(name, "Metal_Plate_011") == 0) {
        setColors(s, {0.24f, 0.25f, 0.26f}, {0.42f, 0.43f, 0.44f},
                  {0.07f, 0.075f, 0.08f}, {0.55f, 0.56f, 0.57f});
        s.patternScale = 2.0f; s.patternAspect = 1.0f;
        s.jointWidth = 0.04f; s.roughness = 0.45f;
        s.metallic = 0.70f; s.relief = 0.80f; s.accentAmount = 0.20f;
    } else if (std::strcmp(name, "Sci-fi_Floor_002") == 0) {
        setColors(s, {0.24f, 0.25f, 0.25f}, {0.44f, 0.45f, 0.44f},
                  {0.05f, 0.055f, 0.05f}, {0.34f, 0.32f, 0.25f});
        s.patternScale = 5.0f; s.roughness = 0.55f;
        s.metallic = 0.65f; s.accentAmount = 0.15f;
    } else if (std::strcmp(name, "Sci-fi_Floor_001") == 0) {
        setColors(s, {0.14f, 0.15f, 0.16f}, {0.31f, 0.32f, 0.33f},
                  {0.025f, 0.03f, 0.03f}, {0.28f, 0.30f, 0.32f});
        s.patternScale = 4.0f; s.roughness = 0.42f;
        s.metallic = 0.75f; s.glaze = 0.20f; s.accentAmount = 0.15f;
    } else if (std::strcmp(name, "Sci-Fi_Wall_014") == 0) {
        setColors(s, {0.28f, 0.23f, 0.18f}, {0.46f, 0.40f, 0.33f},
                  {0.05f, 0.04f, 0.035f}, {0.32f, 0.26f, 0.20f});
        s.patternScale = 3.0f; s.jointWidth = 0.03f;
        s.roughness = 0.60f; s.metallic = 0.55f; s.accentAmount = 0.15f;
    } else if (std::strcmp(name, "Metal_Panels_009") == 0) {
        // Dedicated stadium acrylic panel profile: light translucent polymer
        // plates with deeper seams and raised panel normals (the surface
        // opacity multiplier itself lives on material 99 in SceneMaterialTable).
        setColors(s, {0.62f, 0.74f, 0.80f}, {0.78f, 0.86f, 0.90f},
                  {0.24f, 0.34f, 0.40f}, {0.55f, 0.72f, 0.80f});
        s.patternScale = 6.0f; s.patternAspect = 1.7f;
        s.jointWidth = 0.055f; s.jointDepth = 0.85f;
        s.bumpAmplitude = 1.25f; s.relief = 0.85f; s.bevel = 0.36f;
        s.roughness = 0.18f; s.shininess = 0.85f; s.metallic = 0.0f;
        s.glaze = 0.85f; s.accentAmount = 0.05f; s.mossAmount = 0.0f;
        s.porosity = 0.02f; s.crackAmount = 0.0f; s.erosion = 0.05f;
    } else if (std::strcmp(name, "Sci-fi_Armor_001") == 0) {
        setColors(s, {0.06f, 0.065f, 0.07f}, {0.16f, 0.17f, 0.18f},
                  {0.015f, 0.015f, 0.018f}, {0.28f, 0.32f, 0.34f});
        s.patternScale = 4.5f; s.roughness = 0.40f;
        s.metallic = 0.75f; s.accentAmount = 0.18f; s.relief = 0.85f;
    } else if (std::strcmp(name, "Plastic_Mesh_001") == 0) {
        setColors(s, {0.025f, 0.028f, 0.03f}, {0.10f, 0.11f, 0.12f},
                  {0.01f, 0.01f, 0.012f}, {0.18f, 0.20f, 0.21f});
        s.patternScale = 11.0f; s.roughness = 0.55f;
        s.metallic = 0.05f; s.glaze = 0.15f;
        s.relief = 0.90f; s.accentAmount = 0.20f; s.hueJitter = 0.15f;
    }
}

// Analysis-driven refinements measured from the staged five-map source packs
// (see docs/specs/procedural_texture_analysis.md and scripts/analyze_textures.py).
// Values are pre-gain linear RGB literals matching applyAuthoredTextureOverrides;
// resetProceduralTextureSettings applies the per-index brightness gain after.
void applyAnalysisOverrides(ProceduralTextureSettings& s, const char* name) {
    auto pct = [&s](float p, float sec, float j, float a) {
        s.primaryFraction = p; s.secondaryFraction = sec;
        s.jointFraction = j; s.accentFraction = a;
    };
    // ── Ground / grass / sand / mud / gravel ─────────────────────────────
    if (std::strcmp(name, "Ground_Dirt_007") == 0) {
        setColors(s, {0.056f, 0.036f, 0.022f}, {0.086f, 0.063f, 0.043f},
                  {0.028f, 0.018f, 0.010f}, {0.10f, 0.075f, 0.045f});
        s.colorVariation = 0.35f; s.secondaryMix = 0.40f; s.jointTint = 0.55f; s.accentAmount = 0.10f;
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.jointWidth = 0.05f; s.jointDepth = 0.35f;
        s.detailScale = 8.0f; s.grainScale = 30.0f; s.strataScale = 5.0f; s.fiberScale = 10.0f;
        s.warp = 0.45f; s.erosion = 0.30f; s.bumpAmplitude = 0.65f; s.porosity = 0.35f;
        s.crackAmount = 0.10f; s.mossAmount = 0.03f; s.bevel = 0.30f; s.edgeWear = 0.15f; s.relief = 0.50f;
        s.roughness = 0.96f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.65f;
        s.microDetail = 0.75f; s.roughnessVariation = 0.25f; s.glaze = 0.0f;
        s.macroScale = 1.2f; s.cellJitter = 0.70f; s.hueJitter = 0.15f;
        pct(62, 20, 12, 6); s.organicBlend = 0.70f; s.sdfRelief = 0.55f;
    } else if (std::strcmp(name, "Dead_leaves_001") == 0) {
        setColors(s, {0.289f, 0.153f, 0.065f}, {0.451f, 0.257f, 0.122f},
                  {0.042f, 0.017f, 0.008f}, {0.76f, 0.53f, 0.29f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.55f; s.jointTint = 0.75f; s.accentAmount = 0.22f;
        s.patternScale = 8.0f; s.jointWidth = 0.05f; s.jointDepth = 0.50f;
        s.detailScale = 6.0f; s.grainScale = 24.0f; s.fiberScale = 12.0f;
        s.warp = 0.55f; s.erosion = 0.45f; s.bumpAmplitude = 0.85f; s.porosity = 0.10f;
        s.crackAmount = 0.25f; s.mossAmount = 0.02f; s.bevel = 0.35f; s.edgeWear = 0.30f; s.relief = 0.85f;
        s.roughness = 0.97f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.85f;
        s.microDetail = 0.70f; s.roughnessVariation = 0.20f;
        s.macroScale = 1.8f; s.cellJitter = 0.88f; s.hueJitter = 0.55f;
        pct(52, 26, 14, 8); s.organicBlend = 0.55f; s.sdfRelief = 0.45f;
    } else if (std::strcmp(name, "Grass_001") == 0) {
        setColors(s, {0.107f, 0.148f, 0.026f}, {0.193f, 0.275f, 0.061f},
                  {0.025f, 0.038f, 0.006f}, {0.26f, 0.32f, 0.11f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.50f; s.jointTint = 0.65f; s.accentAmount = 0.25f;
        s.patternScale = 8.0f; s.jointWidth = 0.05f; s.jointDepth = 0.45f;
        s.detailScale = 8.0f; s.grainScale = 30.0f; s.fiberScale = 16.0f;
        s.warp = 0.45f; s.erosion = 0.35f; s.bumpAmplitude = 1.0f; s.porosity = 0.15f;
        s.crackAmount = 0.10f; s.mossAmount = 0.12f; s.bevel = 0.20f; s.edgeWear = 0.25f; s.relief = 0.90f;
        s.roughness = 0.88f; s.shininess = 0.10f; s.wetness = 0.0f; s.aoStrength = 0.75f;
        s.microDetail = 0.60f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.3f; s.cellJitter = 0.80f; s.hueJitter = 0.40f;
        pct(58, 24, 12, 6); s.organicBlend = 0.72f; s.sdfRelief = 0.85f;
    } else if (std::strcmp(name, "Grass_003") == 0) {
        setColors(s, {0.126f, 0.122f, 0.045f}, {0.230f, 0.217f, 0.104f},
                  {0.050f, 0.044f, 0.018f}, {0.60f, 0.56f, 0.45f});
        s.colorVariation = 0.65f; s.secondaryMix = 0.50f; s.jointTint = 0.65f; s.accentAmount = 0.22f;
        s.patternScale = 8.0f; s.jointWidth = 0.05f; s.jointDepth = 0.45f;
        s.detailScale = 8.0f; s.grainScale = 26.0f; s.fiberScale = 16.0f;
        s.warp = 0.50f; s.erosion = 0.30f; s.bumpAmplitude = 0.90f; s.porosity = 0.15f;
        s.crackAmount = 0.10f; s.mossAmount = 0.08f; s.bevel = 0.20f; s.edgeWear = 0.30f; s.relief = 0.80f;
        s.roughness = 0.90f; s.shininess = 0.08f; s.wetness = 0.0f; s.aoStrength = 0.75f;
        s.microDetail = 0.60f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.4f; s.cellJitter = 0.80f; s.hueJitter = 0.45f;
        pct(58, 24, 10, 8); s.organicBlend = 0.75f; s.sdfRelief = 0.80f;
    } else if (std::strcmp(name, "Grass_004") == 0) {
        setColors(s, {0.265f, 0.209f, 0.076f}, {0.449f, 0.326f, 0.148f},
                  {0.085f, 0.060f, 0.020f}, {0.72f, 0.55f, 0.30f});
        s.colorVariation = 0.60f; s.secondaryMix = 0.55f; s.jointTint = 0.70f; s.accentAmount = 0.30f;
        s.patternScale = 7.5f; s.jointWidth = 0.05f; s.jointDepth = 0.45f;
        s.detailScale = 8.0f; s.grainScale = 30.0f; s.fiberScale = 18.0f;
        s.warp = 0.55f; s.erosion = 0.40f; s.bumpAmplitude = 1.05f; s.porosity = 0.15f;
        s.crackAmount = 0.12f; s.mossAmount = 0.05f; s.bevel = 0.20f; s.edgeWear = 0.35f; s.relief = 0.95f;
        s.roughness = 0.93f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.70f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.5f; s.cellJitter = 0.80f; s.hueJitter = 0.55f;
        pct(56, 26, 10, 8); s.organicBlend = 0.75f; s.sdfRelief = 0.90f;
    } else if (std::strcmp(name, "Grass_005") == 0) {
        setColors(s, {0.059f, 0.064f, 0.035f}, {0.105f, 0.096f, 0.055f},
                  {0.035f, 0.038f, 0.020f}, {0.155f, 0.125f, 0.080f});
        s.colorVariation = 0.50f; s.secondaryMix = 0.55f; s.jointTint = 0.70f; s.accentAmount = 0.30f;
        s.patternScale = 8.5f; s.jointWidth = 0.05f; s.jointDepth = 0.45f;
        s.detailScale = 8.0f; s.grainScale = 30.0f; s.fiberScale = 14.0f;
        s.warp = 0.50f; s.erosion = 0.35f; s.bumpAmplitude = 0.90f; s.porosity = 0.20f;
        s.crackAmount = 0.15f; s.mossAmount = 0.30f; s.bevel = 0.20f; s.edgeWear = 0.20f; s.relief = 0.85f;
        s.roughness = 0.93f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.65f;
        s.microDetail = 0.55f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.5f; s.cellJitter = 0.80f; s.hueJitter = 0.35f;
        pct(60, 22, 11, 7); s.organicBlend = 0.75f; s.sdfRelief = 0.85f;
    } else if (std::strcmp(name, "Ground_Grass_001") == 0) {
        setColors(s, {0.253f, 0.212f, 0.096f}, {0.404f, 0.318f, 0.162f},
                  {0.105f, 0.080f, 0.035f}, {0.63f, 0.55f, 0.41f});
        s.colorVariation = 0.60f; s.secondaryMix = 0.55f; s.jointTint = 0.75f; s.accentAmount = 0.35f;
        s.patternScale = 9.0f; s.jointWidth = 0.05f; s.jointDepth = 0.45f;
        s.detailScale = 7.0f; s.grainScale = 30.0f; s.fiberScale = 14.0f;
        s.warp = 0.45f; s.erosion = 0.35f; s.bumpAmplitude = 0.85f; s.porosity = 0.20f;
        s.crackAmount = 0.15f; s.mossAmount = 0.10f; s.bevel = 0.20f; s.edgeWear = 0.25f; s.relief = 0.70f;
        s.roughness = 0.90f; s.shininess = 0.08f; s.wetness = 0.0f; s.aoStrength = 0.75f;
        s.microDetail = 0.60f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.5f; s.cellJitter = 0.80f; s.hueJitter = 0.50f;
        pct(55, 27, 11, 7); s.organicBlend = 0.75f; s.sdfRelief = 0.70f;
    } else if (std::strcmp(name, "Sand_007") == 0) {
        setColors(s, {0.513f, 0.433f, 0.359f}, {0.615f, 0.531f, 0.443f},
                  {0.400f, 0.335f, 0.275f}, {0.72f, 0.63f, 0.535f});
        s.colorVariation = 0.45f; s.secondaryMix = 0.45f; s.jointTint = 0.50f; s.accentAmount = 0.15f;
        s.patternScale = 4.0f; s.patternAspect = 1.6f; s.jointWidth = 0.06f; s.jointDepth = 0.20f;
        s.detailScale = 5.0f; s.grainScale = 36.0f; s.strataScale = 5.0f; s.fiberScale = 8.0f;
        s.warp = 0.45f; s.erosion = 0.30f; s.bumpAmplitude = 0.65f; s.porosity = 0.12f;
        s.crackAmount = 0.03f; s.mossAmount = 0.0f; s.bevel = 0.35f; s.edgeWear = 0.10f; s.relief = 0.60f;
        s.roughness = 0.55f; s.shininess = 0.10f; s.wetness = 0.12f; s.aoStrength = 0.60f;
        s.microDetail = 0.55f; s.roughnessVariation = 0.12f; s.glaze = 0.0f;
        s.macroScale = 1.0f; s.cellJitter = 0.55f; s.hueJitter = 0.10f;
        pct(70, 17, 9, 4); s.organicBlend = 0.55f; s.sdfRelief = 0.50f;
    } else if (std::strcmp(name, "Sand_002") == 0) {
        setColors(s, {0.372f, 0.224f, 0.102f}, {0.533f, 0.363f, 0.193f},
                  {0.175f, 0.082f, 0.030f}, {0.66f, 0.48f, 0.27f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.50f; s.jointTint = 0.60f; s.accentAmount = 0.18f;
        s.patternScale = 5.5f; s.patternAspect = 1.2f; s.jointWidth = 0.08f; s.jointDepth = 0.20f;
        s.detailScale = 5.0f; s.grainScale = 24.0f; s.fiberScale = 8.0f;
        s.warp = 0.35f; s.erosion = 0.35f; s.bumpAmplitude = 0.85f; s.porosity = 0.32f;
        s.crackAmount = 0.04f; s.mossAmount = 0.0f; s.bevel = 0.30f; s.edgeWear = 0.15f; s.relief = 0.68f;
        s.roughness = 0.93f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.55f;
        s.microDetail = 0.70f; s.roughnessVariation = 0.30f; s.glaze = 0.0f;
        s.macroScale = 1.4f; s.cellJitter = 0.75f; s.hueJitter = 0.30f;
        pct(68, 18, 9, 5); s.organicBlend = 0.50f; s.sdfRelief = 0.55f;
    } else if (std::strcmp(name, "Snow_001") == 0) {
        setColors(s, {0.444f, 0.454f, 0.465f}, {0.528f, 0.539f, 0.549f},
                  {0.330f, 0.340f, 0.350f}, {0.55f, 0.56f, 0.58f});
        s.colorVariation = 0.25f; s.secondaryMix = 0.35f; s.jointTint = 0.35f; s.accentAmount = 0.10f;
        s.patternScale = 3.0f; s.jointWidth = 0.15f; s.jointDepth = 0.20f;
        s.detailScale = 6.0f; s.grainScale = 28.0f; s.fiberScale = 6.0f;
        s.warp = 0.65f; s.erosion = 0.35f; s.bumpAmplitude = 0.55f; s.porosity = 0.02f;
        s.crackAmount = 0.05f; s.mossAmount = 0.0f; s.bevel = 0.40f; s.edgeWear = 0.15f; s.relief = 0.38f;
        s.roughness = 0.93f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.45f;
        s.microDetail = 0.50f; s.roughnessVariation = 0.18f; s.glaze = 0.0f;
        s.macroScale = 1.8f; s.cellJitter = 0.55f; s.hueJitter = 0.05f;
        pct(70, 18, 8, 4); s.organicBlend = 0.75f; s.sdfRelief = 0.40f;
    } else if (std::strcmp(name, "Dirt_006") == 0) {
        setColors(s, {0.402f, 0.340f, 0.309f}, {0.546f, 0.469f, 0.423f},
                  {0.200f, 0.160f, 0.145f}, {0.60f, 0.52f, 0.47f});
        s.colorVariation = 0.40f; s.secondaryMix = 0.45f; s.jointTint = 0.50f; s.accentAmount = 0.15f;
        s.patternScale = 12.0f; s.jointWidth = 0.05f; s.jointDepth = 0.40f;
        s.detailScale = 6.0f; s.grainScale = 28.0f; s.fiberScale = 8.0f;
        s.warp = 0.35f; s.erosion = 0.30f; s.bumpAmplitude = 0.75f; s.porosity = 0.35f;
        s.crackAmount = 0.12f; s.mossAmount = 0.04f; s.bevel = 0.28f; s.edgeWear = 0.15f; s.relief = 0.70f;
        s.roughness = 0.80f; s.shininess = 0.10f; s.wetness = 0.0f; s.aoStrength = 0.70f;
        s.microDetail = 0.70f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.5f; s.cellJitter = 0.75f; s.hueJitter = 0.12f;
        pct(60, 22, 12, 6); s.organicBlend = 0.55f; s.sdfRelief = 0.55f;
    } else if (std::strcmp(name, "Ground_Dirt_008") == 0) {
        setColors(s, {0.206f, 0.112f, 0.067f}, {0.430f, 0.251f, 0.139f},
                  {0.045f, 0.022f, 0.012f}, {0.62f, 0.39f, 0.23f});
        s.colorVariation = 0.65f; s.secondaryMix = 0.50f; s.jointTint = 0.70f; s.accentAmount = 0.30f;
        s.patternScale = 12.0f; s.jointWidth = 0.07f; s.jointDepth = 0.55f;
        s.detailScale = 6.0f; s.grainScale = 20.0f; s.fiberScale = 8.0f;
        s.warp = 0.40f; s.erosion = 0.42f; s.bumpAmplitude = 0.90f; s.porosity = 0.42f;
        s.crackAmount = 0.20f; s.mossAmount = 0.05f; s.bevel = 0.28f; s.edgeWear = 0.25f; s.relief = 0.88f;
        s.roughness = 0.93f; s.shininess = 0.05f; s.wetness = 0.0f; s.aoStrength = 0.80f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.5f; s.cellJitter = 0.80f; s.hueJitter = 0.35f;
        pct(58, 24, 12, 6); s.organicBlend = 0.60f; s.sdfRelief = 0.70f;
    } else if (std::strcmp(name, "Ground_Forest_002") == 0) {
        setColors(s, {0.266f, 0.159f, 0.054f}, {0.459f, 0.303f, 0.136f},
                  {0.100f, 0.055f, 0.015f}, {0.68f, 0.48f, 0.26f});
        s.colorVariation = 0.65f; s.secondaryMix = 0.55f; s.jointTint = 0.75f; s.accentAmount = 0.25f;
        s.patternScale = 9.0f; s.jointWidth = 0.05f; s.jointDepth = 0.50f;
        s.detailScale = 7.0f; s.grainScale = 26.0f; s.fiberScale = 14.0f;
        s.warp = 0.45f; s.erosion = 0.40f; s.bumpAmplitude = 0.85f; s.porosity = 0.32f;
        s.crackAmount = 0.18f; s.mossAmount = 0.08f; s.bevel = 0.25f; s.edgeWear = 0.25f; s.relief = 0.80f;
        s.roughness = 0.70f; s.shininess = 0.12f; s.wetness = 0.12f; s.aoStrength = 0.85f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.5f; s.cellJitter = 0.78f; s.hueJitter = 0.50f;
        pct(58, 25, 11, 6); s.organicBlend = 0.70f; s.sdfRelief = 0.65f;
    } else if (std::strcmp(name, "Forest_Floor_004") == 0) {
        setColors(s, {0.166f, 0.143f, 0.111f}, {0.304f, 0.277f, 0.231f},
                  {0.040f, 0.035f, 0.030f}, {0.50f, 0.51f, 0.42f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.50f; s.jointTint = 0.65f; s.accentAmount = 0.30f;
        s.patternScale = 10.0f; s.jointWidth = 0.05f; s.jointDepth = 0.40f;
        s.detailScale = 8.0f; s.grainScale = 26.0f; s.fiberScale = 12.0f;
        s.warp = 0.40f; s.erosion = 0.30f; s.bumpAmplitude = 0.65f; s.porosity = 0.30f;
        s.crackAmount = 0.15f; s.mossAmount = 0.25f; s.bevel = 0.25f; s.edgeWear = 0.20f; s.relief = 0.60f;
        s.roughness = 0.86f; s.shininess = 0.08f; s.wetness = 0.0f; s.aoStrength = 0.70f;
        s.microDetail = 0.70f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.6f; s.cellJitter = 0.85f; s.hueJitter = 0.30f;
        pct(55, 27, 12, 6); s.organicBlend = 0.70f; s.sdfRelief = 0.45f;
    } else if (std::strcmp(name, "Ground_Forest_003") == 0) {
        setColors(s, {0.089f, 0.073f, 0.041f}, {0.173f, 0.140f, 0.086f},
                  {0.028f, 0.021f, 0.011f}, {0.29f, 0.31f, 0.20f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.55f; s.jointTint = 0.70f; s.accentAmount = 0.40f;
        s.patternScale = 9.0f; s.jointWidth = 0.06f; s.jointDepth = 0.50f;
        s.detailScale = 6.0f; s.grainScale = 24.0f; s.fiberScale = 10.0f;
        s.warp = 0.45f; s.erosion = 0.35f; s.bumpAmplitude = 0.85f; s.porosity = 0.35f;
        s.crackAmount = 0.18f; s.mossAmount = 0.55f; s.bevel = 0.25f; s.edgeWear = 0.20f; s.relief = 0.90f;
        s.roughness = 0.91f; s.shininess = 0.10f; s.wetness = 0.0f; s.aoStrength = 0.85f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.5f; s.cellJitter = 0.75f; s.hueJitter = 0.40f;
        pct(52, 25, 13, 10); s.organicBlend = 0.80f; s.sdfRelief = 0.70f;
    } else if (std::strcmp(name, "Ground_Wet_002") == 0) {
        setColors(s, {0.030f, 0.020f, 0.013f}, {0.057f, 0.040f, 0.026f},
                  {0.013f, 0.009f, 0.006f}, {0.085f, 0.068f, 0.045f});
        s.colorVariation = 0.45f; s.secondaryMix = 0.45f; s.jointTint = 0.75f; s.accentAmount = 0.15f;
        s.patternScale = 4.5f; s.patternAspect = 1.2f; s.jointWidth = 0.06f; s.jointDepth = 0.55f;
        s.detailScale = 6.0f; s.grainScale = 26.0f; s.fiberScale = 6.0f;
        s.warp = 0.50f; s.erosion = 0.35f; s.bumpAmplitude = 0.65f; s.porosity = 0.25f;
        s.crackAmount = 0.10f; s.mossAmount = 0.05f; s.bevel = 0.30f; s.edgeWear = 0.20f; s.relief = 0.40f;
        s.roughness = 0.45f; s.shininess = 0.25f; s.wetness = 0.90f; s.aoStrength = 0.70f;
        s.microDetail = 0.55f; s.roughnessVariation = 0.40f; s.glaze = 0.18f;
        s.macroScale = 1.0f; s.cellJitter = 0.65f; s.hueJitter = 0.15f;
        pct(58, 20, 14, 8); s.organicBlend = 0.65f; s.sdfRelief = 0.35f;
    } else if (std::strcmp(name, "Ground_Wet_003") == 0) {
        setColors(s, {0.029f, 0.019f, 0.011f}, {0.055f, 0.036f, 0.021f},
                  {0.012f, 0.008f, 0.005f}, {0.080f, 0.056f, 0.034f});
        s.colorVariation = 0.45f; s.secondaryMix = 0.40f; s.jointTint = 0.75f; s.accentAmount = 0.12f;
        s.patternScale = 4.5f; s.patternAspect = 1.0f; s.jointWidth = 0.05f; s.jointDepth = 0.45f;
        s.detailScale = 5.0f; s.grainScale = 26.0f; s.fiberScale = 6.0f;
        s.warp = 0.60f; s.erosion = 0.30f; s.bumpAmplitude = 0.55f; s.porosity = 0.20f;
        s.crackAmount = 0.06f; s.mossAmount = 0.03f; s.bevel = 0.30f; s.edgeWear = 0.15f; s.relief = 0.30f;
        s.roughness = 0.28f; s.shininess = 0.30f; s.wetness = 0.95f; s.aoStrength = 0.65f;
        s.microDetail = 0.45f; s.roughnessVariation = 0.25f; s.glaze = 0.25f;
        s.macroScale = 0.9f; s.cellJitter = 0.55f; s.hueJitter = 0.12f;
        pct(55, 20, 15, 10); s.organicBlend = 0.65f; s.sdfRelief = 0.25f;
    } else if (std::strcmp(name, "Ground_Wet_Rocks_001") == 0) {
        setColors(s, {0.161f, 0.083f, 0.035f}, {0.296f, 0.135f, 0.052f},
                  {0.060f, 0.028f, 0.010f}, {0.38f, 0.17f, 0.065f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.50f; s.jointTint = 0.75f; s.accentAmount = 0.30f;
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.jointWidth = 0.08f; s.jointDepth = 0.70f;
        s.detailScale = 6.0f; s.grainScale = 20.0f; s.strataScale = 3.0f; s.fiberScale = 8.0f;
        s.warp = 0.45f; s.erosion = 0.45f; s.bumpAmplitude = 1.0f; s.porosity = 0.25f;
        s.crackAmount = 0.35f; s.mossAmount = 0.03f; s.bevel = 0.30f; s.edgeWear = 0.25f; s.relief = 0.95f;
        s.roughness = 0.70f; s.shininess = 0.15f; s.wetness = 0.55f; s.aoStrength = 0.80f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.45f; s.glaze = 0.15f;
        s.macroScale = 1.3f; s.cellJitter = 0.80f; s.hueJitter = 0.35f;
        pct(55, 25, 14, 6); s.organicBlend = 0.45f; s.sdfRelief = 0.90f;
    } else if (std::strcmp(name, "Mud_001") == 0) {
        setColors(s, {0.153f, 0.114f, 0.079f}, {0.227f, 0.172f, 0.122f},
                  {0.045f, 0.030f, 0.018f}, {0.29f, 0.225f, 0.165f});
        s.colorVariation = 0.50f; s.secondaryMix = 0.45f; s.jointTint = 0.80f; s.accentAmount = 0.18f;
        s.patternScale = 6.5f; s.jointWidth = 0.07f; s.jointDepth = 0.75f;
        s.detailScale = 5.0f; s.grainScale = 20.0f; s.fiberScale = 8.0f;
        s.warp = 0.45f; s.erosion = 0.35f; s.bumpAmplitude = 0.95f; s.porosity = 0.22f;
        s.crackAmount = 0.65f; s.mossAmount = 0.02f; s.bevel = 0.30f; s.edgeWear = 0.25f; s.relief = 0.90f;
        s.roughness = 0.30f; s.shininess = 0.25f; s.wetness = 0.85f; s.aoStrength = 0.85f;
        s.microDetail = 0.60f; s.roughnessVariation = 0.30f; s.glaze = 0.22f;
        s.macroScale = 1.3f; s.cellJitter = 0.65f; s.hueJitter = 0.22f;
        pct(56, 19, 18, 7); s.organicBlend = 0.50f; s.sdfRelief = 0.80f;
    } else if (std::strcmp(name, "Mud_Rocks_001") == 0) {
        setColors(s, {0.139f, 0.114f, 0.099f}, {0.232f, 0.204f, 0.191f},
                  {0.060f, 0.050f, 0.043f}, {0.34f, 0.32f, 0.31f});
        s.colorVariation = 0.50f; s.secondaryMix = 0.55f; s.jointTint = 0.70f; s.accentAmount = 0.22f;
        s.patternScale = 8.0f; s.jointWidth = 0.08f; s.jointDepth = 0.65f;
        s.detailScale = 6.0f; s.grainScale = 22.0f; s.fiberScale = 8.0f;
        s.warp = 0.40f; s.erosion = 0.40f; s.bumpAmplitude = 1.0f; s.porosity = 0.18f;
        s.crackAmount = 0.40f; s.mossAmount = 0.02f; s.bevel = 0.35f; s.edgeWear = 0.20f; s.relief = 0.95f;
        s.roughness = 0.25f; s.shininess = 0.30f; s.wetness = 0.85f; s.aoStrength = 0.85f;
        s.microDetail = 0.55f; s.roughnessVariation = 0.25f; s.glaze = 0.30f;
        s.macroScale = 1.3f; s.cellJitter = 0.75f; s.hueJitter = 0.20f;
        pct(48, 34, 12, 6); s.organicBlend = 0.35f; s.sdfRelief = 0.90f;
    } else if (std::strcmp(name, "Pebbles_005") == 0) {
        setColors(s, {0.179f, 0.211f, 0.274f}, {0.453f, 0.505f, 0.589f},
                  {0.015f, 0.020f, 0.032f}, {0.70f, 0.66f, 0.58f});
        s.colorVariation = 0.60f; s.secondaryMix = 0.55f; s.jointTint = 0.70f; s.accentAmount = 0.30f;
        s.patternScale = 8.0f; s.jointWidth = 0.10f; s.jointDepth = 0.65f; s.bevel = 0.55f;
        s.detailScale = 6.0f; s.grainScale = 22.0f; s.warp = 0.35f; s.erosion = 0.35f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.10f; s.crackAmount = 0.08f; s.mossAmount = 0.02f;
        s.edgeWear = 0.25f; s.relief = 1.0f;
        s.roughness = 0.32f; s.shininess = 0.25f; s.wetness = 0.75f; s.aoStrength = 0.85f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.50f; s.glaze = 0.20f;
        s.macroScale = 1.5f; s.cellJitter = 0.80f; s.hueJitter = 0.60f;
        pct(50, 28, 14, 8); s.organicBlend = 0.40f; s.sdfRelief = 0.80f;
    } else if (std::strcmp(name, "Pebbles_006") == 0) {
        setColors(s, {0.202f, 0.188f, 0.183f}, {0.442f, 0.437f, 0.456f},
                  {0.055f, 0.050f, 0.050f}, {0.66f, 0.66f, 0.70f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.55f; s.jointTint = 0.65f; s.accentAmount = 0.25f;
        s.patternScale = 16.0f; s.jointWidth = 0.10f; s.jointDepth = 0.55f; s.bevel = 0.22f;
        s.detailScale = 6.0f; s.grainScale = 24.0f; s.warp = 0.35f; s.erosion = 0.45f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.10f; s.crackAmount = 0.10f; s.mossAmount = 0.02f;
        s.edgeWear = 0.25f; s.relief = 0.90f;
        s.roughness = 0.32f; s.shininess = 0.25f; s.wetness = 0.70f; s.aoStrength = 0.80f;
        s.microDetail = 0.60f; s.roughnessVariation = 0.45f; s.glaze = 0.15f;
        s.macroScale = 1.5f; s.cellJitter = 0.82f; s.hueJitter = 0.22f;
        pct(48, 30, 14, 8); s.organicBlend = 0.38f; s.sdfRelief = 0.75f;
    } else if (std::strcmp(name, "Ground_Wet_Pebbles_001") == 0) {
        setColors(s, {0.075f, 0.066f, 0.059f}, {0.182f, 0.166f, 0.152f},
                  {0.025f, 0.020f, 0.017f}, {0.29f, 0.27f, 0.25f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.55f; s.jointTint = 0.65f; s.accentAmount = 0.20f;
        s.patternScale = 18.0f; s.jointWidth = 0.10f; s.jointDepth = 0.65f; s.bevel = 0.50f;
        s.detailScale = 6.0f; s.grainScale = 24.0f; s.warp = 0.35f; s.erosion = 0.40f;
        s.bumpAmplitude = 0.85f; s.porosity = 0.12f; s.crackAmount = 0.10f; s.mossAmount = 0.05f;
        s.edgeWear = 0.25f; s.relief = 0.70f;
        s.roughness = 0.28f; s.shininess = 0.30f; s.wetness = 0.90f; s.aoStrength = 0.85f;
        s.microDetail = 0.65f; s.roughnessVariation = 0.35f; s.glaze = 0.25f;
        s.macroScale = 1.2f; s.cellJitter = 0.82f; s.hueJitter = 0.35f;
        pct(45, 25, 22, 8); s.organicBlend = 0.45f; s.sdfRelief = 0.70f;
    }
    // ── Rock / bark (measured palettes and surface responses) ────────────
    else if (std::strcmp(name, "Rough_rock_021") == 0) {
        setColors(s, {0.255f, 0.235f, 0.165f}, {0.474f, 0.438f, 0.339f},
                  {0.095f, 0.085f, 0.055f}, {0.66f, 0.61f, 0.49f});
        s.patternAspect = 1.6f; s.jointWidth = 0.055f; s.jointDepth = 0.50f; s.detailScale = 6.0f;
        s.warp = 0.45f; s.erosion = 0.45f; s.grainScale = 22.0f; s.porosity = 0.30f;
        s.crackAmount = 0.28f; s.mossAmount = 0.02f; s.bevel = 0.35f; s.edgeWear = 0.28f; s.relief = 0.95f;
        s.roughness = 0.98f; s.shininess = 0.05f; s.aoStrength = 0.80f; s.roughnessVariation = 0.22f;
        s.hueJitter = 0.22f; s.colorVariation = 0.50f; s.secondaryMix = 0.55f; s.accentAmount = 0.22f;
        pct(58, 20, 14, 8);
    } else if (std::strcmp(name, "Rough_rock_006") == 0) {
        setColors(s, {0.145f, 0.095f, 0.072f}, {0.400f, 0.278f, 0.200f},
                  {0.035f, 0.024f, 0.020f}, {0.58f, 0.45f, 0.34f});
        s.patternAspect = 1.2f; s.jointWidth = 0.08f; s.jointDepth = 0.80f; s.warp = 0.55f;
        s.erosion = 0.55f; s.porosity = 0.18f; s.crackAmount = 0.55f; s.mossAmount = 0.0f;
        s.strataScale = 2.0f; s.bevel = 0.22f; s.relief = 1.10f; s.roughness = 0.99f;
        s.shininess = 0.02f; s.aoStrength = 0.85f; s.roughnessVariation = 0.25f;
        s.hueJitter = 0.45f; s.colorVariation = 0.65f; s.secondaryMix = 0.60f;
        s.jointTint = 0.60f; s.accentAmount = 0.25f; pct(55, 20, 16, 9); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Rough_rock_018") == 0) {
        setColors(s, {0.363f, 0.307f, 0.217f}, {0.557f, 0.486f, 0.368f},
                  {0.145f, 0.115f, 0.072f}, {0.73f, 0.665f, 0.545f});
        s.patternAspect = 1.0f; s.jointWidth = 0.05f; s.jointDepth = 0.35f; s.detailScale = 6.0f;
        s.warp = 0.45f; s.erosion = 0.40f; s.grainScale = 22.0f; s.porosity = 0.55f;
        s.crackAmount = 0.30f; s.mossAmount = 0.02f; s.bevel = 0.42f; s.relief = 0.85f;
        s.roughness = 0.98f; s.shininess = 0.05f; s.roughnessVariation = 0.18f;
        s.hueJitter = 0.22f; s.colorVariation = 0.45f; s.secondaryMix = 0.55f;
        s.jointTint = 0.50f; s.accentAmount = 0.18f; pct(62, 20, 11, 7);
    } else if (std::strcmp(name, "Rough_rock_001") == 0) {
        setColors(s, {0.192f, 0.151f, 0.121f}, {0.348f, 0.284f, 0.229f},
                  {0.065f, 0.050f, 0.038f}, {0.50f, 0.42f, 0.35f});
        s.patternAspect = 1.1f; s.jointWidth = 0.065f; s.jointDepth = 0.65f; s.warp = 0.45f;
        s.erosion = 0.75f; s.grainScale = 22.0f; s.porosity = 0.22f; s.crackAmount = 0.60f;
        s.mossAmount = 0.0f; s.strataScale = 4.0f; s.bevel = 0.16f; s.edgeWear = 0.30f;
        s.relief = 1.05f; s.roughness = 0.97f; s.shininess = 0.05f; s.aoStrength = 0.82f;
        s.roughnessVariation = 0.25f; s.hueJitter = 0.35f; s.secondaryMix = 0.55f;
        s.accentAmount = 0.28f; pct(56, 21, 15, 8); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Canyon_Rock_001") == 0) {
        setColors(s, {0.126f, 0.090f, 0.064f}, {0.220f, 0.159f, 0.112f},
                  {0.048f, 0.034f, 0.024f}, {0.31f, 0.23f, 0.16f});
        s.patternScale = 5.0f; s.jointWidth = 0.035f; s.jointDepth = 0.65f; s.detailScale = 7.0f;
        s.warp = 0.25f; s.erosion = 0.45f; s.grainScale = 24.0f; s.porosity = 0.12f;
        s.crackAmount = 0.40f; s.mossAmount = 0.01f; s.strataScale = 8.0f; s.bevel = 0.18f;
        s.edgeWear = 0.25f; s.relief = 0.95f; s.roughness = 0.99f; s.shininess = 0.02f;
        s.aoStrength = 0.80f; s.microDetail = 0.72f; s.roughnessVariation = 0.25f;
        s.hueJitter = 0.22f; s.colorVariation = 0.45f; s.secondaryMix = 0.55f;
        s.jointTint = 0.50f; s.accentAmount = 0.25f; pct(48, 24, 19, 9); s.organicBlend = 0.35f;
    } else if (std::strcmp(name, "Rock_Moss_001") == 0) {
        setColors(s, {0.184f, 0.141f, 0.081f}, {0.141f, 0.108f, 0.038f},
                  {0.036f, 0.028f, 0.010f}, {0.090f, 0.075f, 0.015f});
        s.patternScale = 4.5f; s.patternAspect = 1.2f; s.jointWidth = 0.05f; s.jointDepth = 0.35f;
        s.detailScale = 6.0f; s.warp = 0.55f; s.erosion = 0.30f; s.grainScale = 24.0f;
        s.porosity = 0.15f; s.crackAmount = 0.18f; s.mossAmount = 0.85f; s.strataScale = 4.0f;
        s.bevel = 0.55f; s.edgeWear = 0.15f; s.relief = 0.68f; s.roughness = 0.64f;
        s.shininess = 0.04f; s.wetness = 0.08f; s.aoStrength = 0.60f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.20f; s.hueJitter = 0.30f; s.secondaryMix = 0.55f;
        s.jointTint = 0.60f; s.accentAmount = 0.55f; pct(38, 16, 10, 36); s.organicBlend = 0.80f;
    } else if (std::strcmp(name, "Bark_001") == 0) {
        setColors(s, {0.048f, 0.029f, 0.014f}, {0.073f, 0.044f, 0.020f},
                  {0.015f, 0.009f, 0.005f}, {0.080f, 0.055f, 0.027f});
        s.patternScale = 4.0f; s.patternAspect = 0.22f; s.jointWidth = 0.075f;
        s.jointDepth = 0.70f; s.warp = 0.50f; s.erosion = 0.30f; s.porosity = 0.22f;
        s.crackAmount = 0.35f; s.mossAmount = 0.02f; s.strataScale = 2.0f; s.bevel = 0.35f;
        s.roughness = 0.98f; s.shininess = 0.02f; s.aoStrength = 0.70f; s.microDetail = 0.70f;
        s.roughnessVariation = 0.25f; s.secondaryMix = 0.45f; s.jointTint = 0.60f;
        pct(62, 19, 14, 5);
    } else if (std::strcmp(name, "Bark_003") == 0) {
        setColors(s, {0.119f, 0.093f, 0.060f}, {0.192f, 0.155f, 0.109f},
                  {0.035f, 0.029f, 0.016f}, {0.065f, 0.072f, 0.024f});
        s.patternScale = 4.0f; s.patternAspect = 0.30f; s.jointWidth = 0.085f; s.warp = 0.45f;
        s.erosion = 0.55f; s.grainScale = 21.0f; s.porosity = 0.28f; s.crackAmount = 0.42f;
        s.mossAmount = 0.45f; s.strataScale = 2.0f; s.bevel = 0.32f; s.relief = 0.85f;
        s.roughness = 0.95f; s.shininess = 0.03f; s.wetness = 0.05f; s.aoStrength = 0.65f;
        s.roughnessVariation = 0.25f; s.hueJitter = 0.40f; s.accentAmount = 0.55f;
        pct(50, 18, 14, 18); s.organicBlend = 0.70f;
    } else if (std::strcmp(name, "Bark_004") == 0) {
        setColors(s, {0.204f, 0.083f, 0.034f}, {0.315f, 0.144f, 0.059f},
                  {0.105f, 0.042f, 0.017f}, {0.46f, 0.235f, 0.115f});
        s.patternScale = 5.0f; s.patternAspect = 0.30f; s.jointWidth = 0.05f;
        s.jointDepth = 0.30f; s.warp = 0.30f; s.porosity = 0.18f; s.mossAmount = 0.0f;
        s.strataScale = 2.0f; s.bevel = 0.50f; s.relief = 0.62f; s.roughness = 0.94f;
        s.shininess = 0.05f; s.aoStrength = 0.70f; s.microDetail = 0.55f; s.hueJitter = 0.35f;
        s.colorVariation = 0.50f; s.secondaryMix = 0.55f; s.jointTint = 0.45f;
        s.accentAmount = 0.50f; pct(58, 19, 11, 12); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Bark_005") == 0) {
        setColors(s, {0.314f, 0.079f, 0.082f}, {0.524f, 0.299f, 0.299f},
                  {0.085f, 0.018f, 0.025f}, {0.74f, 0.235f, 0.170f});
        s.patternScale = 4.0f; s.patternAspect = 1.10f; s.jointWidth = 0.075f;
        s.jointDepth = 0.65f; s.warp = 0.70f; s.erosion = 0.60f; s.grainScale = 22.0f;
        s.porosity = 0.12f; s.crackAmount = 0.45f; s.mossAmount = 0.0f; s.strataScale = 2.0f;
        s.fiberScale = 6.0f; s.bevel = 0.55f; s.relief = 0.90f; s.roughness = 0.98f;
        s.shininess = 0.02f; s.aoStrength = 0.55f; s.microDetail = 0.50f;
        s.roughnessVariation = 0.18f; s.hueJitter = 0.50f; s.colorVariation = 0.70f;
        s.secondaryMix = 0.40f; s.jointTint = 0.50f; s.accentAmount = 0.45f;
        pct(56, 16, 16, 12); s.organicBlend = 0.70f;
    } else if (std::strcmp(name, "Bark_006") == 0) {
        setColors(s, {0.070f, 0.041f, 0.018f}, {0.122f, 0.072f, 0.032f},
                  {0.022f, 0.014f, 0.006f}, {0.060f, 0.072f, 0.022f});
        s.patternAspect = 0.28f; s.jointWidth = 0.10f; s.jointDepth = 0.85f; s.warp = 0.45f;
        s.erosion = 0.40f; s.porosity = 0.28f; s.crackAmount = 0.45f; s.mossAmount = 0.35f;
        s.strataScale = 2.0f; s.bevel = 0.35f; s.relief = 1.05f; s.roughness = 0.71f;
        s.shininess = 0.15f; s.aoStrength = 0.90f; s.microDetail = 0.62f;
        s.roughnessVariation = 0.22f; s.accentAmount = 0.35f; pct(54, 17, 20, 9); s.organicBlend = 0.60f;
    } else if (std::strcmp(name, "Bark_006_Grey") == 0) {
        setColors(s, {0.136f, 0.113f, 0.087f}, {0.197f, 0.170f, 0.146f},
                  {0.048f, 0.039f, 0.029f}, {0.225f, 0.205f, 0.170f});
        s.patternScale = 5.0f; s.patternAspect = 1.0f; s.jointWidth = 0.11f; s.jointDepth = 0.85f;
        s.detailScale = 8.0f; s.warp = 0.60f; s.erosion = 0.45f; s.grainScale = 26.0f;
        s.porosity = 0.40f; s.mossAmount = 0.08f; s.strataScale = 2.0f; s.fiberScale = 8.0f;
        s.bevel = 0.55f; s.relief = 0.85f; s.roughness = 0.96f; s.shininess = 0.20f;
        s.aoStrength = 0.95f; s.microDetail = 0.60f; s.roughnessVariation = 0.20f;
        s.hueJitter = 0.30f; s.colorVariation = 0.45f; s.jointTint = 0.65f;
        s.accentAmount = 0.25f; pct(50, 18, 22, 10); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Bark_Pine_001") == 0) {
        setColors(s, {0.239f, 0.185f, 0.131f}, {0.403f, 0.326f, 0.250f},
                  {0.075f, 0.052f, 0.033f}, {0.58f, 0.50f, 0.40f});
        s.patternScale = 8.0f; s.patternAspect = 1.20f; s.jointWidth = 0.07f; s.jointDepth = 0.40f;
        s.detailScale = 8.0f; s.warp = 0.50f; s.erosion = 0.45f; s.grainScale = 24.0f;
        s.porosity = 0.22f; s.crackAmount = 0.45f; s.mossAmount = 0.05f; s.strataScale = 2.0f;
        s.fiberScale = 6.0f; s.bevel = 0.45f; s.relief = 0.70f; s.roughness = 0.94f;
        s.shininess = 0.05f; s.aoStrength = 0.45f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.30f; s.hueJitter = 0.45f; s.secondaryMix = 0.55f;
        s.accentAmount = 0.35f; pct(54, 20, 14, 12); s.organicBlend = 0.60f;
    } else if (std::strcmp(name, "Bark_Pine_002") == 0) {
        setColors(s, {0.230f, 0.124f, 0.096f}, {0.421f, 0.268f, 0.211f},
                  {0.055f, 0.025f, 0.018f}, {0.72f, 0.53f, 0.45f});
        s.patternScale = 4.5f; s.patternAspect = 0.80f; s.jointWidth = 0.10f; s.jointDepth = 0.80f;
        s.warp = 0.55f; s.erosion = 0.42f; s.crackAmount = 0.50f; s.mossAmount = 0.02f;
        s.strataScale = 2.0f; s.relief = 1.0f; s.roughness = 0.99f; s.shininess = 0.02f;
        s.aoStrength = 0.92f; s.roughnessVariation = 0.20f; s.hueJitter = 0.45f;
        s.colorVariation = 0.60f; s.secondaryMix = 0.55f; s.jointTint = 0.60f;
        s.accentAmount = 0.30f; pct(52, 18, 18, 12); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Bark_Pine_003") == 0) {
        setColors(s, {0.118f, 0.088f, 0.062f}, {0.203f, 0.175f, 0.137f},
                  {0.045f, 0.030f, 0.021f}, {0.250f, 0.255f, 0.190f});
        s.patternScale = 5.5f; s.patternAspect = 1.0f; s.jointWidth = 0.08f; s.jointDepth = 0.55f;
        s.warp = 0.50f; s.erosion = 0.45f; s.grainScale = 22.0f; s.crackAmount = 0.35f;
        s.mossAmount = 0.25f; s.strataScale = 2.0f; s.fiberScale = 6.0f; s.bevel = 0.40f;
        s.relief = 0.90f; s.roughness = 0.93f; s.shininess = 0.15f; s.aoStrength = 0.85f;
        s.roughnessVariation = 0.30f; s.hueJitter = 0.40f; s.colorVariation = 0.50f;
        s.accentAmount = 0.35f; pct(56, 16, 16, 12);
    }
    // ── Wood / metal / tech (measured palettes, layout scales, roughness) ─
    else if (std::strcmp(name, "Wood_007") == 0) {
        setColors(s, {0.536f, 0.318f, 0.145f}, {0.760f, 0.503f, 0.251f},
                  {0.205f, 0.102f, 0.046f}, {0.33f, 0.21f, 0.10f});
        s.colorVariation = 0.45f; s.secondaryMix = 0.35f; s.jointTint = 0.35f; s.accentAmount = 0.05f;
        s.patternScale = 3.0f; s.patternAspect = 0.35f; s.jointWidth = 0.03f; s.jointDepth = 0.45f;
        s.detailScale = 8.0f; s.grainScale = 37.0f; s.fiberScale = 14.0f; s.warp = 0.65f;
        s.erosion = 0.22f; s.bumpAmplitude = 0.85f; s.porosity = 0.08f; s.crackAmount = 0.08f;
        s.mossAmount = 0.0f; s.bevel = 0.18f; s.edgeWear = 0.12f; s.relief = 0.72f;
        s.roughness = 0.88f; s.shininess = 0.10f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.55f; s.microDetail = 0.60f; s.roughnessVariation = 0.45f;
        s.macroScale = 1.6f; s.cellJitter = 0.65f; s.hueJitter = 0.28f;
        pct(70, 16, 10, 4); s.organicBlend = 0.40f; s.sdfRelief = 0.85f;
    } else if (std::strcmp(name, "Wood_015") == 0) {
        setColors(s, {0.118f, 0.093f, 0.089f}, {0.269f, 0.222f, 0.215f},
                  {0.045f, 0.030f, 0.028f}, {0.20f, 0.17f, 0.16f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.40f; s.jointTint = 0.60f; s.accentAmount = 0.05f;
        s.patternScale = 3.5f; s.patternAspect = 0.30f; s.jointWidth = 0.035f; s.jointDepth = 0.55f;
        s.detailScale = 8.0f; s.grainScale = 60.0f; s.fiberScale = 21.0f; s.warp = 0.85f;
        s.erosion = 0.35f; s.bumpAmplitude = 0.90f; s.porosity = 0.18f; s.crackAmount = 0.55f;
        s.mossAmount = 0.04f; s.bevel = 0.30f; s.edgeWear = 0.15f; s.relief = 0.90f;
        s.roughness = 0.88f; s.shininess = 0.03f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.85f; s.microDetail = 0.70f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.8f; s.cellJitter = 0.75f; s.hueJitter = 0.30f;
        pct(60, 14, 22, 4); s.organicBlend = 0.50f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Wood_012_Tiles") == 0) {
        setColors(s, {0.137f, 0.061f, 0.034f}, {0.189f, 0.088f, 0.049f},
                  {0.062f, 0.036f, 0.028f}, {0.24f, 0.12f, 0.065f});
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.jointWidth = 0.065f; s.jointDepth = 0.60f;
        s.detailScale = 6.0f; s.grainScale = 48.0f; s.fiberScale = 16.0f; s.warp = 0.20f;
        s.erosion = 0.18f; s.bumpAmplitude = 1.0f; s.porosity = 0.08f; s.crackAmount = 0.10f;
        s.mossAmount = 0.0f; s.bevel = 0.32f; s.edgeWear = 0.25f; s.relief = 1.0f;
        s.roughness = 0.38f; s.shininess = 0.10f; s.wetness = 0.05f; s.glaze = 0.08f;
        s.aoStrength = 0.65f; s.microDetail = 0.55f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.5f; s.cellJitter = 0.15f; s.hueJitter = 0.22f;
        pct(72, 14, 10, 4); s.organicBlend = 0.25f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Wood_Planks_008") == 0) {
        setColors(s, {0.076f, 0.068f, 0.055f}, {0.144f, 0.132f, 0.110f},
                  {0.030f, 0.025f, 0.020f}, {0.14f, 0.125f, 0.10f});
        s.patternScale = 16.0f; s.patternAspect = 0.03f; s.jointWidth = 0.055f; s.jointDepth = 0.55f;
        s.detailScale = 8.0f; s.grainScale = 200.0f; s.fiberScale = 32.0f; s.warp = 0.55f;
        s.erosion = 0.55f; s.bumpAmplitude = 1.0f; s.porosity = 0.25f; s.crackAmount = 0.45f;
        s.mossAmount = 0.05f; s.bevel = 0.22f; s.edgeWear = 0.20f; s.relief = 0.95f;
        s.roughness = 0.88f; s.shininess = 0.08f; s.metallic = 0.0f; s.wetness = 0.0f; s.glaze = 0.0f;
        s.aoStrength = 0.80f; s.microDetail = 0.75f; s.roughnessVariation = 0.45f;
        s.macroScale = 1.8f; s.cellJitter = 0.55f; s.hueJitter = 0.38f;
        pct(62, 14, 16, 8); s.organicBlend = 0.35f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Wood_Planks_009") == 0) {
        setColors(s, {0.167f, 0.097f, 0.058f}, {0.254f, 0.153f, 0.093f},
                  {0.061f, 0.032f, 0.017f}, {0.30f, 0.19f, 0.12f});
        s.patternScale = 10.0f; s.patternAspect = 0.045f; s.jointWidth = 0.032f; s.jointDepth = 0.55f;
        s.detailScale = 8.0f; s.grainScale = 112.0f; s.fiberScale = 20.0f; s.warp = 0.35f;
        s.erosion = 0.25f; s.bumpAmplitude = 0.95f; s.porosity = 0.10f; s.crackAmount = 0.25f;
        s.mossAmount = 0.0f; s.bevel = 0.22f; s.edgeWear = 0.20f; s.relief = 0.90f;
        s.roughness = 0.78f; s.shininess = 0.08f; s.metallic = 0.0f; s.wetness = 0.0f; s.glaze = 0.02f;
        s.aoStrength = 0.70f; s.microDetail = 0.70f; s.roughnessVariation = 0.40f;
        s.macroScale = 1.6f; s.cellJitter = 0.40f; s.hueJitter = 0.30f;
        pct(68, 15, 13, 4); s.organicBlend = 0.35f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Wood_Planks_010") == 0) {
        setColors(s, {0.577f, 0.399f, 0.251f}, {0.732f, 0.546f, 0.388f},
                  {0.045f, 0.030f, 0.018f}, {0.62f, 0.48f, 0.32f});
        s.patternScale = 8.0f; s.patternAspect = 0.06f; s.jointWidth = 0.045f; s.jointDepth = 0.80f;
        s.detailScale = 5.0f; s.grainScale = 68.0f; s.fiberScale = 16.0f; s.warp = 0.25f;
        s.erosion = 0.15f; s.bumpAmplitude = 0.55f; s.porosity = 0.08f; s.crackAmount = 0.10f;
        s.mossAmount = 0.0f; s.bevel = 0.28f; s.edgeWear = 0.15f; s.relief = 0.75f;
        s.roughness = 0.55f; s.shininess = 0.12f; s.metallic = 0.0f; s.wetness = 0.0f; s.glaze = 0.04f;
        s.aoStrength = 0.55f; s.microDetail = 0.55f; s.roughnessVariation = 0.35f;
        s.macroScale = 1.4f; s.cellJitter = 0.35f; s.hueJitter = 0.22f;
        pct(72, 14, 10, 4); s.organicBlend = 0.30f; s.sdfRelief = 0.90f;
    } else if (std::strcmp(name, "Wood_floor_002") == 0) {
        setColors(s, {0.368f, 0.263f, 0.175f}, {0.493f, 0.383f, 0.272f},
                  {0.190f, 0.125f, 0.075f}, {0.30f, 0.23f, 0.16f});
        s.patternScale = 8.0f; s.patternAspect = 0.35f; s.jointWidth = 0.045f; s.jointDepth = 0.55f;
        s.detailScale = 7.0f; s.grainScale = 160.0f; s.fiberScale = 12.0f; s.warp = 0.35f;
        s.erosion = 0.25f; s.bumpAmplitude = 0.90f; s.porosity = 0.10f; s.crackAmount = 0.18f;
        s.mossAmount = 0.0f; s.bevel = 0.30f; s.edgeWear = 0.30f; s.relief = 0.85f;
        s.roughness = 0.94f; s.shininess = 0.03f; s.metallic = 0.0f; s.wetness = 0.0f; s.glaze = 0.0f;
        s.aoStrength = 0.75f; s.microDetail = 0.65f; s.roughnessVariation = 0.30f;
        s.macroScale = 1.5f; s.cellJitter = 0.55f; s.hueJitter = 0.30f;
        pct(66, 16, 12, 6); s.organicBlend = 0.35f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Wood_floor_004") == 0) {
        setColors(s, {0.387f, 0.191f, 0.105f}, {0.509f, 0.286f, 0.161f},
                  {0.160f, 0.070f, 0.035f}, {0.35f, 0.18f, 0.09f});
        s.patternScale = 8.0f; s.patternAspect = 0.35f; s.jointWidth = 0.045f; s.jointDepth = 0.55f;
        s.detailScale = 7.0f; s.grainScale = 68.0f; s.fiberScale = 12.0f; s.warp = 0.35f;
        s.erosion = 0.30f; s.bumpAmplitude = 0.90f; s.porosity = 0.12f; s.crackAmount = 0.20f;
        s.mossAmount = 0.0f; s.bevel = 0.28f; s.edgeWear = 0.35f; s.relief = 0.85f;
        s.roughness = 0.99f; s.shininess = 0.02f; s.metallic = 0.0f; s.wetness = 0.0f; s.glaze = 0.0f;
        s.aoStrength = 0.75f; s.microDetail = 0.65f; s.roughnessVariation = 0.15f;
        s.macroScale = 1.5f; s.cellJitter = 0.60f; s.hueJitter = 0.32f;
        pct(65, 16, 13, 6); s.organicBlend = 0.35f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Wood_Roof_Tiles_001") == 0) {
        setColors(s, {0.043f, 0.036f, 0.029f}, {0.090f, 0.078f, 0.062f},
                  {0.012f, 0.010f, 0.008f}, {0.13f, 0.115f, 0.09f});
        s.patternScale = 16.0f; s.patternAspect = 1.4f; s.jointWidth = 0.08f; s.jointDepth = 0.65f;
        s.detailScale = 6.0f; s.grainScale = 68.0f; s.fiberScale = 16.0f; s.warp = 0.45f;
        s.erosion = 0.55f; s.bumpAmplitude = 1.0f; s.porosity = 0.20f; s.crackAmount = 0.35f;
        s.mossAmount = 0.06f; s.bevel = 0.35f; s.edgeWear = 0.25f; s.relief = 1.0f;
        s.roughness = 0.86f; s.shininess = 0.05f; s.metallic = 0.0f; s.wetness = 0.0f; s.glaze = 0.0f;
        s.aoStrength = 0.70f; s.microDetail = 0.65f; s.roughnessVariation = 0.40f;
        s.macroScale = 1.6f; s.cellJitter = 0.85f; s.hueJitter = 0.40f;
        pct(62, 16, 16, 6); s.organicBlend = 0.40f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Metal_Pattern_008") == 0) {
        setColors(s, {0.149f, 0.172f, 0.177f}, {0.232f, 0.270f, 0.276f},
                  {0.043f, 0.046f, 0.046f}, {0.30f, 0.35f, 0.355f});
        s.colorVariation = 0.40f; s.secondaryMix = 0.40f; s.jointTint = 0.60f; s.accentAmount = 0.12f;
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.jointWidth = 0.05f; s.jointDepth = 0.65f;
        s.detailScale = 6.0f; s.grainScale = 40.0f; s.fiberScale = 12.0f; s.warp = 0.05f;
        s.erosion = 0.08f; s.bumpAmplitude = 1.0f; s.porosity = 0.05f; s.crackAmount = 0.02f;
        s.mossAmount = 0.0f; s.bevel = 0.40f; s.edgeWear = 0.55f; s.relief = 1.0f;
        s.roughness = 0.37f; s.shininess = 0.30f; s.metallic = 0.70f; s.glaze = 0.20f;
        s.wetness = 0.0f; s.aoStrength = 0.65f; s.microDetail = 0.45f;
        s.roughnessVariation = 0.50f; s.macroScale = 1.3f; s.cellJitter = 0.15f; s.hueJitter = 0.22f;
        pct(58, 22, 14, 6); s.organicBlend = 0.15f; s.sdfRelief = 0.85f;
    } else if (std::strcmp(name, "Metal_Plate_Sci-fi_002") == 0) {
        setColors(s, {0.001f, 0.317f, 0.629f}, {0.001f, 0.377f, 0.677f},
                  {0.012f, 0.130f, 0.200f}, {0.02f, 0.45f, 0.72f});
        s.colorVariation = 0.25f; s.secondaryMix = 0.45f; s.jointTint = 0.50f; s.accentAmount = 0.15f;
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.jointWidth = 0.055f; s.jointDepth = 0.55f;
        s.detailScale = 6.0f; s.grainScale = 126.0f; s.fiberScale = 12.0f; s.warp = 0.02f;
        s.erosion = 0.08f; s.bumpAmplitude = 1.0f; s.porosity = 0.05f; s.crackAmount = 0.03f;
        s.mossAmount = 0.0f; s.bevel = 0.32f; s.edgeWear = 0.35f; s.relief = 0.80f;
        s.roughness = 0.64f; s.shininess = 0.30f; s.metallic = 0.55f; s.glaze = 0.15f;
        s.wetness = 0.0f; s.aoStrength = 0.70f; s.microDetail = 0.45f;
        s.roughnessVariation = 0.20f; s.macroScale = 1.2f; s.cellJitter = 0.15f; s.hueJitter = 0.08f;
        pct(64, 20, 12, 4); s.organicBlend = 0.15f; s.sdfRelief = 0.80f;
    } else if (std::strcmp(name, "Metal_Plate_011") == 0) {
        setColors(s, {0.116f, 0.116f, 0.119f}, {0.270f, 0.270f, 0.274f},
                  {0.055f, 0.055f, 0.058f}, {0.30f, 0.30f, 0.30f});
        s.colorVariation = 0.25f; s.secondaryMix = 0.45f; s.jointTint = 0.50f; s.accentAmount = 0.12f;
        s.patternScale = 2.0f; s.patternAspect = 1.0f; s.jointWidth = 0.045f; s.jointDepth = 0.55f;
        s.detailScale = 7.0f; s.grainScale = 183.0f; s.fiberScale = 12.0f; s.warp = 0.02f;
        s.erosion = 0.10f; s.bumpAmplitude = 0.90f; s.porosity = 0.08f; s.crackAmount = 0.03f;
        s.mossAmount = 0.0f; s.bevel = 0.30f; s.edgeWear = 0.35f; s.relief = 0.80f;
        s.roughness = 0.57f; s.shininess = 0.30f; s.metallic = 0.55f; s.glaze = 0.10f;
        s.wetness = 0.0f; s.aoStrength = 0.65f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.25f; s.macroScale = 1.3f; s.cellJitter = 0.15f; s.hueJitter = 0.12f;
        pct(54, 24, 14, 8); s.organicBlend = 0.15f; s.sdfRelief = 0.75f;
    } else if (std::strcmp(name, "Metal_Panels_009") == 0) {
        // Acrylic roof-plate profile overrides the historical dark metal pack:
        // pale translucent polymer panels, crisp recessed seams, glossy low
        // roughness and strong geometric panel relief for normal/bump detail.
        setColors(s, {0.58f, 0.72f, 0.79f}, {0.78f, 0.87f, 0.92f},
                  {0.20f, 0.31f, 0.38f}, {0.66f, 0.80f, 0.86f});
        s.colorVariation = 0.30f; s.secondaryMix = 0.42f; s.jointTint = 0.70f; s.accentAmount = 0.05f;
        s.patternScale = 6.0f; s.patternAspect = 1.7f; s.jointWidth = 0.055f; s.jointDepth = 0.85f;
        s.detailScale = 8.0f; s.grainScale = 60.0f; s.fiberScale = 12.0f; s.warp = 0.06f;
        s.erosion = 0.05f; s.bumpAmplitude = 1.25f; s.porosity = 0.02f; s.crackAmount = 0.0f;
        s.mossAmount = 0.0f; s.bevel = 0.36f; s.edgeWear = 0.08f; s.relief = 0.85f;
        s.roughness = 0.18f; s.shininess = 0.85f; s.metallic = 0.0f; s.glaze = 0.85f;
        s.wetness = 0.0f; s.aoStrength = 0.55f; s.microDetail = 0.35f;
        s.roughnessVariation = 0.18f; s.macroScale = 1.2f; s.cellJitter = 0.25f; s.hueJitter = 0.04f;
        pct(78, 10, 10, 2); s.organicBlend = 0.08f; s.sdfRelief = 0.65f;
    } else if (std::strcmp(name, "Greeble_Techno_002") == 0) {
        setColors(s, {0.619f, 0.175f, 0.032f}, {0.872f, 0.258f, 0.006f},
                  {0.075f, 0.040f, 0.026f}, {0.843f, 0.749f, 0.680f});
        s.colorVariation = 0.55f; s.secondaryMix = 0.45f; s.jointTint = 0.75f; s.accentAmount = 0.30f;
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.jointWidth = 0.045f; s.jointDepth = 0.60f;
        s.detailScale = 9.0f; s.grainScale = 28.0f; s.fiberScale = 12.0f; s.warp = 0.05f;
        s.erosion = 0.15f; s.bumpAmplitude = 1.0f; s.porosity = 0.10f; s.crackAmount = 0.02f;
        s.mossAmount = 0.0f; s.bevel = 0.22f; s.edgeWear = 0.45f; s.relief = 1.0f;
        s.roughness = 0.78f; s.shininess = 0.18f; s.metallic = 0.20f; s.glaze = 0.20f;
        s.wetness = 0.0f; s.aoStrength = 0.85f; s.microDetail = 0.60f;
        s.roughnessVariation = 0.35f; s.macroScale = 2.0f; s.cellJitter = 0.85f; s.hueJitter = 0.45f;
        pct(38, 24, 28, 10); s.organicBlend = 0.25f; s.sdfRelief = 1.0f;
    } else if (std::strcmp(name, "Sci-fi_Armor_001") == 0) {
        setColors(s, {0.014f, 0.014f, 0.014f}, {0.034f, 0.034f, 0.036f},
                  {0.006f, 0.006f, 0.007f}, {0.06f, 0.075f, 0.085f});
        s.colorVariation = 0.20f; s.secondaryMix = 0.35f; s.jointTint = 0.55f; s.accentAmount = 0.05f;
        s.patternScale = 5.0f; s.patternAspect = 1.6f; s.jointWidth = 0.050f; s.jointDepth = 0.75f;
        s.detailScale = 6.0f; s.grainScale = 40.0f; s.fiberScale = 12.0f; s.warp = 0.0f;
        s.erosion = 0.15f; s.bumpAmplitude = 1.0f; s.porosity = 0.05f; s.crackAmount = 0.02f;
        s.mossAmount = 0.0f; s.bevel = 0.30f; s.edgeWear = 0.20f; s.relief = 0.85f;
        s.roughness = 0.62f; s.shininess = 0.25f; s.metallic = 0.70f; s.glaze = 0.15f;
        s.wetness = 0.0f; s.aoStrength = 0.80f; s.microDetail = 0.40f;
        s.roughnessVariation = 0.45f; s.macroScale = 1.3f; s.cellJitter = 0.35f; s.hueJitter = 0.06f;
        pct(64, 14, 18, 4); s.organicBlend = 0.15f; s.sdfRelief = 0.85f;
    } else if (std::strcmp(name, "Sci-fi_Floor_001") == 0) {
        setColors(s, {0.161f, 0.161f, 0.161f}, {0.202f, 0.202f, 0.200f},
                  {0.065f, 0.065f, 0.065f}, {0.20f, 0.20f, 0.19f});
        s.colorVariation = 0.25f; s.secondaryMix = 0.45f; s.jointTint = 0.55f; s.accentAmount = 0.10f;
        s.patternScale = 6.0f; s.patternAspect = 1.0f; s.jointWidth = 0.055f; s.jointDepth = 0.45f;
        s.detailScale = 7.0f; s.grainScale = 96.0f; s.fiberScale = 12.0f; s.warp = 0.05f;
        s.erosion = 0.12f; s.bumpAmplitude = 0.60f; s.porosity = 0.08f; s.crackAmount = 0.03f;
        s.mossAmount = 0.0f; s.bevel = 0.22f; s.edgeWear = 0.30f; s.relief = 0.50f;
        s.roughness = 0.45f; s.shininess = 0.30f; s.metallic = 0.60f; s.glaze = 0.15f;
        s.wetness = 0.0f; s.aoStrength = 0.60f; s.microDetail = 0.40f;
        s.roughnessVariation = 0.35f; s.macroScale = 1.3f; s.cellJitter = 0.20f; s.hueJitter = 0.10f;
        pct(60, 18, 16, 6); s.organicBlend = 0.15f; s.sdfRelief = 0.50f;
    } else if (std::strcmp(name, "Sci-fi_Floor_002") == 0) {
        setColors(s, {0.163f, 0.162f, 0.161f}, {0.235f, 0.234f, 0.232f},
                  {0.075f, 0.072f, 0.068f}, {0.163f, 0.149f, 0.134f});
        s.colorVariation = 0.25f; s.secondaryMix = 0.45f; s.jointTint = 0.60f; s.accentAmount = 0.12f;
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.jointWidth = 0.060f; s.jointDepth = 0.55f;
        s.detailScale = 9.0f; s.grainScale = 183.0f; s.fiberScale = 12.0f; s.warp = 0.15f;
        s.erosion = 0.35f; s.bumpAmplitude = 0.70f; s.porosity = 0.18f; s.crackAmount = 0.06f;
        s.mossAmount = 0.0f; s.bevel = 0.22f; s.edgeWear = 0.30f; s.relief = 0.55f;
        s.roughness = 0.59f; s.shininess = 0.25f; s.metallic = 0.60f; s.glaze = 0.20f;
        s.wetness = 0.0f; s.aoStrength = 0.80f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.50f; s.macroScale = 1.8f; s.cellJitter = 0.30f; s.hueJitter = 0.12f;
        pct(58, 20, 14, 8); s.organicBlend = 0.30f; s.sdfRelief = 0.50f;
    } else if (std::strcmp(name, "Sci-Fi_Wall_014") == 0) {
        setColors(s, {0.162f, 0.149f, 0.146f}, {0.211f, 0.194f, 0.190f},
                  {0.062f, 0.056f, 0.054f}, {0.16f, 0.12f, 0.08f});
        s.colorVariation = 0.30f; s.secondaryMix = 0.40f; s.jointTint = 0.55f; s.accentAmount = 0.10f;
        s.patternScale = 6.0f; s.patternAspect = 1.333f; s.jointWidth = 0.028f; s.jointDepth = 0.35f;
        s.detailScale = 7.0f; s.grainScale = 36.0f; s.fiberScale = 12.0f; s.warp = 0.10f;
        s.erosion = 0.30f; s.bumpAmplitude = 0.55f; s.porosity = 0.12f; s.crackAmount = 0.05f;
        s.mossAmount = 0.0f; s.bevel = 0.25f; s.edgeWear = 0.25f; s.relief = 0.45f;
        s.roughness = 0.68f; s.shininess = 0.30f; s.metallic = 0.58f; s.glaze = 0.15f;
        s.wetness = 0.0f; s.aoStrength = 0.65f; s.microDetail = 0.50f;
        s.roughnessVariation = 0.35f; s.macroScale = 1.7f; s.cellJitter = 0.60f; s.hueJitter = 0.14f;
        pct(64, 16, 12, 8); s.organicBlend = 0.25f; s.sdfRelief = 0.45f;
    } else if (std::strcmp(name, "Plastic_Mesh_001") == 0) {
        setColors(s, {0.010f, 0.010f, 0.010f}, {0.016f, 0.016f, 0.017f},
                  {0.004f, 0.004f, 0.004f}, {0.022f, 0.022f, 0.024f});
        s.colorVariation = 0.20f; s.secondaryMix = 0.35f; s.jointTint = 0.70f; s.accentAmount = 0.05f;
        s.patternScale = 8.0f; s.patternAspect = 1.0f; s.jointWidth = 0.085f; s.jointDepth = 0.85f;
        s.detailScale = 6.0f; s.grainScale = 48.0f; s.fiberScale = 12.0f; s.warp = 0.0f;
        s.erosion = 0.10f; s.bumpAmplitude = 1.0f; s.porosity = 0.30f; s.crackAmount = 0.02f;
        s.mossAmount = 0.0f; s.bevel = 0.35f; s.edgeWear = 0.30f; s.relief = 1.0f;
        s.roughness = 0.50f; s.shininess = 0.20f; s.metallic = 0.02f; s.glaze = 0.10f;
        s.wetness = 0.0f; s.aoStrength = 0.85f; s.microDetail = 0.35f;
        s.roughnessVariation = 0.10f; s.macroScale = 1.2f; s.cellJitter = 0.20f; s.hueJitter = 0.05f;
        pct(44, 14, 34, 8); s.organicBlend = 0.15f; s.sdfRelief = 1.0f;
    }
    // ── Coating / floor / organic / crystal (measured palettes) ──────────
    else if (std::strcmp(name, "Linoleum_Floor_001") == 0) {
        setColors(s, {0.003f, 0.002f, 0.001f}, {0.470f, 0.460f, 0.451f},
                  {0.020f, 0.020f, 0.018f}, {0.300f, 0.290f, 0.270f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 10.0f; s.patternAspect = 1.0f; s.jointWidth = 0.012f;
        s.jointDepth = 0.08f; s.bevel = 0.05f; s.edgeWear = 0.08f;
        s.detailScale = 4.0f; s.grainScale = 28.0f; s.warp = 0.02f; s.erosion = 0.04f;
        s.bumpAmplitude = 0.35f; s.porosity = 0.03f; s.crackAmount = 0.02f;
        s.mossAmount = 0.0f; s.relief = 0.06f; s.sdfRelief = 0.5f;
        s.roughness = 0.40f; s.shininess = 0.45f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.30f; s.aoStrength = 0.30f; s.microDetail = 0.35f;
        s.roughnessVariation = 0.18f; s.colorVariation = 0.04f; s.secondaryMix = 0.50f;
        s.jointTint = 0.15f; s.accentAmount = 0.08f; s.hueJitter = 0.04f; s.cellJitter = 0.0f;
        pct(50, 48, 1, 1); s.organicBlend = 0.05f;
    } else if (std::strcmp(name, "Asphalt_001") == 0) {
        setColors(s, {0.035f, 0.034f, 0.028f}, {0.103f, 0.101f, 0.086f},
                  {0.018f, 0.017f, 0.014f}, {0.260f, 0.250f, 0.220f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 5.0f; s.patternAspect = 1.0f; s.jointWidth = 0.03f;
        s.jointDepth = 0.30f; s.bevel = 0.12f; s.edgeWear = 0.15f;
        s.detailScale = 7.0f; s.grainScale = 46.0f; s.warp = 0.10f; s.erosion = 0.30f;
        s.bumpAmplitude = 0.85f; s.porosity = 0.52f; s.crackAmount = 0.12f;
        s.mossAmount = 0.0f; s.relief = 0.38f; s.sdfRelief = 0.8f;
        s.roughness = 0.98f; s.shininess = 0.05f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.70f; s.microDetail = 0.85f;
        s.roughnessVariation = 0.18f; s.colorVariation = 0.35f; s.secondaryMix = 0.55f;
        s.jointTint = 0.45f; s.accentAmount = 0.10f; s.hueJitter = 0.12f; s.cellJitter = 0.60f;
        pct(34, 44, 16, 6); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Wall_Plaster_001") == 0) {
        setColors(s, {0.128f, 0.146f, 0.169f}, {0.127f, 0.124f, 0.118f},
                  {0.090f, 0.092f, 0.095f}, {0.180f, 0.190f, 0.205f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 3.0f; s.patternAspect = 1.0f; s.jointWidth = 0.025f;
        s.jointDepth = 0.30f; s.bevel = 0.12f; s.edgeWear = 0.25f;
        s.detailScale = 6.0f; s.grainScale = 28.0f; s.warp = 0.55f; s.erosion = 0.40f;
        s.bumpAmplitude = 0.75f; s.porosity = 0.18f; s.crackAmount = 0.18f;
        s.mossAmount = 0.0f; s.relief = 0.45f;
        s.roughness = 0.71f; s.shininess = 0.20f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.75f; s.microDetail = 0.65f;
        s.roughnessVariation = 0.20f; s.colorVariation = 0.35f; s.secondaryMix = 0.55f;
        s.jointTint = 0.55f; s.accentAmount = 0.35f; s.hueJitter = 0.12f; s.cellJitter = 0.65f;
        pct(64, 20, 8, 8); s.organicBlend = 0.60f;
    } else if (std::strcmp(name, "Plaster_Rough_001") == 0) {
        setColors(s, {0.977f, 0.966f, 0.871f}, {1.041f, 1.030f, 0.934f},
                  {0.680f, 0.640f, 0.520f}, {0.960f, 0.940f, 0.860f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.jointWidth = 0.03f;
        s.jointDepth = 0.30f; s.bevel = 0.15f; s.edgeWear = 0.15f;
        s.detailScale = 10.0f; s.grainScale = 36.0f; s.warp = 0.30f; s.erosion = 0.45f;
        s.bumpAmplitude = 1.05f; s.porosity = 0.40f; s.crackAmount = 0.04f;
        s.mossAmount = 0.0f; s.relief = 0.88f;
        s.roughness = 0.94f; s.shininess = 0.05f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.80f; s.microDetail = 0.85f;
        s.roughnessVariation = 0.18f; s.colorVariation = 0.12f; s.secondaryMix = 0.45f;
        s.jointTint = 0.25f; s.accentAmount = 0.10f; s.hueJitter = 0.05f; s.cellJitter = 0.65f;
        pct(66, 26, 3, 5); s.organicBlend = 0.50f;
    } else if (std::strcmp(name, "Plaster_002") == 0) {
        setColors(s, {0.341f, 0.271f, 0.210f}, {0.412f, 0.333f, 0.265f},
                  {0.225f, 0.165f, 0.120f}, {0.470f, 0.385f, 0.310f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 3.0f; s.patternAspect = 1.0f; s.jointWidth = 0.025f;
        s.jointDepth = 0.25f; s.bevel = 0.10f; s.edgeWear = 0.12f;
        s.detailScale = 12.0f; s.grainScale = 40.0f; s.warp = 0.25f; s.erosion = 0.38f;
        s.bumpAmplitude = 0.75f; s.porosity = 0.38f; s.crackAmount = 0.04f;
        s.mossAmount = 0.0f; s.relief = 0.60f;
        s.roughness = 0.91f; s.shininess = 0.08f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.65f; s.microDetail = 0.80f;
        s.roughnessVariation = 0.18f; s.colorVariation = 0.15f; s.secondaryMix = 0.45f;
        s.jointTint = 0.45f; s.accentAmount = 0.08f; s.hueJitter = 0.04f; s.cellJitter = 0.60f;
        pct(66, 24, 6, 4); s.organicBlend = 0.45f;
    } else if (std::strcmp(name, "Plaster_001") == 0) {
        setColors(s, {0.688f, 0.688f, 0.688f}, {0.763f, 0.763f, 0.763f},
                  {0.380f, 0.380f, 0.380f}, {0.750f, 0.750f, 0.745f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 6.0f; s.patternAspect = 1.0f; s.jointWidth = 0.020f;
        s.jointDepth = 0.40f; s.bevel = 0.10f; s.edgeWear = 0.22f;
        s.detailScale = 6.0f; s.grainScale = 30.0f; s.warp = 0.30f; s.erosion = 0.25f;
        s.bumpAmplitude = 0.65f; s.porosity = 0.20f; s.crackAmount = 0.12f;
        s.mossAmount = 0.0f; s.relief = 0.55f;
        s.roughness = 0.80f; s.shininess = 0.12f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.0f; s.aoStrength = 0.60f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.15f; s.colorVariation = 0.22f; s.secondaryMix = 0.45f;
        s.jointTint = 0.40f; s.accentAmount = 0.10f; s.hueJitter = 0.04f; s.cellJitter = 0.60f;
        pct(64, 26, 6, 4); s.organicBlend = 0.45f;
    } else if (std::strcmp(name, "Lava_005") == 0) {
        setColors(s, {0.011f, 0.004f, 0.000f}, {0.078f, 0.009f, 0.001f},
                  {0.040f, 0.005f, 0.0005f}, {1.000f, 0.340f, 0.020f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 5.0f; s.patternAspect = 1.0f; s.jointWidth = 0.10f;
        s.jointDepth = 0.85f; s.bevel = 0.40f; s.edgeWear = 0.15f;
        s.detailScale = 6.0f; s.grainScale = 26.0f; s.warp = 0.80f; s.erosion = 0.35f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.20f; s.crackAmount = 0.65f;
        s.mossAmount = 0.0f; s.relief = 1.05f;
        s.roughness = 0.96f; s.shininess = 0.18f; s.metallic = 0.0f; s.wetness = 0.05f;
        s.glaze = 0.06f; s.aoStrength = 0.70f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.25f; s.colorVariation = 0.45f; s.secondaryMix = 0.45f;
        s.jointTint = 0.30f; s.accentAmount = 0.60f; s.hueJitter = 0.35f; s.cellJitter = 0.65f;
        pct(45, 24, 9, 22); s.organicBlend = 0.35f;
    } else if (std::strcmp(name, "Sapphire_001") == 0) {
        setColors(s, {0.000f, 0.073f, 0.458f}, {0.000f, 0.195f, 0.829f},
                  {0.000f, 0.022f, 0.130f}, {0.050f, 0.520f, 0.980f});
        s.technique = ProceduralCompositionTechnique::Intersection;
        s.patternScale = 6.0f; s.patternAspect = 1.0f; s.jointWidth = 0.05f;
        s.jointDepth = 0.65f; s.bevel = 0.45f; s.edgeWear = 0.35f;
        s.detailScale = 6.0f; s.grainScale = 22.0f; s.warp = 0.40f; s.erosion = 0.08f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.05f; s.crackAmount = 0.18f;
        s.mossAmount = 0.0f; s.relief = 1.0f;
        s.roughness = 0.18f; s.shininess = 0.75f; s.metallic = 0.12f; s.wetness = 0.0f;
        s.glaze = 0.70f; s.aoStrength = 0.70f; s.microDetail = 0.50f;
        s.roughnessVariation = 0.22f; s.colorVariation = 0.35f; s.secondaryMix = 0.50f;
        s.jointTint = 0.55f; s.accentAmount = 0.35f; s.hueJitter = 0.18f; s.cellJitter = 0.70f;
        pct(44, 38, 10, 8); s.organicBlend = 0.25f;
    } else if (std::strcmp(name, "Crystal_Metal_001") == 0) {
        setColors(s, {0.113f, 0.101f, 0.101f}, {0.661f, 0.148f, 0.148f},
                  {0.030f, 0.024f, 0.024f}, {0.420f, 0.365f, 0.365f});
        s.technique = ProceduralCompositionTechnique::Intersection;
        s.patternScale = 3.5f; s.patternAspect = 1.0f; s.jointWidth = 0.04f;
        s.jointDepth = 0.55f; s.bevel = 0.35f; s.edgeWear = 0.30f;
        s.detailScale = 9.0f; s.grainScale = 24.0f; s.warp = 0.35f; s.erosion = 0.15f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.12f; s.crackAmount = 0.22f;
        s.mossAmount = 0.0f; s.relief = 1.0f;
        s.roughness = 0.98f; s.shininess = 0.15f; s.metallic = 0.18f; s.wetness = 0.0f;
        s.glaze = 0.05f; s.aoStrength = 0.70f; s.microDetail = 0.60f;
        s.roughnessVariation = 0.30f; s.colorVariation = 0.40f; s.secondaryMix = 0.50f;
        s.jointTint = 0.45f; s.accentAmount = 0.25f; s.hueJitter = 0.25f; s.cellJitter = 0.75f;
        pct(46, 40, 8, 6); s.organicBlend = 0.35f;
    } else if (std::strcmp(name, "Alien_Flesh_002") == 0) {
        setColors(s, {0.006f, 0.036f, 0.006f}, {0.047f, 0.280f, 0.047f},
                  {0.001f, 0.008f, 0.001f}, {0.140f, 0.600f, 0.130f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 16.0f; s.patternAspect = 1.0f; s.jointWidth = 0.08f;
        s.jointDepth = 0.60f; s.bevel = 0.40f; s.edgeWear = 0.25f;
        s.detailScale = 12.0f; s.grainScale = 30.0f; s.warp = 0.85f; s.erosion = 0.20f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.18f; s.crackAmount = 0.25f;
        s.mossAmount = 0.0f; s.relief = 1.0f;
        s.roughness = 0.45f; s.shininess = 0.55f; s.metallic = 0.0f; s.wetness = 0.55f;
        s.glaze = 0.32f; s.aoStrength = 0.85f; s.microDetail = 0.70f;
        s.roughnessVariation = 0.55f; s.colorVariation = 0.35f; s.secondaryMix = 0.50f;
        s.jointTint = 0.45f; s.accentAmount = 0.30f; s.hueJitter = 0.30f; s.cellJitter = 0.75f;
        pct(32, 48, 8, 12); s.organicBlend = 0.55f;
    } else if (std::strcmp(name, "Metal_Alien_001") == 0) {
        setColors(s, {0.030f, 0.026f, 0.021f}, {0.556f, 0.533f, 0.500f},
                  {0.010f, 0.008f, 0.006f}, {0.860f, 0.835f, 0.790f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 11.0f; s.patternAspect = 1.0f; s.jointWidth = 0.07f;
        s.jointDepth = 0.70f; s.bevel = 0.55f; s.edgeWear = 0.35f;
        s.detailScale = 9.0f; s.grainScale = 26.0f; s.warp = 0.55f; s.erosion = 0.25f;
        s.bumpAmplitude = 1.15f; s.porosity = 0.20f; s.crackAmount = 0.18f;
        s.mossAmount = 0.0f; s.relief = 1.05f;
        s.roughness = 0.52f; s.shininess = 0.65f; s.metallic = 0.72f; s.wetness = 0.0f;
        s.glaze = 0.32f; s.aoStrength = 0.85f; s.microDetail = 0.75f;
        s.roughnessVariation = 0.45f; s.colorVariation = 0.35f; s.secondaryMix = 0.50f;
        s.jointTint = 0.40f; s.accentAmount = 0.55f; s.hueJitter = 0.08f; s.cellJitter = 0.78f;
        pct(30, 42, 12, 16); s.organicBlend = 0.45f;
    } else if (std::strcmp(name, "Abstract_Organic_004") == 0) {
        setColors(s, {0.045f, 0.157f, 0.002f}, {0.130f, 0.296f, 0.011f},
                  {0.018f, 0.065f, 0.0005f}, {0.360f, 0.520f, 0.060f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 7.0f; s.patternAspect = 1.05f; s.jointWidth = 0.05f;
        s.jointDepth = 0.55f; s.bevel = 0.35f; s.edgeWear = 0.25f;
        s.detailScale = 8.0f; s.grainScale = 28.0f; s.warp = 0.60f; s.erosion = 0.28f;
        s.bumpAmplitude = 1.0f; s.porosity = 0.12f; s.crackAmount = 0.18f;
        s.mossAmount = 0.0f; s.relief = 0.95f;
        s.roughness = 0.84f; s.shininess = 0.22f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.05f; s.aoStrength = 0.85f; s.microDetail = 0.60f;
        s.roughnessVariation = 0.25f; s.colorVariation = 0.42f; s.secondaryMix = 0.50f;
        s.jointTint = 0.50f; s.accentAmount = 0.35f; s.hueJitter = 0.40f; s.cellJitter = 0.65f;
        pct(46, 28, 16, 10); s.organicBlend = 0.40f;
    } else if (std::strcmp(name, "Abstract_Organic_005") == 0) {
        setColors(s, {0.167f, 0.374f, 0.586f}, {0.394f, 0.732f, 0.946f},
                  {0.095f, 0.250f, 0.470f}, {0.440f, 0.770f, 0.970f});
        s.technique = ProceduralCompositionTechnique::SurfaceShift;
        s.patternScale = 16.0f; s.patternAspect = 1.0f; s.jointWidth = 0.09f;
        s.jointDepth = 0.25f; s.bevel = 0.30f; s.edgeWear = 0.15f;
        s.detailScale = 10.0f; s.grainScale = 26.0f; s.warp = 0.90f; s.erosion = 0.30f;
        s.bumpAmplitude = 0.55f; s.porosity = 0.08f; s.crackAmount = 0.12f;
        s.mossAmount = 0.0f; s.relief = 0.35f;
        s.roughness = 0.50f; s.shininess = 0.15f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.06f; s.aoStrength = 0.55f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.05f; s.colorVariation = 0.30f; s.secondaryMix = 0.48f;
        s.jointTint = 0.45f; s.accentAmount = 0.15f; s.hueJitter = 0.12f; s.cellJitter = 0.70f;
        pct(43, 38, 15, 4); s.organicBlend = 0.45f;
    } else if (std::strcmp(name, "Abstract_005") == 0) {
        setColors(s, {0.163f, 0.163f, 0.163f}, {0.743f, 0.743f, 0.743f},
                  {0.025f, 0.025f, 0.025f}, {0.500f, 0.500f, 0.500f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 10.0f; s.patternAspect = 1.0f; s.jointWidth = 0.08f;
        s.jointDepth = 0.60f; s.bevel = 0.35f; s.edgeWear = 0.30f;
        s.detailScale = 8.0f; s.grainScale = 28.0f; s.warp = 0.85f; s.erosion = 0.25f;
        s.bumpAmplitude = 1.10f; s.porosity = 0.12f; s.crackAmount = 0.20f;
        s.mossAmount = 0.0f; s.relief = 1.0f;
        s.roughness = 0.64f; s.shininess = 0.50f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.25f; s.aoStrength = 0.70f; s.microDetail = 0.70f;
        s.roughnessVariation = 0.55f; s.colorVariation = 0.30f; s.secondaryMix = 0.55f;
        s.jointTint = 0.55f; s.accentAmount = 0.35f; s.hueJitter = 0.05f; s.cellJitter = 0.75f;
        pct(42, 26, 20, 12); s.organicBlend = 0.40f;
    } else if (std::strcmp(name, "Abstract_004") == 0) {
        setColors(s, {0.016f, 0.110f, 0.348f}, {0.026f, 0.183f, 0.486f},
                  {0.008f, 0.045f, 0.200f}, {0.065f, 0.300f, 0.650f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.jointWidth = 0.035f;
        s.jointDepth = 0.45f; s.bevel = 0.35f; s.edgeWear = 0.30f;
        s.detailScale = 8.0f; s.grainScale = 26.0f; s.warp = 0.20f; s.erosion = 0.15f;
        s.strataScale = 24.0f; s.bumpAmplitude = 0.85f; s.porosity = 0.05f;
        s.crackAmount = 0.12f; s.mossAmount = 0.0f; s.relief = 0.70f;
        s.roughness = 0.58f; s.shininess = 0.40f; s.metallic = 0.0f; s.wetness = 0.0f;
        s.glaze = 0.30f; s.aoStrength = 0.60f; s.microDetail = 0.50f;
        s.roughnessVariation = 0.50f; s.colorVariation = 0.25f; s.secondaryMix = 0.50f;
        s.jointTint = 0.45f; s.accentAmount = 0.35f; s.hueJitter = 0.10f; s.cellJitter = 0.65f;
        pct(46, 28, 18, 8); s.organicBlend = 0.35f;
    } else if (std::strcmp(name, "Abstract_006") == 0) {
        setColors(s, {0.221f, 0.221f, 0.221f}, {0.338f, 0.338f, 0.338f},
                  {0.078f, 0.078f, 0.078f}, {0.450f, 0.450f, 0.450f});
        s.technique = ProceduralCompositionTechnique::Union;
        s.patternScale = 4.0f; s.patternAspect = 1.0f; s.jointWidth = 0.08f;
        s.jointDepth = 0.45f; s.bevel = 0.30f; s.edgeWear = 0.25f;
        s.detailScale = 8.0f; s.grainScale = 24.0f; s.warp = 0.15f; s.erosion = 0.20f;
        s.strataScale = 24.0f; s.bumpAmplitude = 0.85f; s.porosity = 0.08f;
        s.crackAmount = 0.15f; s.mossAmount = 0.0f; s.relief = 0.60f;
        s.roughness = 0.54f; s.shininess = 0.45f; s.metallic = 0.10f; s.wetness = 0.0f;
        s.glaze = 0.22f; s.aoStrength = 0.65f; s.microDetail = 0.55f;
        s.roughnessVariation = 0.55f; s.colorVariation = 0.30f; s.secondaryMix = 0.50f;
        s.jointTint = 0.45f; s.accentAmount = 0.35f; s.hueJitter = 0.05f; s.cellJitter = 0.45f;
        pct(40, 28, 22, 10); s.organicBlend = 0.25f;
    }
    // ── Masonry / tile packs without dedicated authored branches ─────────
    else if (std::strcmp(name, "Roof_Tiles_Terracota_002") == 0) {
        setColors(s, {0.260f, 0.035f, 0.011f}, {0.330f, 0.050f, 0.015f},
                  {0.100f, 0.030f, 0.015f}, {0.22f, 0.24f, 0.12f});
        s.colorVariation = 0.35f; s.secondaryMix = 0.35f; s.jointTint = 0.55f;
        s.accentAmount = 0.08f;
        s.patternScale = 7.5f; s.patternAspect = 0.8f; s.jointWidth = 0.045f;
        s.jointDepth = 0.50f; s.detailScale = 5.0f; s.grainScale = 24.0f;
        s.erosion = 0.30f; s.roughness = 0.68f; s.shininess = 0.35f;
        s.glaze = 0.35f; s.relief = 0.95f; s.hueJitter = 0.22f;
        s.mossAmount = 0.02f; pct(62, 20, 12, 6); s.organicBlend = 0.55f;
    }
}

void applyFamilyDefaults(ProceduralTextureSettings& s, F family, uint32_t subtype,
                         uint32_t baseIndex, const char* name) {
    switch (family) {
        case F::Ground:
            setColors(s, {0.16f, 0.12f, 0.08f}, {0.30f, 0.23f, 0.15f},
                      {0.06f, 0.05f, 0.04f}, {0.14f, 0.25f, 0.09f});
            s.patternScale = 4.0f; s.detailScale = 5.0f; s.grainScale = 22.0f;
            s.roughness = 0.90f; s.relief = 0.65f; s.porosity = 0.30f;
            s.crackAmount = 0.15f; s.mossAmount = 0.08f; s.bumpAmplitude = 0.8f;
            if (subtype == 1) { // Dirt
                setColors(s, {0.19f, 0.14f, 0.09f}, {0.35f, 0.27f, 0.18f},
                          {0.08f, 0.06f, 0.04f}, {0.22f, 0.30f, 0.12f});
                s.porosity = 0.40f; s.crackAmount = 0.20f;
            } else if (subtype == 2) { // Forest Floor
                setColors(s, {0.10f, 0.09f, 0.05f}, {0.24f, 0.18f, 0.09f},
                          {0.04f, 0.035f, 0.025f}, {0.22f, 0.34f, 0.10f});
                s.mossAmount = 0.20f; s.roughness = 0.94f;
            } else if (subtype == 3) { // Leaf Litter
                setColors(s, {0.22f, 0.12f, 0.05f}, {0.36f, 0.25f, 0.09f},
                          {0.06f, 0.045f, 0.03f}, {0.36f, 0.17f, 0.06f});
                s.hueJitter = 0.65f; s.relief = 0.8f; s.roughness = 0.88f;
            } else if (subtype == 4) { // Wet Ground
                setColors(s, {0.09f, 0.08f, 0.06f}, {0.19f, 0.16f, 0.11f},
                          {0.035f, 0.03f, 0.025f}, {0.12f, 0.20f, 0.09f});
                s.wetness = 0.75f; s.roughness = 0.55f; s.relief = 0.45f;
            } else if (subtype == 5) { // Snow
                setColors(s, {0.72f, 0.78f, 0.86f}, {0.88f, 0.91f, 0.95f},
                          {0.55f, 0.62f, 0.72f}, {0.65f, 0.75f, 0.85f});
                s.roughness = 0.55f; s.relief = 0.4f; s.glaze = 0.35f;
                s.mossAmount = 0.0f; s.porosity = 0.05f;
            } else if (subtype == 6) { // Mossy Ground
                setColors(s, {0.12f, 0.16f, 0.06f}, {0.25f, 0.30f, 0.10f},
                          {0.05f, 0.06f, 0.03f}, {0.30f, 0.42f, 0.13f});
                s.mossAmount = 0.65f; s.roughness = 0.95f;
            } else if (subtype == 7) { // Peat
                setColors(s, {0.07f, 0.055f, 0.035f}, {0.15f, 0.11f, 0.07f},
                          {0.03f, 0.025f, 0.02f}, {0.12f, 0.18f, 0.07f});
                s.fiberScale = 10.0f; s.roughness = 0.95f;
            } else if (subtype == 8) { // Compacted soil
                setColors(s, {0.20f, 0.16f, 0.115f}, {0.36f, 0.29f, 0.20f},
                          {0.075f, 0.06f, 0.045f}, {0.20f, 0.29f, 0.12f});
                s.relief = 0.45f; s.crackAmount = 0.10f; s.porosity = 0.22f;
                s.roughness = 0.92f; s.patternScale = 3.2f;
            } else if (subtype == 9) { // Loose soil
                setColors(s, {0.19f, 0.14f, 0.09f}, {0.34f, 0.25f, 0.16f},
                          {0.07f, 0.055f, 0.04f}, {0.20f, 0.30f, 0.11f});
                s.relief = 0.80f; s.porosity = 0.50f; s.crackAmount = 0.18f;
                s.roughness = 0.95f; s.patternScale = 5.0f;
            } else if (subtype == 10) { // Sandy soil
                setColors(s, {0.42f, 0.32f, 0.19f}, {0.60f, 0.48f, 0.29f},
                          {0.16f, 0.12f, 0.07f}, {0.30f, 0.34f, 0.16f});
                s.relief = 0.55f; s.grainScale = 36.0f; s.roughness = 0.90f;
            } else if (subtype == 11) { // Stony soil
                setColors(s, {0.21f, 0.18f, 0.14f}, {0.38f, 0.34f, 0.28f},
                          {0.07f, 0.06f, 0.05f}, {0.22f, 0.29f, 0.13f});
                s.relief = 0.85f; s.porosity = 0.28f; s.crackAmount = 0.20f;
                s.roughness = 0.90f;
            } else if (subtype == 12) { // Organic debris
                setColors(s, {0.20f, 0.13f, 0.065f}, {0.36f, 0.25f, 0.13f},
                          {0.055f, 0.04f, 0.025f}, {0.28f, 0.24f, 0.11f});
                s.relief = 0.85f; s.mossAmount = 0.10f; s.roughness = 0.93f;
                s.hueJitter = 0.55f; s.cellJitter = 0.85f;
            } else if (subtype == 13) { // Roots
                setColors(s, {0.16f, 0.11f, 0.065f}, {0.31f, 0.22f, 0.13f},
                          {0.045f, 0.032f, 0.02f}, {0.18f, 0.28f, 0.10f});
                s.relief = 0.90f; s.fiberScale = 14.0f; s.roughness = 0.92f;
            } else if (subtype == 14) { // Ice
                setColors(s, {0.42f, 0.55f, 0.64f}, {0.64f, 0.77f, 0.84f},
                          {0.18f, 0.27f, 0.34f}, {0.70f, 0.84f, 0.90f});
                s.relief = 0.35f; s.roughness = 0.16f; s.shininess = 0.75f;
                s.glaze = 0.65f; s.wetness = 0.20f; s.porosity = 0.02f;
                s.crackAmount = 0.30f; s.mossAmount = 0.0f;
            } else if (subtype == 15) { // Frozen ice
                setColors(s, {0.52f, 0.60f, 0.66f}, {0.72f, 0.79f, 0.83f},
                          {0.28f, 0.34f, 0.38f}, {0.78f, 0.85f, 0.88f});
                s.relief = 0.48f; s.roughness = 0.48f; s.shininess = 0.40f;
                s.glaze = 0.30f; s.porosity = 0.22f; s.crackAmount = 0.42f;
                s.mossAmount = 0.0f;
            }
            break;

        case F::Grass:
            setColors(s, {0.10f, 0.26f, 0.055f}, {0.22f, 0.38f, 0.09f},
                      {0.035f, 0.08f, 0.02f}, {0.36f, 0.34f, 0.12f});
            s.patternScale = 6.0f; s.detailScale = 8.0f; s.grainScale = 30.0f;
            s.roughness = 0.92f; s.relief = 0.85f; s.mossAmount = 0.15f;
            s.fiberScale = 14.0f; s.hueJitter = 0.45f;
            if (subtype == 1) { // Dry
                setColors(s, {0.28f, 0.25f, 0.10f}, {0.42f, 0.36f, 0.16f},
                          {0.12f, 0.10f, 0.045f}, {0.50f, 0.42f, 0.20f});
                s.mossAmount = 0.05f;
            } else if (subtype == 2) { // Short turf
                s.patternScale = 9.0f; s.relief = 0.65f;
            } else if (subtype == 3) { // Tall grass
                s.relief = 1.05f; s.fiberScale = 18.0f; s.patternScale = 5.0f;
            } else if (subtype == 4) { // Forest grass
                setColors(s, {0.07f, 0.18f, 0.045f}, {0.17f, 0.29f, 0.075f},
                          {0.025f, 0.06f, 0.02f}, {0.22f, 0.32f, 0.11f});
                s.mossAmount = 0.35f;
            } else if (subtype == 5) { // Wet grass
                setColors(s, {0.075f, 0.20f, 0.045f}, {0.17f, 0.33f, 0.075f},
                          {0.025f, 0.055f, 0.02f}, {0.30f, 0.38f, 0.14f});
                s.wetness = 0.55f; s.roughness = 0.62f; s.glaze = 0.25f;
            } else if (subtype == 6) { // Root-bound turf
                setColors(s, {0.09f, 0.20f, 0.05f}, {0.20f, 0.32f, 0.085f},
                          {0.06f, 0.045f, 0.025f}, {0.26f, 0.24f, 0.12f});
                s.relief = 0.78f; s.patternScale = 8.0f; s.mossAmount = 0.10f;
            }
            break;

        case F::Rock:
            setColors(s, {0.23f, 0.22f, 0.21f}, {0.40f, 0.37f, 0.33f},
                      {0.055f, 0.05f, 0.05f}, {0.18f, 0.28f, 0.10f});
            s.patternScale = 4.0f; s.detailScale = 5.0f; s.grainScale = 20.0f;
            s.roughness = 0.82f; s.relief = 0.9f; s.crackAmount = 0.35f;
            s.strataScale = 5.0f; s.mossAmount = 0.05f; s.porosity = 0.20f;
            if (subtype == 1) { // Granite
                setColors(s, {0.30f, 0.29f, 0.28f}, {0.50f, 0.47f, 0.43f},
                          {0.08f, 0.075f, 0.07f}, {0.22f, 0.30f, 0.14f});
                s.grainScale = 28.0f; s.crackAmount = 0.15f; s.porosity = 0.10f;
            } else if (subtype == 2) { // Basalt
                setColors(s, {0.10f, 0.105f, 0.11f}, {0.22f, 0.23f, 0.24f},
                          {0.025f, 0.025f, 0.03f}, {0.15f, 0.25f, 0.10f});
                s.patternScale = 3.0f; s.crackAmount = 0.45f; s.strataScale = 2.0f;
            } else if (subtype == 3) { // Layered sandstone
                setColors(s, {0.38f, 0.25f, 0.13f}, {0.56f, 0.40f, 0.22f},
                          {0.14f, 0.08f, 0.04f}, {0.38f, 0.28f, 0.14f});
                s.strataScale = 8.0f; s.porosity = 0.35f; s.crackAmount = 0.20f;
            } else if (subtype == 4) { // Slate
                setColors(s, {0.14f, 0.15f, 0.17f}, {0.27f, 0.29f, 0.31f},
                          {0.04f, 0.045f, 0.05f}, {0.18f, 0.27f, 0.12f});
                s.strataScale = 12.0f; s.patternAspect = 2.2f;
            } else if (subtype == 5) { // Pitted limestone
                setColors(s, {0.42f, 0.40f, 0.35f}, {0.62f, 0.59f, 0.52f},
                          {0.16f, 0.14f, 0.11f}, {0.24f, 0.32f, 0.14f});
                s.porosity = 0.65f; s.crackAmount = 0.25f;
            } else if (subtype == 6) { // Canyon strata
                setColors(s, {0.36f, 0.17f, 0.08f}, {0.62f, 0.33f, 0.15f},
                          {0.10f, 0.045f, 0.025f}, {0.42f, 0.26f, 0.13f});
                s.strataScale = 10.0f; s.erosion = 0.55f; s.relief = 1.0f;
            } else if (subtype == 7) { // Mossy rock
                setColors(s, {0.20f, 0.20f, 0.18f}, {0.34f, 0.33f, 0.28f},
                          {0.05f, 0.05f, 0.04f}, {0.16f, 0.30f, 0.075f});
                s.mossAmount = 0.65f; s.roughness = 0.88f;
            } else if (subtype == 8) { // Wet rock
                setColors(s, {0.12f, 0.13f, 0.13f}, {0.24f, 0.25f, 0.23f},
                          {0.035f, 0.04f, 0.04f}, {0.12f, 0.22f, 0.10f});
                s.wetness = 0.80f; s.roughness = 0.42f; s.glaze = 0.25f;
            } else if (subtype == 9) { // Chipped boulder
                s.erosion = 0.65f; s.crackAmount = 0.45f; s.relief = 1.0f;
                s.patternScale = 3.0f;
            } else if (subtype == 10) { // Marble
                setColors(s, {0.64f, 0.63f, 0.60f}, {0.82f, 0.81f, 0.77f},
                          {0.20f, 0.20f, 0.20f}, {0.42f, 0.40f, 0.36f});
                s.roughness = 0.24f; s.shininess = 0.72f; s.glaze = 0.60f;
                s.relief = 0.40f; s.crackAmount = 0.10f; s.porosity = 0.04f;
                s.warp = 0.85f; s.strataScale = 3.0f;
            } else if (subtype == 11) { // Weathered rock
                setColors(s, {0.30f, 0.29f, 0.26f}, {0.48f, 0.45f, 0.39f},
                          {0.10f, 0.09f, 0.075f}, {0.20f, 0.30f, 0.11f});
                s.erosion = 0.80f; s.porosity = 0.40f; s.mossAmount = 0.20f;
                s.roughness = 0.88f;
            } else if (subtype == 12) { // Eroded rock
                setColors(s, {0.34f, 0.31f, 0.25f}, {0.54f, 0.49f, 0.40f},
                          {0.12f, 0.10f, 0.08f}, {0.24f, 0.32f, 0.13f});
                s.erosion = 0.95f; s.porosity = 0.28f; s.roughness = 0.86f;
                s.relief = 0.80f;
            } else if (subtype == 13) { // Cracked rock
                setColors(s, {0.24f, 0.23f, 0.22f}, {0.42f, 0.39f, 0.35f},
                          {0.04f, 0.035f, 0.035f}, {0.16f, 0.26f, 0.10f});
                s.crackAmount = 0.85f; s.jointDepth = 0.75f; s.relief = 0.95f;
            } else if (subtype == 14) { // Embedded pebbles
                setColors(s, {0.30f, 0.27f, 0.23f}, {0.52f, 0.45f, 0.37f},
                          {0.09f, 0.075f, 0.065f}, {0.34f, 0.33f, 0.28f});
                s.crackAmount = 0.30f; s.hueJitter = 0.65f; s.roughness = 0.84f;
            } else if (subtype == 15) { // Mossy limestone
                setColors(s, {0.45f, 0.42f, 0.36f}, {0.64f, 0.60f, 0.52f},
                          {0.14f, 0.13f, 0.10f}, {0.18f, 0.32f, 0.085f});
                s.porosity = 0.55f; s.mossAmount = 0.65f; s.roughness = 0.90f;
            }
            break;

        case F::Sand:
            setColors(s, {0.55f, 0.43f, 0.24f}, {0.74f, 0.61f, 0.36f},
                      {0.25f, 0.18f, 0.10f}, {0.60f, 0.47f, 0.27f});
            s.patternScale = 5.0f; s.detailScale = 5.0f; s.grainScale = 34.0f;
            s.roughness = 0.88f; s.relief = 0.55f; s.porosity = 0.18f;
            s.jointDepth = 0.25f; s.jointWidth = 0.08f; s.crackAmount = 0.05f;
            if (subtype == 1) { // Fine sand
                setColors(s, {0.62f, 0.51f, 0.33f}, {0.80f, 0.70f, 0.48f},
                          {0.32f, 0.25f, 0.15f}, {0.72f, 0.58f, 0.34f});
                s.grainScale = 44.0f; s.relief = 0.4f; s.patternScale = 7.0f;
            } else if (subtype == 2) { // Coarse beach
                setColors(s, {0.48f, 0.40f, 0.27f}, {0.67f, 0.57f, 0.38f},
                          {0.20f, 0.15f, 0.10f}, {0.55f, 0.46f, 0.30f});
                s.grainScale = 20.0f; s.porosity = 0.35f; s.relief = 0.7f;
            } else if (subtype == 3) { // Wet tidal sand
                setColors(s, {0.30f, 0.25f, 0.16f}, {0.48f, 0.40f, 0.25f},
                          {0.10f, 0.08f, 0.05f}, {0.36f, 0.30f, 0.18f});
                s.wetness = 0.85f; s.roughness = 0.42f; s.relief = 0.45f;
            } else if (subtype == 4) { // Pebbled sand
                s.grainScale = 14.0f; s.relief = 0.8f; s.patternScale = 8.0f;
            } else if (subtype == 5) { // Desert sand
                setColors(s, {0.62f, 0.49f, 0.29f}, {0.80f, 0.67f, 0.43f},
                          {0.30f, 0.22f, 0.12f}, {0.68f, 0.54f, 0.32f});
                s.relief = 0.62f; s.patternScale = 5.5f; s.roughness = 0.90f;
                s.grainScale = 40.0f; s.porosity = 0.10f;
            } else if (subtype == 6) { // Stony sand
                setColors(s, {0.42f, 0.37f, 0.29f}, {0.63f, 0.56f, 0.44f},
                          {0.15f, 0.12f, 0.09f}, {0.60f, 0.52f, 0.40f});
                s.relief = 0.85f; s.patternScale = 7.5f; s.grainScale = 18.0f;
                s.hueJitter = 0.45f;
            } else if (subtype == 7) { // Fine sediment
                setColors(s, {0.48f, 0.41f, 0.31f}, {0.66f, 0.58f, 0.44f},
                          {0.20f, 0.16f, 0.11f}, {0.56f, 0.49f, 0.36f});
                s.relief = 0.32f; s.grainScale = 46.0f; s.roughness = 0.88f;
            } else if (subtype == 8) { // Wet rippled sand
                setColors(s, {0.30f, 0.26f, 0.18f}, {0.46f, 0.40f, 0.28f},
                          {0.10f, 0.08f, 0.055f}, {0.36f, 0.31f, 0.21f});
                s.wetness = 0.80f; s.roughness = 0.38f; s.relief = 0.55f;
                s.glaze = 0.22f;
            }
            break;

        case F::Mud:
            setColors(s, {0.12f, 0.095f, 0.065f}, {0.24f, 0.19f, 0.12f},
                      {0.045f, 0.035f, 0.025f}, {0.16f, 0.24f, 0.10f});
            s.patternScale = 4.0f; s.detailScale = 5.0f; s.grainScale = 18.0f;
            s.roughness = 0.72f; s.wetness = 0.45f; s.relief = 0.55f;
            s.crackAmount = 0.25f; s.porosity = 0.20f; s.mossAmount = 0.05f;
            if (subtype == 0) { // Wet smooth mud
                s.wetness = 0.85f; s.roughness = 0.35f; s.relief = 0.5f;
                s.glaze = 0.25f; s.crackAmount = 0.12f;
            } else if (subtype == 1) { // Dry cracked mud
                setColors(s, {0.28f, 0.22f, 0.15f}, {0.42f, 0.35f, 0.25f},
                          {0.07f, 0.055f, 0.04f}, {0.20f, 0.26f, 0.12f});
                s.wetness = 0.0f; s.roughness = 0.92f; s.crackAmount = 0.75f;
                s.patternScale = 7.0f; s.jointDepth = 0.65f;
            } else if (subtype == 2) { // Rocky mud
                s.patternScale = 6.0f; s.relief = 0.85f; s.jointDepth = 0.6f;
            } else if (subtype == 3) { // Clay
                setColors(s, {0.30f, 0.18f, 0.11f}, {0.48f, 0.30f, 0.18f},
                          {0.10f, 0.06f, 0.035f}, {0.35f, 0.26f, 0.14f});
                s.wetness = 0.35f; s.relief = 0.4f;
            } else if (subtype == 4) { // Slurry
                s.wetness = 0.95f; s.roughness = 0.28f; s.relief = 0.35f;
                s.crackAmount = 0.05f; s.warp = 0.7f;
            } else if (subtype == 5) { // Compacted mud
                setColors(s, {0.21f, 0.17f, 0.12f}, {0.38f, 0.31f, 0.22f},
                          {0.075f, 0.06f, 0.045f}, {0.20f, 0.27f, 0.12f});
                s.wetness = 0.25f; s.roughness = 0.78f; s.relief = 0.40f;
                s.crackAmount = 0.10f; s.porosity = 0.16f;
            } else if (subtype == 6) { // Loose mud
                setColors(s, {0.18f, 0.14f, 0.10f}, {0.34f, 0.26f, 0.18f},
                          {0.06f, 0.045f, 0.035f}, {0.18f, 0.26f, 0.10f});
                s.wetness = 0.35f; s.roughness = 0.82f; s.relief = 0.78f;
                s.jointWidth = 0.11f; s.jointDepth = 0.55f;
            } else if (subtype == 7) { // Deep cracked mud
                setColors(s, {0.29f, 0.23f, 0.16f}, {0.45f, 0.37f, 0.26f},
                          {0.045f, 0.032f, 0.022f}, {0.22f, 0.26f, 0.12f});
                s.wetness = 0.0f; s.roughness = 0.94f; s.crackAmount = 0.95f;
                s.jointWidth = 0.075f; s.jointDepth = 0.85f; s.relief = 0.85f;
            } else if (subtype == 8) { // Organic mud
                setColors(s, {0.10f, 0.085f, 0.055f}, {0.21f, 0.17f, 0.10f},
                          {0.035f, 0.028f, 0.02f}, {0.16f, 0.28f, 0.09f});
                s.wetness = 0.70f; s.roughness = 0.48f; s.relief = 0.60f;
                s.mossAmount = 0.40f; s.accentAmount = 0.35f; s.porosity = 0.35f;
            }
            break;

        case F::Gravel:
            setColors(s, {0.32f, 0.30f, 0.27f}, {0.52f, 0.48f, 0.43f},
                      {0.10f, 0.09f, 0.08f}, {0.22f, 0.30f, 0.12f});
            s.patternScale = 9.0f; s.detailScale = 6.0f; s.grainScale = 22.0f;
            s.roughness = 0.84f; s.relief = 0.9f; s.jointDepth = 0.55f;
            s.jointWidth = 0.12f; s.cellJitter = 0.85f; s.hueJitter = 0.55f;
            if (subtype == 1) { // Angular gravel
                setColors(s, {0.28f, 0.27f, 0.26f}, {0.47f, 0.45f, 0.42f},
                          {0.08f, 0.075f, 0.07f}, {0.20f, 0.28f, 0.12f});
                s.bevel = 0.08f; s.erosion = 0.5f; s.cellJitter = 0.65f;
            } else if (subtype == 2) { // Wet pebbles
                setColors(s, {0.16f, 0.16f, 0.15f}, {0.32f, 0.31f, 0.28f},
                          {0.04f, 0.04f, 0.035f}, {0.12f, 0.20f, 0.09f});
                s.wetness = 0.85f; s.roughness = 0.35f; s.glaze = 0.25f;
            } else if (subtype == 3) { // Mixed cobble
                s.patternScale = 7.0f; s.relief = 1.0f; s.hueJitter = 0.75f;
            } else if (subtype == 4) { // Fine gravel
                setColors(s, {0.36f, 0.32f, 0.26f}, {0.56f, 0.50f, 0.42f},
                          {0.14f, 0.12f, 0.10f}, {0.28f, 0.32f, 0.16f});
                s.patternScale = 14.0f; s.relief = 0.6f; s.grainScale = 30.0f;
            } else if (subtype == 5) { // Stony sediment
                setColors(s, {0.30f, 0.28f, 0.24f}, {0.48f, 0.44f, 0.37f},
                          {0.12f, 0.105f, 0.085f}, {0.26f, 0.31f, 0.16f});
                s.patternScale = 8.0f; s.relief = 0.75f; s.hueJitter = 0.50f;
            } else if (subtype == 6) { // Wet gravel
                setColors(s, {0.14f, 0.14f, 0.13f}, {0.29f, 0.28f, 0.25f},
                          {0.035f, 0.035f, 0.03f}, {0.12f, 0.20f, 0.09f});
                s.wetness = 0.88f; s.roughness = 0.32f; s.glaze = 0.28f;
                s.patternScale = 11.0f;
            } else if (subtype == 7) { // Loose stones
                setColors(s, {0.28f, 0.26f, 0.23f}, {0.46f, 0.42f, 0.36f},
                          {0.10f, 0.09f, 0.075f}, {0.22f, 0.30f, 0.13f});
                s.patternScale = 7.0f; s.relief = 1.0f; s.jointDepth = 0.65f;
                s.cellJitter = 0.90f;
            }
            break;

        case F::Masonry:
            setColors(s, {0.42f, 0.14f, 0.075f}, {0.58f, 0.24f, 0.12f},
                      {0.20f, 0.18f, 0.15f}, {0.16f, 0.27f, 0.09f});
            s.patternScale = 6.0f; s.patternAspect = 2.1f;
            s.jointWidth = 0.07f; s.jointDepth = 0.60f;
            s.detailScale = 5.0f; s.grainScale = 24.0f; s.erosion = 0.35f;
            s.roughness = 0.80f; s.relief = 0.95f; s.bevel = 0.22f;
            s.crackAmount = 0.18f; s.mossAmount = 0.08f; s.porosity = 0.22f;
            s.hueJitter = 0.35f; s.cellJitter = 0.55f;
            if (subtype == 1) { // Herringbone
                s.patternAspect = 2.0f; s.patternScale = 5.0f;
            } else if (subtype == 2) { // Basket weave
                s.patternAspect = 1.0f; s.patternScale = 6.0f;
            } else if (subtype == 3) { // Stacked stone block
                setColors(s, {0.30f, 0.29f, 0.27f}, {0.46f, 0.43f, 0.38f},
                          {0.09f, 0.085f, 0.08f}, {0.20f, 0.30f, 0.11f});
                s.patternScale = 5.0f; s.patternAspect = 2.4f; s.mossAmount = 0.20f;
            } else if (subtype == 4) { // Rubble stone
                setColors(s, {0.27f, 0.27f, 0.25f}, {0.43f, 0.41f, 0.36f},
                          {0.08f, 0.075f, 0.07f}, {0.18f, 0.28f, 0.10f});
                s.patternScale = 5.0f; s.patternAspect = 1.4f; s.cellJitter = 0.9f;
                s.mossAmount = 0.18f; s.jointWidth = 0.10f;
            } else if (subtype == 5) { // Cobblestone
                setColors(s, {0.24f, 0.23f, 0.21f}, {0.40f, 0.37f, 0.32f},
                          {0.07f, 0.065f, 0.06f}, {0.18f, 0.27f, 0.10f});
                s.patternScale = 8.0f; s.patternAspect = 1.0f; s.cellJitter = 0.95f;
                s.crackAmount = 0.10f; s.mossAmount = 0.12f; s.bevel = 0.35f;
            } else if (subtype == 6) { // Flagstone
                setColors(s, {0.28f, 0.26f, 0.23f}, {0.45f, 0.42f, 0.36f},
                          {0.08f, 0.075f, 0.065f}, {0.19f, 0.28f, 0.10f});
                s.patternScale = 4.0f; s.patternAspect = 1.7f; s.cellJitter = 0.85f;
                s.jointWidth = 0.09f; s.mossAmount = 0.15f;
            } else if (subtype == 7) { // Concrete block
                setColors(s, {0.40f, 0.39f, 0.36f}, {0.56f, 0.54f, 0.50f},
                          {0.16f, 0.15f, 0.14f}, {0.20f, 0.28f, 0.12f});
                s.jointWidth = 0.05f; s.patternAspect = 2.4f; s.patternScale = 5.0f;
                s.erosion = 0.45f; s.mossAmount = 0.05f; s.porosity = 0.30f;
            } else if (subtype == 8) { // Portuguese wave paving
                setColors(s, {0.16f, 0.16f, 0.15f}, {0.86f, 0.85f, 0.80f},
                          {0.07f, 0.07f, 0.065f}, {0.24f, 0.28f, 0.14f});
                s.patternScale = 10.0f; s.patternAspect = 1.0f; s.cellJitter = 0.45f;
                s.jointWidth = 0.12f; s.erosion = 0.25f; s.mossAmount = 0.08f;
            } else if (subtype == 9) { // Brick pavers
                setColors(s, {0.35f, 0.17f, 0.09f}, {0.50f, 0.27f, 0.15f},
                          {0.16f, 0.15f, 0.13f}, {0.18f, 0.26f, 0.10f});
                s.patternScale = 7.0f; s.patternAspect = 1.5f; s.hueJitter = 0.5f;
            } else if (subtype == 10) { // Hex concrete pavers
                setColors(s, {0.39f, 0.39f, 0.36f}, {0.56f, 0.55f, 0.50f},
                          {0.17f, 0.17f, 0.15f}, {0.22f, 0.29f, 0.12f});
                s.patternScale = 6.5f; s.patternAspect = 1.0f;
                s.jointWidth = 0.045f; s.jointDepth = 0.55f;
            } else if (subtype == 11) { // Rough concrete
                setColors(s, {0.40f, 0.39f, 0.36f}, {0.58f, 0.56f, 0.51f},
                          {0.16f, 0.15f, 0.13f}, {0.26f, 0.30f, 0.17f});
                s.relief = 0.62f; s.erosion = 0.45f; s.porosity = 0.42f;
                s.roughness = 0.90f; s.patternScale = 4.5f;
            } else if (subtype == 12) { // Cracked concrete
                setColors(s, {0.36f, 0.35f, 0.33f}, {0.54f, 0.52f, 0.48f},
                          {0.095f, 0.09f, 0.085f}, {0.22f, 0.28f, 0.14f});
                s.relief = 0.70f; s.crackAmount = 0.70f; s.jointWidth = 0.03f;
                s.jointDepth = 0.65f; s.porosity = 0.28f;
            } else if (subtype == 13) { // Mortar
                setColors(s, {0.48f, 0.46f, 0.42f}, {0.66f, 0.63f, 0.58f},
                          {0.30f, 0.28f, 0.24f}, {0.36f, 0.34f, 0.26f});
                s.relief = 0.38f; s.porosity = 0.48f; s.grainScale = 34.0f;
                s.roughness = 0.88f; s.crackAmount = 0.12f;
            } else if (subtype == 14) { // Worn brick
                setColors(s, {0.38f, 0.16f, 0.085f}, {0.54f, 0.27f, 0.14f},
                          {0.20f, 0.18f, 0.15f}, {0.20f, 0.27f, 0.10f});
                s.erosion = 0.60f; s.relief = 0.90f; s.porosity = 0.25f;
            } else if (subtype == 15) { // Weathered brick
                setColors(s, {0.32f, 0.20f, 0.14f}, {0.48f, 0.34f, 0.25f},
                          {0.12f, 0.11f, 0.095f}, {0.22f, 0.32f, 0.11f});
                s.erosion = 0.78f; s.crackAmount = 0.32f; s.mossAmount = 0.25f;
                s.roughness = 0.90f; s.porosity = 0.30f;
            }
            break;

        case F::Tile:
            setColors(s, {0.48f, 0.20f, 0.10f}, {0.66f, 0.33f, 0.17f},
                      {0.16f, 0.13f, 0.10f}, {0.18f, 0.26f, 0.10f});
            s.patternScale = 5.0f; s.patternAspect = 1.0f;
            s.jointWidth = 0.055f; s.jointDepth = 0.55f;
            s.detailScale = 5.0f; s.grainScale = 24.0f; s.erosion = 0.25f;
            s.roughness = 0.42f; s.shininess = 0.55f; s.glaze = 0.65f;
            s.relief = 0.85f; s.bevel = 0.25f; s.mossAmount = 0.06f;
            s.porosity = 0.15f; s.crackAmount = 0.16f; s.hueJitter = 0.35f;
            if (subtype == 0) { // Square tile
                setColors(s, {0.55f, 0.52f, 0.46f}, {0.74f, 0.70f, 0.62f},
                          {0.18f, 0.16f, 0.14f}, {0.26f, 0.32f, 0.18f});
                s.patternAspect = 1.0f; s.roughness = 0.35f; s.glaze = 0.75f;
            } else if (subtype == 1) { // Terracotta floor
                setColors(s, {0.45f, 0.18f, 0.08f}, {0.65f, 0.31f, 0.14f},
                          {0.14f, 0.10f, 0.07f}, {0.20f, 0.26f, 0.10f});
                s.patternScale = 5.0f; s.roughness = 0.58f; s.glaze = 0.35f;
            } else if (subtype == 2) { // Curved roof tile
                setColors(s, {0.50f, 0.17f, 0.07f}, {0.70f, 0.30f, 0.12f},
                          {0.13f, 0.075f, 0.045f}, {0.18f, 0.25f, 0.09f});
                s.patternScale = 7.0f; s.patternAspect = 0.75f;
                s.glaze = 0.42f; s.roughness = 0.52f; s.mossAmount = 0.12f;
                s.relief = 1.05f;
            } else if (subtype == 3) { // Flat roof tile
                setColors(s, {0.42f, 0.16f, 0.08f}, {0.62f, 0.28f, 0.13f},
                          {0.11f, 0.07f, 0.045f}, {0.19f, 0.27f, 0.10f});
                s.patternScale = 8.0f; s.patternAspect = 1.5f;
                s.roughness = 0.62f; s.mossAmount = 0.14f;
            } else if (subtype == 4) { // Japanese roof tile
                setColors(s, {0.13f, 0.14f, 0.15f}, {0.25f, 0.27f, 0.29f},
                          {0.04f, 0.045f, 0.05f}, {0.16f, 0.24f, 0.10f});
                s.patternScale = 6.0f; s.patternAspect = 2.6f;
                s.roughness = 0.40f; s.glaze = 0.68f; s.relief = 1.0f;
            } else if (subtype == 5) { // Wood roof shingle
                setColors(s, {0.20f, 0.13f, 0.075f}, {0.36f, 0.25f, 0.15f},
                          {0.055f, 0.04f, 0.03f}, {0.18f, 0.26f, 0.10f});
                s.roughness = 0.88f; s.glaze = 0.0f; s.fiberScale = 10.0f;
                s.patternAspect = 1.3f; s.relief = 0.9f; s.mossAmount = 0.15f;
            } else if (subtype == 6) { // Blue azulejo
                setColors(s, {0.74f, 0.79f, 0.86f}, {0.10f, 0.22f, 0.48f},
                          {0.22f, 0.26f, 0.32f}, {0.12f, 0.28f, 0.55f});
                s.patternScale = 4.0f; s.glaze = 0.85f; s.roughness = 0.28f;
                s.shininess = 0.75f; s.relief = 0.55f; s.colorVariation = 0.15f;
                s.secondaryMix = 0.75f; s.accentAmount = 0.65f;
            } else if (subtype == 7) { // Patterned azulejo
                setColors(s, {0.72f, 0.77f, 0.84f}, {0.15f, 0.32f, 0.58f},
                          {0.20f, 0.25f, 0.34f}, {0.55f, 0.42f, 0.15f});
                s.patternScale = 4.0f; s.glaze = 0.85f; s.roughness = 0.28f;
                s.relief = 0.55f; s.secondaryMix = 0.75f; s.accentAmount = 0.55f;
            } else if (subtype == 8) { // Hex tile
                setColors(s, {0.55f, 0.54f, 0.50f}, {0.74f, 0.72f, 0.66f},
                          {0.16f, 0.15f, 0.13f}, {0.26f, 0.32f, 0.18f});
                s.patternScale = 8.0f; s.roughness = 0.38f; s.glaze = 0.7f;
            } else if (subtype == 9) { // Octagon tile
                setColors(s, {0.52f, 0.50f, 0.46f}, {0.70f, 0.67f, 0.61f},
                          {0.15f, 0.14f, 0.12f}, {0.12f, 0.24f, 0.38f});
                s.patternScale = 8.0f; s.roughness = 0.35f; s.glaze = 0.72f;
                s.accentAmount = 0.35f;
            } else if (subtype == 10) { // Glazed quarry
                setColors(s, {0.43f, 0.19f, 0.10f}, {0.62f, 0.33f, 0.18f},
                          {0.13f, 0.09f, 0.07f}, {0.20f, 0.26f, 0.10f});
                s.patternScale = 5.0f; s.glaze = 0.62f; s.roughness = 0.36f;
            } else if (subtype == 11) { // Terracotta wall tile
                setColors(s, {0.46f, 0.19f, 0.085f}, {0.64f, 0.32f, 0.15f},
                          {0.13f, 0.095f, 0.065f}, {0.19f, 0.26f, 0.10f});
                s.patternAspect = 1.7f; s.patternScale = 6.0f;
                s.roughness = 0.58f; s.glaze = 0.35f;
            } else if (subtype == 13) { // Glazed ceramic
                setColors(s, {0.22f, 0.42f, 0.45f}, {0.38f, 0.60f, 0.62f},
                          {0.07f, 0.14f, 0.16f}, {0.72f, 0.80f, 0.74f});
                s.roughness = 0.18f; s.shininess = 0.85f; s.glaze = 0.88f;
                s.relief = 0.55f; s.porosity = 0.06f; s.crackAmount = 0.08f;
                s.mossAmount = 0.0f;
            } else if (subtype == 14) { // Worn ceramic
                setColors(s, {0.42f, 0.34f, 0.25f}, {0.60f, 0.51f, 0.39f},
                          {0.14f, 0.11f, 0.085f}, {0.20f, 0.28f, 0.11f});
                s.roughness = 0.62f; s.glaze = 0.25f; s.relief = 0.70f;
                s.erosion = 0.65f; s.crackAmount = 0.40f; s.porosity = 0.25f;
                s.mossAmount = 0.15f;
            }
            if (hasToken(name, "Stylized")) {
                s.erosion = 0.42f; s.jointWidth = 0.075f;
            }
            break;

        case F::Wood:
            setColors(s, {0.24f, 0.13f, 0.065f}, {0.42f, 0.25f, 0.12f},
                      {0.055f, 0.035f, 0.02f}, {0.28f, 0.22f, 0.10f});
            s.patternScale = 4.0f; s.patternAspect = 0.28f;
            s.jointWidth = 0.025f; s.jointDepth = 0.45f;
            s.detailScale = 5.0f; s.grainScale = 18.0f; s.fiberScale = 12.0f;
            s.roughness = 0.78f; s.relief = 0.75f; s.erosion = 0.30f;
            s.crackAmount = 0.18f; s.porosity = 0.12f; s.mossAmount = 0.05f;
            s.hueJitter = 0.25f; s.shininess = 0.25f;
            if (subtype == 1) { // Vertical planks
                s.patternAspect = 0.28f; s.patternScale = 4.0f;
            } else if (subtype == 2) { // Parquet
                s.patternScale = 5.0f; s.patternAspect = 1.0f;
                s.jointWidth = 0.03f; s.erosion = 0.25f;
            } else if (subtype == 3) { // Weathered wood
                setColors(s, {0.22f, 0.20f, 0.17f}, {0.40f, 0.37f, 0.32f},
                          {0.055f, 0.05f, 0.045f}, {0.24f, 0.28f, 0.16f});
                s.roughness = 0.90f; s.erosion = 0.55f; s.crackAmount = 0.35f;
                s.shininess = 0.05f;
            } else if (subtype == 4) { // Polished wood
                setColors(s, {0.27f, 0.12f, 0.045f}, {0.48f, 0.25f, 0.09f},
                          {0.07f, 0.035f, 0.018f}, {0.40f, 0.30f, 0.12f});
                s.roughness = 0.34f; s.glaze = 0.55f; s.shininess = 0.65f;
            } else if (subtype == 5) { // Rough timber
                s.roughness = 0.90f; s.crackAmount = 0.35f; s.erosion = 0.5f;
                s.jointDepth = 0.55f;
            } else if (subtype == 6) { // Wood shingles
                setColors(s, {0.22f, 0.17f, 0.11f}, {0.39f, 0.31f, 0.20f},
                          {0.055f, 0.045f, 0.035f}, {0.22f, 0.28f, 0.12f});
                s.patternAspect = 1.2f; s.roughness = 0.88f; s.mossAmount = 0.12f;
            } else if (subtype == 9) { // Smooth wood
                setColors(s, {0.36f, 0.22f, 0.11f}, {0.55f, 0.38f, 0.22f},
                          {0.10f, 0.06f, 0.035f}, {0.36f, 0.27f, 0.13f});
                s.roughness = 0.48f; s.shininess = 0.55f; s.glaze = 0.35f;
                s.relief = 0.55f; s.crackAmount = 0.08f; s.erosion = 0.12f;
                s.fiberScale = 16.0f;
            } else if (subtype == 10) { // Mossy wood
                setColors(s, {0.18f, 0.14f, 0.085f}, {0.33f, 0.27f, 0.16f},
                          {0.045f, 0.035f, 0.025f}, {0.16f, 0.30f, 0.075f});
                s.roughness = 0.92f; s.mossAmount = 0.55f; s.accentAmount = 0.45f;
                s.crackAmount = 0.30f; s.erosion = 0.42f;
            } else if (subtype == 11) { // Lichen wood
                setColors(s, {0.26f, 0.24f, 0.19f}, {0.43f, 0.40f, 0.33f},
                          {0.06f, 0.055f, 0.045f}, {0.48f, 0.52f, 0.34f});
                s.roughness = 0.90f; s.mossAmount = 0.35f; s.accentAmount = 0.42f;
                s.erosion = 0.52f; s.crackAmount = 0.35f;
            } else if (subtype == 12) { // Weathered roots
                setColors(s, {0.20f, 0.14f, 0.075f}, {0.36f, 0.27f, 0.15f},
                          {0.05f, 0.035f, 0.02f}, {0.24f, 0.30f, 0.12f});
                s.relief = 0.78f; s.roughness = 0.90f; s.erosion = 0.55f;
                s.fiberScale = 14.0f; s.crackAmount = 0.28f; s.mossAmount = 0.20f;
            }
            break;

        case F::Bark:
            setColors(s, {0.16f, 0.105f, 0.065f}, {0.31f, 0.22f, 0.14f},
                      {0.035f, 0.025f, 0.018f}, {0.18f, 0.27f, 0.10f});
            s.patternScale = 4.0f; s.patternAspect = 0.25f;
            s.fiberScale = 12.0f; s.detailScale = 7.0f; s.grainScale = 20.0f;
            s.jointWidth = 0.09f; s.jointDepth = 0.75f;
            s.roughness = 0.92f; s.relief = 1.0f; s.erosion = 0.35f;
            s.crackAmount = 0.40f; s.mossAmount = 0.10f; s.porosity = 0.25f;
            s.hueJitter = 0.35f;
            if (subtype == 1) { // Ridged
                s.fiberScale = 9.0f; s.patternAspect = 0.35f; s.jointDepth = 0.65f;
            } else if (subtype == 2) { // Smooth
                setColors(s, {0.25f, 0.21f, 0.16f}, {0.40f, 0.35f, 0.28f},
                          {0.06f, 0.05f, 0.04f}, {0.22f, 0.29f, 0.13f});
                s.roughness = 0.72f; s.jointDepth = 0.35f; s.relief = 0.6f;
                s.erosion = 0.22f; s.mossAmount = 0.06f;
            } else if (subtype == 3) { // Peeling
                setColors(s, {0.20f, 0.14f, 0.09f}, {0.38f, 0.29f, 0.20f},
                          {0.045f, 0.03f, 0.02f}, {0.34f, 0.32f, 0.20f});
                s.erosion = 0.55f; s.relief = 0.9f;
            } else if (subtype == 4) { // Pine plate
                setColors(s, {0.24f, 0.13f, 0.07f}, {0.42f, 0.24f, 0.13f},
                          {0.05f, 0.03f, 0.02f}, {0.24f, 0.30f, 0.13f});
                s.patternScale = 5.0f; s.patternAspect = 1.1f; s.fiberScale = 7.0f;
                s.jointWidth = 0.12f; s.relief = 1.05f;
            } else if (subtype == 5) { // Cork
                setColors(s, {0.35f, 0.25f, 0.15f}, {0.52f, 0.39f, 0.25f},
                          {0.16f, 0.10f, 0.06f}, {0.26f, 0.30f, 0.15f});
                s.porosity = 0.55f; s.jointDepth = 0.45f; s.relief = 0.7f;
                s.crackAmount = 0.30f; s.grainScale = 26.0f;
            } else if (subtype == 6) { // Grey weathered
                setColors(s, {0.23f, 0.23f, 0.22f}, {0.40f, 0.39f, 0.37f},
                          {0.06f, 0.06f, 0.055f}, {0.25f, 0.32f, 0.17f});
                s.erosion = 0.50f; s.mossAmount = 0.18f;
            } else if (subtype == 7) { // Mossy bark
                setColors(s, {0.15f, 0.12f, 0.075f}, {0.29f, 0.24f, 0.15f},
                          {0.03f, 0.025f, 0.015f}, {0.15f, 0.32f, 0.07f});
                s.mossAmount = 0.65f; s.accentAmount = 0.55f; s.roughness = 0.95f;
                s.jointDepth = 0.85f;
            } else if (subtype == 8) { // Lichen bark
                setColors(s, {0.22f, 0.21f, 0.17f}, {0.38f, 0.36f, 0.30f},
                          {0.05f, 0.05f, 0.04f}, {0.46f, 0.50f, 0.36f});
                s.mossAmount = 0.35f; s.accentAmount = 0.45f; s.roughness = 0.93f;
                s.erosion = 0.52f;
            } else if (subtype == 9) { // Root bark
                setColors(s, {0.22f, 0.15f, 0.085f}, {0.38f, 0.28f, 0.17f},
                          {0.05f, 0.035f, 0.02f}, {0.22f, 0.30f, 0.11f});
                s.relief = 0.85f; s.roughness = 0.90f; s.fiberScale = 10.0f;
                s.jointDepth = 0.60f; s.crackAmount = 0.30f;
            }
            break;

        case F::Metal:
            setColors(s, {0.34f, 0.36f, 0.39f}, {0.56f, 0.59f, 0.63f},
                      {0.085f, 0.09f, 0.10f}, {0.42f, 0.25f, 0.10f});
            s.patternScale = 4.0f; s.patternAspect = 1.0f;
            s.jointWidth = 0.035f; s.jointDepth = 0.50f;
            s.detailScale = 6.0f; s.grainScale = 28.0f;
            s.roughness = 0.34f; s.shininess = 0.70f; s.metallic = 0.85f;
            s.glaze = 0.40f; s.relief = 0.7f; s.porosity = 0.10f;
            s.crackAmount = 0.05f; s.mossAmount = 0.0f; s.erosion = 0.18f;
            s.cellJitter = 0.35f; s.hueJitter = 0.18f;
            if (subtype == 1) { // Patterned metal
                setColors(s, {0.28f, 0.30f, 0.33f}, {0.52f, 0.55f, 0.59f},
                          {0.07f, 0.075f, 0.085f}, {0.60f, 0.44f, 0.18f});
                s.patternScale = 6.0f; s.patternAspect = 1.0f;
            } else if (subtype == 2) { // Riveted plates
                setColors(s, {0.30f, 0.31f, 0.33f}, {0.50f, 0.52f, 0.55f},
                          {0.06f, 0.065f, 0.07f}, {0.38f, 0.24f, 0.11f});
                s.patternScale = 3.0f; s.patternAspect = 1.5f; s.jointWidth = 0.05f;
            } else if (subtype == 3) { // Metal panels
                setColors(s, {0.32f, 0.33f, 0.35f}, {0.54f, 0.56f, 0.59f},
                          {0.065f, 0.07f, 0.075f}, {0.40f, 0.27f, 0.12f});
                s.patternScale = 3.0f; s.patternAspect = 1.8f;
            } else if (subtype == 4) { // Greeble tech
                setColors(s, {0.20f, 0.23f, 0.26f}, {0.43f, 0.47f, 0.50f},
                          {0.035f, 0.04f, 0.045f}, {0.20f, 0.55f, 0.60f});
                s.patternScale = 5.0f; s.patternAspect = 1.0f;
                s.detailScale = 9.0f; s.relief = 0.95f; s.accentAmount = 0.25f;
            } else if (subtype == 5) { // Sci-fi armor
                setColors(s, {0.16f, 0.19f, 0.22f}, {0.36f, 0.42f, 0.46f},
                          {0.03f, 0.035f, 0.04f}, {0.18f, 0.55f, 0.66f});
                s.patternScale = 4.0f; s.patternAspect = 1.4f;
                s.relief = 0.95f; s.accentAmount = 0.22f; s.jointDepth = 0.65f;
            } else if (subtype == 6) { // Sci-fi floor
                setColors(s, {0.13f, 0.16f, 0.19f}, {0.30f, 0.35f, 0.38f},
                          {0.025f, 0.03f, 0.035f}, {0.18f, 0.48f, 0.60f});
                s.patternScale = 4.0f; s.patternAspect = 1.0f;
                s.relief = 0.85f; s.accentAmount = 0.35f; s.jointWidth = 0.055f;
            } else if (subtype == 7) { // Sci-fi wall
                setColors(s, {0.15f, 0.18f, 0.21f}, {0.33f, 0.38f, 0.42f},
                          {0.03f, 0.035f, 0.04f}, {0.22f, 0.50f, 0.62f});
                s.patternAspect = 1.7f; s.patternScale = 4.0f;
                s.accentAmount = 0.22f;
            } else if (subtype == 8) { // Diamond plate
                setColors(s, {0.34f, 0.35f, 0.37f}, {0.56f, 0.57f, 0.60f},
                          {0.075f, 0.08f, 0.085f}, {0.44f, 0.28f, 0.12f});
                s.patternScale = 10.0f; s.patternAspect = 1.0f;
                s.relief = 0.85f; s.jointDepth = 0.35f;
            } else if (subtype == 9) { // Rusted steel
                setColors(s, {0.22f, 0.19f, 0.17f}, {0.38f, 0.34f, 0.30f},
                          {0.045f, 0.035f, 0.03f}, {0.38f, 0.15f, 0.055f});
                s.roughness = 0.78f; s.metallic = 0.35f; s.accentAmount = 0.55f;
                s.erosion = 0.55f; s.porosity = 0.35f; s.glaze = 0.0f;
            } else if (subtype == 10) { // Plastic mesh
                setColors(s, {0.10f, 0.12f, 0.14f}, {0.26f, 0.30f, 0.32f},
                          {0.04f, 0.045f, 0.05f}, {0.20f, 0.38f, 0.32f});
                s.roughness = 0.52f; s.metallic = 0.05f; s.glaze = 0.2f;
                s.patternScale = 9.0f; s.relief = 0.9f; s.shininess = 0.35f;
            } else if (subtype == 11) { // Painted metal
                setColors(s, {0.20f, 0.34f, 0.42f}, {0.38f, 0.54f, 0.62f},
                          {0.06f, 0.09f, 0.10f}, {0.42f, 0.34f, 0.24f});
                s.roughness = 0.42f; s.shininess = 0.35f; s.metallic = 0.15f;
                s.glaze = 0.30f; s.erosion = 0.45f; s.accentAmount = 0.35f;
                s.relief = 0.65f;
            } else if (subtype == 12) { // Corroded metal
                setColors(s, {0.19f, 0.17f, 0.15f}, {0.34f, 0.30f, 0.26f},
                          {0.04f, 0.032f, 0.028f}, {0.40f, 0.20f, 0.075f});
                s.roughness = 0.80f; s.metallic = 0.28f; s.accentAmount = 0.60f;
                s.porosity = 0.48f; s.erosion = 0.62f; s.glaze = 0.0f;
                s.relief = 0.75f;
            } else if (subtype == 13) { // Worn metal
                setColors(s, {0.42f, 0.43f, 0.44f}, {0.62f, 0.63f, 0.64f},
                          {0.09f, 0.095f, 0.10f}, {0.32f, 0.31f, 0.27f});
                s.roughness = 0.46f; s.metallic = 0.75f; s.glaze = 0.20f;
                s.erosion = 0.55f; s.relief = 0.72f; s.patternScale = 5.0f;
            }
            break;

        case F::Coating:
            setColors(s, {0.48f, 0.46f, 0.42f}, {0.66f, 0.63f, 0.58f},
                      {0.16f, 0.15f, 0.13f}, {0.35f, 0.30f, 0.20f});
            s.patternScale = 3.0f; s.detailScale = 5.0f; s.grainScale = 26.0f;
            s.roughness = 0.84f; s.relief = 0.55f; s.porosity = 0.22f;
            s.crackAmount = 0.12f; s.mossAmount = 0.04f; s.erosion = 0.28f;
            s.jointDepth = 0.35f; s.jointWidth = 0.04f;
            if (subtype == 1) { // Rough stucco
                s.detailScale = 8.0f; s.relief = 0.85f; s.erosion = 0.45f;
                s.porosity = 0.38f; s.roughness = 0.92f;
            } else if (subtype == 2) { // Cracked plaster
                s.crackAmount = 0.72f; s.relief = 0.65f;
                s.jointDepth = 0.55f; s.jointWidth = 0.025f;
            } else if (subtype == 3) { // Asphalt
                setColors(s, {0.055f, 0.055f, 0.06f}, {0.16f, 0.16f, 0.17f},
                          {0.025f, 0.025f, 0.03f}, {0.24f, 0.23f, 0.21f});
                s.grainScale = 32.0f; s.porosity = 0.45f; s.roughness = 0.88f;
                s.crackAmount = 0.48f; s.patternScale = 5.0f; s.relief = 0.55f;
            } else if (subtype == 4) { // Linoleum
                setColors(s, {0.30f, 0.31f, 0.29f}, {0.48f, 0.49f, 0.45f},
                          {0.10f, 0.10f, 0.09f}, {0.38f, 0.34f, 0.22f});
                s.roughness = 0.42f; s.glaze = 0.55f; s.relief = 0.3f;
                s.crackAmount = 0.04f; s.patternScale = 4.0f;
            } else if (subtype == 5) { // Terrazzo floor
                setColors(s, {0.46f, 0.43f, 0.38f}, {0.68f, 0.64f, 0.58f},
                          {0.16f, 0.15f, 0.14f}, {0.56f, 0.44f, 0.33f});
                s.patternScale = 12.0f; s.patternAspect = 1.0f; s.cellJitter = 0.9f;
                s.roughness = 0.36f; s.glaze = 0.55f; s.relief = 0.45f;
                s.hueJitter = 0.65f;
            } else if (subtype == 6) { // Painted concrete
                setColors(s, {0.36f, 0.38f, 0.37f}, {0.55f, 0.57f, 0.54f},
                          {0.13f, 0.13f, 0.12f}, {0.48f, 0.26f, 0.18f});
                s.patternAspect = 1.8f; s.erosion = 0.55f; s.accentAmount = 0.3f;
            } else if (subtype == 7) { // Pavement stone
                setColors(s, {0.27f, 0.26f, 0.24f}, {0.44f, 0.42f, 0.37f},
                          {0.08f, 0.075f, 0.07f}, {0.19f, 0.28f, 0.10f});
                s.patternScale = 6.0f; s.patternAspect = 1.5f; s.cellJitter = 0.8f;
                s.jointDepth = 0.55f; s.jointWidth = 0.08f; s.crackAmount = 0.2f;
            } else if (subtype == 8) { // Concrete
                setColors(s, {0.38f, 0.38f, 0.36f}, {0.56f, 0.55f, 0.52f},
                          {0.14f, 0.14f, 0.13f}, {0.24f, 0.30f, 0.16f});
                s.porosity = 0.35f; s.crackAmount = 0.25f; s.erosion = 0.38f;
            } else if (subtype == 9) { // Rough concrete
                setColors(s, {0.40f, 0.39f, 0.36f}, {0.58f, 0.56f, 0.51f},
                          {0.16f, 0.15f, 0.13f}, {0.26f, 0.30f, 0.17f});
                s.porosity = 0.46f; s.erosion = 0.50f; s.roughness = 0.92f;
                s.relief = 0.75f; s.detailScale = 7.0f;
            } else if (subtype == 10) { // Cracked concrete
                setColors(s, {0.36f, 0.35f, 0.33f}, {0.54f, 0.52f, 0.48f},
                          {0.09f, 0.085f, 0.08f}, {0.22f, 0.28f, 0.14f});
                s.crackAmount = 0.72f; s.jointWidth = 0.03f;
                s.jointDepth = 0.65f; s.porosity = 0.30f; s.relief = 0.72f;
            } else if (subtype == 11) { // Mortar
                setColors(s, {0.48f, 0.46f, 0.42f}, {0.66f, 0.63f, 0.58f},
                          {0.30f, 0.28f, 0.24f}, {0.36f, 0.34f, 0.26f});
                s.relief = 0.40f; s.porosity = 0.46f; s.grainScale = 34.0f;
                s.roughness = 0.88f; s.crackAmount = 0.12f;
            } else if (subtype == 12) { // Worn paint
                setColors(s, {0.58f, 0.56f, 0.50f}, {0.76f, 0.73f, 0.66f},
                          {0.27f, 0.25f, 0.21f}, {0.35f, 0.26f, 0.18f});
                s.erosion = 0.62f; s.relief = 0.50f; s.roughness = 0.76f;
                s.accentAmount = 0.38f; s.porosity = 0.18f;
            } else if (subtype == 0) { // Smooth plaster
                s.roughness = 0.70f; s.relief = 0.4f; s.porosity = 0.12f;
                s.crackAmount = 0.08f;
            }
            break;

        case F::Organic:
            setColors(s, {0.17f, 0.13f, 0.19f}, {0.40f, 0.33f, 0.45f},
                      {0.04f, 0.03f, 0.05f}, {0.60f, 0.46f, 0.20f});
            s.patternScale = 4.0f; s.detailScale = 5.0f; s.grainScale = 20.0f;
            s.roughness = 0.66f; s.relief = 0.85f; s.crackAmount = 0.25f;
            s.mossAmount = 0.0f; s.accentAmount = 0.25f; s.warp = 0.55f;
            s.cellJitter = 0.85f; s.hueJitter = 0.45f; s.porosity = 0.15f;
            s.glaze = 0.15f; s.shininess = 0.45f;
            if (subtype == 1) { // Cellular abstract
                setColors(s, {0.14f, 0.20f, 0.23f}, {0.35f, 0.46f, 0.48f},
                          {0.03f, 0.05f, 0.06f}, {0.55f, 0.40f, 0.24f});
                s.patternScale = 6.0f; s.patternAspect = 1.0f;
            } else if (subtype == 2) { // Wavy abstract
                setColors(s, {0.18f, 0.15f, 0.24f}, {0.43f, 0.36f, 0.52f},
                          {0.05f, 0.04f, 0.07f}, {0.58f, 0.50f, 0.24f});
                s.patternScale = 5.0f; s.warp = 0.8f;
            } else if (subtype == 3) { // Flesh
                setColors(s, {0.35f, 0.11f, 0.10f}, {0.58f, 0.24f, 0.21f},
                          {0.14f, 0.035f, 0.04f}, {0.52f, 0.30f, 0.24f});
                s.roughness = 0.28f; s.wetness = 0.65f; s.glaze = 0.45f;
                s.patternScale = 5.0f; s.crackAmount = 0.35f;
            } else if (subtype == 4) { // Lava
                setColors(s, {0.055f, 0.045f, 0.04f}, {0.20f, 0.16f, 0.13f},
                          {0.02f, 0.015f, 0.012f}, {1.0f, 0.30f, 0.035f});
                s.roughness = 0.74f; s.patternScale = 6.0f; s.patternAspect = 1.0f;
                s.jointWidth = 0.08f; s.jointDepth = 0.75f;
                s.accentAmount = 0.55f; s.relief = 1.0f; s.crackAmount = 0.65f;
                s.metallic = 0.0f; s.wetness = 0.1f; s.glaze = 0.15f;
            } else if (subtype == 5) { // Sapphire crystal
                setColors(s, {0.06f, 0.15f, 0.42f}, {0.20f, 0.42f, 0.78f},
                          {0.02f, 0.05f, 0.15f}, {0.55f, 0.78f, 0.95f});
                s.patternScale = 5.0f; s.patternAspect = 1.0f;
                s.roughness = 0.16f; s.shininess = 0.80f; s.metallic = 0.35f;
                s.glaze = 0.75f; s.relief = 0.95f; s.jointDepth = 0.6f;
                s.crackAmount = 0.22f; s.erosion = 0.12f;
            } else if (subtype == 6) { // Crystal metal
                setColors(s, {0.10f, 0.16f, 0.20f}, {0.32f, 0.44f, 0.50f},
                          {0.03f, 0.05f, 0.06f}, {0.55f, 0.76f, 0.82f});
                s.roughness = 0.22f; s.shininess = 0.75f; s.metallic = 0.80f;
                s.glaze = 0.60f; s.relief = 0.95f; s.crackAmount = 0.28f;
            } else if (subtype == 7) { // Marble vein
                setColors(s, {0.65f, 0.63f, 0.59f}, {0.82f, 0.80f, 0.76f},
                          {0.18f, 0.17f, 0.16f}, {0.38f, 0.36f, 0.32f});
                s.roughness = 0.24f; s.shininess = 0.72f; s.glaze = 0.68f;
                s.relief = 0.35f; s.crackAmount = 0.25f; s.warp = 0.8f;
                s.patternScale = 3.0f;
            }
            break;

        default:
            break;
    }

    // Component percentages are the true 3D behaviour percentages. Defaults
    // match each family's dominant structure (masonry/tile joints vs. ground
    // soils with embedded secondary grains and moss/weathering accents).
    switch (family) {
        case F::Masonry:
        case F::Tile:
        case F::Wood:
        case F::Metal:
            s.primaryFraction = 64.0f; s.secondaryFraction = 15.0f;
            s.jointFraction = 15.0f; s.accentFraction = 6.0f;
            break;
        case F::Bark:
            s.primaryFraction = 66.0f; s.secondaryFraction = 13.0f;
            s.jointFraction = 14.0f; s.accentFraction = 7.0f;
            break;
        case F::Organic:
            s.primaryFraction = 60.0f; s.secondaryFraction = 21.0f;
            s.jointFraction = 10.0f; s.accentFraction = 9.0f;
            break;
        default:
            s.primaryFraction = 63.0f; s.secondaryFraction = 18.0f;
            s.jointFraction = 11.0f; s.accentFraction = 8.0f;
            break;
    }
    s.organicBlend = 0.65f;
    s.sdfRelief = 1.0f;
    s.sdfEnabled = true;

    // Continuous 3D coordinate defaults: world space, frequency 1. Local
    // transforms and frequency are explicit per-profile controls.
    s.coordinateSpace = ProceduralCoordinateSpace::World;
    s.coordinateFrequency = 1.0f;
    s.coordinateOrigin = glm::vec3(0.0f);
    s.coordinateYawDeg = 0.0f;

    // Multi-scale true-SDF displacement defaults: symmetric gains, detail
    // noise tuned per family so rock/bark/leaf detail is richer while soft
    // snow/sand stays smooth; scales are bounded to 1..4.
    s.displacementPositive = 1.0f;
    s.displacementNegative = 1.0f;
    s.displacementStrength = 1.0f;
    s.displacementDetailScale = 1.0f;
    s.displacementNoiseIntensity = 0.30f;
    s.displacementScales = 3u;
    s.displacementInfluence = 0.75f;
    switch (family) {
        case F::Ground:
            s.displacementNoiseIntensity = (subtype == 5) ? 0.18f : 0.36f;
            s.displacementScales = (subtype == 5) ? 2u : 3u;
            break;
        case F::Grass:
            s.displacementNoiseIntensity = 0.38f;
            break;
        case F::Rock:
            s.displacementNoiseIntensity = 0.46f;
            s.displacementScales = 4u;
            break;
        case F::Sand:
            s.displacementNoiseIntensity = 0.22f;
            s.displacementScales = 2u;
            break;
        case F::Mud:
            s.displacementNoiseIntensity = 0.28f;
            break;
        case F::Gravel:
            s.displacementNoiseIntensity = 0.34f;
            break;
        case F::Masonry:
            s.displacementNoiseIntensity = 0.28f;
            break;
        case F::Tile:
            s.displacementNoiseIntensity = 0.18f;
            break;
        case F::Wood:
            s.displacementNoiseIntensity = 0.32f;
            break;
        case F::Bark:
            s.displacementNoiseIntensity = 0.44f;
            s.displacementScales = 4u;
            break;
        case F::Metal:
            s.displacementNoiseIntensity = 0.16f;
            s.displacementScales = 2u;
            break;
        case F::Coating:
            s.displacementNoiseIntensity = 0.30f;
            break;
        case F::Organic:
            s.displacementNoiseIntensity = 0.26f;
            break;
        default:
            break;
    }
    if (subtype == 5 && family == F::Ground) { // Snow
        s.displacementScales = 2u;
    }

    applyAuthoredTextureOverrides(s, name);
    applyAnalysisOverrides(s, name);

    // Per-index deterministic variation so every texture is unique even when
    // it shares a family/subtype template. Small hue/brightness shift and
    // seed offset keep the palette natural.
    const float h = static_cast<float>((baseIndex * 2654435761u) & 0xffffu) / 65535.0f;
    const float gain = 0.88f + 0.24f * h;
    s.primaryColor *= gain;
    s.secondaryColor *= gain;
    s.seed = 1337u + baseIndex * 7919u;
    s.subtype = subtype;
    (void)family;
}

// Per-material composition technique selected from the analysed source pack
// and the shader recipe implemented for that family/subtype.
ProceduralCompositionTechnique defaultTechnique(F family, uint32_t subtype,
                                                const char* /*name*/) {
    using T = ProceduralCompositionTechnique;
    switch (family) {
        case F::Ground:
            if (subtype == 4 || subtype == 5 || subtype == 14 || subtype == 15)
                return T::SurfaceShift;
            return T::Union;
        case F::Sand:
            if (subtype == 0 || subtype == 1 || subtype == 3 ||
                subtype == 5 || subtype == 7 || subtype == 8)
                return T::SurfaceShift;
            return T::Union;
        case F::Mud:
            if (subtype == 0 || subtype == 3 || subtype == 4 ||
                subtype == 5 || subtype == 7 || subtype == 8)
                return T::SurfaceShift;
            return T::Union;
        case F::Masonry:
            if (subtype == 11 || subtype == 12 || subtype == 13)
                return T::SurfaceShift;
            return T::Union;
        case F::Tile:
            if (subtype == 2 || subtype == 4 || subtype == 6 ||
                subtype == 7 || subtype == 8 || subtype == 9 ||
                subtype == 12)
                return T::Intersection;
            return T::Union;
        case F::Wood:
            return (subtype == 7 || subtype == 12) ? T::SurfaceShift
                                                   : T::Union;
        case F::Bark:
            return subtype == 2 ? T::SurfaceShift : T::Union;
        case F::Metal:
            return subtype == 0 ? T::SurfaceShift : T::Union;
        case F::Coating:
            if (subtype == 0 || subtype == 1 || subtype == 2 ||
                subtype == 3 || subtype == 4 || subtype == 6 ||
                subtype == 8 || subtype >= 9)
                return T::SurfaceShift;
            return T::Union;
        case F::Organic:
            if (subtype == 2 || subtype == 7) return T::SurfaceShift;
            if (subtype == 5 || subtype == 6) return T::Intersection;
            return T::Union;
        default:
            return T::Union;
    }
}

}  // namespace

void resetProceduralTextureSettings(uint32_t baseIndex,
                                    ProceduralTextureSettings& settings) {
    // `.vkprocedural` is the authored source of truth for the catalogue and
    // every procedural variable. Stadium material bases 199..252 map one-to-one
    // to the canonical authored profiles in profile slots 113..166 of
    // assets/materials/stadium.vkprocedural; source indices 0..112 keep the
    // exact existing catalogue behaviour and 113..198 stay reserved for the
    // engine's terrain-mix/paint/video/extra/pattern material slots.
    if (const ProceduralTextureEntry* stadium =
            StadiumMaterialProfiles::entryForMaterialBase(baseIndex)) {
        settings = stadium->settings;
        return;
    }
    const ProceduralTextureDocument& document = ProceduralTextureDocument::builtin();
    if (const ProceduralTextureEntry* entry = document.find(baseIndex)) {
        settings = entry->settings;
        return;
    }
    settings = ProceduralTextureSettings{};
    const ProceduralTextureInfo* info = proceduralTextureInfo(baseIndex);
    if (!info) {
        settings.seed = 1337u + baseIndex * 7919u;
        return;
    }
    const char* name = info->name;
    applyFamilyDefaults(settings, info->family, info->defaultSubtype,
                        baseIndex, name);
    settings.technique = defaultTechnique(info->family, info->defaultSubtype,
                                          name);

    // Small name-driven tweaks. Wetness now drives spatial water film/puddle
    // coverage in the 3D evaluator, so keep the authored base roughness (the
    // water mask provides the localised gloss) instead of flattening it.
    if (hasToken(name, "Wet")) {
        settings.wetness = std::max(settings.wetness, 0.65f);
    }
    if (hasToken(name, "Moss")) {
        settings.mossAmount = std::max(settings.mossAmount, 0.55f);
    }
    if (hasToken(name, "Rough")) {
        settings.roughness = std::max(settings.roughness, 0.86f);
        settings.relief = std::max(settings.relief, 0.85f);
    }
    if (hasToken(name, "Grey")) {
        settings.primaryColor *= 0.82f;
        settings.secondaryColor *= 0.86f;
    }
    settings.subtype = info->defaultSubtype;
}

void applyProceduralTextureSubtypeDefaults(ProceduralTextureFamily family,
                                           uint32_t subtype,
                                           ProceduralTextureSettings& settings) {
    settings = ProceduralTextureSettings{};
    const uint32_t count = proceduralTextureSubtypeCount(family);
    const uint32_t cleanSub = count > 0 ? std::min(subtype, count - 1u) : 0u;
    applyFamilyDefaults(settings, family, cleanSub, 0u, "");
    settings.technique = defaultTechnique(family, cleanSub, "");
    settings.subtype = cleanSub;
}

ProceduralTextureParamsGpu packProceduralTextureParameters(
    uint32_t baseIndex, const ProceduralTextureSettings& s,
    uint32_t resolution, const ProceduralSdfSettings* quality) {
    ProceduralTextureParamsGpu g{};
    const ProceduralTextureInfo* info = proceduralTextureInfo(baseIndex);
    const ProceduralTextureEntry* stadium =
        StadiumMaterialProfiles::entryForMaterialBase(baseIndex);
    const uint32_t family = stadium
        ? static_cast<uint32_t>(stadium->family)
        : (info ? static_cast<uint32_t>(info->family)
                : static_cast<uint32_t>(ProceduralTextureFamily::Ground));
    g.header = glm::uvec4(baseIndex, family, s.subtype, s.seed);
    g.colorA = glm::vec4(s.primaryColor, s.colorVariation);
    g.colorB = glm::vec4(s.secondaryColor, s.secondaryMix);
    g.colorC = glm::vec4(s.jointColor, s.jointTint);
    g.colorD = glm::vec4(s.accentColor, s.accentAmount);
    g.shapeA = glm::vec4(s.patternScale, s.patternAspect, s.jointWidth,
                         s.jointDepth);
    g.shapeB = glm::vec4(s.detailScale, s.warp, s.erosion, s.bumpAmplitude);
    g.shapeC = glm::vec4(s.grainScale, s.porosity, s.crackAmount, s.mossAmount);
    g.shapeD = glm::vec4(s.strataScale, s.bevel, s.edgeWear, s.relief);
    g.surfaceA = glm::vec4(s.roughness, s.shininess, s.metallic, s.wetness);
    g.surfaceB = glm::vec4(s.aoStrength, s.microDetail, s.roughnessVariation,
                           s.glaze);
    g.extraA = glm::vec4(s.macroScale, s.fiberScale, s.cellJitter, s.hueJitter);
    g.componentA = glm::vec4(s.primaryFraction, s.secondaryFraction,
                             s.jointFraction, s.accentFraction);
    g.componentB = glm::vec4(
        s.organicBlend, s.sdfRelief,
        static_cast<float>(static_cast<uint32_t>(s.technique)),
        s.sdfEnabled ? 1.0f : 0.0f);
    const ProceduralSdfSettings q = quality ? *quality
                                           : ProceduralSdfSettings{};
    // Preset detail/lod multipliers only filter micro-detail and shading
    // work; lattice counts, seeds and repetition positions are untouched.
    const float lodAtten = 1.0f - 0.25f * std::clamp(q.lodFilter, 0.0f, 1.0f);
    const float detailX = std::clamp(q.geometryDetail * lodAtten, 0.25f, 2.0f);
    const float detailY = std::clamp(q.shadingDetail * lodAtten, 0.0f, 1.5f);
    const float octaves = static_cast<float>(std::clamp(
        q.noiseOctaves + (q.evaluationBudget > 1 ? 1 : 0), 1, 5));
    const float cand = q.pebbleCandidateRadius > 0 ? 1.0f : 0.0f;
    g.qualityParams = glm::vec4(detailX, detailY, octaves, cand);
    const float Lq = ProceduralSdfBounds::lipschitzBoundQ(g);
    // Signed coordinate frequency: positive = world, negative = local.
    const float coordFrequency =
        std::clamp(s.coordinateFrequency, 0.05f, 32.0f);
    const bool localSpace =
        s.coordinateSpace == ProceduralCoordinateSpace::Local;
    ProceduralDisplacementControls disp;
    disp.positiveGain = s.displacementPositive;
    disp.negativeGain = s.displacementNegative;
    disp.strength = s.displacementStrength;
    disp.detailScale = s.displacementDetailScale;
    disp.noiseIntensity = s.displacementNoiseIntensity;
    disp.scales = std::clamp(s.displacementScales, 1u, 4u);
    disp.influence = s.displacementInfluence;
    const float dispWord = static_cast<float>(
        packProceduralDisplacementWord(disp));
    g.lipParams = glm::vec4(Lq, 1.0f / Lq,
                            localSpace ? -coordFrequency : coordFrequency,
                            dispWord);
    glm::vec3 cellCounts(1.0f);
    glm::vec3 latticeOffset(0.0f);
    int cellBond = 0;
    bool cellWarp = true;
    const bool hasCell = ProceduralSdfBounds::cellLattice(
        g, cellCounts, cellBond, latticeOffset, cellWarp);
    const bool hasLatticeOffset =
        std::fabs(latticeOffset.x) > 1.0e-6f ||
        std::fabs(latticeOffset.y) > 1.0e-6f ||
        std::fabs(latticeOffset.z) > 1.0e-6f;
    const float cellFlags = static_cast<float>(
        (hasCell ? 8 : 0) | ((cellBond & 3) << 0) | (cellWarp ? 4 : 0) |
        (hasLatticeOffset ? 16 : 0));
    g.cellParams = glm::vec4(cellCounts, cellFlags);
    const float yawRad = glm::radians(s.coordinateYawDeg);
    g.cellOffset = glm::vec4(s.coordinateOrigin.x, s.coordinateOrigin.y,
                             s.coordinateOrigin.z, yawRad);
    (void)resolution;
    return g;
}

bool proceduralTextureSettingsEqual(const ProceduralTextureSettings& a,
                                    const ProceduralTextureSettings& b) {
    if (a.subtype != b.subtype || a.seed != b.seed) return false;
    const glm::vec3 ca[] = {a.primaryColor, a.secondaryColor, a.jointColor,
                            a.accentColor};
    const glm::vec3 cb[] = {b.primaryColor, b.secondaryColor, b.jointColor,
                            b.accentColor};
    for (int i = 0; i < 4; ++i)
        if (ca[i].x != cb[i].x || ca[i].y != cb[i].y || ca[i].z != cb[i].z)
            return false;
    const float af[] = {
        a.colorVariation, a.secondaryMix, a.jointTint, a.accentAmount,
        a.patternScale, a.patternAspect, a.jointWidth, a.jointDepth,
        a.detailScale, a.warp, a.erosion, a.bumpAmplitude,
        a.grainScale, a.porosity, a.crackAmount, a.mossAmount,
        a.strataScale, a.bevel, a.edgeWear, a.relief,
        a.roughness, a.shininess, a.metallic, a.wetness,
        a.aoStrength, a.microDetail, a.roughnessVariation, a.glaze,
        a.macroScale, a.fiberScale, a.cellJitter, a.hueJitter,
        a.primaryFraction, a.secondaryFraction, a.jointFraction, a.accentFraction,
        a.organicBlend, a.sdfRelief,
        a.coordinateFrequency, a.coordinateOrigin.x, a.coordinateOrigin.y,
        a.coordinateOrigin.z, a.coordinateYawDeg,
        a.displacementPositive, a.displacementNegative,
        a.displacementStrength, a.displacementDetailScale,
        a.displacementNoiseIntensity, a.displacementInfluence,
    };
    const float bf[] = {
        b.colorVariation, b.secondaryMix, b.jointTint, b.accentAmount,
        b.patternScale, b.patternAspect, b.jointWidth, b.jointDepth,
        b.detailScale, b.warp, b.erosion, b.bumpAmplitude,
        b.grainScale, b.porosity, b.crackAmount, b.mossAmount,
        b.strataScale, b.bevel, b.edgeWear, b.relief,
        b.roughness, b.shininess, b.metallic, b.wetness,
        b.aoStrength, b.microDetail, b.roughnessVariation, b.glaze,
        b.macroScale, b.fiberScale, b.cellJitter, b.hueJitter,
        b.primaryFraction, b.secondaryFraction, b.jointFraction, b.accentFraction,
        b.organicBlend, b.sdfRelief,
        b.coordinateFrequency, b.coordinateOrigin.x, b.coordinateOrigin.y,
        b.coordinateOrigin.z, b.coordinateYawDeg,
        b.displacementPositive, b.displacementNegative,
        b.displacementStrength, b.displacementDetailScale,
        b.displacementNoiseIntensity, b.displacementInfluence,
    };
    for (size_t i = 0; i < sizeof(af) / sizeof(af[0]); ++i)
        if (af[i] != bf[i]) return false;
    return a.sdfEnabled == b.sdfEnabled && a.technique == b.technique &&
           a.coordinateSpace == b.coordinateSpace &&
           a.displacementScales == b.displacementScales;
}
