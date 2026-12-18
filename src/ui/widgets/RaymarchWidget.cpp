#include "src/ui/widgets/RaymarchWidget.hpp"

#include <imgui.h>
#include <algorithm>
#include <functional>
#include <vector>

#include "src/core/math/Camera.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"

RaymarchWidget::RaymarchWidget(SdfRenderer* sdf, Camera* cam, VegetationRenderer* veg,
                               Settings* settings_)
    : Widget("Raymarch Quality", WidgetCategory::Rendering, u8"\uf124"), sdfRenderer(sdf), camera(cam),
      vegetationRenderer(veg), settings(settings_) {
    open_ = false;
}

namespace {
// Column width matches the Settings menu (shared helper default).
constexpr float kRaymarchColWidth = ImGuiComponents::kColumnWidth;
} // namespace

void RaymarchWidget::render() {
    if (!sdfRenderer) return;
    ImGui::SetNextWindowSize(ImVec2(640, 560), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(320, 300), ImVec2(FLT_MAX, FLT_MAX));
    WindowGuard wg(displayTitle().c_str(), &open_,
        ImGuiWindowFlags_HorizontalScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (!wg.visible()) return;

    // All tuning below binds per-frame locals read from the shared config
    // (SdfRenderer owns the only stored copy); edits commit through the
    // renderer setters, which clamp and route uploads/rebuilds. Fire and
    // smoke are both just shapes in that generic scene.

    // ---- Sections: each is self-contained (header + controls) so the
    // ---- column packer below can move it as a whole, exactly like the
    // ---- Settings menu. The estimated height seeds the packer's column
    // ---- assignment on the first frame (the measured height replaces it).
    // ---- The shape picked in the first section drives which sections are
    // ---- built at all: Cloud shows the volumetric controls, Sphere/Cube are
    // ---- opaque bodies so only their rig + generic/rendering sections apply.
    std::vector<ColumnSection> sections;
    std::vector<float> sectionEstH;
    sections.reserve(12);
    sectionEstH.reserve(12);
    auto addSection = [&](float estH, std::function<void()> draw) {
        sections.emplace_back(std::move(draw));
        sectionEstH.push_back(estH);
    };
    const int shapeSel = sdfRenderer->config().smoke.shape;
    const bool cloudShape = (shapeSel == 0);
    const bool fireShape = (shapeSel == 3);

    // Terrain solid path: rasterized tessellated chunks vs. the full-screen
    // octree SDF raymarch. Both paths share the same cell src/geometry/materials/mapping,
    // analytic normals, SDF shadow/RT shading and tessellation displacement (the
    // raymarcher folds the height offset into the marched SDF).
    addSection(360.0f, [this]() {
        ImGui::Text("Terrain Octree Path");
        ImGuiComponents::ColSeparator();
        if (!settings) {
            ImGui::TextWrapped("No Settings bound to this widget.");
            return;
        }
        ImGui::TextWrapped("Terrain is rendered exclusively by the full-screen "
                           "octree SDF raymarch: every Solid and Water layer is "
                           "marched in one pass. Solid hits shade through "
                           "shadeSolidSurface(); water hits take the water surface "
                           "branch. Chunk VBOs/IBOs are no longer generated for "
                           "terrain, so there is no raster fallback for local "
                           "scenes. The raymarch reconstructs the local surface "
                           "triangle for the same up-to-three-brush barycentric "
                           "blend and folds the per-material tessellation height "
                           "offset into the SDF.");
        {
            ImGuiComponents::FieldLabel("Terrain path",
                "Ray marched octree is the only terrain path for local scenes.");
            ImGui::TextUnformatted("Ray marched octree");
            ImGuiComponents::TooltipOnHover(
                "Full-screen octree SDF march over solid AND water layers. "
                "Terrain chunk meshes are no longer built or uploaded.");
        }
        {
            bool tess = settings->tessellationEnabled;
            ImGui::PushID("TessDisplacement##octree");
            if (ImGui::Checkbox("Tessellation displacement", &tess)) {
                settings->tessellationEnabled = tess;
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "On: the raymarch subtracts the per-material height offset from "
                "the cell SDF (bumps the SDF), so the marched surface matches the "
                "displaced surface. Off: the surface stays undisplaced.");
        }
        {
            bool disp = settings->displacementEnabled;
            ImGui::PushID("TrueDisplacement##octree");
            if (ImGui::Checkbox("True displacement master", &disp))
                settings->displacementEnabled = disp;
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Master gate for true raymarched displacement and live 3D "
                "procedural SDF CSG geometry. Off (Minimal default): the primary "
                "march intersects the flat base octree surface. On (Maximum): "
                "each material's displacement/3D SDF shape is ray-marched. The "
                "material must still enable its own displacement/3D SDF fields. "
                "Legacy tessellation displacement is separate.");
            bool ao = settings->displacementAOEnabled;
            ImGui::PushID("DisplacementAO##octree");
            if (ImGui::Checkbox("Displacement SDF ambient occlusion", &ao))
                settings->displacementAOEnabled = ao;
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Adds a small hemisphere SDF occlusion term evaluated on the displaced "
                "surface (multiplied with the material AO texture). Only runs when AO "
                "is enabled and the hit material uses displacement.");
        }
        {
            ImGuiComponents::FieldLabel("SS hit epsilon",
                "Screen-space hit tolerance in pixels (0 = off). 0.25 removes "
                "over-resolution at distance and on grazing rays; hit positions "
                "move by at most this many pixels.");
            float ss = settings->octreeRaymarchScreenEps;
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("SSEps##octree");
            if (ImGui::SliderFloat("##v", &ss, 0.0f, 1.0f, "%.2f px")) {
                settings->octreeRaymarchScreenEps = ss;
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Screen-space hit tolerance in pixels (0 = off). 0.25 removes "
                "over-resolution at distance and on grazing rays; hit positions "
                "move by at most this many pixels.");
        }
        {
            // Geometric LOD: the march stops descending into stored children
            // once a cell covers at most this many pixels, so this single
            // number decides the distance at which terrain coarsens.
            ImGuiComponents::FieldLabel("LOD cell",
                "Screen-space cell target in pixels: the march samples the "
                "parent field instead of descending once a cell covers at most "
                "this many pixels. Larger coarsens closer (faster, blockier "
                "distant terrain), smaller keeps leaf detail further out.");
            float pixels = settings->octreeRaymarchLodPixels;
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("LODCell##octree");
            if (ImGui::SliderFloat("##v", &pixels, 1.0f, 32.0f, "%.1f px")) {
                settings->octreeRaymarchLodPixels = pixels;
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Screen-space cell target in pixels (8 px default). The march "
                "stops descending into children once a cell covers at most this "
                "many pixels, so this is the distance where LOD coarsening "
                "starts. Lower = finer detail further away and more node "
                "visits; higher = faster, coarser distance.");
        }
        {
            // Step-budget LOD: distance ramp for the per-root primary budget.
            ImGuiComponents::FieldLabel("LOD distance",
                "Primary step-budget ramp in metres: roots entered before the "
                "near distance keep the full budget, roots past the far "
                "distance get the half-budget floor, linear in between.");
            float nearDist = settings->octreeRaymarchLodFullDist;
            float farDist = settings->octreeRaymarchLodFarDist;
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("LODFull##octree");
            if (ImGui::DragFloat("##v", &nearDist, 5.0f, 0.0f, 20000.0f,
                                 "near %.0f m")) {
                settings->octreeRaymarchLodFullDist =
                    std::clamp(nearDist, 0.0f, settings->octreeRaymarchLodFarDist);
            }
            ImGui::PopID();
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("LODFar##octree");
            if (ImGui::DragFloat("##v", &farDist, 25.0f, 1.0f, 100000.0f,
                                 "far %.0f m")) {
                settings->octreeRaymarchLodFarDist =
                    std::max(farDist, settings->octreeRaymarchLodFullDist + 1.0f);
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Distance ramp for the per-root primary step budget (300 m / "
                "3000 m default). Near roots keep the full budget; past the "
                "far distance the budget drops to half (never below the "
                "measured-safe floor), linear in between.");
        }
        {
            // Unified ray transport A/B controls. Bit flags let any
            // combination be tested; F = all four bits, A = none.
            ImGui::TextUnformatted("Unified ray transport");
            int mode = std::clamp(settings->rayTransportMode, 0, 15);
            bool unified = (mode & 1) != 0;
            bool adaptive = (mode & 2) != 0;
            bool merge = (mode & 4) != 0;
            bool contribution = (mode & 8) != 0;
            ImGui::PushID("Transport##unified");
            if (ImGui::Checkbox("Unified traversal (B)", &unified))
                mode = (mode & ~1) | (unified ? 1 : 0);
            ImGui::PopID();
            ImGui::PushID("Transport##adaptive");
            if (ImGui::Checkbox("Adaptive bounded medium (C)", &adaptive))
                mode = (mode & ~2) | (adaptive ? 2 : 0);
            ImGui::PopID();
            ImGui::PushID("Transport##merge");
            if (ImGui::Checkbox("Interval merging (D)", &merge))
                mode = (mode & ~4) | (merge ? 4 : 0);
            ImGui::PopID();
            ImGui::PushID("Transport##contribution");
            if (ImGui::Checkbox("Contribution cut / rejection (E)", &contribution))
                mode = (mode & ~8) | (contribution ? 8 : 0);
            ImGui::PopID();
            settings->rayTransportMode = std::clamp(mode, 0, 15);
            int mediumSteps = std::clamp(settings->rayTransportMediumSteps, 2, 16);
            ImGui::TextUnformatted("Medium segment budget");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("TransportSteps##unified");
            if (ImGui::SliderInt("##v", &mediumSteps, 2, 16))
                settings->rayTransportMediumSteps = std::clamp(mediumSteps, 2, 16);
            ImGui::PopID();
            float eps = std::clamp(settings->rayTransportContributionEpsilon,
                                   0.0f, 0.05f);
            ImGui::TextUnformatted("Contribution epsilon");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("TransportEps##unified");
            if (ImGui::SliderFloat("##v", &eps, 0.0f, 0.05f, "%.4f"))
                settings->rayTransportContributionEpsilon =
                    std::clamp(eps, 0.0f, 0.05f);
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Runtime-selectable unified ray transport experiments. "
                "B shares the root-interval scheduler and incremental stack "
                "descent across secondary/continuation rays; C integrates "
                "atmosphere in bounded adaptive segments; D coalesces contiguous "
                "empty/solid traversal skips; E weights secondary rejection and "
                "terminates layers by remaining transmittance. All four = F, "
                "none = reference A; the settings default is D+E (12). Flags "
                "0..15, steps 2..16, epsilon 0..0.05.");
        }
        {
            ImGui::TextUnformatted("Virtual SDF Octree (experimental)");
            ImGuiComponents::ColSeparator();
            bool local = settings->proceduralVirtualOctreeEnabled;
            ImGui::PushID("VirtualSdf##octree");
            if (ImGui::Checkbox("Enable Virtual SDF Octree", &local)) {
                settings->proceduralVirtualOctreeEnabled = local;
                if (!local) settings->proceduralVirtualSharedCache = false;
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Experimental temporary spatial hierarchy for procedural SDF "
                "regions. Conservative Lipschitz cell intervals skip/prune "
                "outside cells and subdivide inconclusive cells; unresolved "
                "leaves and unsupported bounds always fall back to the exact "
                "ray marcher. Default off. Env: VULKAN_PROCEDURAL_VIRTUAL_OCTREE=1.");
            bool shared = settings->proceduralVirtualSharedCache;
            ImGui::BeginDisabled(!local);
            ImGui::PushID("VirtualSdf##shared");
            if (ImGui::Checkbox("Enable shared cache", &shared))
                settings->proceduralVirtualSharedCache = shared;
            ImGui::PopID();
            ImGui::EndDisabled();
            ImGuiComponents::TooltipOnHover(
                "Per-frame-slot GPU hash cache of virtual-cell conservative "
                "intervals shared by all camera rays in the frame; cleared by "
                "a GPU fill + barrier each use and keyed by the full field "
                "revision. Env: VULKAN_PROCEDURAL_VIRTUAL_SHARED_CACHE=1.");
            int depth = std::clamp(settings->proceduralVirtualMaxDepth, 1, 6);
            ImGui::TextUnformatted("Max virtual depth");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("VirtualSdfDepth##octree");
            if (ImGui::SliderInt("##v", &depth, 1, 6))
                settings->proceduralVirtualMaxDepth = depth;
            ImGui::PopID();
            int maxNodes = std::clamp(settings->proceduralVirtualMaxNodes, 1, 1024);
            ImGui::TextUnformatted("Max virtual nodes / ray");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("VirtualSdfNodes##octree");
            if (ImGui::SliderInt("##v", &maxNodes, 8, 512))
                settings->proceduralVirtualMaxNodes = maxNodes;
            ImGui::PopID();
            float minCell = std::clamp(settings->proceduralVirtualMinCellSize,
                                      0.0f, 100000.0f);
            ImGui::TextUnformatted("Min virtual cell size (m)");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("VirtualSdfMinCell##octree");
            if (ImGui::DragFloat("##v", &minCell, 0.01f, 0.0f, 100.0f,
                                 "%.3f m"))
                settings->proceduralVirtualMinCellSize = minCell;
            ImGui::PopID();
            int strategy = std::clamp(settings->proceduralVirtualStrategy, 0, 7);
            int strategyIndex = (strategy & 3) == 1 ? 1
                              : ((strategy & 3) == 2 || (strategy & 3) == 3 ? 2 : 0);
            if ((strategy & 4) != 0 && strategyIndex == 2) strategyIndex = 3;
            const char* strategyItems[] = {
                "Centre sample",
                "Centre + 8 corners",
                "Adaptive corners",
                "Adaptive + parent reuse"
            };
            ImGui::TextUnformatted("Sampling strategy");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("VirtualSdfStrategy##octree");
            if (ImGui::Combo("##v", &strategyIndex, strategyItems, 4)) {
                const int map[4] = {0, 1, 2, 6};
                settings->proceduralVirtualStrategy = map[strategyIndex];
            }
            ImGui::PopID();
            bool stats = settings->proceduralVirtualStats;
            ImGui::PushID("VirtualSdfStats##octree");
            if (ImGui::Checkbox("Detailed performance statistics", &stats))
                settings->proceduralVirtualStats = stats;
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Opt-in atomic counters logged as [SVSO] stats at shutdown: "
                "SDF evaluations, virtual node visits/subdivisions, pruned "
                "outside/inside cells, cache hits/misses/collisions, fallback "
                "and bounds-unavailable counts, average/max depth and estimated "
                "field evaluations saved. Env: VULKAN_PROCEDURAL_VIRTUAL_STATS=1.");
            ImGui::TextWrapped(
                "Debug views 138-147 (Virtual SDF ...) are in the Debug Mode "
                "list and work in the Procedural Texture Lab.");
        }
    });

    // 0: Shape (generic SDF rig: cloud / sphere / cube + translation,
    // scale, rotation). First section: it picks which SDF is rendered, so
    // the sections below only build the inputs for that selection.
    addSection(420.0f, [this]() {
        ImGui::Text("Shape");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Generic SDF shape (SdfModel: translation, scale, "
                           "rotation). Cloud is a billowy volumetric body; "
                           "Sphere/Cube are opaque solid bodies; Fire is one "
                           "procedural flame rendered by the generic volume "
                           "path.");
        SdfEffectConfig& cfg = sdfRenderer->config();
        {
            int shape = cfg.smoke.shape;
            const char* shapeItems[] = {"Cloud", "Sphere", "Cube", "Fire"};
            ImGuiComponents::FieldLabel("Shape", "Cloud/Sphere/Cube/Fire - the generic SDF object this rig places.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Shape##smoke");
            if (ImGui::Combo("##v", &shape, shapeItems, 4)) {
                sdfRenderer->setSmokeShape(shape);
            }
            ImGui::PopID();
        }
        ImGui::Spacing();
        ImGuiComponents::FieldLabel("Translation", "Shape center in world units (rebuilds the scene).");
        {
            glm::vec3 pos = cfg.smoke.pos;
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Translation##smoke");
            if (ImGui::DragFloat3("##v", &pos[0], 1.0f)) {
                sdfRenderer->setSmokePosition(pos);
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover("Shape center in world units (rebuilds the scene).");
        }
        if (camera && ImGui::Button("Go to shape (center camera)")) {
            camera->translate(cfg.smoke.pos - camera->getPosition());
        }
        ImGuiComponents::TooltipOnHover("Teleport the camera to the shape center.");
        ImGui::Spacing();
        float v = cfg.smoke.scale;
        if (ImGuiComponents::SliderFloatField("Scale", &v, 8.0f, 1024.0f, "%.0f",
                "Master scale in meters: cloud growth, sphere radius, cube bounding radius, fire instance scale (rebuilds the scene).",
                ImGuiSliderFlags_Logarithmic)) {
            sdfRenderer->setSmokeScale(v);
        }
        ImGui::Spacing();
        {
            float yaw = cfg.smoke.yawDeg;
            float pitch = cfg.smoke.pitchDeg;
            float roll = cfg.smoke.rollDeg;
            bool rotChanged = false;
            rotChanged |= ImGuiComponents::SliderFloatField("Yaw", &yaw, -180.0f, 180.0f, "%.0f",
                "Rotation about Y, degrees.");
            rotChanged |= ImGuiComponents::SliderFloatField("Pitch", &pitch, -180.0f, 180.0f, "%.0f",
                "Rotation about X, degrees.");
            rotChanged |= ImGuiComponents::SliderFloatField("Roll", &roll, -180.0f, 180.0f, "%.0f",
                "Rotation about Z, degrees.");
            if (rotChanged) {
                sdfRenderer->setSmokeRotation(yaw, pitch, roll);
            }
        }
    });

    // 1: Raymarcher (generic traversal + shading controls).
    addSection(300.0f, [this]() {
        ImGui::Text("Raymarcher");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Generic GPU SDF raymarcher (surface/volume/emissive/transparent). "
                           "Traversal, grid and shading are shared by every SDF shape.");
        if (ImGuiComponents::SliderFloatField("Time scale", &timeScale, 0.0f, 4.0f, "%.2f",
                "Global SDF time multiplier.")) {
            // live: read every frame by the SDF task
        }
        static int mode = 1;
        ImGui::RadioButton("Surface##raymarch", &mode, 0);
        ImGui::SameLine(); ImGui::RadioButton("Volume##raymarch", &mode, 1);
        ImGui::SameLine(); ImGui::RadioButton("Emissive##raymarch", &mode, 2);
        ImGui::SameLine(); ImGui::RadioButton("Transparent##raymarch", &mode, 3);
        sdfRenderer->setRenderMode(static_cast<SdfRenderer::RenderMode>(mode));
        // Debug view: bit 0 = on, bits 1-2 = Steps / Candidates / Field.
        // Candidates BLACK = no SDF ever evaluated along the ray.
        // Field WHITE = ray passed close to a surface.
        static int dbg = 0;
        ImGui::RadioButton("Debug off##raymarch", &dbg, 0);
        ImGui::SameLine(); ImGui::RadioButton("Steps##raymarch", &dbg, 1);
        ImGui::SameLine(); ImGui::RadioButton("Candidates##raymarch", &dbg, 2);
        ImGui::SameLine(); ImGui::RadioButton("Field##raymarch", &dbg, 3);
        uint32_t flags = 0u;
        if (dbg == 1) flags = 1u;
        else if (dbg == 2) flags = 1u | (1u << 1u);
        else if (dbg == 3) flags = 1u | (2u << 1u);
        sdfRenderer->setDebugFlags(flags);
    });

    // 2: Fire shape (lava-anchored volumetric flames).
    addSection(480.0f, [this]() {
        ImGui::Text("Fire");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Volumetric flames: the generic Fire shape (one "
                           "flame on the volume path) and the lava-anchored "
                           "flames streamed from brush-4 terrain.");
        SdfEffectConfig& cfg = sdfRenderer->config();
        float v = 0.0f;
        // Display-only conversion: the shared value is flames/m².
        float areaPerFlame = (cfg.lava.density > 0.0f) ? (1.0f / cfg.lava.density) : 10000.0f;
        if (ImGuiComponents::SliderFloatField("m² per flame", &areaPerFlame, 100.0f, 100000.0f, "%.0f",
                "Lava surface area per flame (default 1 per 10000 m²). Applies to newly streamed chunks.",
                ImGuiSliderFlags_Logarithmic)) {
            sdfRenderer->setLavaDensity(1.0f / std::max(areaPerFlame, 1.0f));
        }
        v = cfg.lava.scale;
        if (ImGuiComponents::SliderFloatField("Flame scale", &v, 0.25f, 1024.0f, "%.1f",
                "Flame size multiplier (log scale, up to 1024). Applies to newly streamed chunks.",
                ImGuiSliderFlags_Logarithmic)) {
            sdfRenderer->setLavaScale(v);
        }
        v = cfg.lava.spikiness;
        if (ImGuiComponents::SliderFloatField("Spikiness", &v, 0.0f, 1.5f, "%.2f",
                "Flame tongue amplitude (0 = smooth rounded capsule). Applies on next scene rebuild.")) {
            sdfRenderer->setLavaSpikiness(v);
        }
        v = cfg.lava.tipRadius;
        if (ImGuiComponents::SliderFloatField("Tip radius", &v, 0.01f, 32.0f, "%.2f",
                "Flame tip roundness, local units x flame scale (= meters at scale 32). 0.01 ~ sharp cone tip. Applies on next scene rebuild.",
                ImGuiSliderFlags_Logarithmic)) {
            sdfRenderer->setLavaTipRadius(v);
        }
        v = cfg.lava.baseRadius;
        if (ImGuiComponents::SliderFloatField("Base radius", &v, 0.05f, 32.0f, "%.2f",
                "Flame base width, local units x flame scale (= meters at scale 32, up to 1024 m). Applies on next scene rebuild.",
                ImGuiSliderFlags_Logarithmic)) {
            sdfRenderer->setLavaBaseRadius(v);
        }
        v = cfg.lava.height;
        if (ImGuiComponents::SliderFloatField("Height", &v, 0.5f, 10.0f, "%.2f",
                "Flame base-to-tip height in local units (x instance scale). Applies on next scene rebuild.")) {
            sdfRenderer->setLavaHeight(v);
        }
        v = cfg.lava.spikeFreq;
        if (ImGuiComponents::SliderFloatField("Spike freq", &v, 0.5f, 6.0f, "%.2f",
                "Tongue count around the flame axis. Applies on next scene rebuild.")) {
            sdfRenderer->setLavaSpikeFreq(v);
        }
        v = cfg.lava.flameDensity;
        if (ImGuiComponents::SliderFloatField("Flame density", &v, 0.05f, 1.5f, "%.2f",
                "Volumetric density (lower = more transparent, like real flames). Applies on next scene rebuild.")) {
            sdfRenderer->setLavaFlameDensity(v);
        }
        auto st = sdfRenderer->getStats();
        ImGui::Text("flames=%u chunks=%u containers=%u cells=%u draws=%u",
            st.lavaAnchors, st.lavaChunks,
            st.containerCount, st.gridCellCount, st.lastDrawInstances);
    });

    // 3: Smoke shape (cloud only: procedural smoke-grenade billow + bullet
    // interaction; Sphere/Cube use the opaque surface path instead).
    if (cloudShape) addSection(520.0f, [this]() {
        ImGui::Text("Smoke");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Procedural smoke grenade: growing sphere, layered "
                           "noise, bullet tunnel + pressure wave + turbulent "
                           "wake with refill. Animation loops every loop duration.");
        SdfEffectConfig& cfg = sdfRenderer->config();
        bool enabled = cfg.smoke.enabled;
        if (ImGuiComponents::CheckboxField("Enable smoke", &enabled,
                "Master toggle for the smoke volume (rebuilds the scene).")) {
            sdfRenderer->setSmokeEnabled(enabled);
        }
        float v = cfg.smoke.growthDuration;
        if (ImGuiComponents::SliderFloatField("Growth time", &v, 0.5f, 60.0f, "%.1f",
                "Rapid expansion time in seconds; the auto bullet waits it out.")) {
            sdfRenderer->setSmokeGrowthDuration(v);
        }
        v = cfg.smoke.loopDuration;
        {
            ImGuiComponents::FieldLabel("Loop duration", "Smoke animation repeats every loop duration.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Loop duration##smoke");
            if (ImGui::SliderFloat("##v", &v, 2.0f, 120.0f, "%.0f")) {
                sdfRenderer->setSmokeLoopDuration(v);
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover("Smoke animation repeats every loop duration.");
        }
        v = cfg.smoke.dissipation;
        {
            ImGuiComponents::FieldLabel("Dissipation", "End-of-loop fade strength.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Dissipation##smoke");
            if (ImGui::SliderFloat("##v", &v, 0.0f, 2.0f, "%.2f")) {
                sdfRenderer->setSmokeDissipation(v);
            }
            ImGui::PopID();
        }
        v = cfg.smoke.density;
        if (ImGuiComponents::SliderFloatField("Density", &v, 0.05f, 2.0f, "%.2f",
                "Base material density (rebuilds scene).")) {
            sdfRenderer->setSmokeDensity(v);
        }
        v = cfg.smoke.noiseScale;
        if (ImGuiComponents::SliderFloatField("Noise scale", &v, 0.001f, 0.2f, "%.4f",
                "Noise feature scale (1/m).", ImGuiSliderFlags_Logarithmic)) {
            sdfRenderer->setSmokeNoiseScale(v);
        }
        v = cfg.smoke.noiseStrength;
        if (ImGuiComponents::SliderFloatField("Noise strength", &v, 0.0f, 2.0f, "%.2f",
                "Noise contrast.")) {
            sdfRenderer->setSmokeNoiseStrength(v);
        }
        v = cfg.smoke.noiseWarp;
        if (ImGuiComponents::SliderFloatField("Noise warp", &v, 0.0f, 2.0f, "%.2f",
                "Domain warp amount.")) {
            sdfRenderer->setSmokeNoiseWarp(v);
        }
        {
            v = cfg.smoke.windSpeed;
            float wa = cfg.smoke.windAngleDeg;
            bool windChanged = false;
            windChanged |= ImGuiComponents::SliderFloatField("Wind speed", &v, 0.0f, 60.0f, "%.1f",
                "Wind advection speed (m/s).");
            windChanged |= ImGuiComponents::SliderFloatField("Wind angle", &wa, 0.0f, 360.0f, "%.0f",
                "Wind direction in the XZ plane, 0 = +X.");
            if (windChanged) {
                sdfRenderer->setSmokeWind(v, wa);
            }
        }
    });

    // 4: Bullet (the projectile itself; its tunnel carve only feeds the
    // cloud volume, so a solid/fire shape hides it).
    if (!fireShape) addSection(430.0f, [this]() {
        ImGui::Text("Bullet");
        ImGuiComponents::ColSeparator();
        SdfEffectConfig& cfg = sdfRenderer->config();
        float br = cfg.bullet.radius;
        float bfr = cfg.bullet.finalRadius;
        float bs = cfg.bullet.speed;
        float bl = cfg.bullet.length;
        float ba = cfg.bullet.angleDeg;
        float bld = cfg.bullet.loopDuration;
        bool bChanged = false;
        bChanged |= ImGuiComponents::SliderFloatField("Bullet radius", &br, 0.5f, 100.0f, "%.1f",
            "Initial radius at launch (m); the tunnel tapers to the final radius at the head.",
            ImGuiSliderFlags_Logarithmic);
        bChanged |= ImGuiComponents::SliderFloatField("Final radius", &bfr, 0.5f, 100.0f, "%.1f",
            "Radius at the head (m).", ImGuiSliderFlags_Logarithmic);
        bChanged |= ImGuiComponents::SliderFloatField("Bullet speed", &bs, 1.0f, 1000.0f, "%.0f",
            "Flight speed (m/s).", ImGuiSliderFlags_Logarithmic);
        bChanged |= ImGuiComponents::SliderFloatField("Bullet length", &bl, 10.0f, 2000.0f, "%.0f",
            "Path length (m).", ImGuiSliderFlags_Logarithmic);
        bChanged |= ImGuiComponents::SliderFloatField("Bullet angle", &ba, 0.0f, 360.0f, "%.0f",
            "Flight direction in the XZ plane, 0 = +X.");
        {
            ImGuiComponents::FieldLabel("Loop duration",
                "Auto bullet: one shot per loop duration. Manually fired bullets are one-shot.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Loop duration##bullet");
            if (ImGui::SliderFloat("##v", &bld, 1.0f, 60.0f, "%.0f")) {
                bChanged = true;
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover("Auto bullet: one shot per loop duration. Manually fired bullets are one-shot.");
        }
        if (bChanged) {
            sdfRenderer->setBulletDefaults(br, bfr, bs, bl, ba, bld);
        }
        float ts = cfg.bullet.tunnelStrength;
        float tf = cfg.bullet.tunnelFalloff;
        bool tChanged = false;
        tChanged |= ImGuiComponents::SliderFloatField("Tunnel strength", &ts, 0.0f, 1.0f, "%.2f",
            "How strongly the tunnel core thins the smoke.");
        tChanged |= ImGuiComponents::SliderFloatField("Tunnel falloff", &tf, 0.5f, 100.0f, "%.1f",
            "Tunnel edge softness (m).", ImGuiSliderFlags_Logarithmic);
        if (tChanged) {
            sdfRenderer->setSmokeTunnel(ts, tf);
        }
        bool af = cfg.bullet.autoFire;
        if (ImGuiComponents::CheckboxField("Auto-fire each loop", &af,
                "Fire the template bullet automatically every loop.")) {
            sdfRenderer->setAutoFire(af);
        }
        if (ImGui::Button("Fire bullet")) {
            sdfRenderer->fireBullet(cfg.bullet.angleDeg);
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear bullets")) {
            sdfRenderer->clearBullets();
        }
        ImGui::Text("bullets in flight: %u", sdfRenderer->bulletSlotsUsed());
    });

    // 5: Shockwave (cloud only: reference air compression + compression
    // turbulence; the density responses live in the smoke shader).
    if (cloudShape) addSection(280.0f, [this]() {
        ImGui::Text("Shockwave");
        ImGuiComponents::ColSeparator();
        ImGui::TextWrapped("Air compression around the bullet: a denser shell on "
                           "the tunnel wall, crushed air ahead of the nose and a "
                           "rarefied core, plus loop-locked ripple turbulence.");
        SdfEffectConfig& cfg = sdfRenderer->config();
        float a = cfg.bullet.pressureRadius;
        float b = cfg.bullet.pressureStrength;
        float rAmp = cfg.bullet.rippleAmp;
        float rFreq = cfg.bullet.rippleFreq;
        bool changed = false;
        {
            ImGuiComponents::FieldLabel("Radius", "Forward push radius (m).");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Radius##pressure");
            if (ImGui::SliderFloat("##v", &a, 0.5f, 150.0f, "%.1f")) changed = true;
            ImGui::PopID();
        }
        {
            ImGuiComponents::FieldLabel("Strength", "Shock push (value / 4 = reference uPush, default 6 -> 1.5).");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Strength##pressure");
            if (ImGui::SliderFloat("##v", &b, 0.0f, 30.0f, "%.1f")) changed = true;
            ImGui::PopID();
        }
        changed |= ImGuiComponents::SliderFloatField("Ripple amp", &rAmp, 0.0f, 0.15f, "%.3f",
            "Compression-turbulence ripple amplitude on the tunnel wall (reference 0.05).");
        changed |= ImGuiComponents::SliderFloatField("Ripple freq", &rFreq, 2.0f, 20.0f, "%.1f",
            "Ripple bands per local bore radius (reference 9).");
        if (changed) {
            sdfRenderer->setSmokeShock(a, b, rAmp, rFreq);
        }
    });

    // 6: Wake (cloud only: bullet wake metric + tunnel refill).
    if (cloudShape) addSection(300.0f, [this]() {
        ImGui::Text("Wake");
        ImGuiComponents::ColSeparator();
        SdfEffectConfig& cfg = sdfRenderer->config();
        float a = cfg.bullet.wakeStrength;
        float b = cfg.bullet.wakeRadius;
        float c = cfg.bullet.wakeExpansion;
        float d = cfg.bullet.wakeLength;
        float e = cfg.bullet.wakeDissipation;
        bool changed = false;
        {
            ImGuiComponents::FieldLabel("Strength", "Wake strength.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Strength##wake");
            if (ImGui::SliderFloat("##v", &a, 0.0f, 2.0f, "%.2f")) changed = true;
            ImGui::PopID();
        }
        {
            ImGuiComponents::FieldLabel("Radius", "Wake radius (m).");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Radius##wake");
            if (ImGui::SliderFloat("##v", &b, 0.5f, 100.0f, "%.1f")) changed = true;
            ImGui::PopID();
        }
        changed |= ImGuiComponents::SliderFloatField("Expansion", &c, 0.0f, 1.0f, "%.2f",
            "Wake expansion rate.");
        changed |= ImGuiComponents::SliderFloatField("Length", &d, 1.0f, 500.0f, "%.0f",
            "Wake length (m).");
        {
            ImGuiComponents::FieldLabel("Dissipation", "Dissipation doubles as the tunnel refill rate.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Dissipation##wake");
            if (ImGui::SliderFloat("##v", &e, 0.05f, 3.0f, "%.2f")) changed = true;
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover("Dissipation doubles as the tunnel refill rate.");
        }
        if (changed) {
            sdfRenderer->setSmokeWake(a, b, c, d, e);
        }
    });

    // 7: Turbulence (cloud only: cone-wall instability + SVF).
    if (cloudShape) addSection(200.0f, [this]() {
        ImGui::Text("Turbulence");
        ImGuiComponents::ColSeparator();
        SdfEffectConfig& cfg = sdfRenderer->config();
        float a = cfg.bullet.turbScale;
        float b = cfg.bullet.turbStrength;
        float c = cfg.bullet.turbSpeed;
        bool changed = false;
        changed |= ImGuiComponents::SliderFloatField("Scale", &a, 0.001f, 1.0f, "%.3f",
            "Turbulence scale (1/m).", ImGuiSliderFlags_Logarithmic);
        {
            ImGuiComponents::FieldLabel("Strength", "Turbulence strength.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Strength##turbulence");
            if (ImGui::SliderFloat("##v", &b, 0.0f, 10.0f, "%.2f")) changed = true;
            ImGui::PopID();
        }
        changed |= ImGuiComponents::SliderFloatField("Speed", &c, 0.0f, 10.0f, "%.2f",
            "Turbulence speed (1/s).");
        if (changed) {
            sdfRenderer->setSmokeTurbulence(a, b, c);
        }
    });

    // 8: Gold tracer (bullet material; bullets feed the cloud only).
    if (!fireShape) addSection(430.0f, [this]() {
        ImGui::Text("Gold");
        ImGuiComponents::ColSeparator();
        SdfEffectConfig& cfg = sdfRenderer->config();
        glm::vec3 deep = cfg.bullet.goldDeep;
        glm::vec3 bright = cfg.bullet.goldBright;
        float sp = cfg.bullet.goldSpecPower;
        float ss = cfg.bullet.goldSpecStrength;
        float fb = cfg.bullet.goldFresnelBoost;
        float wf = cfg.bullet.goldWarmFloor;
        float ps = cfg.bullet.goldPatternScale;
        float nd = cfg.bullet.goldNormalDistort;
        bool changed = false;
        changed |= ImGuiComponents::ColorEdit3Field("Deep gold", &deep[0],
            "Deep gold tint.");
        changed |= ImGuiComponents::ColorEdit3Field("Bright gold", &bright[0],
            "Bright champagne gold tint.");
        changed |= ImGuiComponents::SliderFloatField("Spec power", &sp, 1.0f, 256.0f, "%.0f",
            "Specular power.", ImGuiSliderFlags_Logarithmic);
        changed |= ImGuiComponents::SliderFloatField("Spec strength", &ss, 0.0f, 10.0f, "%.2f",
            "Specular strength.");
        changed |= ImGuiComponents::SliderFloatField("Fresnel boost", &fb, 0.0f, 4.0f, "%.2f",
            "Fresnel boost.");
        changed |= ImGuiComponents::SliderFloatField("Warm floor", &wf, 0.0f, 1.0f, "%.2f",
            "Warm floor tint.");
        changed |= ImGuiComponents::SliderFloatField("Pattern scale", &ps, 0.05f, 8.0f, "%.2f",
            "Noise pattern scale.", ImGuiSliderFlags_Logarithmic);
        changed |= ImGuiComponents::SliderFloatField("Normal distort", &nd, 0.0f, 2.0f, "%.2f",
            "Normal distortion.");
        if (changed) {
            sdfRenderer->setBulletGold(deep, bright, sp, ss, fb, wf, ps, nd);
        }
    });

    // 9: Rendering (cloud only: volumetric shading + smoke debug views).
    if (cloudShape) addSection(330.0f, [this]() {
        ImGui::Text("Rendering");
        ImGuiComponents::ColSeparator();
        SdfEffectConfig& cfg = sdfRenderer->config();
        int ss = cfg.smoke.shadowSamples;
        float sh = cfg.smoke.shadowStrength;
        bool shadowChanged = false;
        shadowChanged |= ImGuiComponents::SliderIntField("Shadow samples", &ss, 1, 8, "%d",
            "Sun self-shadow march samples.");
        shadowChanged |= ImGuiComponents::SliderFloatField("Shadow strength", &sh, 0.0f, 1.0f, "%.2f",
            "Self-shadow strength.");
        if (shadowChanged) {
            sdfRenderer->setSmokeShadow(ss, sh);
        }
        float dsv = cfg.smoke.densityScale;
        if (ImGuiComponents::SliderFloatField("Density scale", &dsv, 0.0f, 3.0f, "%.2f",
                "Live density multiplier (no rebuild).")) {
            sdfRenderer->setSmokeDensityScale(dsv);
        }
        float ab = cfg.smoke.absorption;
        if (ImGuiComponents::SliderFloatField("Absorption", &ab, 0.0f, 3.0f, "%.2f",
                "Absorption coefficient (rebuilds scene).")) {
            sdfRenderer->setSmokeAbsorption(ab);
        }
        float sc = cfg.smoke.scattering;
        if (ImGuiComponents::SliderFloatField("Scattering", &sc, 0.0f, 8.0f, "%.2f",
                "Sun scatter brightness (default 4 = reference).")) {
            sdfRenderer->setSmokeScattering(sc);
        }
        float hs = cfg.smoke.heatStrength;
        if (ImGuiComponents::SliderFloatField("Heat strength", &hs, 0.0f, 3.0f, "%.2f",
                "Hot-air emission multiplier (reference uHeatStrength; 0 = no glow, density churn remains).")) {
            sdfRenderer->setSmokeHeatStrength(hs);
        }
        glm::vec3 scc = cfg.smoke.smokeColor;
        if (ImGuiComponents::ColorEdit3Field("Smoke color", &scc[0],
                "Lit albedo tint of the smoke (shadowed end scales with it).")) {
            sdfRenderer->setSmokeColor(scc);
        }
        int dbg = static_cast<int>(cfg.smoke.debugView);
        const char* dbgItems[] = {"Normal smoke", "1 base SDF", "2 density", "3 bullet SDF",
                                  "4 tunnel", "5 compression", "6 wave", "7 air SVF (m/s)",
                                  "8 wake", "9 final density", "10 ray steps", "11 heat"};
        {
            ImGuiComponents::FieldLabel("Debug view", "Smoke debug visualization.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Debug view##smoke");
            if (ImGui::Combo("##v", &dbg, dbgItems, 12)) {
                sdfRenderer->setSmokeDebug(static_cast<uint32_t>(dbg));
            }
            ImGui::PopID();
        }
    });

    // 10: Wind debug (visualizes the shared wind field; simulated in the
    // wind widget, rendered here).
    addSection(200.0f, [this]() {
        ImGui::Text("Wind Debug");
        ImGuiComponents::ColSeparator();
        if (!vegetationRenderer) {
            ImGui::TextWrapped("No vegetation renderer bound.");
            return;
        }
        WindFieldSettings& wfield = vegetationRenderer->getWindFieldSettings();
        int wdbg = wfield.windDebugMode;
        const char* wdbgItems[] = {"Off", "Velocity heat", "Velocity surface",
                                   "Compression heat", "Direction"};
        {
            ImGuiComponents::FieldLabel("Wind debug", "Raymarched 3D overlay of the final wind field.");
            ImGui::SetNextItemWidth(kRaymarchColWidth);
            ImGui::PushID("Wind debug##raymarch");
            if (ImGui::Combo("##v", &wdbg, wdbgItems, 5)) {
                wfield.windDebugMode = wdbg < 0 ? 0 : (wdbg > 4 ? 4 : wdbg);
            }
            ImGui::PopID();
            ImGuiComponents::TooltipOnHover(
                "Off = normal composite. Velocity heat = 3D heat volume of |wind| (blue calm -> red storm). "
                "Velocity surface = isosurface where wind speed equals the iso below. "
                "Compression heat = 3D volume of -div(wind): red = compressing, blue = expanding air. "
                "Direction = normalized wind direction as RGB in world axes.");
        }
        ImGui::BeginDisabled(wfield.windDebugMode != 2);
        float wiso = wfield.windDebugIso;
        if (ImGuiComponents::SliderFloatField("Surface speed", &wiso, 0.0f, 60.0f, "%.1f",
                "Isosurface speed in m/s (velocity-surface mode only).")) {
            wfield.windDebugIso = wiso < 0.0f ? 0.0f : wiso;
        }
        ImGui::EndDisabled();
    });

    // ---- Packing: same best-fit columns as the Settings menu (fixed 256px
    // ---- columns, overflow scrolls horizontally).
    static std::vector<float> cachedH;
    ImGuiComponents::LayoutSections(sections, cachedH, sectionEstH);
}
