#include "ProceduralTextureSettings.hpp"

#include <algorithm>
#include <cstring>
#include <string>

#include "ProceduralTextureCatalog.hpp"
#include "ProceduralTextureFamily.hpp"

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
        s.crackAmount = 0.75f; s.wetness = 0.0f; s.roughness = 0.94f;
        s.relief = 0.95f; s.cellJitter = 0.55f; s.hueJitter = 0.25f;
    } else if (std::strcmp(name, "Mud_Rocks_001") == 0) {
        setColors(s, {0.20f, 0.17f, 0.13f}, {0.38f, 0.33f, 0.26f},
                  {0.06f, 0.05f, 0.04f}, {0.48f, 0.43f, 0.36f});
        s.patternScale = 5.0f; s.jointWidth = 0.08f; s.jointDepth = 0.65f;
        s.roughness = 0.88f; s.relief = 1.0f; s.hueJitter = 0.35f;
        s.wetness = 0.15f;
    } else if (std::strcmp(name, "Pebbles_005") == 0) {
        setColors(s, {0.22f, 0.26f, 0.32f}, {0.48f, 0.53f, 0.60f},
                  {0.035f, 0.04f, 0.05f}, {0.72f, 0.66f, 0.55f});
        s.patternScale = 7.5f; s.patternAspect = 1.0f;
        s.jointWidth = 0.10f; s.jointDepth = 0.65f; s.bevel = 0.55f;
        s.hueJitter = 0.65f; s.colorVariation = 0.55f;
        s.roughness = 0.78f; s.relief = 1.05f; s.accentAmount = 0.55f;
        s.cellJitter = 0.80f;
    } else if (std::strcmp(name, "Pebbles_006") == 0) {
        setColors(s, {0.38f, 0.40f, 0.40f}, {0.68f, 0.69f, 0.69f},
                  {0.10f, 0.11f, 0.11f}, {0.52f, 0.54f, 0.53f});
        s.patternScale = 10.0f; s.jointWidth = 0.10f;
        s.jointDepth = 0.55f; s.bevel = 0.20f; s.cellJitter = 0.80f;
        s.hueJitter = 0.35f; s.roughness = 0.84f;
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
        setColors(s, {0.15f, 0.16f, 0.17f}, {0.30f, 0.32f, 0.34f},
                  {0.035f, 0.04f, 0.04f}, {0.24f, 0.25f, 0.26f});
        s.patternScale = 2.0f; s.roughness = 0.50f;
        s.metallic = 0.65f; s.accentAmount = 0.15f;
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

    applyAuthoredTextureOverrides(s, name);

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

}  // namespace

void resetProceduralTextureSettings(uint32_t baseIndex,
                                    ProceduralTextureSettings& settings) {
    settings = ProceduralTextureSettings{};
    const ProceduralTextureInfo* info = proceduralTextureInfo(baseIndex);
    if (!info) {
        settings.seed = 1337u + baseIndex * 7919u;
        return;
    }
    const char* name = info->name;
    applyFamilyDefaults(settings, info->family, info->defaultSubtype,
                        baseIndex, name);

    // Small name-driven tweaks.
    if (hasToken(name, "Wet")) {
        settings.wetness = std::max(settings.wetness, 0.65f);
        settings.roughness = std::min(settings.roughness, 0.55f);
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

ProceduralTextureParamsGpu packProceduralTextureParameters(
    uint32_t baseIndex, const ProceduralTextureSettings& s,
    uint32_t resolution) {
    ProceduralTextureParamsGpu g{};
    const ProceduralTextureInfo* info = proceduralTextureInfo(baseIndex);
    const uint32_t family = info
        ? static_cast<uint32_t>(info->family)
        : static_cast<uint32_t>(ProceduralTextureFamily::Ground);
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
    g.componentB = glm::vec4(s.organicBlend, s.sdfRelief, 0.0f,
                             s.sdfEnabled ? 1.0f : 0.0f);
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
    };
    for (size_t i = 0; i < sizeof(af) / sizeof(af[0]); ++i)
        if (af[i] != bf[i]) return false;
    return a.sdfEnabled == b.sdfEnabled;
}
