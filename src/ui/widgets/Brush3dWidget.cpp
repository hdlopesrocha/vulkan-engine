#include "src/core/math/geometry/Vertex.hpp"
#include "src/ui/widgets/Brush3dWidget.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/core/commands/CommandManager.hpp"
#include "src/commands/brush/SetBrushControlModeCommand.hpp"
#include "src/commands/brush/SetBrushPaintModeCommand.hpp"
#include "src/commands/brush/SetBrushDragModeCommand.hpp"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <memory>
#include <string>
#include "src/ui/widgets/components/ImGuiHelpers.hpp"
#include "src/ui/widgets/components/WindowGuard.hpp"
#include "src/ui/widgets/components/SecondarySdfControls.hpp"
#include "src/geometry/sdf/primitives/SvgShape.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"

// Static label arrays for combo boxes
const char* Brush3dWidget::sdfTypeNames[] = {
    "Sphere", "Box", "Capsule", "Octahedron", "Pyramid", "Torus", "Cone", "Cylinder",
    "Tapered Cylinder", "Tapered Capsule", "SVG Extrusion", "Tetrahedron", "Prism"
};
const char* Brush3dWidget::brushModeNames[] = { "Add", "Remove", "Paint" };
const char* Brush3dWidget::layerNames[] = { "Opaque", "Transparent" };
const char* Brush3dWidget::effectTypeNames[] = {
    "Perlin Distort", "Perlin Carve", "Sine Distort", "Voronoi Carve",
    "Ridged Noise Distort", "Ridged Noise Carve"
};

static const char* brushControlModeNames[] = {
    "Translate", "Aim", "Scale", "Texture", "Attributes", "Color"
};

static const char* brushDragModeNames[] = { "Drag", "Click" };

Brush3dWidget::Brush3dWidget(TextureArrayManager* texMgr, uint32_t loadedLayers, Brush3dManager& mgr, CommandManager* commandMgr)
    : Widget("Brush Editor", WidgetCategory::Geometry, u8"\uf1fc"),
            manager(mgr),
            textureArrayManager(texMgr),
            loadedTextureLayers(loadedLayers),
            commandManager(commandMgr)
{
}

std::string Brush3dWidget::layerDisplayName(int targetLayer) const {
    if (scene_) {
        if (const Layer* l = scene_->findLayer(targetLayer)) return l->name();
    }
    if (targetLayer >= 0 && targetLayer < 2) return layerNames[targetLayer];
    return "Layer";
}

void Brush3dWidget::render() {
    if (!open_) return;

    ImGui::SetNextWindowSize(ImVec2(1280, 680), ImGuiCond_FirstUseEver);
    WindowGuard wg(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;
    if (ImGui::Button("+ Add Brush Entry")) {
        manager.addEntry();
        dirty = true;
    }
    ImGui::SameLine();
    if (!manager.getEntries().empty() && ImGui::Button("- Remove Last")) {
        manager.removeLast();
        dirty = true;
    }

    ImGui::Separator();

    // Navigation controls for the manager-owned entries list
    auto &entriesRef = manager.getEntries();
    if (entriesRef.empty()) {
        ImGui::Text("No brush entries");
    } else {
        // Query current index from manager so UI and manager always agree
        int currentIndex = manager.getSelectedIndex();
        ImGui::Text("Entry %d / %zu", currentIndex + 1, entriesRef.size());
        ImGui::SameLine();
        if (ImGui::Button("Prev")) { manager.prev(); currentIndex = manager.getSelectedIndex(); dirty = true;
}
        ImGui::SameLine();
        if (ImGui::Button("Next")) { manager.next(); currentIndex = manager.getSelectedIndex(); dirty = true;}
        ImGui::SameLine();
        int idx = currentIndex;
        if (ImGui::InputInt("##entryIdx", &idx)) {
            manager.setSelectedIndex(idx);
            currentIndex = manager.getSelectedIndex();
        }

        ImGui::Separator();

        // Render only the selected entry (use the updated currentIndex)
        int sel = currentIndex;
        ImGui::PushID(sel);
        std::string layerLabel = layerDisplayName(entriesRef[sel].targetLayer);
        char label[128];
        snprintf(label, sizeof(label), "Entry %d: %s (%s)", sel,
                 sdfTypeNames[entriesRef[sel].sdfType],
                 layerLabel.c_str());
        if (ImGui::CollapsingHeader(label, ImGuiTreeNodeFlags_DefaultOpen)) {
            renderEntry(sel);
        }
        ImGui::PopID();
    }

    ImGui::Separator();

    // ── Brush mapper: per-brush image source (Image / TextureMixer / Video) ──
    if (ImGui::CollapsingHeader("Brush Mapper")) {
        renderBrushMapper();
    }

    ImGui::Separator();

    // SVG upload dialog: rendered every frame (also while closed), applies the
    // picked file to the currently selected entry.
    {
        std::filesystem::path chosenSvg;
        if (svgPicker_.render(chosenSvg)) {
            const int sel = manager.getSelectedIndex();
            if (sel >= 0 && sel < static_cast<int>(entriesRef.size())) {
                entriesRef[sel].svgPath = chosenSvg.string();
                svgStatus_.clear();
                dirty = true;
            }
        }
    }

    // WindowGuard will call ImGui::End() automatically
}

void Brush3dWidget::renderEntry(int index) {
    auto &entriesRef = manager.getEntries();
    BrushEntry& e = entriesRef[index];

    // Brush control mode (synced with radial menu via SetBrushControlEvent)
    {
        int mode = static_cast<int>(manager.controlMode);
        if (ImGui::Combo("Control Mode", &mode, brushControlModeNames, IM_ARRAYSIZE(brushControlModeNames))) {
            manager.controlMode = static_cast<BrushControlMode>(mode);
            if (commandManager) {
                commandManager->queue(std::make_shared<SetBrushControlModeCommand>(manager.controlMode));
            }
            dirty = true;
        }
    }

    // SDF Type
    if (ImGui::Combo("SDF Type", &e.sdfType, sdfTypeNames, IM_ARRAYSIZE(sdfTypeNames))) {
        dirty = true;
    }

    // Legacy two-SDF interpolation UI removed: recursive composite brushes now
    // provide linear shape blending through the Composite/Blend operation and
    // the reusable Texture Mixer provides material blending.

    // Brush Mode
    if (ImGui::Combo("Mode", &e.brushMode, brushModeNames, IM_ARRAYSIZE(brushModeNames))) {
        BrushPaintMode pm = BrushPaintMode::ADD;
        if (e.brushMode == 1) pm = BrushPaintMode::REMOVE;
        else if (e.brushMode == 2) pm = BrushPaintMode::PAINT;
        manager.paintMode = pm;
        if (commandManager) {
            commandManager->queue(std::make_shared<SetBrushPaintModeCommand>(pm));
        }
        dirty = true;
    }

    // Drag Mode
    {
        int dm = static_cast<int>(manager.dragMode);
        if (ImGui::Combo("Drag Mode", &dm, brushDragModeNames, IM_ARRAYSIZE(brushDragModeNames))) {
            manager.dragMode = static_cast<BrushDragMode>(dm);
            if (commandManager) {
                commandManager->queue(std::make_shared<SetBrushDragModeCommand>(manager.dragMode));
            }
            dirty = true;
        }
    }

    // Target Layer (dynamic list from the Scene; falls back to Opaque/Transparent)
    {
        const size_t nLayers = scene_ ? scene_->layerCount() : 2;
        const Layer* current = scene_ ? scene_->findLayer(e.targetLayer) : nullptr;
        if (!current) {
            const Layer* first = (scene_ && scene_->layerAt(0)) ? scene_->layerAt(0) : nullptr;
            e.targetLayer = first ? first->id() : 0;
            dirty = true;
        }
        std::string preview = layerDisplayName(e.targetLayer);
        if (ImGui::BeginCombo("Layer", preview.c_str())) {
            for (size_t i = 0; i < nLayers; ++i) {
                const Layer* l = scene_ ? scene_->layerAt(i) : nullptr;
                if (!l) continue;
                const bool sel = (l->id() == e.targetLayer);
                if (ImGui::Selectable(l->name().c_str(), sel)) {
                    e.targetLayer = l->id();
                    dirty = true;
                }
            }
            ImGui::EndCombo();
        }
    }

    // Material picker with thumbnail
    renderMaterialPicker(e);

    // Transform
    if (ImGui::DragFloat3("Translate", &e.translate.x, 1.0f, -100000.0f, 100000.0f)) {
        dirty = true;
    }
    if (ImGui::DragFloat3("Scale", &e.scale.x, 1.0f, 0.1f, 100000.0f)) {
        dirty = true;
    }
    if (ImGui::DragFloat("Yaw", &e.yaw, 1.0f, -360.0f, 360.0f)) dirty = true;
    if (ImGui::DragFloat("Pitch", &e.pitch, 1.0f, -360.0f, 360.0f)) dirty = true;
    if (ImGui::DragFloat("Roll", &e.roll, 1.0f, -360.0f, 360.0f)) dirty = true;

    // Min size
    if (ImGui::DragFloat("Min Size", &e.minSize, 1.0f, 0.1f, 1000.0f)) {
        dirty = true;
    }

    // Render toggle and opacity
    if (ImGui::Checkbox("Render Brush", &e.renderEnabled)) {
        dirty = true;
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Draw the brush preview and evaluate the brush in PAINT/REMOVE shading.\n"
        "Turn off to hide this brush without changing its SDF or apply behaviour.");
    if (ImGui::SliderFloat("Opacity", &e.opacity, 0.0f, 1.0f)) {
        dirty = true;
    }

    // HSV tint controls
    ImGui::SeparatorText("Vertex HSV Tint");
    if (ImGui::SliderFloat("Hue", &e.hsv.x, 0.0f, 360.0f, "%.0f°")) dirty = true;
    if (ImGui::SliderFloat("Saturation", &e.hsv.y, 0.0f, 1.0f, "%.2f")) dirty = true;
    if (ImGui::SliderFloat("Value", &e.hsv.z, 0.0f, 1.0f, "%.2f")) dirty = true;

    // Sweep mode toggle
    if (ImGui::Checkbox("Sweep Mode", &e.sweepMode)) {
        if (e.sweepMode) {
            e.previousTranslate = e.translate;
        }
        dirty = true;
    }
    if (e.sweepMode) {
        ImGui::Indent();
        ImGui::Text("Prev: %.1f, %.1f, %.1f -> Cur: %.1f, %.1f, %.1f",
                     e.previousTranslate.x, e.previousTranslate.y, e.previousTranslate.z,
                     e.translate.x, e.translate.y, e.translate.z);
        ImGui::Unindent();
    }

    // Secondary SDF displacement. The primary SDF defines the volume; this
    // GPU-only pattern moves the painted material's surface and is oriented by
    // the last drag segment's velocity.
    ImGui::SeparatorText("Secondary SDF Displacement");
    {
        int source = e.useSecondarySdf
            ? std::clamp(e.secondarySdfType, 0, secondary_sdf::kCount - 1) : 0;
        if (ImGui::Combo("Displacement Source", &source, secondary_sdf::kNames,
                         secondary_sdf::kCount)) {
            e.useSecondarySdf = source != 0;
            e.secondarySdfType = source != 0 ? source : 1;
            dirty = true;
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Texture uses the material height path. The SDF patterns are evaluated live "
            "on the GPU and are never stored in the octree.");
        if (e.useSecondarySdf) {
            ImGui::Indent();
            static const char* operationNames[] = {
                "Displace (surface offset)", "Union", "Intersection", "Subtraction"
            };
            int operation = static_cast<int>(e.secondarySdfOperation);
            if (ImGui::Combo("SDF Operation", &operation, operationNames,
                             IM_ARRAYSIZE(operationNames))) {
                e.secondarySdfOperation =
                    static_cast<SecondarySdfOperation>(std::clamp(operation, 0, 3));
                dirty = true;
            }
            ImGuiHelpers::SetTooltipIfHovered(
                "How the secondary SDF combines with the primary brush SDF:\n"
                "Displace folds the pattern into the surface; Union/Intersection/\n"
                "Subtraction evaluate the pattern as a CSG solid.");
            const bool voronoi = (e.secondarySdfType == 4);
            if (voronoi) {
                if (ImGui::DragFloat("Voronoi Border Width", &e.secondarySdfDisplacement,
                                     0.05f, 0.0f, 1000.0f, "%.3f")) dirty = true;
                ImGuiHelpers::SetTooltipIfHovered(
                    "World-unit gap between sharp 3D Voronoi fragments. The cut is baked "
                    "into the raymarch SDF table when the brush material is applied.");
                if (ImGui::DragFloat("Voronoi Cell Size", &e.secondarySdfRepeat,
                                     1.0f, 0.01f, 10000.0f, "%.3f")) dirty = true;
                ImGuiHelpers::SetTooltipIfHovered(
                    "World-unit size of one 3D Voronoi cell. Larger values create "
                    "fewer, larger fragments.");
            } else {
                if (ImGui::DragFloat("Displacement Scale", &e.secondarySdfDisplacement,
                                     0.1f, -1000.0f, 1000.0f, "%.3f")) dirty = true;
                ImGuiHelpers::SetTooltipIfHovered(
                    "World-unit secondary-SDF scale. In Displace mode it is the peak "
                    "surface offset (negative recesses); in CSG modes it sets the "
                    "secondary feature size.");
                if (ImGui::DragFloat("Repeat Scale", &e.secondarySdfRepeat,
                                     1.0f, 0.01f, 10000.0f, "%.3f")) dirty = true;
                ImGuiHelpers::SetTooltipIfHovered(
                    "World-unit size of one pattern cell. Larger values make fewer, larger scales.");
            }

            dirty |= SecondarySdfControls::drawPrimitiveGeometry(
                e.secondarySdfType, "brushPrimitive",
                &e.secondarySdfRadius, &e.secondarySdfHeight,
                &e.secondarySdfTopRadius, &e.secondarySdfVariation,
                &e.secondarySdfCaps, &e.secondarySdfAxis,
                &e.secondarySdfAxisMode, /*allowBrushAxis=*/true);

            dirty |= SecondarySdfControls::drawBlendControls(
                e.secondarySdfType, "brushBlend",
                &e.secondarySdfTargetType, &e.secondarySdfBlend,
                &e.secondarySdfBlendEasing, &e.secondarySdfBlendRamp,
                &e.secondarySdfBlendRampOffset,
                &e.secondarySdfBlendRampLength,
                &e.secondarySdfTargetRadius, &e.secondarySdfTargetHeight,
                &e.secondarySdfTargetTopRadius,
                e.secondarySdfRadius, e.secondarySdfHeight,
                e.secondarySdfTopRadius);

            ImGui::Text("Drag Segment");
            ImGui::TextDisabled("time %.3f s  |v| %.3f m/s  intensity %.3f",
                                e.secondarySdfSegmentTime,
                                glm::length(e.secondarySdfVelocity),
                                e.secondarySdfIntensity);
            if (ImGui::DragFloat3("Segment Velocity", &e.secondarySdfVelocity.x, 0.5f)) dirty = true;
            if (ImGui::SliderFloat("Segment Intensity", &e.secondarySdfIntensity, 0.0f, 1.0f)) dirty = true;
            if (ImGui::DragFloat("Segment Time", &e.secondarySdfSegmentTime, 0.01f, 0.0f, 100000.0f)) dirty = true;
            ImGui::Unindent();
        }
    }

    // Capsule-specific parameters
    if (e.sdfType == 2) { // Capsule
        ImGui::Text("Capsule Parameters:");
        if (ImGui::DragFloat3("Point A", &e.capsuleA.x, 1.0f)) dirty = true;
        if (ImGui::DragFloat3("Point B", &e.capsuleB.x, 1.0f)) dirty = true;
        if (ImGui::DragFloat("Radius", &e.capsuleRadius, 0.1f, 0.01f, 10000.0f)) dirty = true;
    }

    // Torus-specific parameters
    if (e.sdfType == 5) { // Torus
        ImGui::Text("Torus Parameters:");
        if (ImGui::DragFloat("Major Radius", &e.torusRadii.x, 0.01f, 0.01f, 1.0f)) dirty = true;
        if (ImGui::DragFloat("Minor Radius", &e.torusRadii.y, 0.01f, 0.01f, 1.0f)) dirty = true;
    }

    // Tapered cylinder-specific parameters
    if (e.sdfType == 8) { // Tapered Cylinder
        ImGui::Text("Tapered Cylinder Parameters:");
        if (ImGui::DragFloat("Bottom Radius", &e.taperedCylinderRadii.x, 0.01f, 0.01f, 10.0f)) dirty = true;
        if (ImGui::DragFloat("Top Radius", &e.taperedCylinderRadii.y, 0.01f, 0.01f, 10.0f)) dirty = true;
    }

    // Tapered capsule-specific parameters
    if (e.sdfType == 9) { // Tapered Capsule
        ImGui::Text("Tapered Capsule Parameters:");
        if (ImGui::DragFloat3("Point A", &e.capsuleA.x, 1.0f)) dirty = true;
        if (ImGui::DragFloat3("Point B", &e.capsuleB.x, 1.0f)) dirty = true;
        if (ImGui::DragFloat("Radius A", &e.taperedCapsuleRadii.x, 0.01f, 0.01f, 10.0f)) dirty = true;
        if (ImGui::DragFloat("Radius B", &e.taperedCapsuleRadii.y, 0.01f, 0.01f, 10.0f)) dirty = true;
    }

    // Generic prism parameters (sdfType 12): regular N-gon extruded along
    // local Z, normalized in the primitive's local frame and scaled by Scale.
    if (e.sdfType == 12) {
        ImGui::Text("Prism Parameters:");
        if (ImGui::DragInt("Sides (N >= 3)", &e.prismSides, 1.0f, 3, 256)) {
            dirty = true;
        }
        if (e.prismSides < 3) {
            e.prismSides = 3;
            dirty = true;
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Number of polygon sides N (N >= 3). Vertices lie on a circle of Radius.");
        if (ImGui::DragFloat("Radius", &e.prismRadius, 0.01f, 0.01f, 10.0f)) dirty = true;
        ImGuiHelpers::SetTooltipIfHovered(
            "Normalized circumradius of the polygon, scaled by Scale.");
        if (ImGui::DragFloat("Half Depth", &e.prismHalfDepth, 0.01f, 0.01f, 10.0f)) dirty = true;
        ImGuiHelpers::SetTooltipIfHovered(
            "Normalized half extrusion along local Z, scaled by Scale.");
    }

    // SVG extrusion parameters (sdfType 10): profile from an uploaded SVG,
    // extruded along local Y and intersected with the Scale box.
    if (e.sdfType == 10) {
        ImGui::SeparatorText("SVG Extrusion (profile \u2229 box)");
        char pathBuf[512];
        std::snprintf(pathBuf, sizeof(pathBuf), "%s", e.svgPath.c_str());
        ImGui::SetNextItemWidth(320.0f);
        if (ImGui::InputText("SVG File", pathBuf, sizeof(pathBuf))) {
            e.svgPath = pathBuf;
            svgStatus_.clear();
            dirty = true;
        }
        ImGui::SameLine();
        if (ImGui::Button("Upload SVG...##svg")) {
            svgPicker_.open(e.svgPath.empty() ? std::filesystem::path("assets/svg") : std::filesystem::path(e.svgPath),
                            false, "Mode: Open");
        }
        ImGuiHelpers::SetTooltipIfHovered("Pick an SVG file; its closed shapes become the brush profile");
        if (ImGui::Checkbox("Tint by SVG fill colours", &e.svgTintFromFill)) dirty = true;
        ImGui::SameLine();
        if (ImGui::Button("Reload SVG")) {
            SvgShape probe;
            std::string err;
            if (SvgShape::loadFromFileResolved(e.svgPath, probe, err)) {
                svgStatus_ = "loaded " + std::to_string(probe.contours.size()) + " contours";
            } else {
                svgStatus_ = err;
            }
        }
        if (!svgStatus_.empty()) {
            const bool ok = svgStatus_.rfind("loaded", 0) == 0;
            ImGui::TextColored(ok ? ImVec4(0.2f, 0.9f, 0.2f, 1.0f) : ImVec4(1.0f, 0.35f, 0.35f, 1.0f),
                               "%s", svgStatus_.c_str());
        }
        ImGui::TextDisabled("Profile in local XZ; extruded along Y, clipped to the Scale box");
    }

    // Effect
    if (ImGui::Checkbox("Use Effect", &e.useEffect)) dirty = true;
    if (e.useEffect) {
        ImGui::Indent();
        if (ImGui::Combo("Effect", &e.effectType, effectTypeNames, IM_ARRAYSIZE(effectTypeNames))) {
            dirty = true;
        }
        if (ImGui::DragFloat("Amplitude", &e.effectAmplitude, 0.5f, 0.0f, 1000.0f)) dirty = true;
        if (ImGui::DragFloat("Frequency", &e.effectFrequency, 0.0001f, 0.0001f, 1.0f, "%.4f")) dirty = true;

        // PerlinCarve / RidgedNoiseCarve threshold
        if (e.effectType == 1 || e.effectType == 5) {
            if (ImGui::DragFloat("Threshold", &e.effectThreshold, 0.01f, 0.0f, 1.0f)) dirty = true;
        }
        // Voronoi cell size
        if (e.effectType == 3) {
            if (ImGui::DragFloat("Cell Size", &e.effectCellSize, 1.0f, 1.0f, 1000.0f)) dirty = true;
        }
        if (ImGui::DragFloat("Brightness", &e.effectBrightness, 0.01f, -1.0f, 1.0f)) dirty = true;
        if (ImGui::DragFloat("Contrast", &e.effectContrast, 0.01f, -2.0f, 2.0f)) dirty = true;

        ImGui::Unindent();
    }

    // Delete button
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.6f, 0.1f, 0.1f, 1.0f));
    char delLabel[32];
    snprintf(delLabel, sizeof(delLabel), "Delete##%d", index);
    if (ImGui::Button(delLabel)) {
        manager.removeAt(index);
        dirty = true;
        ImGui::PopStyleColor();
        return; // early return since indices changed
    }
    ImGui::PopStyleColor();
}

void Brush3dWidget::renderMaterialPicker(BrushEntry& entry) {
    if (!textureArrayManager) {
        ImGui::Text("Material: %d (no texture manager)", entry.materialIndex);
        return;
    }

    ImGui::Text("Material:");
    ImGui::SameLine();

    // Show current material thumbnail
    int maxMat = static_cast<int>(loadedTextureLayers);
    if (maxMat <= 0) maxMat = 1;

    // Thumbnail of current material
    if (entry.materialIndex < maxMat) {
        ImTextureID texId = textureArrayManager->getImTexture(
            static_cast<size_t>(entry.materialIndex), 0); // 0 = albedo
        if (texId) {
            ImGui::Image(texId, ImVec2(32, 32));
            ImGui::SameLine();
        }
    }

    // Slider for quick selection
    if (ImGui::SliderInt("##matIdx", &entry.materialIndex, 0, maxMat - 1)) {
        dirty = true;
    }

    // Scrollable material picker with thumbnails
    if (ImGui::TreeNode("Browse Materials")) {
        float thumbSize = 48.0f;
        float windowWidth = ImGui::GetContentRegionAvail().x;
        int cols = static_cast<int>(windowWidth / (thumbSize + 8.0f));
        if (cols < 1) cols = 1;

        for (int i = 0; i < maxMat; ++i) {
            ImTextureID texId = textureArrayManager->getImTexture(static_cast<size_t>(i), 0);
            if (!texId) continue;

            if (i % cols != 0) ImGui::SameLine();

            ImGui::PushID(i);
            bool selected = (i == entry.materialIndex);
            if (selected) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.6f, 1.0f, 1.0f));
            }
            if (ImGui::ImageButton("##matBtn", texId, ImVec2(thumbSize, thumbSize))) {
                entry.materialIndex = i;
                dirty = true;
            }
            if (selected) {
                ImGui::PopStyleColor();
            }
            ImGuiHelpers::SetTooltipIfHovered("Material %d", i);
            ImGui::PopID();
        }
        ImGui::TreePop();
    }
}

// Per-brush image source (Image / TextureMixer / Video). The rendered image is
// resolved by the shaders from this table (shaders/includes/BrushMap.glsl).
void Brush3dWidget::renderBrushMapper() {
    if (!brushMap_ || brushMap_->size() == 0) {
        ImGui::TextDisabled("No brush map available.");
        return;
    }
    ImGui::Text("Assign the image each brush index samples.");
    // Keep the mapper editor on the normal brush range; the generator reserves
    // the high BrushMap range (kProceduralBrushMapOffset + base) for its own
    // procedural cache-layer mapping table.
    const int maxBrush = std::min(static_cast<int>(brushMap_->size()) - 1, 1023);
    ImGui::SetNextItemWidth(160.0f);
    ImGui::InputInt("Brush index", &mapperBrush_);
    mapperBrush_ = std::max(0, std::min(mapperBrush_, maxBrush));

    BrushImage& img = (*brushMap_)[static_cast<size_t>(mapperBrush_)];
    // The baked TextureMixer source is gone: mixer brushes resolve to shared
    // TextureMaterialMixer records through the material-mix table instead.
    static const char* kTypeNames[] = { "Image", "Video" };
    int type = (img.type == ImageType::Video) ? 1 : 0;
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::Combo("Source", &type, kTypeNames, 2)) {
        img.type = type == 1 ? ImageType::Video : ImageType::Image;
        img.index = 0;
        if (onBrushMapChanged_) onBrushMapChanged_(static_cast<size_t>(mapperBrush_));
    }

    const int maxIndex = (img.type == ImageType::Video)
                             ? 31
                             : std::max<int>(0, static_cast<int>(imageCount_) - 1);
    int localIndex = std::max(0, std::min(static_cast<int>(img.index), maxIndex));
    ImGui::SetNextItemWidth(160.0f);
    if (ImGui::SliderInt("Image", &localIndex, 0, maxIndex)) {
        img.index = static_cast<uint32_t>(localIndex);
        if (onBrushMapChanged_) onBrushMapChanged_(static_cast<size_t>(mapperBrush_));
    }
    ImGui::TextDisabled("brush %d -> %s %u", mapperBrush_, imageTypeName(img.type), img.index);
}
