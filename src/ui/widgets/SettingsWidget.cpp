#include "src/ui/widgets/SettingsWidget.hpp"
#include "src/core/theme/ImGuiTheme.hpp"
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/world/weather/AtmosphereSettings.hpp"
#include "src/world/weather/CloudSettings.hpp"
#include "src/world/weather/SkySettings.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/render/gpu/includes/debug/DebugMode.hpp"
#include "src/render/mapping/SurfaceMappingManager.hpp"
#include "src/core/types/SurfaceMappingMode.hpp"
#include <algorithm>
#include <vector>

SettingsWidget::SettingsWidget(Settings& settingsRef,
                               AtmosphereSettings* atmosphereRef,
                               CloudSettings* cloudsRef,
                               SkySettings* skyRef,
                               SurfaceMappingManager* mappingRef,
                               SettingsDocument* documentRef)
    : Widget("Renderer Settings", WidgetCategory::Rendering, u8"\uf013"),
      settings(settingsRef),
      atmosphere(atmosphereRef),
      clouds(cloudsRef),
      sky(skyRef),
      surfaceMapping(mappingRef),
      document(documentRef) {
    open_ = false;
}

void SettingsWidget::resetToDefaults() {
    settings.resetToDefaults();
    ImGuiTheme::apply(settings.uiTheme);
}

namespace {
// Full-width controls line up with the shared column packer.
constexpr float kSettingsColWidth = ImGuiComponents::kColumnWidth;
} // namespace

void SettingsWidget::render() {
    // Resizable. Only the horizontal scrollbar is kept: vertical overflow is
    // handled by flowing sections into new columns, and the mouse wheel never
    // scrolls vertically (NoScrollWithMouse).
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    // ---- Sections: each must be self-contained (header + controls) so it can
    // ---- be moved as a whole into another column when the current one fills up.
    // ---- Order is deliberate: everyday render controls first, advanced/debug
    // ---- last. Tiny related groups are merged (Display & Performance, Input)
    // ---- so every block stays similarly sized and columns pack without big
    // ---- empty gaps.
    std::vector<ColumnSection> sections;
    sections.reserve(16);

    // 0: Rendering (core toggles — most used)
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Rendering");
        ImGuiComponents::ColSeparator();
        // Grass representation selector: SDF repetition (default), bladed
        // tufts + impostors, or none.
        {
            const char* kGrassModes[] = { "Bladed", "None", "SDF Repetition" };
            int grassMode = static_cast<int>(settings.grassMode);
            ImGuiComponents::FieldLabel("Grass", "Grass representation selector");
            ImGui::SetNextItemWidth(kSettingsColWidth);
            if (ImGui::Combo("##GrassMode", &grassMode, kGrassModes, 3)) {
                settings.grassMode = static_cast<Settings::GrassMode>(grassMode);
            }
            ImGuiComponents::TooltipOnHover("Grass representation:\n"
                           "  SDF Repetition = wind-reactive SDF grass, flowers and\n"
                           "                   small plants repeated inside each biome\n"
                           "  Bladed         = triangle blade tufts + impostors\n"
                           "  None           = no grass\n"
                           "Default and Maximum use SDF Repetition; Minimal selects None.");
        }
        if (ImGui::CollapsingHeader("SDF Vegetation")) {
            ImGui::Checkbox("SDF Leaves", &settings.sdfVegetation.sdfLeaves);
            ImGuiComponents::TooltipOnHover("Render tree crowns as wind-reactive SDF leaf\n"
                           "clusters repeated in 3D instead of leaf cards.");
            ImGuiComponents::SliderFloatField("Patch Size", &settings.sdfVegetation.patchSize,
                0.5f, 12.0f, "%.2f m",
                "Grass patch footprint. Each patch repeats a ~0.8 m world-space\n"
                "plant cell grid (grass, flowers, small plants) in SDF.");
            ImGuiComponents::SliderFloatField("Grass Height", &settings.sdfVegetation.heightScale,
                0.35f, 1.0f, "%.2f",
                "Grass height scale relative to the patch cell size.");
            ImGuiComponents::SliderFloatField("Coverage", &settings.sdfVegetation.density,
                0.0f, 1.0f, "%.2f", "Fraction of repeated cells carrying a plant.");
            ImGuiComponents::SliderFloatField("Wind Response", &settings.sdfVegetation.windResponse,
                0.0f, 1.5f, "%.2f", "Multiplier on wind-field lean.");
            ImGuiComponents::SliderFloatField("Flowers", &settings.sdfVegetation.flowerProbability,
                0.0f, 0.5f, "%.2f", "Probability a populated cell becomes a flower.");
            ImGuiComponents::SliderFloatField("Small Plants",
                &settings.sdfVegetation.smallPlantProbability,
                0.0f, 0.5f, "%.2f", "Probability a populated cell becomes a small broad-leaf plant.");
            ImGuiComponents::SliderFloatField("Leaf Density", &settings.sdfVegetation.leafDensity,
                0.0f, 1.0f, "%.2f", "Fraction of SDF leaf cells filled.");
            ImGuiComponents::SliderFloatField("Leaf Wind",
                &settings.sdfVegetation.leafWindResponse,
                0.0f, 1.5f, "%.2f", "Multiplier on SDF leaf-cluster sway and flutter.");
        }
        ImGuiComponents::SliderIntField("Raycast Pixel Size", &settings.raycastPixelSize, 1, 8, "%d px",
                "SDF and sky-cloud raymarchers cast one ray per NxN screen-pixel\n"
                "block (block center): 1 = one ray per pixel, 2 = 2x2 pixelation\n"
                "(Maximum reference), 4 = 4x4 (Minimal/startup default), up to\n"
                "8x8. Higher = more pixelated and cheaper.");
        // SDF march tiers (perf report 25 M12): step budget + smoke resolve
        // samples. Maximum keeps 64/12; Minimal (the startup default) 32/6.
        // Streams through SdfParamsUBO (no idle, no rebuild), unlike the
        // texture-array tier below it.
        if (ImGuiComponents::SliderIntField("SDF Max Steps", &settings.sdfMaxSteps, 16, 256, "%d steps",
                "SDF march step budget (shader hard-caps at 256). 64 = reference\n"
                "(Maximum), 32 = Minimal tier. Lower = cheaper and coarser.")) {
            if (settings.sdfMaxSteps < 16) settings.sdfMaxSteps = 16;
            if (settings.sdfMaxSteps > 256) settings.sdfMaxSteps = 256;
        }
        if (ImGuiComponents::SliderIntField("SDF Smoke Samples", &settings.sdfSmokeSamples, 4, 12, "%d",
                "Phase-B smoke resolve samples across the measured thickness.\n"
                "12 = reference (Maximum), 6 = Minimal tier. Thin smoke costs\n"
                "thin samples; the shader loop keeps trip count 12 with a break.")) {
            if (settings.sdfSmokeSamples < 4) settings.sdfSmokeSamples = 4;
            if (settings.sdfSmokeSamples > 12) settings.sdfSmokeSamples = 12;
        }
        ImGui::Checkbox("Ray Marching", &settings.rayMarchingEnabled);
        ImGuiComponents::TooltipOnHover("Master gate for the generic SDF raymarcher\n"
                       "(fire, smoke) and its grass shadows.\n"
                       "Off = cleared SDF targets (Minimal preset disables it).\n"
                       "The sky cloud raymarch has its own Volumetric Clouds toggle.");
        // Wind-trail particles (WindRenderer): GPU particles advected by the
        // shared wind field, drawing fading 2 s trails. Trail duration/color/
        // width and the wind parameters live in the Wind Trails widget.
        // toggled; the simulation stops/resumes on the next frame
        ImGuiComponents::CheckboxField("Wind Trails",
                &settings.windParticlesEnabled,
                "GPU particles advected by the shared wind field, each leaving a\n"
                "fading world-space trail. A particle that leaves the view frustum\n"
                "respawns at a random point inside it. Configure count/duration/\n"
                "color/width and the wind parameters in the Wind Trails widget.");
        // Raymarched wind-velocity isosurface (WindRaymarchRenderer).
        // toggled; the overlay appears on the next frame
        ImGuiComponents::CheckboxField("Wind Raymarch",
                &settings.windRaymarchEnabled,
                "Raymarches the shared wind field and renders the shape where the\n"
                "wind speed equals a target velocity. The target and march quality\n"
                "live in the Wind widget (Raymarch Surface).");
        ImGuiComponents::FieldLabel("Vegetation render scale", "Offscreen vegetation resolution");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Vegetation render scale", &settings.vegetationRenderScale, 0.25f, 1.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Vegetation offscreen targets render at this fraction of the swapchain size\n"
                       "(1.0 = full resolution). Leaf detail is leaf-scale, so 0.5 on dense scenes\n"
                       "cuts the shaded vegetation pixels 4x; the composite upsamples the color and\n"
                       "takes the closest of the 2x2 depth taps for the occlusion test.\n"
                       "Applied immediately (one device idle on the frame it changes).");
        ImGuiComponents::FieldLabel("Texture array size", "Material texture-array resolution (px per layer)");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        {
            const char* kTextureSizeItems[] = { "512", "1024", "2048" };
            int sizeIdx = (settings.textureArraySize >= 2048) ? 2
                        : (settings.textureArraySize >= 1024 ? 1 : 0);
            if (ImGui::Combo("##Texture array size", &sizeIdx, kTextureSizeItems, 3)) {
                settings.textureArraySize = (sizeIdx == 2) ? 2048 : (sizeIdx == 1 ? 1024 : 512);
            }
        }
        ImGuiComponents::TooltipOnHover("Resolution of the five material texture arrays (albedo, normal, bump,\n"
                       "roughness, ao). 1024 is ~750 MB of device memory with the content-sized\n"
                       "layer count; 512 quarters it (sources are box-filtered down).\n"
                       "Changing it rebuilds the arrays: one device idle, then a full re-upload\n"
                       "and mixer refresh, so expect a brief hitch on that frame.");
        ImGui::Checkbox("Enable Normal Mapping", &settings.normalMappingEnabled);
        ImGuiComponents::TooltipOnHover("Globally enable/disable normal mapping (normal maps still needed in textures)");
        ImGui::Checkbox("Enable Roughness", &settings.roughnessEnabled);
        ImGuiComponents::TooltipOnHover("Globally enable/disable roughness map influence on specular");
        ImGui::Checkbox("Enable Ambient Occlusion", &settings.aoEnabled);
        ImGuiComponents::TooltipOnHover("Globally enable/disable ambient occlusion mapping");
    });

    // 4: Display & Performance (merged: presentation controls in one place)
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Display & Performance");
        ImGuiComponents::ColSeparator();
        if (ImGui::Button("Reset to Defaults")) {
            resetToDefaults();
        }
        if (document) {
            ImGui::SameLine();
            if (ImGui::Button("Save .vksettings")) {
                document->captureFrom(settings, document->graphicsMode);
                std::string saveError;
                if (document->save(&saveError)) {
                    documentStatus = "Saved " + document->sourcePath;
                } else {
                    documentStatus = "Save failed: " + saveError;
                }
            }
            ImGui::SameLine();
            if (ImGui::Button("Reload .vksettings")) {
                SettingsDocument loaded;
                std::string loadError;
                bool ok = !document->sourcePath.empty()
                    ? loaded.loadFromFile(document->sourcePath, &loadError)
                    : false;
                if (!ok && document->sourcePath.empty()) {
                    loaded = SettingsDocument::loadActive(&loadError);
                    ok = true;
                }
                if (ok) {
                    *document = loaded;
                    document->applyTo(settings);
                    ImGuiTheme::apply(settings.uiTheme);
                    documentStatus = "Loaded " + document->sourcePath;
                } else {
                    documentStatus = "Load failed: " + loadError;
                }
            }
            if (!document->sourcePath.empty())
                ImGui::TextDisabled("Document: %s (mode: %s)",
                                    document->sourcePath.c_str(),
                                    document->graphicsMode.c_str());
            if (!documentStatus.empty())
                ImGui::TextDisabled("%s", documentStatus.c_str());
        }
    });

    // 5: Lighting & Shadows (direct shadow + the global secondary-ray gates)
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Lighting & Shadows");
        ImGuiComponents::ColSeparator();
        // Applied by MyApp on the next frame (start/stop the server there).
        ImGuiComponents::CheckboxField("Serve This Scene", &settings.serveScene,
            "Start a SceneServer bound to this application's live scene: the bundled web\n"
            "viewer and engine clients in --remote mode receive the chunk ladder plus every\n"
            "live octree edit (same protocol as bin/server).");
        if (settings.serveScene) {
            ImGui::SetNextItemWidth(120.0f);
            ImGui::InputInt("Server Port", &settings.serveScenePort);
            settings.serveScenePort = std::clamp(settings.serveScenePort, 1024, 65535);
        }

        ImGui::Checkbox("Enable Shadows", &settings.enableShadows);
        ImGuiComponents::TooltipOnHover(
            "Globally enable or disable SDF-raymarched directional shadows. Each "
            "shadow ray inherits the primary hit's exact octree LOD.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Shadow Softness", &settings.shadowSoftness,
                           0.0f, 32.0f, "%.2f");
        ImGuiComponents::TooltipOnHover(
            "SDF soft-shadow penumbra factor k. 0 = hard shadows; visibility is "
            "min(visibility, k * fieldDistance / rayDistance).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Shadow Max Distance", &settings.shadowMaxDistance,
                           0.0f, 16384.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover(
            "Maximum shadow-ray length. 0 uses the camera far plane. Shorter rays "
            "reduce cost for terrain-scale shadows.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("##Shadow Max Steps", &settings.shadowMaxSteps,
                         1, 256, "%d");
        ImGuiComponents::TooltipOnHover(
            "Hard early-out step budget per shadow ray (shader cap 256).");

        // ── Global secondary-ray gates ────────────────────────────────────
        // Off suppresses the ray march itself, not just the visual result.
        ImGui::Checkbox("Enable Reflections", &settings.enableReflections);
        ImGuiComponents::TooltipOnHover(
            "Global reflection gate. Off: the water mirror lobe is not ray "
            "marched and the solid environment reflection is skipped, so the "
            "secondary reflection cost disappears. Per-layer Reflection "
            "Strength/Enable still apply when this is on.");
        ImGui::Checkbox("Enable Refractions", &settings.enableRefractions);
        ImGuiComponents::TooltipOnHover(
            "Global refraction gate. Off: the water refraction/bed lobe is not "
            "ray marched; the surface keeps its authored tint plus whatever "
            "reflection is enabled. Per-layer refraction settings still apply "
            "when this is on.");

        ImGui::Checkbox("Diffuse GI (bounced light)", &settings.diffuseGIEnabled);
        ImGuiComponents::TooltipOnHover(
            "One-bounce diffuse global illumination: cosine-weighted hemisphere "
            "rays march the solid octree and pick up the colour of the surfaces "
            "they hit, adding the light those surfaces would bounce back. The "
            "secondary hit is shaded cheaply (albedo x sun/ambient, no shadow "
            "ray), so bounce rays never recurse. This is the most expensive "
            "secondary effect; lower Samples or Distance to reduce its cost.");
        ImGui::BeginDisabled(!settings.diffuseGIEnabled);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("##GI Samples", &settings.diffuseGISamples, 1, 16, "%d rays");
        ImGuiComponents::TooltipOnHover(
            "Hemisphere rays per shaded pixel (1..16). More rays = smoother "
            "bounce light and more cost.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##GI Distance", &settings.diffuseGIDistance,
                           4.0f, 1024.0f, "%.0f m", ImGuiSliderFlags_Logarithmic);
        ImGuiComponents::TooltipOnHover(
            "Maximum bounce-ray length. Shorter rays only gather light from "
            "nearby surfaces and retire faster.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##GI Intensity", &settings.diffuseGIIntensity,
                           0.0f, 4.0f, "%.2f");
        ImGuiComponents::TooltipOnHover(
            "Multiplier applied to the gathered bounce light.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("##GI Steps", &settings.diffuseGISteps, 8, 128, "%d steps");
        ImGuiComponents::TooltipOnHover(
            "Maximum trace steps per bounce ray (8..128). The loop stays "
            "dynamic in the shader (never unrolled), so this only changes run "
            "cost; lower values may miss thin/steep surfaces.");
        ImGui::EndDisabled();
    });

    // 6: Camera
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Camera");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Near Plane", "Near clip plane distance (affects depth precision)");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::DragFloat("##Near Plane", &settings.nearPlane, 0.01f, 0.001f, 100.0f, "%.3f");
        ImGuiComponents::TooltipOnHover("Near clip plane distance (affects depth precision)");
        ImGuiComponents::FieldLabel("Far Plane", "Far clip plane distance (view distance)");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::DragFloat("##Far Plane", &settings.farPlane, 10.0f, 100.0f, 100000.0f, "%.1f");
        ImGuiComponents::TooltipOnHover("Far clip plane distance (view distance)");

        // HeightmapIslandTerrain's camera listener extends the procedural heightmap
        // around the camera. Only never-loaded cells are stamped, and the
        // stamp is a union with the existing octree, so prior shapes survive.
        ImGui::Checkbox("Infinite Terrain", &settings.infiniteTerrainEnabled);
        ImGuiComponents::TooltipOnHover(
            "Keep the procedural height map populated in a radius around the "
            "camera as it moves (Main scene). New cells are unioned into the "
            "existing octree; previously built terrain, props and brush edits "
            "are never replaced.");
        ImGui::BeginDisabled(!settings.infiniteTerrainEnabled);
        ImGuiComponents::FieldLabel("Terrain Radius",
            "Horizontal radius around the camera that is kept generated. "
            "Larger radii extend the visible map farther but stamp more cells "
            "per camera step.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Terrain Radius", &settings.infiniteTerrainRadius,
                           128.0f, 8192.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover(
            "Horizontal radius around the camera that is kept generated by "
            "the infinite-terrain listener. 1024 m is the default.");
        ImGui::EndDisabled();
        settings.infiniteTerrainRadius =
            std::clamp(settings.infiniteTerrainRadius, 128.0f, 32768.0f);
    });

    // 7: Vegetation Impostors
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Vegetation Impostors");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Impostor Distance", "Beyond this distance vegetation (and SDF grass in Grass Raycast mode) is replaced by pre-captured impostors.\nSet to 0 to disable impostor rendering.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::DragFloat("##Impostor Distance", &settings.impostorDistance, 5.0f, 0.0f, 5000.0f, "%.0f m");
        ImGuiComponents::TooltipOnHover("Beyond this distance vegetation (and SDF grass in Grass Raycast mode) is replaced by pre-captured impostors.\nSet to 0 to disable impostor rendering.");
        if (settings.impostorDistance < 0.0f) settings.impostorDistance = 0.0f;
    });

    // 8: Level of Detail
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Level of Detail");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("LoD Distance Bias",
            "Scales the distance at which each coarser LoD level takes over "
            "(transition at distance = level * chunkSize * bias). Larger = full "
            "detail farther away (more triangles); smaller = coarser meshes "
            "closer (fewer triangles). 0 = always coarsest, 64+ = full detail "
            "everywhere.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        // live: the per-frame GPU band test reads settings.lodBias directly
        ImGui::SliderFloat("##LoD Distance Bias", &settings.lodBias, 0.0f, 64.0f, "%.1f");
        ImGuiComponents::TooltipOnHover(
            "Scales the distance at which each coarser LoD level takes over "
            "(transition at distance = level * chunkSize * bias). Larger = full "
            "detail farther away (more triangles); smaller = coarser meshes "
            "closer (fewer triangles). 0 = always coarsest, 64+ = full detail "
            "everywhere.");

        ImGuiComponents::FieldLabel("Max Target LoD",
            "Caps the coarsest LoD level the renderer may select for a chunk. "
            "Lower = only finer (more detailed) chunk levels are drawn; 16+ = "
            "unlimited (chunk ladders rarely exceed ~5 levels).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        // live: the per-frame GPU band test reads settings.maxTargetLod directly
        ImGui::SliderInt("##Max Target LoD", &settings.maxTargetLod, 0, 24, "%d");
        ImGuiComponents::TooltipOnHover(
            "Caps the coarsest LoD level the renderer may select for a chunk. "
            "Lower = only finer (more detailed) chunk levels are drawn; 16+ = "
            "unlimited (chunk ladders rarely exceed ~5 levels).");
    });

    // 9: Tessellation
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Tessellation");
        ImGuiComponents::ColSeparator();
        ImGui::Checkbox("Enable Tessellation", &settings.tessellationEnabled);
        ImGuiComponents::TooltipOnHover("Global toggle: when disabled, tessellation and displacement are skipped");
        ImGuiComponents::FieldLabel("Tessellation Factor", "Multiplies per-material min/max tess levels globally");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Tessellation Factor", &settings.tessellationFactor, 0.0f, 8.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("Multiplies per-material min/max tess levels globally");
        ImGuiComponents::FieldLabel("Tess Min Distance", nullptr);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Tess Min Distance", &settings.tessMinDistance, 1.0f, 2048.0f, "%.1f");
        ImGuiComponents::FieldLabel("Tess Max Distance", nullptr);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Tess Max Distance", &settings.tessMaxDistance, 1.0f, 2048.0f, "%.1f");
    });

    // 10: Triplanar Mapping
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Triplanar Mapping");
        ImGuiComponents::ColSeparator();
        ImGuiComponents::FieldLabel("Triplanar Threshold", "? (dead-zone before blending)");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Triplanar Threshold", &settings.triplanarThreshold, 0.0f, 0.5f, "%.3f");
        ImGuiComponents::TooltipOnHover("? (dead-zone before blending)");
        ImGuiComponents::FieldLabel("Triplanar Exponent", "? (>1 = steeper)");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("##Triplanar Exponent", &settings.triplanarExponent, 1.0f, 12.0f, "%.2f");
        ImGuiComponents::TooltipOnHover("? (>1 = steeper)");
    });

    // 10b: Surface Texture Mapping (per-material diagnostics + stats)
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Surface Texture Mapping");
        ImGuiComponents::ColSeparator();
        ImGui::TextDisabled("Surface mapping is configured per material in Textures > Materials.");
        // Mapping diagnostic shortcuts (same canonical DebugMode IDs as the
        // general Debug Visualisation combo).
        {
            static const int kDiagModes[] = {
                0,
                static_cast<int>(DebugMode::SurfaceMappingCheckerboard),
                static_cast<int>(DebugMode::SurfaceMappingUVDensity),
                static_cast<int>(DebugMode::SurfaceMappingTangent),
                static_cast<int>(DebugMode::SurfaceMappingBitangent),
                static_cast<int>(DebugMode::SurfaceMappingNormal),
                static_cast<int>(DebugMode::SurfaceMappingSeeds),
                static_cast<int>(DebugMode::SurfaceMappingChartOrigins),
                static_cast<int>(DebugMode::SurfaceMappingChartBoundaries),
                static_cast<int>(DebugMode::SurfaceMappingChartOverlap),
                static_cast<int>(DebugMode::SurfaceMappingChartIds),
                static_cast<int>(DebugMode::SurfaceMappingInvalid),
                static_cast<int>(DebugMode::SurfaceMappingFallback),
                static_cast<int>(DebugMode::SurfaceMappingSteps),
                static_cast<int>(DebugMode::SurfaceMappingCurvature),
                static_cast<int>(DebugMode::SurfaceMappingDistortion),
            };
            static const char* kDiagNames[] = {
                "Off (material render)", "Mapping Checkerboard", "Mapping UV Density",
                "Mapping Tangent", "Mapping Bitangent", "Mapping Normal",
                "Mapping Seeds", "Mapping Chart Origins", "Mapping Chart Boundaries",
                "Mapping Chart Overlap", "Mapping Chart IDs", "Mapping Invalid Regions",
                "Mapping Fallback Regions", "Mapping Step Count", "Mapping Curvature",
                "Mapping UV Distortion",
            };
            int current = static_cast<int>(debugModeFromInt(settings.debugMode));
            int diagIndex = 0;
            for (int i = 0; i < static_cast<int>(std::size(kDiagModes)); ++i)
                if (kDiagModes[i] == current) { diagIndex = i; break; }
            ImGuiComponents::FieldLabel("Mapping Diagnostic", "Mapping debug visualisation");
            ImGui::SetNextItemWidth(kSettingsColWidth);
            if (ImGui::Combo("##MappingDiagnostic", &diagIndex, kDiagNames,
                             static_cast<int>(std::size(kDiagNames)))) {
                settings.debugMode = kDiagModes[diagIndex];
            }
            ImGuiComponents::TooltipOnHover(
                "Dedicated surface-mapping diagnostics: checkerboard continuity,\n"
                "UV density/distortion, tangent/bitangent/normal frames, seed/chart\n"
                "positions, chart boundaries/overlap/ids, invalid/fallback regions,\n"
                "integration step count and SDF curvature.");
        }
        const uint32_t requestedModes =
            surfaceMapping ? surfaceMapping->stats().requestedModes : 0u;
        const bool sdfMode =
            (requestedModes & surfaceMappingModeBit(
                SurfaceMappingMode::SdfSurfaceFollowing)) != 0u;
        const bool splineMode =
            (requestedModes & surfaceMappingModeBit(
                SurfaceMappingMode::SmoothedGeodesicSplines)) != 0u;
        if (sdfMode) {
            if (ImGui::CollapsingHeader("Advanced SDF Surface-Following")) {
                ImGui::PushID("SdfMapping");
                ImGuiComponents::FieldLabel("Seed Spacing (m)", "World-space seed lattice spacing");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SdfSeedSpacing", &settings.sdfMappingSeedSpacing, 4.0f, 128.0f, "%.1f m");
                ImGuiComponents::FieldLabel("Max Geodesic Patch Radius (m)", "Maximum log-map walk radius");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SdfMaxPatchRadius", &settings.sdfMappingMaxPatchRadius, 8.0f, 256.0f, "%.1f m");
                ImGuiComponents::FieldLabel("Integration Steps", "Bounded log-map walk iterations");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderInt("##SdfSteps", &settings.sdfMappingIntegrationSteps, 4, 64, "%d");
                ImGui::Checkbox("Curvature-Aware Integration", &settings.sdfMappingCurvatureAware);
                ImGuiComponents::TooltipOnHover("Second-order geodesic step using secant directional curvature");
                ImGuiComponents::FieldLabel("Patch Blending Width (m)", "Seed frontier smooth blend width");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SdfBlendWidth", &settings.sdfMappingBlendWidth, 0.1f, 64.0f, "%.1f m");
                ImGuiComponents::FieldLabel("Max Seed Connections", "Seed adjacency graph degree");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderInt("##SdfConnections", &settings.sdfMappingMaxConnections, 1, 8, "%d");
                ImGui::PopID();
            }
        }
        if (splineMode) {
            if (ImGui::CollapsingHeader("Advanced Smoothed Geodesic Splines")) {
                ImGui::PushID("SplineMapping");
                ImGuiComponents::FieldLabel("Radial Curves", "Even radial directions per chart");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                int curves = settings.splineMappingRadialCurves;
                if (ImGui::SliderInt("##SplineRadialCurves", &curves, 4, 32, "%d")) {
                    curves &= ~1;
                    settings.splineMappingRadialCurves = std::clamp(curves, 4, 32);
                }
                ImGuiComponents::FieldLabel("Radial Step Size (m)", "Geodesic distance per radial control step");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SplineRadialStep", &settings.splineMappingRadialStep, 0.25f, 16.0f, "%.2f m");
                ImGuiComponents::FieldLabel("Max Chart Radius (m)", "Maximum chart validity radius");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SplineMaxRadius", &settings.splineMappingMaxRadius, 2.0f, 256.0f, "%.1f m");
                ImGuiComponents::FieldLabel("Max Radial Steps", "Maximum radial control points");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderInt("##SplineMaxSteps", &settings.splineMappingMaxRadialSteps, 1, 16, "%d");
                ImGuiComponents::FieldLabel("Normal Alignment Threshold", "Adaptive substep normal dot gate");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SplineNormalAlign", &settings.splineMappingNormalAlignment, 0.10f, 0.95f, "%.3f");
                ImGuiComponents::FieldLabel("Holonomy Smoothing", "Cyclic Laplacian regularization");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SplineHolonomy", &settings.splineMappingHolonomyStrength, 0.001f, 1.0f, "%.3f");
                ImGuiComponents::FieldLabel("Chart Sampling Density", "Overlap alignment sampling multiplier");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SplineDensity", &settings.splineMappingSampleDensity, 0.25f, 4.0f, "%.2f");
                ImGuiComponents::FieldLabel("Overlap Blending Width (m)", "Smooth cross-chart UV blend band");
                ImGui::SetNextItemWidth(kSettingsColWidth);
                ImGui::SliderFloat("##SplineOverlapBlend", &settings.splineMappingOverlapBlend, 0.1f, 64.0f, "%.1f m");
                ImGui::PopID();
            }
        }
        // Runtime information (numbers come from the CPU/GPU mapping manager).
        if (surfaceMapping) {
            const SurfaceMappingManager::Stats& st = surfaceMapping->stats();
            ImGui::TextDisabled("Per-material requested: SDF=%s Spline=%s",
                (st.requestedModes & surfaceMappingModeBit(
                    SurfaceMappingMode::SdfSurfaceFollowing)) ? "on" : "off",
                (st.requestedModes & surfaceMappingModeBit(
                    SurfaceMappingMode::SmoothedGeodesicSplines)) ? "on" : "off");
            ImGui::TextDisabled("Cache: %s%s  generation: %.2f ms (avg %.2f ms)",
                st.ready ? "ready" : (st.building ? "building" : "stale"),
                st.cacheValid ? "" : " (triplanar fallback)",
                st.lastGenerationMs, st.averageGenerationMs);
            ImGui::TextDisabled("Seeds: %u active, %u valid, %u invalid, %u edges",
                st.activeSeeds, st.validSeeds, st.invalidSeeds, st.seedEdges);
            ImGui::TextDisabled("Charts: %u active, %u valid, %u invalid",
                st.activeCharts, st.validCharts, st.invalidCharts);
            ImGui::TextDisabled("Candidates: S %u/%u  C %u/%u  builds %u (full %u inc %u)",
                st.acceptedSeeds, st.rejectedSeeds,
                st.acceptedCharts, st.rejectedCharts,
                static_cast<unsigned>(st.buildCount), st.fullBuilds,
                st.incrementalBuilds);
            ImGui::TextDisabled("CPU SDF evals: %llu  discarded builds: %llu",
                (unsigned long long)st.cpuSdfEvals,
                (unsigned long long)st.discards);
            ImGui::TextDisabled("GPU memory: %.2f MiB data + %.2f MiB grid",
                double(st.dataBytes) / (1024.0 * 1024.0),
                double(st.gridBytes) / (1024.0 * 1024.0));
            if (st.gpuStatsEnabled) {
                ImGui::TextDisabled("GPU: hits=%llu invalid=%llu fallback=%llu",
                    (unsigned long long)st.gpuValidHits,
                    (unsigned long long)st.gpuInvalidHits,
                    (unsigned long long)st.gpuFallbackHits);
                ImGui::TextDisabled("GPU: sdf=%llu walkSteps=%llu chartEvals=%llu invIters=%llu",
                    (unsigned long long)st.gpuSdfEvals,
                    (unsigned long long)st.gpuWalkSteps,
                    (unsigned long long)st.gpuChartEvals,
                    (unsigned long long)st.gpuInverseIterations);
            }
        }
    });

    // Universal procedural SDF material quality/presets (independent from the
    // global displacement master; performance filters micro-detail only).
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Procedural SDF Materials");
        ImGuiComponents::ColSeparator();
        ProceduralSdfSettings& p = settings.proceduralSdf;
        const char* qualityNames[] = {"Performance", "Balanced",
                                      "High Quality", "Ultra Quality"};
        int q = static_cast<int>(p.quality);
        ImGuiComponents::FieldLabel("Quality Preset",
            "Procedural SDF material quality: filters micro-detail/pebble "
            "candidate radius but retains real SDF geometry and world-anchored "
            "repetition positions. Independent from the displacement master.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##ProcSdfQuality", &q, qualityNames,
                         kProceduralSdfQualityCount)) {
            p = ProceduralSdfSettings::preset(
                static_cast<ProceduralSdfQuality>(q));
        }
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("Geometry Detail", &p.geometryDetail, 0.25f, 1.5f,
                           "%.2f");
        ImGuiComponents::TooltipOnHover(
            "Multiplier on fine micro-detail frequencies and bump amplitude. "
            "Does not move brick/pebble lattice positions or seeds.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("Shading Detail", &p.shadingDetail, 0.0f, 1.25f,
                           "%.2f");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("Noise Octaves", &p.noiseOctaves, 1, 5);
        p.noiseOctaves = std::clamp(p.noiseOctaves, 1, 5);
        const char* candItems[] = {"1 cell (fast)", "3x3x3 bounded"};
        int cand = p.pebbleCandidateRadius > 0 ? 1 : 0;
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##ProcSdfCand", &cand, candItems, 2)) {
            p.pebbleCandidateRadius = cand;
        }
        ImGuiComponents::TooltipOnHover(
            "Repeated-pebble neighbourhood search. Conservative: the evaluator "
            "promotes to 3x3x3 whenever jitter+radius can cross a cell face.");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderFloat("LOD Detail Filter", &p.lodFilter, 0.0f, 1.0f,
                           "%.2f");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::SliderInt("Evaluation Budget", &p.evaluationBudget, 1, 2);
        p.evaluationBudget = std::clamp(p.evaluationBudget, 1, 2);
        const char* inspectItems[] = {"None", "Wireframe Overlay",
                                      "Seam Diagnostic", "SDF Distance",
                                      "SDF Composite Normal",
                                      "SDF Lipschitz Bound"};
        const int inspectModes[] = {0, static_cast<int>(DebugMode::SdfWireframe),
                                    static_cast<int>(DebugMode::SdfSeam),
                                    static_cast<int>(DebugMode::SdfDistance),
                                    static_cast<int>(DebugMode::SdfNormal),
                                    static_cast<int>(DebugMode::SdfLipschitz)};
        int inspect = 0;
        for (int i = 1; i < 6; ++i)
            if (settings.debugMode == inspectModes[i]) inspect = i;
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##ProcSdfInspect", &inspect, inspectItems, 6)) {
            settings.debugMode = inspectModes[inspect];
        }
        ImGuiComponents::TooltipOnHover(
            "Direct SDF diagnostics; wireframe shows analytical repetition "
            "cells/contours without triangle meshes, seam highlights "
            "field/gradient discontinuities at cell boundaries.");
        ImGui::TextDisabled("Presets filter micro detail only; SDF geometry stays authoritative.");
    });

    // 11: Debug Visualisation (advanced — last)
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Debug Visualisation");
        ImGuiComponents::ColSeparator();
        // Canonical IDs/names live in src/render/gpu/includes/debug/DebugMode.hpp; the
        // shaders mirror them in includes/DebugModes.glsl. Both surfaces
        // dispatch on the same IDs, so a view only ever affects the surface
        // it applies to and the rest keeps rendering normally.
        constexpr int modeCount = static_cast<int>(DebugMode::Count);
        // Clamp stale/out-of-range IDs instead of indexing out of bounds.
        int current = static_cast<int>(debugModeFromInt(settings.debugMode));
        // Index shown in the header so no SameLine widget is needed (narrow-column safe).
        ImGui::Text("Debug Mode (%d)", current);
        ImGui::SetNextItemWidth(kSettingsColWidth);
        if (ImGui::Combo("##Debug Mode", &current, kDebugModeNames, modeCount)) {
            settings.debugMode = current;
        }
        ImGuiComponents::TooltipOnHover(
            "Shader diagnostic views. The Octree SDF Raymarch view is produced "
            "by the octree raymarch pass and auto-enables that path even when "
            "'Octree SDF Raymarch' is unchecked: each enabled Solid layer gets "
            "a stable hue (see the Layers widget), leaf cells show their "
            "lattice/refinement depth, magenta marks node-cap fallback cells "
            "and blue marks cells with missing corners.");
        if (current == static_cast<int>(DebugMode::OctreeSdfRaymarch)) {
            ImGui::TextDisabled("Uses the octree SDF raymarch pass (auto-enabled).");
        }

        // toggled overlay of per-mesh bounding boxes
        ImGui::Checkbox("Show Mesh Bounding Boxes", &settings.showBoundingBoxes);
        ImGuiComponents::TooltipOnHover("Render bounding boxes for meshes currently uploaded to the GPU");

        // toggled SDF leaf cube overlay
        ImGui::Checkbox("Show SDF Cubes (indirect cull)", &settings.showSDFDebug);
        ImGuiComponents::TooltipOnHover("Render leaf-node cube faces colored by SDF sign; frustum-culled on the GPU via IndirectRenderer.comp (only visible cubes are drawn)");
    });

    // 10: Tree forests
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Trees");
        ImGuiComponents::ColSeparator();
        ImGui::Checkbox("Cork Oak forests", &settings.corkTreesEnabled);
        ImGuiComponents::TooltipOnHover(
            "Show/hide the three cork-oak generation layers (young,\n"
            "middle-aged, old) and their impostor billboards. Cork groves\n"
            "prefer the lush grass biomes.");
        ImGui::Checkbox("Eucalyptus forests", &settings.eucalyptusTreesEnabled);
        ImGuiComponents::TooltipOnHover(
            "Show/hide the three eucalyptus generation layers and their\n"
            "impostor billboards. Eucalyptus groves prefer the leaf-litter\n"
            "and dirt biomes.");
        ImGui::Checkbox("Pine forests", &settings.pineTreesEnabled);
        ImGuiComponents::TooltipOnHover(
            "Show/hide the three pine generation layers and their impostor\n"
            "billboards. Pine groves prefer the drier bare-dirt band.");
        ImGui::TextDisabled("Each family has 3 mixed generations.");
    });

    // 11: Atmosphere & Sky
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Atmosphere & Sky");
        ImGuiComponents::ColSeparator();
        if (atmosphere) {
            ImGui::Checkbox("Atmosphere", &atmosphere->enabled);
            ImGuiComponents::TooltipOnHover(
                "Master gate for depth fog, exponential height fog, aerial\n"
                "perspective and Rayleigh/Mie scattering. Off = the exact\n"
                "pre-atmosphere render path.");
        } else {
            ImGui::TextDisabled("Atmosphere settings unavailable");
        }
        ImGui::Checkbox("Volumetric Clouds", &settings.cloudsEnabled);
        ImGuiComponents::TooltipOnHover(
            "Master toggle for volumetric clouds (sky raymarch + ground\n"
            "shadows + reflections). Per-tier controls live in the Clouds\n"
            "widget; the three checkboxes below gate the layers from Settings.");
        if (clouds) {
            ImGui::Checkbox("Low clouds", &clouds->lowEnabled);
            ImGui::Checkbox("Mid clouds", &clouds->midEnabled);
            ImGui::Checkbox("High clouds", &clouds->highEnabled);
        }
        if (sky) {
            ImGui::Checkbox("Moon", &sky->moon.enabled);
            ImGuiComponents::TooltipOnHover(
                "Show/hide the lit moon sphere. Its phase follows the current\n"
                "sun direction and its colour is attenuated through the\n"
                "atmosphere.");
            ImGui::Checkbox("Milky Way", &sky->stars.mapEnabled);
            ImGuiComponents::TooltipOnHover(
                "Show/hide the photographic all-sky Milky Way texture. Off\n"
                "leaves the procedural star lattice.");
        }
    });

    // 12: Editor appearance
    sections.emplace_back([this]() {
        ImGuiHelpers::SectionTitle("Editor Appearance");
        ImGuiComponents::ColSeparator();
        const char* themes[] = { "Classic", "Futuristic" };
        int theme = static_cast<int>(settings.uiTheme);
        ImGuiComponents::FieldLabel("UI Theme",
            "Classic: stock ImGui dark style.\n"
            "Futuristic: minimal navy/cyan project theme (default).");
        ImGui::SetNextItemWidth(kSettingsColWidth);
        ImGui::PushID("UI Theme");
        if (ImGui::Combo("##v", &theme, themes, 2)) {
            settings.uiTheme = static_cast<Settings::UiTheme>(theme);
            ImGuiTheme::apply(settings.uiTheme);
        }
        ImGui::PopID();
        ImGuiComponents::TooltipOnHover(
            "Classic: stock ImGui dark style.\n"
            "Futuristic: minimal navy/cyan project theme (default).");
        ImGui::TextDisabled("Applied immediately to every panel.");
    });

    // ---- Packing: best-fit over the last frame's measured section heights.
    static std::vector<float> cachedH;
    static const std::vector<float> estimates = {
        230.0f, 230.0f, 540.0f, 240.0f, 210.0f, 190.0f,
        0.0f,   0.0f,   180.0f, 210.0f, 300.0f, 360.0f,
        150.0f,
    };
    ImGuiComponents::LayoutSections(sections, cachedH, estimates);
}
