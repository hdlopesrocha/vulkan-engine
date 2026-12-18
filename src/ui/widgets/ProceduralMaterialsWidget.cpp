#include "src/ui/widgets/ProceduralMaterialsWidget.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include <imgui.h>

#include "src/geometry/materials/MaterialGroup.hpp"
#include "src/geometry/materials/MaterialMixLibrary.hpp"
#include "src/render/gpu/resources/procedural/ProceduralMaterialGenerator.hpp"
#include "src/geometry/procedural/ProceduralTextureCatalog.hpp"
#include "src/geometry/procedural/ProceduralTextureFamily.hpp"
#include "src/core/types/BrushIndex.hpp"
#include "src/core/settings/Settings.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/render/gpu/resources/TextureArrayManager.hpp"
#include "src/ui/widgets/components/ColumnLayout.hpp"
#include "src/ui/widgets/components/InputHelpers.hpp"
#include "src/ui/widgets/components/ColumnSection.hpp"
#include "src/ui/widgets/components/ImGuiHelpers.hpp"

namespace {

constexpr float kPreviewSize = 360.0f;

const char* kPreviewNames[] = {
    "Combined (GPU)", "Albedo", "Normal", "Height", "Roughness", "AO",
    "Loaded Albedo",
};

int previewMapIndex(int tab) {
    switch (tab) {
        case 1: return 0;  // Albedo
        case 2: return 1;  // Normal
        case 3: return 2;  // Height
        case 4: return 3;  // Roughness
        case 5: return 4;  // AO
        case 6: return 0;  // Loaded albedo (source layer)
        default: return 0;
    }
}

void formatBytes(uint64_t bytes, char* out, size_t outSize) {
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    std::snprintf(out, outSize, "%.2f MB", mb);
}

}  // namespace

ProceduralMaterialsWidget::ProceduralMaterialsWidget(
    ProceduralMaterialGenerator* generator_,
    TextureArrayManager* textures_,
    Settings* settings_,
    Brush3dManager* brushManager_,
    const MaterialMixLibrary* mixLibrary_)
    : Widget("Procedural Material Generator", WidgetCategory::Materials, u8"\uf1b2"),
      generator(generator_),
      textures(textures_),
      settings(settings_),
      brushManager(brushManager_),
      mixLibrary(mixLibrary_) {}

void ProceduralMaterialsWidget::render() {
    if (!generator || !textures) return;
    auto wg = ImGuiComponents::BeginColumnWindow(displayTitle().c_str(), &open_);
    if (!wg.visible()) return;

    if (!generator->ready()) {
        ImGui::TextUnformatted("Procedural material generator is not initialized.");
        return;
    }
    if (generator->baseCount() == 0) {
        ImGui::TextUnformatted("No source materials available.");
        return;
    }
    selectedBase = std::min(selectedBase, generator->baseCount() - 1);
    if (previewSlot != static_cast<int>(selectedBase)) {
        previewSlot = static_cast<int>(selectedBase);
        generator->selectPreview(selectedBase);
    }

    bool changed = false;
    std::vector<ColumnSection> sections;
    sections.reserve(8);
    sections.push_back({[&]() { drawMaterialSelector(changed); }});
    sections.push_back({[&]() { drawPreview(); }, 390.0f});
    sections.push_back({[&]() { drawMaterialInfo(changed); }});
    sections.push_back({[&]() { drawColours(changed); }});
    sections.push_back({[&]() { drawComponents(changed); }});
    sections.push_back({[&]() { drawStructure(changed); }});
    sections.push_back({[&]() { drawImperfections(changed); }});
    sections.push_back({[&]() { drawSurface(changed); }});
    sections.push_back({[&]() { drawResolutionAndProfiling(); }});
    const std::vector<float> estimates(sections.size(), 0.0f);
    ImGuiComponents::LayoutSections(sections, sectionHeights_, estimates);

    if (changed) {
        generator->notifyEdited(selectedBase);
        generator->selectPreview(selectedBase);
    }
}

void ProceduralMaterialsWidget::drawMaterialSelector(bool& changed) {
    ImGuiHelpers::SectionTitle("Source Material");
    ImGuiComponents::ColSeparator();

    const ProceduralTextureInfo* info = proceduralTextureInfo(selectedBase);
    char current[192];
    char brushLabel[64];
    std::snprintf(brushLabel, sizeof(brushLabel), "0x%08X",
                  static_cast<unsigned>(makeProceduralBrush(
                      static_cast<int>(selectedBase))));
    std::snprintf(current, sizeof(current), "%u: %s [%s]  proc brush %s",
                  selectedBase, info ? info->name : "?",
                  info ? proceduralTextureFamilyName(info->family) : "?",
                  brushLabel);
    ImGui::SetNextItemWidth(520.0f);
    if (ImGui::BeginCombo("##proc_material", current)) {
        for (uint32_t base = 0; base < generator->baseCount(); ++base) {
            const ProceduralTextureInfo* item = proceduralTextureInfo(base);
            const ProceduralTextureSettings& s = generator->settings(base);
            char label[256];
            std::snprintf(label, sizeof(label),
                          "%3u  %-32s  %-20s / %-20s  brush 0x%08X%s%s",
                          base, item ? item->name : "?",
                          item ? proceduralTextureFamilyName(item->family) : "?",
                          item ? proceduralTextureSubtypeName(item->family, s.subtype) : "?",
                          static_cast<unsigned>(makeProceduralBrush(
                              static_cast<int>(base))),
                          generator->isBaseGenerated(base) ? "  [ready]" : "  [cached]",
                          generator->isBaseDirty(base) ? " *" : "");
            const bool selected = base == selectedBase;
            if (ImGui::Selectable(label, selected)) {
                selectedBase = base;
                generator->selectPreview(base);
                changed = true;
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Every loaded source texture has a procedural counterpart selected by the "
        "brushIndex most-significant bit. Loaded textures stay at MSB-clear indices.");

    ImGui::TextDisabled("Base brushIndex %u (loaded)  |  procedural brushIndex %d (0x%08X)",
                        selectedBase,
                        makeProceduralBrush(static_cast<int>(selectedBase)),
                        static_cast<unsigned>(makeProceduralBrush(
                            static_cast<int>(selectedBase))));
    ImGui::TextDisabled("Cache slot %d -> array layer %u (%ux%u), %s",
                        generator->slotForBase(selectedBase),
                        generator->layerForBase(selectedBase),
                        textures->width, textures->height,
                        generator->isBaseGenerated(selectedBase)
                            ? "GPU generated" : "queued for GPU generation");

    // Material Group membership: a procedural group brush propagates the MSB
    // to every variation; selecting a member here edits its own profile.
    if (mixLibrary) {
        const MaterialGroup* owner = nullptr;
        uint32_t ownerId = 0;
        for (uint32_t g = 0; g < mixLibrary->groupCount(); ++g) {
            const MaterialGroup& group = mixLibrary->group(g);
            for (const MaterialVariation& v : group.variations) {
                if (static_cast<uint32_t>(brushBaseIndex(
                        static_cast<int>(v.materialIndex))) == selectedBase) {
                    owner = &group;
                    ownerId = g;
                    break;
                }
            }
            if (owner) break;
        }
        if (owner) {
            ImGui::TextDisabled("Material Group: %s (%u variations, influence %.2f)",
                                owner->name.c_str(), ownerId,
                                owner->variationInfluence);
            // Quick jump among group members.
            for (size_t i = 0; i < owner->variations.size(); ++i) {
                const uint32_t member = static_cast<uint32_t>(brushBaseIndex(
                    static_cast<int>(owner->variations[i].materialIndex)));
                if (member >= generator->baseCount()) continue;
                if (i > 0) ImGui::SameLine();
                char btn[96];
                const ProceduralTextureInfo* mi = proceduralTextureInfo(member);
                std::snprintf(btn, sizeof(btn), "%u##grp%zu", member, i);
                if (ImGui::SmallButton(btn)) {
                    selectedBase = member;
                    generator->selectPreview(member);
                    changed = true;
                }
                ImGuiHelpers::SetTooltipIfHovered("%s", mi ? mi->name : "?");
            }
        } else {
            ImGui::TextDisabled("Material Group: ungrouped direct material");
        }
    }

    ImGui::Spacing();
    if (ImGui::Button("Use as Procedural Brush")) {
        if (brushManager) {
            if (brushManager->getEntries().empty()) brushManager->addEntry();
            if (BrushEntry* entry = brushManager->getSelectedEntry()) {
                entry->materialIndex = makeProceduralBrush(
                    static_cast<int>(selectedBase));
                generator->ensureBase(selectedBase, false);
                char msg[160];
                std::snprintf(msg, sizeof(msg),
                              "Selected brush now paints procedural brushIndex %d (0x%08X).",
                              entry->materialIndex,
                              static_cast<unsigned>(entry->materialIndex));
                statusMessage = msg;
            }
        }
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Assigns MSB | base material index to the selected brush entry. The "
        "existing int brushIndex/BrushMap/Material Group semantics stay intact.");
    ImGui::SameLine();
    if (ImGui::Button("Use as Loaded Brush")) {
        if (brushManager) {
            if (brushManager->getEntries().empty()) brushManager->addEntry();
            if (BrushEntry* entry = brushManager->getSelectedEntry()) {
                entry->materialIndex = static_cast<int>(selectedBase);
                statusMessage = "Selected brush now paints the loaded texture index.";
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Reset to Catalogue Defaults")) {
        generator->resetBase(selectedBase);
        statusMessage = "Reset procedural profile to its authored catalogue defaults.";
        changed = true;
    }
    if (!statusMessage.empty()) ImGui::TextDisabled("%s", statusMessage.c_str());
}

void ProceduralMaterialsWidget::drawMaterialInfo(bool& changed) {
    ImGuiHelpers::SectionTitle("Subtype & Seed");
    ImGuiComponents::ColSeparator();
    const ProceduralTextureInfo* info = proceduralTextureInfo(selectedBase);
    if (!info) return;
    ProceduralTextureSettings& s = generator->settings(selectedBase);
    const uint32_t subtypeCount = proceduralTextureSubtypeCount(info->family);
    if (subtypeCount > 0) {
        uint32_t sub = std::min(s.subtype, subtypeCount - 1);
        const char* subName = proceduralTextureSubtypeName(info->family, sub);
        int subIndex = static_cast<int>(sub);
        ImGui::Text("Family: %s", proceduralTextureFamilyName(info->family));
        ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
        if (ImGui::BeginCombo("##proc_subtype", subName)) {
            for (uint32_t i = 0; i < subtypeCount; ++i) {
                const bool selected = i == sub;
                if (ImGui::Selectable(proceduralTextureSubtypeName(info->family, i),
                                      selected)) {
                    s.subtype = i;
                    changed = true;
                }
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGuiHelpers::SetTooltipIfHovered(
            "Material subtype inside the family (brick bond, rock formation, sand/mud kind, "
            "wood layout, roof/tile style, bark kind, metal/tech style, organic/crystal kind).");
        (void)subIndex;
    }
    int seed = static_cast<int>(s.seed % 1000000u);
    if (ImGuiComponents::SliderIntField("Seed", &seed, 0, 999999, "%d",
                       "Deterministic seed for every tileable noise and cell hash.")) {
        s.seed = static_cast<uint32_t>(std::max(0, seed));
        changed = true;
    }
}

void ProceduralMaterialsWidget::drawColours(bool& changed) {
    ImGuiHelpers::SectionTitle("Colours");
    ImGuiComponents::ColSeparator();
    ProceduralTextureSettings& s = generator->settings(selectedBase);
    changed |= ImGuiComponents::ColorEdit3Field("Primary Colour", &s.primaryColor.x,
                               "Base linear colour of the main surface/brick/tile.");
    changed |= ImGuiComponents::ColorEdit3Field("Secondary Colour", &s.secondaryColor.x,
                               "Second brick/strata/feature colour blended organically.");
    changed |= ImGuiComponents::ColorEdit3Field("Joint / Crevice Colour", &s.jointColor.x,
                               "Grout, junction, crack and crevice colour.");
    changed |= ImGuiComponents::ColorEdit3Field("Accent / Moss / Weathering", &s.accentColor.x,
                               "Moss, lichen, rust, glaze highlight or pattern accent colour.");
    changed |= ImGuiComponents::SliderFloatField("Colour Variation", &s.colorVariation, 0.0f, 1.0f,
                                "%.2f", "Low-frequency primary/secondary colour blend.");
    changed |= ImGuiComponents::SliderFloatField("Secondary Mix", &s.secondaryMix, 0.0f, 1.0f,
                                "%.2f", "Patch/feature coverage of the secondary colour.");
    changed |= ImGuiComponents::SliderFloatField("Joint Tint", &s.jointTint, 0.0f, 1.0f,
                                "%.2f", "How strongly joint/crack colour bleeds into faces.");
    changed |= ImGuiComponents::SliderFloatField("Accent Amount", &s.accentAmount, 0.0f, 1.0f,
                                "%.2f", "Coverage of moss/rust/pattern/glaze accents.");
}

void ProceduralMaterialsWidget::drawComponents(bool& changed) {
    ImGuiHelpers::SectionTitle("3D SDF Components & Biome Mixing");
    ImGuiComponents::ColSeparator();
    ProceduralTextureSettings& s = generator->settings(selectedBase);
    changed |= ImGuiComponents::SliderFloatField("Primary Component %", &s.primaryFraction, 0.0f, 100.0f,
                                "%.1f", "Target surface share of the primary 3D SDF solid component.");
    changed |= ImGuiComponents::SliderFloatField("Secondary Component %", &s.secondaryFraction, 0.0f, 100.0f,
                                "%.1f", "Target share of the secondary 3D SDF colour/structure component.");
    changed |= ImGuiComponents::SliderFloatField("Joint / Crevice %", &s.jointFraction, 0.0f, 100.0f,
                                "%.1f", "Share of the recessed joint/crevice component vs. solid faces.");
    changed |= ImGuiComponents::SliderFloatField("Accent / Moss %", &s.accentFraction, 0.0f, 100.0f,
                                "%.1f", "Target coverage of the 3D accent component (moss, rust, glaze, crystal).");
    ImGuiHelpers::SetTooltipIfHovered(
        "The four percentages are normalized by the shared 3D SDF evaluator. They select "
        "component coverage/weights inside each material and across mixed biome/ground contributions.");
    changed |= ImGuiComponents::SliderFloatField("Organic Mixing", &s.organicBlend, 0.0f, 1.0f,
                                "%.2f", "Widens and noise-perturbs component boundaries for organic biome/ground blends.");
    changed |= ImGuiComponents::SliderFloatField("3D SDF Relief (m)", &s.sdfRelief, 0.0f, 4.0f,
                                "%.2f", "Physical world-space relief depth of the 3D SDF composition (metres).");
    const char* techniqueNames[] = {"Union of SDFs", "Intersection of SDFs",
                                    "Surface Shift"};
    int technique = static_cast<int>(s.technique);
    if (ImGui::Combo("Composition Technique", &technique, techniqueNames, 3)) {
        s.technique = static_cast<ProceduralCompositionTechnique>(
            std::clamp(technique, 0, 2));
        changed = true;
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Union: separate SDF solids with own colours/materials; Intersection: slab clipped by "
        "pattern/cutter SDFs; Surface Shift: scalar height offset only.");
    bool enabled = s.sdfEnabled;
    if (ImGui::Checkbox("Live 3D SDF Material (ray-marched)", &enabled)) {
        s.sdfEnabled = enabled;
        changed = true;
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Evaluate the 3D SDF components at world-space sample points during ray marching and "
        "shading. When disabled the baked texture-array slice is used as fallback.");
    ImGui::TextDisabled("3D field: 4 components + water film/puddles, world-space q = pos * uvScale");
    ImGui::TextDisabled("Union/Intersection=SDF CSG geometry, Surface Shift=scalar height offset; z=0.5 bake preview.");
}

void ProceduralMaterialsWidget::drawStructure(bool& changed) {
    ImGuiHelpers::SectionTitle("Pattern Structure & Junctions");
    ImGuiComponents::ColSeparator();
    ProceduralTextureSettings& s = generator->settings(selectedBase);
    changed |= ImGuiComponents::SliderFloatField("Pattern Scale", &s.patternScale, 1.0f, 24.0f,
                                "%.2f", "Cells/rows/tiles per texture repeat.");
    changed |= ImGuiComponents::SliderFloatField("Pattern Aspect", &s.patternAspect, 0.15f, 4.0f,
                                "%.2f", "Cell width/height ratio (bricks, planks, tiles, roof).");
    changed |= ImGuiComponents::SliderFloatField("Junction Width", &s.jointWidth, 0.005f, 0.35f,
                                "%.3f", "Mortar/grout/seam/crack/junction thickness.");
    changed |= ImGuiComponents::SliderFloatField("Junction Depth", &s.jointDepth, 0.0f, 1.5f,
                                "%.2f", "Recess depth of joints/junctions in the height field.");
    changed |= ImGuiComponents::SliderFloatField("Detail Scale", &s.detailScale, 1.0f, 16.0f,
                                "%.2f", "Medium-detail noise/feature frequency.");
    changed |= ImGuiComponents::SliderFloatField("Warp / Irregularity", &s.warp, 0.0f, 2.0f,
                                "%.2f", "Domain warp and organic irregularity of the pattern.");
    changed |= ImGuiComponents::SliderFloatField("Noise Erosion", &s.erosion, 0.0f, 1.0f,
                                "%.2f", "Edge chipping, wear and noise erosion of faces.");
    changed |= ImGuiComponents::SliderFloatField("Relief Intensity", &s.relief, 0.0f, 2.0f,
                                "%.2f", "Main pattern height scale in the generated maps.");
    changed |= ImGuiComponents::SliderFloatField("Bump Amplitude", &s.bumpAmplitude, 0.0f, 2.0f,
                                "%.2f", "Height/normal contrast multiplier.");
    changed |= ImGuiComponents::SliderFloatField("Strata / Layer Scale", &s.strataScale, 1.0f, 24.0f,
                                "%.2f", "Rock strata, masonry banding and layered frequency.");
    changed |= ImGuiComponents::SliderFloatField("Bevel / Rounding", &s.bevel, 0.0f, 1.0f,
                                "%.2f", "Edge rounding/bevel softness of bricks, tiles and stones.");
    changed |= ImGuiComponents::SliderFloatField("Edge Wear", &s.edgeWear, 0.0f, 1.0f,
                                "%.2f", "Exposed/brightened wear along edges and corners.");
    changed |= ImGuiComponents::SliderFloatField("Macro Scale", &s.macroScale, 0.25f, 8.0f,
                                "%.2f", "Low-frequency regional colour/height variation.");
    changed |= ImGuiComponents::SliderFloatField("Fiber / Grain Scale", &s.fiberScale, 1.0f, 32.0f,
                                "%.2f", "Fiber/grain frequency for wood, bark and directional detail.");
    changed |= ImGuiComponents::SliderFloatField("Cell Jitter", &s.cellJitter, 0.0f, 1.0f,
                                "%.2f", "Irregularity/jitter of Voronoi stones, pebbles and cracks.");
    changed |= ImGuiComponents::SliderFloatField("Hue / Value Jitter", &s.hueJitter, 0.0f, 1.0f,
                                "%.2f", "Per-brick/per-cell hue and value variation.");
}

void ProceduralMaterialsWidget::drawImperfections(bool& changed) {
    ImGuiHelpers::SectionTitle("Imperfections & Organic Details");
    ImGuiComponents::ColSeparator();
    ProceduralTextureSettings& s = generator->settings(selectedBase);
    changed |= ImGuiComponents::SliderFloatField("Grain Scale", &s.grainScale, 2.0f, 48.0f,
                                "%.2f", "Fine grain/speckle/pore frequency.");
    changed |= ImGuiComponents::SliderFloatField("Porosity", &s.porosity, 0.0f, 1.0f,
                                "%.2f", "Pits, pores, voids and pinholes in the surface.");
    changed |= ImGuiComponents::SliderFloatField("Cracks", &s.crackAmount, 0.0f, 1.0f,
                                "%.2f", "Fracture/crack/crazing network coverage and depth.");
    changed |= ImGuiComponents::SliderFloatField("Moss / Lichen", &s.mossAmount, 0.0f, 1.0f,
                                "%.2f", "Organic growth/lichen/moss coverage in crevices and patches.");
    changed |= ImGuiComponents::SliderFloatField("Micro Detail", &s.microDetail, 0.0f, 1.0f,
                                "%.2f", "Fine micro-surface contribution to height/albedo.");
    changed |= ImGuiComponents::SliderFloatField("Roughness Variation", &s.roughnessVariation, 0.0f, 1.0f,
                                "%.2f", "Organic spatial breakup of the roughness map.");
}

void ProceduralMaterialsWidget::drawSurface(bool& changed) {
    ImGuiHelpers::SectionTitle("Surface Response");
    ImGuiComponents::ColSeparator();
    ProceduralTextureSettings& s = generator->settings(selectedBase);
    changed |= ImGuiComponents::SliderFloatField("Roughness", &s.roughness, 0.02f, 1.0f,
                                "%.2f", "Base roughness map value (higher = more matte).");
    changed |= ImGuiComponents::SliderFloatField("Shininess", &s.shininess, 0.0f, 1.0f,
                                "%.2f", "Specular emphasis; lowers the generated roughness.");
    changed |= ImGuiComponents::SliderFloatField("Metallic Look", &s.metallic, 0.0f, 1.0f,
                                "%.2f", "Metallic response: glossier, tighter highlights.");
    changed |= ImGuiComponents::SliderFloatField("Wetness", &s.wetness, 0.0f, 1.0f,
                                "%.2f", "Wetness darkens/glosses and fills recesses with reflective water film/puddles.");
    changed |= ImGuiComponents::SliderFloatField("AO Strength", &s.aoStrength, 0.0f, 1.0f,
                                "%.2f", "Cavity/junction ambient occlusion depth.");
    changed |= ImGuiComponents::SliderFloatField("Glaze / Polish", &s.glaze, 0.0f, 1.0f,
                                "%.2f", "Ceramic glaze or polished finish layer.");
}

void ProceduralMaterialsWidget::drawPreview() {
    ImGuiHelpers::SectionTitle("Generated Texture Preview");
    ImGuiComponents::ColSeparator();
    const uint32_t layer = generator->layerForBase(selectedBase);
    const bool generated = generator->isBaseGenerated(selectedBase);

    static const char* kPreviewMapNames[] = {
        "Lit Preview", "Albedo", "Normal", "Height", "Roughness", "AO", "Loaded Source" };
    ImGuiComponents::SelectionMenuField("Preview Map", &selectedPreviewTab,
                       kPreviewMapNames, 7,
                       "Choose which generated map or the loaded source layer to inspect.",
                       320.0f);
    const int tab = selectedPreviewTab;
    if (!generated && tab != 6) {
        ImGui::Text("Generating base %u on the GPU...", selectedBase);
    } else {
        ImTextureID tex = 0;
        if (tab == 0) {
            tex = reinterpret_cast<ImTextureID>(generator->previewDescriptorSet());
        } else if (tab == 6) {
            tex = textures->getImTexture(selectedBase, 0);
        } else {
            tex = textures->getImTexture(layer, previewMapIndex(tab));
        }
        if (tex) ImGui::Image(tex, ImVec2(kPreviewSize, kPreviewSize));
        else ImGui::TextUnformatted("Preview descriptor unavailable.");
    }
    if (tab == 6) {
        ImGui::TextDisabled("Loaded source layer %u (MSB-clear brushIndex %u).",
                            selectedBase, selectedBase);
    } else {
        ImGui::TextDisabled("Generated layer %u, map %s, RGBA8 UNORM",
                            layer, kPreviewMapNames[tab]);
    }
    if (tab == 0) {
        ImGui::TextDisabled(
            "Combined lit preview computed on the GPU from the actual generated "
            "albedo, normal, roughness and AO layers.");
    }
    ImGui::Text("Current generation resolution: %ux%u",
                generator->resolution(), generator->resolution());
}

void ProceduralMaterialsWidget::drawResolutionAndProfiling() {
    ImGuiHelpers::SectionTitle("Resolution & Profiling");
    ImGuiComponents::ColSeparator();

    static int kSizes[] = {512, 1024, 2048};
    int currentSize = settings ? std::clamp(settings->textureArraySize, 256, 4096) : 1024;
    int sizeIdx = currentSize >= 2048 ? 2 : (currentSize >= 1024 ? 1 : 0);
    ImGui::SetNextItemWidth(ImGuiComponents::kColumnWidth);
    auto resolutionItem = [](void* data, int i) -> const char* {
        static char buf[16];
        const int size = static_cast<const int*>(data)[i];
        std::snprintf(buf, sizeof(buf), "%d x %d", size, size);
        return buf;
    };
    if (ImGui::Combo("##proc_resolution", &sizeIdx, resolutionItem, kSizes, 3)) {
        if (settings) {
            settings->textureArraySize = kSizes[sizeIdx];
            statusMessage = "Resolution change queued; texture arrays rebuild on the next frame.";
        }
    }
    ImGuiHelpers::SetTooltipIfHovered(
        "Generation resolution follows the engine material texture-array tier. "
        "Changing it rebuilds the five arrays and regenerates assigned cache slots.");
    ImGui::Text("Array: %ux%u | Generator: %ux%u | Cache: %u/%u slots, %u bases generated",
                textures->width, textures->height,
                generator->resolution(), generator->resolution(),
                generator->stats().assignedSlots, generator->poolSlotCount(),
                generator->generatedBaseCount());

    ImGui::Spacing();
    const auto& st = generator->stats();
    ImGui::Text("Generations: %llu | Dispatches: last %llu, total %llu (preview %llu)",
                static_cast<unsigned long long>(st.generations),
                static_cast<unsigned long long>(st.dispatches),
                static_cast<unsigned long long>(st.totalDispatches),
                static_cast<unsigned long long>(st.previewDispatches));
    ImGui::Text("Cache evictions: %llu",
                static_cast<unsigned long long>(st.cacheEvictions));
    if (st.timestampsSupported) {
        ImGui::Text("GPU stages (ms): surface %.3f | normal %.3f | preview %.3f",
                    st.lastStageMs[0], st.lastStageMs[1], st.lastPreviewMs);
        ImGui::Text("GPU total %.3f ms | CPU wall %.3f ms (avg %.3f ms)",
                    st.lastGpuTotalMs, st.lastCpuMs, st.avgCpuMs);
    } else {
        ImGui::Text("GPU timestamps unavailable; CPU wall %.3f ms (avg %.3f ms)",
                    st.lastCpuMs, st.avgCpuMs);
    }
    ImGui::Text("Update latency (edit -> generated): %.3f ms", st.lastUpdateLatencyMs);
    char intermediateText[32];
    char previewText[32];
    formatBytes(st.intermediateBytes, intermediateText, sizeof(intermediateText));
    formatBytes(st.previewBytes, previewText, sizeof(previewText));
    ImGui::Text("GPU scratch: height record %s | combined preview %s",
                intermediateText, previewText);
    ImGui::TextDisabled(
        "Cache layers reuse the 33 legacy mixer layers plus %u appended reserve layers. "
        "Brush MSB selects generated layers; MSB-clear indices keep loaded textures.",
        kProceduralExtraPoolLayers);
    ImGui::TextDisabled(
        "Edits run the surface -> normal -> preview compute chain, coalesced and throttled. "
        "No CPU texture generation or steady-state GPU work.");
}
