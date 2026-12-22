// CPU validation for the per-texture procedural material model, catalogue and
// brushIndex MSB encoding. No Vulkan device is required; GPU generation and
// scene integration are exercised by scripts/test_procedural_materials.sh.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

#include "src/geometry/procedural/ProceduralCompositionTechnique.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureDocument.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/geometry/procedural/ProceduralTextureSettings.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/types/GraphicsQuality.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/app/commands/GraphicsSettingsCommand.hpp"
#include "src/geometry/procedural/gpu_types/ProceduralTextureParamsGpu.hpp"

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool condition, const std::string& what) {
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
    }
}

bool finite3(const glm::vec3& v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool close(float a, float b, float eps = 1.0e-4f) {
    return std::fabs(a - b) <= eps;
}

}  // namespace

int main() {
    // GPU record layout parity.
    check(sizeof(ProceduralTextureParamsGpu) == 288, "params GPU size 288");
    check(offsetof(ProceduralTextureParamsGpu, header) == 0, "header offset");
    check(offsetof(ProceduralTextureParamsGpu, colorA) == 16, "colorA offset");
    check(offsetof(ProceduralTextureParamsGpu, extraA) == 176, "extraA offset");
    check(offsetof(ProceduralTextureParamsGpu, componentA) == 192, "componentA offset");
    check(offsetof(ProceduralTextureParamsGpu, componentB) == 208, "componentB offset");
    check(offsetof(ProceduralTextureParamsGpu, qualityParams) == 224, "qualityParams offset");
    check(offsetof(ProceduralTextureParamsGpu, lipParams) == 240, "lipParams offset");
    check(offsetof(ProceduralTextureParamsGpu, cellParams) == 256, "cellParams offset");
    check(offsetof(ProceduralTextureParamsGpu, cellOffset) == 272, "cellOffset offset");

    // Brush-index MSB encoding: loaded indices stay non-negative, procedural
    // counterparts set bit 31 while preserving the low-bit base index.
    check(!isProceduralBrush(57), "loaded brush 57 is not procedural");
    check(makeProceduralBrush(57) == static_cast<int>(0x80000039u),
          "procedural brush 57 sets MSB");
    check(isProceduralBrush(makeProceduralBrush(57)),
          "procedural brush 57 detected");
    check(brushBaseIndex(makeProceduralBrush(57)) == 57,
          "procedural brush base round-trips");
    check(isValidBrush(makeProceduralBrush(57)),
          "procedural negative brush is valid");
    check(isValidBrush(0) && isValidBrush(255), "loaded brushes valid");
    check(!isValidBrush(DISCARD_BRUSH_INDEX), "discard sentinel invalid");
    check(!isProceduralBrush(DISCARD_BRUSH_INDEX),
          "discard sentinel not misread as procedural");
    check(kProceduralBrushMapOffset >= 1024u &&
              kProceduralBrushMapOffset + kProceduralTextureBaseCount <
                  kProceduralBrushMapOffset * 2u,
          "BrushMap procedural range is disjoint from low brushes");

    // Family/subtype tables cover every material family.
    check(kProceduralTextureFamilyCount == 13, "13 material families");
    for (uint32_t f = 0; f < kProceduralTextureFamilyCount; ++f) {
        const auto family = static_cast<ProceduralTextureFamily>(f);
        const char* fname = proceduralTextureFamilyName(family);
        check(fname != nullptr && std::string(fname) != "Unknown",
              "family name present");
        const uint32_t count = proceduralTextureSubtypeCount(family);
        check(count >= 5, "family has multiple material subtypes");
        for (uint32_t s = 0; s < count; ++s) {
            const char* sname = proceduralTextureSubtypeName(family, s);
            check(sname != nullptr && std::string(sname) != "Unknown",
                  "subtype name present");
        }
        check(std::string(proceduralTextureSubtypeName(family, count)) ==
                  "Unknown",
              "out-of-range subtype is Unknown");
    }

    // The catalogue implements all 113 source textures and every profile maps
    // to a valid family/subtype with finite, usable defaults.
    check(kProceduralTextureBaseCount == 113, "113 source textures");
    std::set<std::string> names;
    for (uint32_t base = 0; base < kProceduralTextureBaseCount; ++base) {
        const ProceduralTextureInfo* info = proceduralTextureInfo(base);
        check(info != nullptr, "catalogue entry exists");
        if (!info) continue;
        check(info->name != nullptr && info->name[0] != '\0',
              "catalogue name non-empty");
        check(names.insert(info->name).second, "catalogue name unique");
        check(info->family != ProceduralTextureFamily::Count,
              "catalogue family valid");
        check(info->defaultSubtype <
                  proceduralTextureSubtypeCount(info->family),
              "catalogue default subtype valid");
        check(std::string(proceduralTextureMaterialName(base)) == info->name,
              "material name lookup matches catalogue");

        ProceduralTextureSettings s;
        resetProceduralTextureSettings(base, s);
        check(s.subtype == info->defaultSubtype, "default subtype matches");
        check(finite3(s.primaryColor) && finite3(s.secondaryColor) &&
                  finite3(s.jointColor) && finite3(s.accentColor),
              "default colours finite");
        check(std::isfinite(s.colorVariation) && std::isfinite(s.secondaryMix) &&
                  std::isfinite(s.jointTint) && std::isfinite(s.accentAmount),
              "colour controls finite");
        check(s.patternScale >= 1.0f && s.patternAspect > 0.0f &&
                  s.jointWidth > 0.0f && s.jointDepth >= 0.0f,
              "pattern controls usable");
        check(s.detailScale > 0.0f && s.grainScale > 0.0f &&
                  s.strataScale > 0.0f && s.fiberScale > 0.0f,
              "detail frequencies positive");
        check(s.roughness >= 0.02f && s.roughness <= 1.0f,
              "roughness in range");
        check(s.shininess >= 0.0f && s.metallic >= 0.0f && s.wetness >= 0.0f &&
                  s.glaze >= 0.0f && s.porosity >= 0.0f && s.crackAmount >= 0.0f &&
                  s.mossAmount >= 0.0f && s.erosion >= 0.0f,
              "surface controls in range");
        check(std::isfinite(s.aoStrength) && std::isfinite(s.microDetail) &&
                  std::isfinite(s.roughnessVariation) && std::isfinite(s.macroScale) &&
                  std::isfinite(s.cellJitter) && std::isfinite(s.hueJitter),
              "extra controls finite");
        check(s.seed != 0, "deterministic seed set");
        const float pctSum = s.primaryFraction + s.secondaryFraction +
                             s.jointFraction + s.accentFraction;
        check(s.primaryFraction > 0.0f && s.secondaryFraction > 0.0f &&
                  s.jointFraction > 0.0f && s.accentFraction > 0.0f &&
                  pctSum > 0.0f,
              "component percentages valid");
        check(s.organicBlend >= 0.0f && s.organicBlend <= 1.0f,
              "organic blend in range");
        check(std::isfinite(s.sdfRelief) && s.sdfRelief >= 0.0f,
              "3D SDF relief finite");
        check(s.sdfEnabled, "3D SDF material enabled by default");
        check(static_cast<uint32_t>(s.technique) <
                  kProceduralCompositionTechniqueCount,
              "composition technique valid");
    }
    check(std::string(proceduralCompositionTechniqueName(
              ProceduralCompositionTechnique::Union)) == "Union of SDFs",
          "union technique name");
    check(std::string(proceduralCompositionTechniqueName(
              ProceduralCompositionTechnique::Intersection)) ==
              "Intersection of SDFs",
          "intersection technique name");
    check(std::string(proceduralCompositionTechniqueName(
              ProceduralCompositionTechnique::SurfaceShift)) ==
              "Surface Shift",
          "surface shift technique name");
    {
        ProceduralTextureSettings sand;
        resetProceduralTextureSettings(8, sand);  // Sand_007 dune ripples
        check(sand.technique == ProceduralCompositionTechnique::SurfaceShift,
              "dune sand uses surface shift");
        ProceduralTextureSettings azulejo;
        resetProceduralTextureSettings(110, azulejo);  // Azulejos_003
        check(azulejo.technique == ProceduralCompositionTechnique::Intersection,
              "azulejo tile uses pattern intersection");
        ProceduralTextureSettings gravel;
        resetProceduralTextureSettings(49, gravel);  // Pebbles_005
        check(gravel.technique == ProceduralCompositionTechnique::Union,
              "pebbles use SDF union");
        check(gravel.wetness > 0.0f, "wet pebbles carry water/wetness");
        ProceduralTextureSettings mud;
        resetProceduralTextureSettings(70, mud);  // Mud_001 wet cracking mud
        check(mud.wetness > 0.0f, "wet cracking mud carries water/wetness");
    }
    check(proceduralTextureInfo(kProceduralTextureBaseCount) == nullptr,
          "out-of-range catalogue entry is null");

    // Known source mappings (keep in sync with SceneMaterialTable order).
    const struct {
        uint32_t base;
        const char* name;
        ProceduralTextureFamily family;
        uint32_t subtype;
    } expected[] = {
        {0, "Wall_Stone_010", ProceduralTextureFamily::Masonry, 0},
        {3, "Grass_001", ProceduralTextureFamily::Grass, 0},
        {4, "Lava_005", ProceduralTextureFamily::Organic, 4},
        {7, "Rough_rock_021", ProceduralTextureFamily::Rock, 0},
        {8, "Sand_007", ProceduralTextureFamily::Sand, 0},
        {29, "Bark_006", ProceduralTextureFamily::Bark, 0},
        {35, "Stylized_Roof_Tiles_001", ProceduralTextureFamily::Tile, 2},
        {49, "Pebbles_005", ProceduralTextureFamily::Gravel, 0},
        {57, "Pavement_Brick_001", ProceduralTextureFamily::Masonry, 2},
        {66, "Dirt_006", ProceduralTextureFamily::Ground, 1},
        {70, "Mud_001", ProceduralTextureFamily::Mud, 1},
        {78, "Roof_Tiles_Terracotta_007", ProceduralTextureFamily::Tile, 3},
        {90, "Wall_Plaster_001", ProceduralTextureFamily::Coating, 0},
        {103, "Stone_Tiles_004", ProceduralTextureFamily::Masonry, 0},
        {112, "Azulejos_002", ProceduralTextureFamily::Tile, 7},
        {6, "Linoleum_Floor_001", ProceduralTextureFamily::Coating, 4},
        {12, "Concrete_Blocks_013", ProceduralTextureFamily::Masonry, 10},
        {42, "Wood_012_Tiles", ProceduralTextureFamily::Wood, 8},
        {88, "Metal_Alien_001", ProceduralTextureFamily::Organic, 1},
        {100, "Tiles_Stone_006", ProceduralTextureFamily::Tile, 0},
        {104, "Tiles_028", ProceduralTextureFamily::Tile, 12},
        {109, "Tiles_015", ProceduralTextureFamily::Tile, 7},
    };
    for (const auto& e : expected) {
        const ProceduralTextureInfo* info = proceduralTextureInfo(e.base);
        check(info && std::string(info->name) == e.name &&
                  info->family == e.family && info->defaultSubtype == e.subtype,
              std::string("catalogue mapping for ") + e.name);
    }

    // Packing mirrors every editable field into the std430 record.
    ProceduralTextureSettings s;
    resetProceduralTextureSettings(57, s);
    s.subtype = 3;
    s.seed = 12345;
    s.primaryColor = glm::vec3(0.11f, 0.22f, 0.33f);
    s.secondaryColor = glm::vec3(0.44f, 0.55f, 0.66f);
    s.jointColor = glm::vec3(0.07f, 0.08f, 0.09f);
    s.accentColor = glm::vec3(0.21f, 0.31f, 0.41f);
    s.colorVariation = 0.25f;
    s.secondaryMix = 0.35f;
    s.jointTint = 0.45f;
    s.accentAmount = 0.55f;
    s.patternScale = 7.5f;
    s.patternAspect = 1.75f;
    s.jointWidth = 0.09f;
    s.jointDepth = 0.81f;
    s.detailScale = 6.5f;
    s.warp = 0.27f;
    s.erosion = 0.33f;
    s.bumpAmplitude = 1.4f;
    s.grainScale = 23.0f;
    s.porosity = 0.42f;
    s.crackAmount = 0.52f;
    s.mossAmount = 0.62f;
    s.strataScale = 9.0f;
    s.bevel = 0.71f;
    s.edgeWear = 0.39f;
    s.relief = 0.84f;
    s.roughness = 0.48f;
    s.shininess = 0.66f;
    s.metallic = 0.12f;
    s.wetness = 0.23f;
    s.aoStrength = 0.74f;
    s.microDetail = 0.85f;
    s.roughnessVariation = 0.46f;
    s.glaze = 0.37f;
    s.macroScale = 2.25f;
    s.fiberScale = 13.0f;
    s.cellJitter = 0.61f;
    s.hueJitter = 0.49f;
    s.primaryFraction = 51.0f;
    s.secondaryFraction = 22.0f;
    s.jointFraction = 17.0f;
    s.accentFraction = 10.0f;
    s.organicBlend = 0.77f;
    s.sdfRelief = 1.35f;
    s.sdfEnabled = false;
    s.technique = ProceduralCompositionTechnique::Intersection;
    const ProceduralTextureParamsGpu g =
        packProceduralTextureParameters(57, s, 1024);
    check(g.header.x == 57 && g.header.y == 6 && g.header.z == 3 &&
              g.header.w == 12345,
          "header packs base/family/subtype/seed");
    check(close(g.colorA.w, 0.25f) && close(g.colorB.w, 0.35f) &&
              close(g.colorC.w, 0.45f) && close(g.colorD.w, 0.55f),
          "colour controls pack");
    check(g.shapeA == glm::vec4(7.5f, 1.75f, 0.09f, 0.81f),
          "junction/pattern controls pack");
    check(close(g.shapeB.z, 0.33f) && close(g.shapeB.w, 1.4f),
          "erosion/bump pack");
    check(close(g.surfaceA.x, 0.48f) && close(g.surfaceA.y, 0.66f) &&
              close(g.surfaceA.z, 0.12f) && close(g.surfaceA.w, 0.23f),
          "surface response packs");
    check(close(g.extraA.x, 2.25f) && close(g.extraA.y, 13.0f) &&
              close(g.extraA.z, 0.61f) && close(g.extraA.w, 0.49f),
          "extra controls pack");
    check(close(g.componentA.x, 51.0f) && close(g.componentA.y, 22.0f) &&
              close(g.componentA.z, 17.0f) && close(g.componentA.w, 10.0f),
          "component percentages pack");
    check(close(g.componentB.x, 0.77f) && close(g.componentB.y, 1.35f) &&
              close(g.componentB.z, 1.0f) && close(g.componentB.w, 0.0f),
          "component organic/relief/technique/enabled pack");
    check(g.qualityParams.z >= 1.0f && g.qualityParams.z <= 5.0f &&
              (close(g.qualityParams.w, 0.0f) || close(g.qualityParams.w, 1.0f)),
          "default quality payload packs octaves/candidate radius");
    check(std::isfinite(g.lipParams.x) && g.lipParams.x > 0.0f &&
              std::isfinite(g.lipParams.y) &&
              close(g.lipParams.x * g.lipParams.y, 1.0f, 1.0e-4f),
          "conservative Lipschitz payload packs L and 1/L");
    ProceduralSdfSettings ultra =
        ProceduralSdfSettings::preset(ProceduralSdfQuality::UltraQuality);
    ProceduralTextureParamsGpu gu =
        packProceduralTextureParameters(57, s, 1024, &ultra);
    check(close(gu.qualityParams.z, 5.0f) &&
              close(gu.qualityParams.w, 1.0f),
          "quality preset overrides octave/candidate payload");
    ProceduralSdfSettings perf =
        ProceduralSdfSettings::preset(ProceduralSdfQuality::Performance);
    ProceduralTextureParamsGpu gp =
        packProceduralTextureParameters(57, s, 1024, &perf);
    check(gp.qualityParams.x < gu.qualityParams.x &&
              gp.qualityParams.y < gu.qualityParams.y,
          "quality presets reduce detail/shading multipliers");
    check(std::string(proceduralSdfQualityName(
              ProceduralSdfQuality::HighQuality)) == "High Quality",
          "quality preset display name");

    check(proceduralTextureSettingsEqual(s, s),
          "settings equality reflexive");
    ProceduralTextureSettings changed = s;
    changed.jointDepth += 0.1f;
    check(!proceduralTextureSettingsEqual(s, changed),
          "settings equality detects edit");
    ProceduralTextureSettings changedTechnique = s;
    changedTechnique.technique = ProceduralCompositionTechnique::Union;
    check(!proceduralTextureSettingsEqual(s, changedTechnique),
          "settings equality detects composition technique edit");
    ProceduralTextureSettings reset;
    resetProceduralTextureSettings(57, reset);
    check(reset.subtype == 2 && reset.seed != 0,
          "reset restores catalogue defaults");
    {
        const ProceduralTextureDocument& document =
            ProceduralTextureDocument::builtin();
        std::string docError;
        check(document.entries.size() == kProceduralTextureBaseCount,
              ".vkprocedural loads all 113 procedural texture entries");
        check(document.validate(&docError),
              ".vkprocedural validates: " + docError);
        const ProceduralTextureEntry* entry = document.find(57);
        check(entry != nullptr && entry->name == "Pavement_Brick_001" &&
                  proceduralTextureSettingsEqual(reset, entry->settings),
              "reset reads every procedural variable from .vkprocedural");
        const std::string text = document.serialize();
        check(text.find("\"primaryColor\"") != std::string::npos &&
                  text.find("\"patternScale\"") != std::string::npos &&
                  text.find("\"roughness\"") != std::string::npos &&
                  text.find("\"primaryFraction\"") != std::string::npos &&
                  text.find("\"sdfRelief\"") != std::string::npos &&
                  text.find("\"sdfEnabled\"") != std::string::npos &&
                  text.find("\"technique\"") != std::string::npos,
              ".vkprocedural serializes all procedural variable groups");
        ProceduralTextureDocument round;
        check(round.deserialize(text, &docError) &&
                  round.entries.size() == document.entries.size() &&
                  round.serialize() == text,
              ".vkprocedural canonical round-trip");
    }

    // Graphics presets: Minimal ray-marches the flat base octree surface;
    // Maximum restores tessellation, true displacement and live 3D SDF CSG.
    {
        Settings defaults;
        check(!defaults.tessellationEnabled && !defaults.displacementEnabled,
              "default settings keep the primary march flat");
        Settings preset;
        preset.tessellationEnabled = true;
        preset.displacementEnabled = true;
        preset.enableShadows = true;
        preset.enableReflections = true;
        preset.enableRefractions = true;
        preset.diffuseGIEnabled = true;
        GraphicsSettingsCommand(GraphicsQuality::Minimal).execute(preset);
        check(!preset.tessellationEnabled && !preset.displacementEnabled,
              "Minimal preset ray-marches a flat base surface");
        check(!preset.enableShadows && !preset.enableReflections &&
                  !preset.enableRefractions && !preset.diffuseGIEnabled,
              "Minimal preset disables secondary ray-march gates");
        GraphicsSettingsCommand(GraphicsQuality::Maximum).execute(preset);
        check(preset.tessellationEnabled && preset.displacementEnabled,
              "Maximum preset restores tessellation and true displacement");
        check(preset.enableShadows && preset.enableReflections &&
                  preset.enableRefractions && preset.diffuseGIEnabled,
              "Maximum preset enables secondary ray-march gates");
    }

    if (g_failures == 0) {
        std::printf("ok: procedural texture CPU test (%d checks, 0 failures)\n",
                    g_checks);
        return 0;
    }
    std::fprintf(stderr, "FAILED: %d/%d checks failed\n", g_failures, g_checks);
    return 1;
}
