#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>

#include "src/core/math/geometry/BoundingBox.hpp"
#include "src/core/math/geometry/Transformation.hpp"
#include "src/core/types/BrushImage.hpp"
#include "src/core/types/MaterialProperties.hpp"
#include "src/core/types/SecondarySdfOperation.hpp"
#include "src/geometry/brushes/brush/SimpleBrush.hpp"
#include "src/geometry/brushes/textureCoordinates/TriplanarMappingPainter.hpp"
#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/geometry/materials/SurfaceEffectPreset.hpp"
#include "src/geometry/materials/SurfaceEffectStore.hpp"
#include "src/geometry/octree/Octree.hpp"
#include "src/geometry/octree/Simplifier.hpp"
#include "src/geometry/sdf/operations/AddSignedDistanceOperation.hpp"
#include "src/geometry/sdf/primitives/BoxDistanceFunction.hpp"
#include "src/geometry/sdf/primitives/SphereDistanceFunction.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/scenes/SceneLoaderCallback.hpp"
#include "src/world/scenes/document/SceneDocument.hpp"
#include "src/world/scenes/document/SceneJson.hpp"

// Surface Effects Lab scene demonstration. Materials are organised as five
// columns (metal, stone, granite, concrete, wood) by six rows (A original,
// B appearance effects, C multiple layers, D additional PBR material source,
// E geometric SDF effects, F secondary-ray / reflection showcase). Two flat
// comparison boards show original versus layered stone. Every object uses a
// dedicated lab material slot that shares the existing source texture layers.
class SurfaceEffectsLabLoader : public SceneLoaderCallback {
public:
    static constexpr uint32_t kBase = kSurfaceEffectLabMaterialBase;
    static constexpr int kColumns = 5;
    static constexpr int kRows = 6;
    static constexpr int kExtraSlots = 2;
    static constexpr int kSourceByColumn[kColumns] = {5, 7, 25, 12, 33};
    // Column source layers: 5 Metal_Pattern_008, 7 Rough_rock_021,
    // 25 Rough_rock_001 (granite), 12 Concrete_Blocks_013, 33 Wood_015.

    static int slotFor(int column, int row) { return column * kRows + row; }
    static int materialIndexForSlot(int slot) {
        return static_cast<int>(kBase) + slot;
    }

    static void configureLabMaterials(std::vector<MaterialProperties>& materials,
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

    static void configureStacks(SurfaceEffectStore& store) {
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

    void loadScene(std::vector<Octree*>& octrees,
                   std::vector<Octree::OctreeNodeDataHandler>& updateHandlers,
                   std::vector<Octree::OctreeNodeDataHandler>& deleteHandlers) override {
        if (octrees.empty() || !octrees[0]) return;
        Octree& layer = *octrees[0];
        Octree::OctreeNodeDataHandler update;
        Octree::OctreeNodeDataHandler remove;
        if (!updateHandlers.empty()) update = updateHandlers[0];
        if (!deleteHandlers.empty()) remove = deleteHandlers[0];

        float rootHalfExtent = 8.0f;
        float floorTile = 0.45f;
        float floorSimplifier = 0.008f;
        glm::vec3 floorCenter(0.0f, -0.25f, 0.3f);
        glm::vec3 floorHalfExtents(5.5f, 0.25f, 5.5f);
        float tile = 0.09f;
        float objectSimplifier = 0.006f;
        if (const SceneDocument* document = sceneDocument()) {
            double number = 0.0;
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "rootHalfExtent", number) && number > 0.0)
                rootHalfExtent = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration, "objectsTile",
                                    number) && number > 0.0)
                tile = static_cast<float>(number);
            if (sceneJsonReadNumber(document->sceneConfiguration,
                                    "objectsSimplifier", number) &&
                number >= 0.0) {
                objectSimplifier = static_cast<float>(number);
            }
            if (const geojson::Value* floor =
                    document->configMember("floor");
                floor && floor->isObject()) {
                sceneJsonReadVec3(sceneJsonMember(*floor, "center"), floorCenter);
                sceneJsonReadVec3(sceneJsonMember(*floor, "halfExtents"),
                                  floorHalfExtents);
                if (sceneJsonReadNumber(*floor, "tileSize", number) &&
                    number > 0.0)
                    floorTile = static_cast<float>(number);
                if (sceneJsonReadNumber(*floor, "simplifier", number) &&
                    number >= 0.0)
                    floorSimplifier = static_cast<float>(number);
            }
        }
        layer.setMin(glm::vec3(-rootHalfExtent));
        layer.setLength(2.0f * rootHalfExtent);
        layer.reset();

        // Static floor slab (existing Stone_Floor_002 source layer; no stack).
        {
            const Simplifier simplifier(floorSimplifier);
            BoundingBox box(floorCenter - floorHalfExtents,
                            floorCenter + floorHalfExtents);
            Transformation model(floorHalfExtents, floorCenter, 0.0f, 0.0f,
                                 0.0f);
            BoxDistanceFunction shape(model, floorTile);
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(materialIndexForSlot(kColumns * kRows + kExtraSlots)),
                        TriplanarMappingPainter(), floorTile, simplifier, update, remove);
            std::cout << "\tsurface effects lab: static floor slab (material "
                      << materialIndexForSlot(kColumns * kRows + kExtraSlots) << ")\n";
        }

        const Simplifier simplifier(objectSimplifier);
        auto stampBox = [&](glm::vec3 center, glm::vec3 half, int material,
                            const char* label) {
            Transformation model(half, center, 0.0f, 0.0f, 0.0f);
            BoxDistanceFunction shape(model, tile);
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(material), TriplanarMappingPainter(), tile,
                        simplifier, update, remove);
            std::cout << "\tsurface effects lab: " << label << " (material "
                      << material << ")\n";
        };
        auto stampSphere = [&](glm::vec3 center, float radius, int material,
                               const char* label) {
            Transformation model(glm::vec3(radius), center, 0.0f, 0.0f, 0.0f);
            SphereDistanceFunction shape(model, tile);
            layer.apply(AddSignedDistanceOperation(), shape,
                        SimpleBrush(material), TriplanarMappingPainter(), tile,
                        simplifier, update, remove);
            std::cout << "\tsurface effects lab: " << label << " (material "
                      << material << ")\n";
        };

        if (const SceneDocument* document = sceneDocument()) {
            if (!document->objects.empty()) {
                for (const geojson::Value& object : document->objects) {
                    if (!object.isObject()) continue;
                    std::string shapeName;
                    sceneJsonReadString(object, "shape", shapeName);
                    glm::vec3 center(0.0f);
                    sceneJsonReadVec3(sceneJsonMember(object, "center"), center);
                    double number = 0.0;
                    int material = materialIndexForSlot(0);
                    if (sceneJsonReadNumber(object, "materialSlot", number))
                        material = materialIndexForSlot(
                            static_cast<int>(std::llround(number)));
                    std::string label;
                    if (!sceneJsonReadString(object, "label", label))
                        sceneJsonReadString(object, "id", label);
                    if (label.empty()) label = shapeName;
                    if (shapeName == "box") {
                        glm::vec3 half(1.0f);
                        if (!sceneJsonReadVec3(
                                sceneJsonMember(object, "halfExtents"), half)) {
                            continue;
                        }
                        stampBox(center, half, material, label.c_str());
                    } else if (shapeName == "sphere") {
                        if (!sceneJsonReadNumber(object, "radius", number) ||
                            number <= 0.0) {
                            continue;
                        }
                        stampSphere(center, static_cast<float>(number), material,
                                    label.c_str());
                    }
                }
                return;
            }
        }

        static const char* kColName[kColumns] = {"Metal", "Stone", "Granite",
                                                 "Concrete", "Wood"};
        static const char* kRowName[kRows] = {"A Original", "B Appearance",
                                              "C Multi Layer", "D Extra Material",
                                              "E Geometric SDF", "F Secondary Rays"};
        for (int row = 0; row < kRows; ++row) {
            const float z = -3.0f + static_cast<float>(row) * 1.25f;
            for (int col = 0; col < kColumns; ++col) {
                const float x = -3.4f + static_cast<float>(col) * 1.7f;
                const int mat = materialIndexForSlot(slotFor(col, row));
                std::string label = std::string(kRowName[row]) + " / " +
                                    kColName[col];
                if (col == 3 || col == 4) {
                    stampBox(glm::vec3(x, 0.38f, z), glm::vec3(0.40f, 0.38f, 0.40f),
                             mat, label.c_str());
                } else {
                    stampSphere(glm::vec3(x, 0.45f, z), 0.45f, mat, label.c_str());
                }
            }
        }
        // Flat comparison boards in front of the grid.
        stampBox(glm::vec3(-0.95f, 0.10f, 4.15f), glm::vec3(0.82f, 0.10f, 0.40f),
                 materialIndexForSlot(kColumns * kRows), "Flat board original");
        stampBox(glm::vec3(0.95f, 0.10f, 4.15f), glm::vec3(0.82f, 0.10f, 0.40f),
                 materialIndexForSlot(kColumns * kRows + 1),
                 "Flat board polished/abraded");
    }

    SceneCameraPose cameraPose() const override {
        // Three-quarter elevated view of the five-by-six comparison grid plus
        // the flat boards in front.
        SceneCameraPose pose = makeSceneCameraPose(
            glm::vec3(0.0f, 4.7f, 11.2f), 0.0f, -22.0f, 0.0f);
        pose.farPlane = 500.0f;
        return pose;
    }
};
