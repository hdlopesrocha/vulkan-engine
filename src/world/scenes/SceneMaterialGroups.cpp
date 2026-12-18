#include "src/world/scenes/SceneMaterialGroups.hpp"

#include <vector>

namespace {

// Stable layer indices (mirror src/geometry/materials/SceneMaterialTable.cpp / LandBrush.glsl).
constexpr uint32_t kGrass001 = 3;
constexpr uint32_t kGrass003 = 63;
constexpr uint32_t kGrass004 = 64;
constexpr uint32_t kGrass005 = 65;
constexpr uint32_t kGroundGrass = 22;
constexpr uint32_t kForestFloor = 67;
constexpr uint32_t kGroundForest002 = 68;
constexpr uint32_t kGroundForest003 = 69;
constexpr uint32_t kDeadLeaves = 2;
constexpr uint32_t kDirt007 = 1;
constexpr uint32_t kDirt006 = 66;
constexpr uint32_t kBareDirt = 21;
constexpr uint32_t kMud = 70;
constexpr uint32_t kMudRocks = 48;
constexpr uint32_t kWet002 = 71;
constexpr uint32_t kWet003 = 73;
constexpr uint32_t kWetPebbles = 72;
constexpr uint32_t kPebbles005 = 49;
constexpr uint32_t kPebbles006 = 50;
constexpr uint32_t kPath001 = 75;
constexpr uint32_t kPath002 = 76;
constexpr uint32_t kPath003 = 77;
constexpr uint32_t kRock021 = 7;
constexpr uint32_t kRock006 = 17;
constexpr uint32_t kRock018 = 24;
constexpr uint32_t kRock001 = 25;
constexpr uint32_t kRockMoss = 74;
constexpr uint32_t kRockWet = 47;
constexpr uint32_t kCanyon = 15;
constexpr uint32_t kSand007 = 8;
constexpr uint32_t kSand002 = 10;
constexpr uint32_t kSnow = 9;

MaterialVariation var(uint32_t material, float weight = 1.0f, float bias = 0.0f) {
    MaterialVariation v;
    v.materialIndex = material;
    v.weight = weight;
    v.bias = bias;
    return v;
}

GroupMixerSettings mixer(uint32_t layer, float scale, float contrast, float width,
                         uint32_t octaves, float heightInfluence = 0.0f,
                         float heightMin = -1.0e9f, float heightMax = 1.0e9f) {
    GroupMixerSettings s;
    s.noiseLayer = layer;
    s.noiseScale = scale;
    s.blendContrast = contrast;
    s.blendWidth = width;
    s.octaves = octaves;
    s.heightInfluence = heightInfluence;
    s.heightMin = heightMin;
    s.heightMax = heightMax;
    return s;
}

} // namespace

MaterialMixLibrary buildSceneMaterialMixLibrary(uint32_t materialCount,
                                                uint32_t firstMixerLayer,
                                                uint32_t mixerCount) {
    MaterialMixLibrary lib;
    lib.setMaterialCount(materialCount);

    // ── Material Groups (level 1) ───────────────────────────────────────
    // Group ids are the order below; keep them stable for vegetation rules.
    MaterialGroup grass;
    grass.name = "Grass";
    grass.variations = {var(kGrass001), var(kGrass003), var(kGrass004), var(kGrass005)};
    grass.mixer = mixer(0u, 0.010f, 1.15f, 0.60f, 3u);
    grass.variationInfluence = 0.60f;
    grass.vegetationDensity = glm::vec4(1.00f, 0.15f, 0.70f, 0.35f);
    grass.vegetationTint = glm::vec4(1.00f, 1.02f, 0.92f, 0.15f);
    const uint32_t grassId = lib.addGroup(grass);

    MaterialGroup rock;
    rock.name = "Rock";
    rock.variations = {var(kRock021), var(kRock006), var(kRock018), var(kRock001)};
    rock.mixer = mixer(1u, 0.018f, 1.30f, 0.45f, 3u);
    rock.variationInfluence = 0.45f;
    rock.vegetationDensity = glm::vec4(0.05f, 0.00f, 0.05f, 0.02f);
    rock.vegetationTint = glm::vec4(0.86f, 0.92f, 0.84f, 0.00f);
    const uint32_t rockId = lib.addGroup(rock);

    MaterialGroup soil;
    soil.name = "Soil";
    soil.variations = {var(kDirt007), var(kDirt006), var(kBareDirt)};
    soil.mixer = mixer(2u, 0.014f, 1.10f, 0.55f, 2u);
    soil.variationInfluence = 0.50f;
    soil.vegetationDensity = glm::vec4(0.50f, 0.35f, 0.40f, 0.60f);
    soil.vegetationTint = glm::vec4(0.98f, 0.94f, 0.82f, 0.20f);
    const uint32_t soilId = lib.addGroup(soil);

    MaterialGroup sand;
    sand.name = "Sand";
    sand.variations = {var(kSand007), var(kSand002)};
    sand.mixer = mixer(3u, 0.035f, 1.20f, 0.50f, 3u);
    sand.variationInfluence = 0.55f;
    sand.vegetationDensity = glm::vec4(0.08f, 0.00f, 0.05f, 0.03f);
    sand.vegetationTint = glm::vec4(1.05f, 0.98f, 0.82f, 0.00f);
    const uint32_t sandId = lib.addGroup(sand);

    MaterialGroup mud;
    mud.name = "Mud";
    mud.variations = {var(kMud), var(kWet002), var(kWet003), var(kMudRocks)};
    mud.mixer = mixer(4u, 0.020f, 1.25f, 0.50f, 3u);
    mud.variationInfluence = 0.55f;
    mud.vegetationDensity = glm::vec4(0.10f, 0.05f, 0.20f, 0.10f);
    mud.vegetationTint = glm::vec4(0.82f, 0.88f, 0.78f, 0.00f);
    const uint32_t mudId = lib.addGroup(mud);

    MaterialGroup forestFloor;
    forestFloor.name = "Forest Floor";
    forestFloor.variations = {var(kForestFloor), var(kGroundForest003),
                              var(kGroundForest002), var(kDeadLeaves)};
    forestFloor.mixer = mixer(5u, 0.012f, 1.05f, 0.65f, 3u);
    forestFloor.variationInfluence = 0.65f;
    // The OSM woodland brushes paint this whole group, so it also carries the
    // densest understory: leaf litter, ferns and ground plants (the tree band
    // is already 1.0).
    forestFloor.vegetationDensity = glm::vec4(0.35f, 0.85f, 1.00f, 1.00f);
    forestFloor.vegetationTint = glm::vec4(0.92f, 1.00f, 0.86f, 0.80f);
    const uint32_t forestId = lib.addGroup(forestFloor);

    MaterialGroup moss;
    moss.name = "Moss";
    moss.variations = {var(kRockMoss)};
    moss.mixer = mixer(6u, 0.045f, 1.35f, 0.40f, 2u);
    moss.variationInfluence = 0.50f;
    moss.vegetationDensity = glm::vec4(0.20f, 0.10f, 0.50f, 0.15f);
    moss.vegetationTint = glm::vec4(0.84f, 0.96f, 0.80f, 0.10f);
    const uint32_t mossId = lib.addGroup(moss);

    MaterialGroup gravel;
    gravel.name = "Gravel";
    gravel.variations = {var(kPebbles005), var(kPebbles006)};
    gravel.mixer = mixer(7u, 0.040f, 1.20f, 0.45f, 2u);
    gravel.variationInfluence = 0.55f;
    gravel.vegetationDensity = glm::vec4(0.05f, 0.00f, 0.10f, 0.08f);
    gravel.vegetationTint = glm::vec4(0.94f, 0.94f, 0.90f, 0.00f);
    const uint32_t gravelId = lib.addGroup(gravel);

    MaterialGroup leaves;
    leaves.name = "Leaves";
    leaves.variations = {var(kDeadLeaves)};
    leaves.mixer = mixer(0u, 0.030f, 1.0f, 0.5f, 1u);
    leaves.variationInfluence = 0.0f;
    leaves.vegetationDensity = glm::vec4(0.25f, 0.20f, 0.60f, 0.70f);
    leaves.vegetationTint = glm::vec4(0.98f, 0.90f, 0.78f, 0.55f);
    const uint32_t leavesId = lib.addGroup(leaves);

    MaterialGroup snow;
    snow.name = "Snow";
    snow.variations = {var(kSnow)};
    snow.mixer = mixer(1u, 0.050f, 1.0f, 0.5f, 1u);
    snow.variationInfluence = 0.0f;
    snow.vegetationDensity = glm::vec4(0.00f, 0.00f, 0.00f, 0.00f);
    snow.vegetationTint = glm::vec4(1.00f, 1.00f, 1.00f, 0.00f);
    const uint32_t snowId = lib.addGroup(snow);

    MaterialGroup paving;
    paving.name = "Paving";
    paving.variations = {var(kPath001), var(kPath002), var(kPath003), var(kCanyon)};
    paving.mixer = mixer(2u, 0.060f, 1.30f, 0.40f, 2u);
    paving.variationInfluence = 0.35f;

    // Natural materials that the palette uses outside the main families get
    // their own single-variation groups, so vegetation rules and debug views
    // can still refer to a group id for every natural terrain material.
    MaterialGroup canyon;
    canyon.name = "Canyon Rock";
    canyon.variations = {var(kCanyon)};
    canyon.mixer = mixer(3u, 0.030f, 1.0f, 0.5f, 1u);
    canyon.variationInfluence = 0.0f;
    canyon.vegetationDensity = glm::vec4(0.02f, 0.00f, 0.04f, 0.01f);
    canyon.vegetationTint = glm::vec4(0.90f, 0.86f, 0.80f, 0.0f);
    const uint32_t canyonId = lib.addGroup(canyon);

    MaterialGroup meadow;
    meadow.name = "Ground Grass";
    meadow.variations = {var(kGroundGrass)};
    meadow.mixer = mixer(4u, 0.020f, 1.0f, 0.5f, 1u);
    meadow.variationInfluence = 0.0f;
    meadow.vegetationDensity = glm::vec4(0.85f, 0.20f, 0.65f, 0.30f);
    meadow.vegetationTint = glm::vec4(1.00f, 1.00f, 0.90f, 0.10f);
    const uint32_t meadowId = lib.addGroup(meadow);

    // Wet families are single-variation groups: they are only painted at the
    // water line, so their group mixer must never blend them into dry highland
    // gravel/rock.
    MaterialGroup wetGravel;
    wetGravel.name = "Wet Gravel";
    wetGravel.variations = {var(kWetPebbles)};
    wetGravel.mixer = mixer(5u, 0.040f, 1.0f, 0.5f, 1u);
    wetGravel.variationInfluence = 0.0f;
    wetGravel.vegetationDensity = glm::vec4(0.02f, 0.00f, 0.04f, 0.01f);
    wetGravel.vegetationTint = glm::vec4(0.88f, 0.92f, 0.86f, 0.0f);
    const uint32_t wetGravelId = lib.addGroup(wetGravel);

    MaterialGroup wetRock;
    wetRock.name = "Wet Rock";
    wetRock.variations = {var(kRockWet)};
    wetRock.mixer = mixer(6u, 0.045f, 1.0f, 0.5f, 1u);
    wetRock.variationInfluence = 0.0f;
    wetRock.vegetationDensity = glm::vec4(0.00f, 0.00f, 0.02f, 0.00f);
    wetRock.vegetationTint = glm::vec4(0.84f, 0.90f, 0.86f, 0.0f);
    const uint32_t wetRockId = lib.addGroup(wetRock);

    paving.vegetationDensity = glm::vec4(0.02f, 0.00f, 0.05f, 0.02f);
    paving.vegetationTint = glm::vec4(0.95f, 0.95f, 0.92f, 0.00f);
    const uint32_t pavingId = lib.addGroup(paving);

    // ── Brush resolution (level 1 for plain terrain materials) ──────────
    // Every natural material keeps its own assignment as the group's primary
    // variation, so the Land Brush palette still decides which member of the
    // family dominates. Mixer slots (the old pre-generated layers) are wired
    // to Terrain Group Mixers below.
    lib.resizeBrushes(materialCount);
    auto assignGroup = [&](uint32_t groupId,
                           std::initializer_list<uint32_t> members) {
        for (uint32_t m : members) lib.setBrushGroup(m, groupId, m);
    };
    assignGroup(grassId, {kGrass001, kGrass003, kGrass004, kGrass005});
    assignGroup(rockId, {kRock021, kRock006, kRock018, kRock001});
    assignGroup(soilId, {kDirt007, kDirt006, kBareDirt});
    assignGroup(sandId, {kSand007, kSand002});
    assignGroup(mudId, {kMud, kWet002, kWet003, kMudRocks});
    assignGroup(forestId, {kForestFloor, kGroundForest003, kGroundForest002});
    assignGroup(mossId, {kRockMoss});
    assignGroup(gravelId, {kPebbles005, kPebbles006});
    assignGroup(wetRockId, {kRockWet});
    assignGroup(wetGravelId, {kWetPebbles});
    assignGroup(leavesId, {kDeadLeaves});
    assignGroup(snowId, {kSnow});
    assignGroup(pavingId, {kPath001, kPath002, kPath003});
    assignGroup(canyonId, {kCanyon});
    assignGroup(meadowId, {kGroundGrass});

    // ── Terrain Group Mixers (level 2), aligned with sceneMixerDescs ─────
    // Each entry keeps the legacy source pair as the pinned primary variation
    // and adds the two families' own variation mixers around it. The result is
    // the same geographic transition, now evaluated on the GPU instead of
    // being baked into a combined layer.
    struct MixSpec {
        const char* name;
        uint32_t groupA;
        uint32_t pinA;
        uint32_t groupB;
        uint32_t pinB;
        uint32_t noiseLayer;
    };
    const std::vector<MixSpec> specs = {
        // Height/slope transitions.
        {"Grass + Sand", grassId, kGrass001, sandId, kSand007, 0u},
        {"Grass + Snow", grassId, kGrass001, snowId, kSnow, 1u},
        {"Rock + Grass", rockId, kRock021, grassId, kGrass001, 2u},
        {"Rock + Snow", rockId, kRock021, snowId, kSnow, 3u},
        {"Rock + Sand", rockId, kRock021, sandId, kSand007, 4u},
        // Ground palette seams.
        {"Grass + Grass", grassId, kGrass001, grassId, kGrass003, 0u},
        {"Grass + Grass", grassId, kGrass003, grassId, kGrass004, 1u},
        {"Grass + Grass", grassId, kGrass004, grassId, kGrass005, 2u},
        {"Grass + Ground Grass", grassId, kGrass005, meadowId, kGroundGrass, 3u},
        {"Ground Grass + Forest Floor", meadowId, kGroundGrass, forestId, kGroundForest003, 4u},
        {"Forest Floor", forestId, kGroundForest003, forestId, kGroundForest002, 5u},
        {"Forest Floor", forestId, kGroundForest002, forestId, kForestFloor, 6u},
        {"Forest Floor + Leaves", forestId, kForestFloor, leavesId, kDeadLeaves, 7u},
        {"Leaves + Soil", leavesId, kDeadLeaves, soilId, kDirt007, 0u},
        {"Soil", soilId, kDirt007, soilId, kDirt006, 1u},
        {"Soil", soilId, kDirt006, soilId, kBareDirt, 2u},
        {"Soil + Gravel", soilId, kBareDirt, gravelId, kPebbles005, 3u},
        {"Mud", mudId, kMud, mudId, kWet002, 4u},
        {"Mud", mudId, kWet002, mudId, kWet003, 5u},
        {"Mud", mudId, kWet003, mudId, kMudRocks, 6u},
        {"Mud + Wet Gravel", mudId, kMudRocks, wetGravelId, kWetPebbles, 7u},
        {"Wet Gravel + Gravel", wetGravelId, kWetPebbles, gravelId, kPebbles005, 0u},
        {"Gravel", gravelId, kPebbles005, gravelId, kPebbles006, 1u},
        {"Gravel + Rock", gravelId, kPebbles006, canyonId, kCanyon, 2u},
        {"Gravel + Sand", gravelId, kPebbles005, sandId, kSand007, 3u},
        {"Sand", sandId, kSand007, sandId, kSand002, 4u},
        {"Paving + Rock", pavingId, kPath003, canyonId, kCanyon, 5u},
        // Rock palette seams.
        {"Rock", rockId, kRock021, rockId, kRock006, 6u},
        {"Rock", rockId, kRock006, rockId, kRock018, 7u},
        {"Rock", rockId, kRock018, rockId, kRock001, 0u},
        {"Rock + Moss", rockId, kRock001, mossId, kRockMoss, 1u},
        {"Moss + Wet Rock", mossId, kRockMoss, wetRockId, kRockWet, 2u},
        {"Wet Rock + Rock", wetRockId, kRockWet, canyonId, kCanyon, 3u},
    };

    for (uint32_t i = 0; i < mixerCount && i < specs.size(); ++i) {
        const MixSpec& s = specs[i];
        TerrainGroupMixer t;
        t.name = s.name;
        t.groups.push_back(TerrainGroupEntry{s.groupA, s.pinA, 1.0f, 0u});
        if (s.groupB != s.groupA || s.pinB != s.pinA)
            t.groups.push_back(TerrainGroupEntry{s.groupB, s.pinB, 1.0f, 0u});
        // Level 2 uses its own noise: wider, slightly softer than level 1 so
        // the family transition reads as broad terrain shape while the
        // variation breakup stays fine-grained.
        t.mixer = mixer(s.noiseLayer, 0.008f, 1.0f, 0.55f, 2u);
        const uint32_t mixerId = lib.addTerrainMixer(t);

        MaterialMixDefinition def;
        def.name = s.name;
        def.terrainMixer = mixerId;
        def.fallbackMaterial = s.pinA;
        const uint32_t defId = lib.addMixDefinition(def);
        lib.setBrushMix(firstMixerLayer + i, defId);
    }

    // ── Extra reusable terrain definitions ──────────────────────────────
    // Not painted by the current Land Brush, but available as shared mix
    // definitions (tests, custom brushes, tooling). Keeping them in the same
    // library avoids duplicating group/mixer data for a new combination.
    auto addExtra = [&](const char* name, uint32_t groupA, uint32_t pinA,
                        uint32_t groupB, uint32_t pinB, uint32_t noiseLayer) {
        TerrainGroupMixer t;
        t.name = name;
        t.groups.push_back(TerrainGroupEntry{groupA, pinA, 1.0f, 0u});
        t.groups.push_back(TerrainGroupEntry{groupB, pinB, 1.0f, 0u});
        t.mixer = mixer(noiseLayer, 0.008f, 1.0f, 0.55f, 2u);
        const uint32_t mixerId = lib.addTerrainMixer(t);
        MaterialMixDefinition def;
        def.name = name;
        def.terrainMixer = mixerId;
        def.fallbackMaterial = pinA;
        lib.addMixDefinition(def);
    };
    addExtra("Grass + Soil", grassId, kGrass001, soilId, kDirt007, 4u);
    addExtra("Soil + Mud", soilId, kDirt007, mudId, kMud, 7u);
    addExtra("Rock + Soil", rockId, kRock021, soilId, kDirt007, 5u);
    addExtra("Grass + Forest Floor", grassId, kGrass001, forestId, kForestFloor, 6u);

    return lib;
}
