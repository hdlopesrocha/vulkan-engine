#include "src/geometry/materials/SurfaceEffectLabSetup.hpp"

#include <algorithm>

#include "src/geometry/materials/SurfaceEffectPreset.hpp"

void SurfaceEffectLabSetup::configureLabMaterials(
    std::vector<MaterialProperties>& materials,
    std::vector<BrushImage>& brushMap) {

        if (materials.size() < static_cast<size_t>(kBase) +
                                    static_cast<size_t>(kSurfaceEffectLabMaterialCount))
            return;
        for (int col = 0; col < kColumns; ++col) {
            const int source = kSourceByColumn[col];
            if (source < 0 || static_cast<size_t>(source) >= materials.size()) continue;
            const MaterialProperties base = materials[static_cast<size_t>(source)];
            for (int row = 0; row < kRows; ++row) {
                const int slot = slotFor(col, row);
                const size_t index = static_cast<size_t>(kBase) + static_cast<size_t>(slot);
                MaterialProperties m = base;
                m.kind = MaterialKind::Texture;
                m.textureIndex = -1;
                // Lab slots carry the surface effect stack, not legacy
                // secondary SDF patterns; keep the original texture intact.
                // Disable legacy tessellation/texture displacement (the shared
                // source table uses large world-unit tessHeightScale for 100 m
                // terrain; these objects are ~1 m and use geometric layers).
                m.mappingMode = false;
                m.displacementPattern = 0;
                m.displacementStrength = 0.0f;
                m.displacementAmplitude = 0.0f;
                m.voronoiGeometric = false;
                m.displacementPatternOperation = SecondarySdfOperation::Displace;
                float reflection = 0.10f;
                if (col == 0) reflection = (row == 5) ? 1.0f : 0.62f;
                else if (col == 1 || col == 2) reflection = (row == 5) ? 0.45f : 0.14f;
                else if (col == 3) reflection = 0.06f;
                else if (col == 4) reflection = 0.05f;
                if (row == 5 && col == 4) reflection = 0.25f;
                m.reflectionStrength = reflection;
                materials[index] = m;
                if (index < brushMap.size())
                    brushMap[index] = BrushImage{ImageType::Image,
                                                 static_cast<uint32_t>(source)};
            }
        }
        // Flat comparison boards (slot 30 original stone, slot 31 modified).
        for (int i = 0; i < kExtraSlots; ++i) {
            const int source = 7;
            const size_t index = static_cast<size_t>(kBase) +
                static_cast<size_t>(kColumns * kRows + i);
            if (index >= materials.size()) break;
            MaterialProperties m = materials[static_cast<size_t>(source)];
            m.kind = MaterialKind::Texture;
            m.textureIndex = -1;
            m.mappingMode = false;
            m.displacementPattern = 0;
            m.displacementStrength = 0.0f;
            m.displacementAmplitude = 0.0f;
            m.voronoiGeometric = false;
            m.reflectionStrength = (i == 1) ? 0.35f : 0.08f;
            materials[index] = m;
            if (index < brushMap.size())
                brushMap[index] = BrushImage{ImageType::Image,
                                             static_cast<uint32_t>(source)};
        }
        // Static floor material slot (31 = boards, 32 = floor).
        {
            const int source = 14;
            const size_t index = static_cast<size_t>(kBase) +
                static_cast<size_t>(kColumns * kRows + kExtraSlots);
            if (index < materials.size()) {
                MaterialProperties m = materials[static_cast<size_t>(source)];
                m.kind = MaterialKind::Texture;
                m.textureIndex = -1;
                m.mappingMode = false;
                m.displacementPattern = 0;
                m.displacementStrength = 0.0f;
                m.displacementAmplitude = 0.0f;
                m.reflectionStrength = 0.08f;
                materials[index] = m;
                if (index < brushMap.size())
                    brushMap[index] = BrushImage{ImageType::Image,
                                                 static_cast<uint32_t>(source)};
            }
        }
    }

void SurfaceEffectLabSetup::configureStacks(SurfaceEffectStore& store) {

        store.resize(std::max<size_t>(store.size(),
            static_cast<size_t>(kBase) + static_cast<size_t>(kSurfaceEffectLabMaterialCount)));
        auto clearSlot = [&](int slot) -> SurfaceEffectStack& {
            SurfaceEffectStack& st = store.stack(
                static_cast<size_t>(kBase) + static_cast<size_t>(slot));
            st.clear();
            return st;
        };
        auto apply = [&](SurfaceEffectStack& st, const char* name, bool visualOnly) {
            if (!applySurfaceEffectPreset(st, name, false, nullptr)) return;
            if (!visualOnly) return;
            for (auto& layer : st.layers) {
                if (layer.isGeometric() &&
                    surfaceEffectTypeSupportsGeometry(layer.type) &&
                    layer.type != SurfaceEffectType::SmoothSdf) {
                    layer.mode = SurfaceEffectMode::Visual;
                }
            }
            for (int i = static_cast<int>(st.layers.size()) - 1; i >= 0; --i) {
                if (st.layers[static_cast<size_t>(i)].type == SurfaceEffectType::SmoothSdf)
                    st.removeLayer(static_cast<size_t>(i));
            }
        };
        auto addLayer = [&](SurfaceEffectStack& st, SurfaceEffectType type) -> SurfaceEffectLayer& {
            SurfaceEffectLayer& l = st.addLayer(type);
            return l;
        };

        // Row A (0): original materials — every stack stays empty.
        for (int col = 0; col < kColumns; ++col) clearSlot(slotFor(col, 0));

        // Row B (1): surface appearance effects.
        {
            auto& st = clearSlot(slotFor(0, 1));
            apply(st, "Fine Metal Scratches", true);
        }
        {
            auto& st = clearSlot(slotFor(1, 1));
            apply(st, "Weathered Rock", true);
        }
        {
            auto& st = clearSlot(slotFor(2, 1));
            apply(st, "Polished Granite", true);
        }
        {
            auto& st = clearSlot(slotFor(3, 1));
            apply(st, "Aged Concrete", true);
        }
        {
            auto& st = clearSlot(slotFor(4, 1));
            apply(st, "Weathered Wood", true);
        }

        // Row C (2): multiple stacked appearance layers.
        {
            auto& st = clearSlot(slotFor(0, 2));
            apply(st, "Fine Metal Scratches", true);
            apply(st, "Rusted Metal", true);
            auto& dirt = addLayer(st, SurfaceEffectType::Dirt);
            dirt.name = "Cavity Dirt";
            dirt.spatialScale = glm::vec3(0.35f);
            dirt.maskType = SurfaceEffectMaskType::Fbm;
            dirt.threshold = 0.45f;
            dirt.clamp();
        }
        {
            auto& st = clearSlot(slotFor(1, 2));
            apply(st, "Weathered Rock", true);
            apply(st, "Wet Stone", true);
        }
        {
            auto& st = clearSlot(slotFor(2, 2));
            apply(st, "Polished Granite", true);
            apply(st, "Fine Surface Abrasion", true);
        }
        {
            auto& st = clearSlot(slotFor(3, 2));
            apply(st, "Aged Concrete", true);
            apply(st, "Wet Stone", true);
        }
        {
            auto& st = clearSlot(slotFor(4, 2));
            apply(st, "Weathered Wood", true);
            auto& dirt = addLayer(st, SurfaceEffectType::Dirt);
            dirt.name = "Wood Grime";
            dirt.spatialScale = glm::vec3(0.4f);
            // Graph/SDF mask selecting a procedural graph cavity field.
            dirt.maskType = SurfaceEffectMaskType::Graph;
            dirt.maskGraphIndex = 0;
            dirt.maskEdge = 0.12f;
            dirt.clamp();
        }

        // Row D (3): additional PBR material layers sourced from existing
        // conventional texture materials (no recursive stacks).
        const int extraSource[kColumns] = {15, 67, 68, 7, 67};
        const char* extraName[kColumns] = {
            "Canyon Rock Overlay", "Forest Floor Overlay", "Moss Ground Overlay",
            "Rock Layer Overlay", "Forest Floor Wood Overlay"};
        for (int col = 0; col < kColumns; ++col) {
            auto& st = clearSlot(slotFor(col, 3));
            auto& l = addLayer(st, SurfaceEffectType::MaterialLayer);
            l.name = extraName[col];
            l.materialIndex = extraSource[col];
            l.spatialScale = glm::vec3(0.55f);
            l.maskType = SurfaceEffectMaskType::Fbm;
            l.maskThreshold = 0.45f;
            l.maskEdge = 0.16f;
            l.maskWarp = 0.6f;
            l.channels.albedo.blendMode = SurfaceEffectBlendMode::MaskedMaterial;
            l.clamp();
            if (col == 2) {
                // Reuse the Procedural SDF Studio definition graph table as a
                // full graph-driven appearance layer over the material layer.
                auto& graph = addLayer(st, SurfaceEffectType::Graph);
                graph.name = "Granite Graph Overlay";
                graph.graphIndex = 0;
                graph.graphEntryTable = false;
                graph.spatialScale = glm::vec3(0.42f);
                graph.intensity = 0.55f;
                graph.channels.albedo.intensity = 0.65f;
                graph.channels.normal.intensity = 0.45f;
                graph.channels.roughness.intensity = 0.55f;
                graph.clamp();
            }
        }

        // Row E (4): geometric SDF effects.
        {
            auto& st = clearSlot(slotFor(0, 4));
            apply(st, "Heavy Metal Scratches", false);
        }
        {
            auto& st = clearSlot(slotFor(1, 4));
            apply(st, "Eroded Limestone", false);
            apply(st, "Chipped Stone", false);
        }
        {
            auto& st = clearSlot(slotFor(2, 4));
            apply(st, "Deep Rock Fractures", false);
        }
        {
            auto& st = clearSlot(slotFor(3, 4));
            apply(st, "Cracked Concrete", false);
            apply(st, "Chipped Stone", false);
        }
        {
            auto& st = clearSlot(slotFor(4, 4));
            apply(st, "Chipped Stone", false);
        }

        // Row F (5): secondary-ray showcase materials (reflective/wet stacks).
        {
            auto& st = clearSlot(slotFor(0, 5));
            apply(st, "Fine Metal Scratches", true);
            apply(st, "Wet Stone", true);
        }
        {
            auto& st = clearSlot(slotFor(1, 5));
            apply(st, "Polished Granite", true);
            apply(st, "Wet Stone", true);
        }
        {
            auto& st = clearSlot(slotFor(2, 5));
            apply(st, "Polished Granite", true);
        }
        {
            auto& st = clearSlot(slotFor(3, 5));
            apply(st, "Aged Concrete", true);
            apply(st, "Wet Stone", true);
        }
        {
            auto& st = clearSlot(slotFor(4, 5));
            apply(st, "Weathered Wood", true);
            apply(st, "Wet Stone", true);
        }
        // Extra flat comparison boards.
        clearSlot(kColumns * kRows);
        {
            auto& st = clearSlot(kColumns * kRows + 1);
            apply(st, "Polished Granite", true);
            apply(st, "Fine Surface Abrasion", true);
        }
        store.markChanged();
    }
