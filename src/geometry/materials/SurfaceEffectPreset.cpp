#include "src/geometry/materials/SurfaceEffectPreset.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "src/core/io/JsonWriter.hpp"

namespace {

SurfaceEffectLayer makeLayer(SurfaceEffectType type, const std::string& name,
                             uint32_t seed, float intensity) {
    SurfaceEffectLayer l;
    l.type = type;
    l.name = name;
    l.setTypeDefaults();
    l.name = name;
    l.seed = seed;
    l.intensity = intensity;
    return l;
}

void saveSpec(SurfaceEffectLayer& l, const glm::vec3& scale, float freq,
              float threshold, float edge, const glm::vec3& direction,
              const glm::vec3& orientation) {
    l.spatialScale = scale;
    l.frequency = freq;
    l.threshold = threshold;
    l.edgeWidth = edge;
    l.direction = direction;
    l.orientation = orientation;
    l.clamp();
}

SurfaceEffectPreset makePreset(const char* name, const char* desc,
                               std::vector<SurfaceEffectLayer> layers) {
    SurfaceEffectPreset p;
    p.name = name;
    p.description = desc;
    for (size_t i = 0; i < layers.size(); ++i) {
        layers[i].id = static_cast<uint32_t>(i + 1);
        layers[i].clamp();
    }
    p.layers = std::move(layers);
    return p;
}


std::vector<SurfaceEffectPreset> buildPresets() {
    std::vector<SurfaceEffectPreset> list;

    {
        auto a = makeLayer(SurfaceEffectType::Scratches, "Fine Micro Scratches",
                           1101u, 0.65f);
        saveSpec(a, glm::vec3(0.10f), 1.8f, 0.38f, 0.05f,
                 glm::vec3(0.45f, 0.30f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        a.maskDensity = 1.2f;
        a.channels.albedo.intensity = 0.30f;
        a.channels.normal.intensity = 0.70f;
        a.channels.roughness.intensity = 0.30f;
        a.channels.metallic.intensity = 0.40f;
        a.heightScale = 0.0015f;
        list.push_back(makePreset("Fine Metal Scratches",
            "Dense shallow micro-scratches exposing slightly brighter metal.",
            {a}));
    }
    {
        auto a = makeLayer(SurfaceEffectType::Scratches, "Heavy Medium Scratches",
                           1102u, 1.0f);
        saveSpec(a, glm::vec3(0.28f), 1.15f, 0.30f, 0.9f,
                 glm::vec3(0.55f, 0.12f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        a.maskDensity = 0.75f;
        a.blendMode = SurfaceEffectBlendMode::Overlay;
        a.mode = SurfaceEffectMode::Geometric;
        a.channels.albedo.intensity = 0.45f;
        a.channels.normal.intensity = 0.9f;
        a.channels.roughness.intensity = 0.45f;
        a.channels.metallic.intensity = 0.65f;
        a.heightScale = 0.004f;
        a.depth = 0.008f; a.maxBound = 0.012f; a.wavelength = 0.05f;
        list.push_back(makePreset("Heavy Metal Scratches",
            "Deeper medium scratches with real geometric grooves.",
            {a}));
    }
    {
        auto a = makeLayer(SurfaceEffectType::Scratches, "Brushed Grain",
                           1103u, 0.55f);
        saveSpec(a, glm::vec3(0.06f, 0.5f, 0.40f), 2.0f, 0.42f, 0.10f,
                 glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        a.maskDensity = 1.8f;
        a.channels.albedo.intensity = 0.2f;
        a.channels.normal.intensity = 0.55f;
        a.channels.roughness.intensity = 0.4f;
        list.push_back(makePreset("Brushed Steel",
            "Directional fine brushing with anisotropic normal breakup.", {a}));
    }
    {
        auto rust = makeLayer(SurfaceEffectType::Rust, "Oxide Patches",
                              1110u, 0.85f);
        saveSpec(rust, glm::vec3(0.32f), 1.1f, 0.52f, 0.16f,
                 glm::vec3(0.0f, 0.2f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        rust.maskType = SurfaceEffectMaskType::Fbm;
        rust.maskWarp = 0.7f;
        auto dirt = makeLayer(SurfaceEffectType::Dirt, "Cavity Grime",
                              1111u, 0.55f);
        saveSpec(dirt, glm::vec3(0.55f), 1.0f, 0.42f, 0.18f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        list.push_back(makePreset("Aged Steel",
            "Mild oxidation and dirt accumulation on weathered steel.",
            {rust, dirt}));
    }
    {
        auto rust = makeLayer(SurfaceEffectType::Rust, "Rust Bloom",
                              1120u, 1.0f);
        saveSpec(rust, glm::vec3(0.24f), 1.35f, 0.48f, 0.22f,
                 glm::vec3(0.3f, 0.4f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        rust.maskType = SurfaceEffectMaskType::Voronoi;
        rust.maskWarp = 0.5f;
        rust.channels.albedo.intensity = 1.0f;
        rust.channels.roughness.intensity = 0.9f;
        rust.channels.metallic.intensity = 1.0f;
        rust.channels.ao.intensity = 0.55f;
        auto pores = makeLayer(SurfaceEffectType::Pores, "Rust Pitting",
                               1121u, 0.6f);
        saveSpec(pores, glm::vec3(0.12f), 1.4f, 0.4f, 0.08f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        pores.channels.albedo.intensity = 0.3f;
        pores.channels.roughness.intensity = 0.3f;
        list.push_back(makePreset("Rusted Metal",
            "Heavy rust bloom with pitting and reduced metallic response.",
            {rust, pores}));
    }
    {
        auto corr = makeLayer(SurfaceEffectType::Corrosion, "Corrosion Bloom",
                              1130u, 0.95f);
        saveSpec(corr, glm::vec3(0.2f), 1.6f, 0.44f, 0.2f,
                 glm::vec3(0.0f, 0.5f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        corr.maskType = SurfaceEffectMaskType::Worley;
        corr.spatialScale = glm::vec3(0.22f);
        corr.channels.albedo.intensity = 1.0f;
        corr.channels.metallic.intensity = 1.0f;
        corr.channels.roughness.intensity = 0.95f;
        auto pits = makeLayer(SurfaceEffectType::Pores, "Corrosion Pits",
                              1131u, 0.9f);
        saveSpec(pits, glm::vec3(0.09f), 1.8f, 0.38f, 0.08f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        pits.mode = SurfaceEffectMode::Geometric;
        pits.channels.albedo.intensity = 0.55f;
        pits.channels.roughness.intensity = 0.5f;
        pits.depth = 0.007f; pits.maxBound = 0.012f; pits.wavelength = 0.035f;
        list.push_back(makePreset("Corroded Industrial Metal",
            "Deep corrosion bloom, chemical staining and geometric pitting.",
            {corr, pits}));
    }
    {
        auto polish = makeLayer(SurfaceEffectType::Polish, "Granite Polish",
                                1140u, 0.9f);
        saveSpec(polish, glm::vec3(0.65f), 1.0f, 0.42f, 0.22f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        polish.maskType = SurfaceEffectMaskType::Fbm;
        polish.maskWarp = 0.8f;
        polish.channels.normal.intensity = 0.75f;
        polish.channels.roughness.intensity = 0.95f;
        polish.channels.wetness.intensity = 0.25f;
        polish.tint = glm::vec3(0.78f, 0.77f, 0.74f);
        list.push_back(makePreset("Polished Granite",
            "Selective micro-normal smoothing and low-roughness polish patches.",
            {polish}));
    }
    {
        auto ero = makeLayer(SurfaceEffectType::Erosion, "Limestone Erosion",
                             1150u, 0.95f);
        saveSpec(ero, glm::vec3(0.42f), 1.1f, 0.40f, 0.16f,
                 glm::vec3(0.0f, 0.4f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        ero.mode = SurfaceEffectMode::Geometric;
        ero.maskType = SurfaceEffectMaskType::Ridged;
        ero.channels.albedo.intensity = 0.55f;
        ero.channels.normal.intensity = 0.8f;
        ero.channels.roughness.intensity = 0.5f;
        ero.depth = 0.018f; ero.maxBound = 0.028f; ero.wavelength = 0.11f;
        list.push_back(makePreset("Eroded Limestone",
            "Rounded multi-scale erosion pockets cut into the SDF surface.",
            {ero}));
    }
    {
        auto ero = makeLayer(SurfaceEffectType::Erosion, "Rock Erosion",
                             1160u, 0.9f);
        saveSpec(ero, glm::vec3(0.5f), 1.0f, 0.46f, 0.18f,
                 glm::vec3(0.2f, 0.6f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        ero.maskType = SurfaceEffectMaskType::Fbm;
        auto moss = makeLayer(SurfaceEffectType::Moss, "Crevice Moss", 1161u, 0.7f);
        saveSpec(moss, glm::vec3(0.36f), 1.0f, 0.55f, 0.18f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        auto wet = makeLayer(SurfaceEffectType::WetFilm, "Damp Sheen", 1162u, 0.5f);
        wet.spatialScale = glm::vec3(0.5f);
        list.push_back(makePreset("Weathered Rock",
            "Erosion, patchy moss and damp sheen on exposed rock.",
            {ero, moss, wet}));
    }
    {
        auto cracks = makeLayer(SurfaceEffectType::Cracks, "Fracture Network",
                                1170u, 0.9f);
        saveSpec(cracks, glm::vec3(0.32f), 1.2f, 0.24f, 0.06f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        cracks.mode = SurfaceEffectMode::Geometric;
        cracks.maskType = SurfaceEffectMaskType::Fracture;
        cracks.depth = 0.02f; cracks.maxBound = 0.03f; cracks.wavelength = 0.08f;
        cracks.channels.albedo.intensity = 0.9f;
        cracks.channels.normal.intensity = 0.85f;
        auto dirt = makeLayer(SurfaceEffectType::Dirt, "Crack Dirt", 1171u, 0.45f);
        dirt.spatialScale = glm::vec3(0.45f);
        list.push_back(makePreset("Cracked Concrete",
            "Voronoi fracture network with dark interior and surface dirt.",
            {cracks, dirt}));
    }
    {
        auto mud = makeLayer(SurfaceEffectType::Dirt, "Dry Mud Crust",
                             1180u, 0.95f);
        saveSpec(mud, glm::vec3(0.34f), 1.3f, 0.44f, 0.16f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        mud.maskType = SurfaceEffectMaskType::Fracture;
        mud.tint = glm::vec3(0.27f, 0.20f, 0.14f);
        auto grain = makeLayer(SurfaceEffectType::Grain, "Cracked Grain", 1181u, 0.65f);
        grain.spatialScale = glm::vec3(0.05f);
        list.push_back(makePreset("Dry Mud",
            "Gravity-assisted dried mud and sediment crust with fine grain.",
            {mud, grain}));
    }
    {
        auto wear = makeLayer(SurfaceEffectType::Weathering, "Wood Weathering",
                              1190u, 0.75f);
        saveSpec(wear, glm::vec3(0.36f), 1.4f, 0.45f, 0.16f,
                 glm::vec3(1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        wear.maskType = SurfaceEffectMaskType::Anisotropic;
        auto grain = makeLayer(SurfaceEffectType::Grain, "Raised Fibres", 1191u, 0.7f);
        grain.spatialScale = glm::vec3(0.07f, 0.5f, 0.2f);
        grain.orientation = glm::vec3(1.0f, 0.0f, 0.0f);
        grain.channels.normal.intensity = 0.65f;
        list.push_back(makePreset("Weathered Wood",
            "Anisotropic fibre aging, faded colour and raised grain.",
            {wear, grain}));
    }
    {
        auto wear = makeLayer(SurfaceEffectType::PaintWear, "Paint Chipping",
                              1200u, 0.95f);
        saveSpec(wear, glm::vec3(0.25f), 1.5f, 0.48f, 0.1f,
                 glm::vec3(0.3f, 0.5f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        wear.maskType = SurfaceEffectMaskType::Fracture;
        auto chips = makeLayer(SurfaceEffectType::Chips, "Edge Chips", 1201u, 0.7f);
        saveSpec(chips, glm::vec3(0.16f), 1.2f, 0.5f, 0.07f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        list.push_back(makePreset("Worn Paint",
            "Flaking paint with exposed substrate and edge chipping.",
            {wear, chips}));
    }
    {
        auto wet = makeLayer(SurfaceEffectType::WetFilm, "Water Film",
                             1210u, 0.85f);
        saveSpec(wet, glm::vec3(0.55f), 1.0f, 0.42f, 0.24f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        wet.maskType = SurfaceEffectMaskType::Fbm;
        wet.maskWarp = 0.6f;
        wet.maskThreshold = 0.42f;
        auto stain = makeLayer(SurfaceEffectType::WetFilm, "Water Stains",
                               1211u, 0.55f);
        stain.spatialScale = glm::vec3(0.3f, 0.8f, 0.4f);
        stain.maskType = SurfaceEffectMaskType::Directional;
        stain.orientation = glm::vec3(0.0f, 1.0f, 0.0f);
        stain.tint = glm::vec3(0.10f, 0.11f, 0.10f);
        list.push_back(makePreset("Wet Stone",
            "Wet film patches, darker water staining and glossy reflections.",
            {wet, stain}));
    }
    {
        auto moss = makeLayer(SurfaceEffectType::Moss, "Moss Cushions",
                              1220u, 0.9f);
        saveSpec(moss, glm::vec3(0.38f), 1.0f, 0.5f, 0.2f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        moss.maskType = SurfaceEffectMaskType::Fbm;
        moss.maskWarp = 0.8f;
        auto lich = makeLayer(SurfaceEffectType::Lichen, "Lichen Spots", 1221u, 0.65f);
        saveSpec(lich, glm::vec3(0.22f), 1.5f, 0.55f, 0.12f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        lich.maskType = SurfaceEffectMaskType::Voronoi;
        lich.maskRepeat = 1.2f;
        list.push_back(makePreset("Mossy Rock",
            "Organic moss cushions and pale lichen spots.",
            {moss, lich}));
    }
    {
        auto chips = makeLayer(SurfaceEffectType::Chips, "Stone Chips",
                               1230u, 0.95f);
        saveSpec(chips, glm::vec3(0.22f), 1.25f, 0.52f, 0.08f,
                 glm::vec3(0.2f, 0.3f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        chips.mode = SurfaceEffectMode::Geometric;
        chips.maskType = SurfaceEffectMaskType::Voronoi;
        chips.depth = 0.025f; chips.maxBound = 0.035f; chips.wavelength = 0.065f;
        list.push_back(makePreset("Chipped Stone",
            "Angular chipped facets removed from the geometric surface.",
            {chips}));
    }
    {
        auto cracks = makeLayer(SurfaceEffectType::Cracks, "Deep Fractures",
                                1240u, 1.0f);
        saveSpec(cracks, glm::vec3(0.42f), 1.0f, 0.20f, 0.05f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        cracks.mode = SurfaceEffectMode::Geometric;
        cracks.maskType = SurfaceEffectMaskType::Fracture;
        cracks.depth = 0.04f; cracks.maxBound = 0.055f; cracks.wavelength = 0.1f;
        cracks.channels.albedo.intensity = 1.0f;
        cracks.channels.ao.intensity = 0.9f;
        auto ero = makeLayer(SurfaceEffectType::Erosion, "Fracture Erosion",
                             1241u, 0.65f);
        saveSpec(ero, glm::vec3(0.5f), 1.1f, 0.44f, 0.16f,
                 glm::vec3(0.0f, 0.4f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        list.push_back(makePreset("Deep Rock Fractures",
            "Deep carved fracture network with chipped wall erosion.",
            {cracks, ero}));
    }
    {
        auto scratches = makeLayer(SurfaceEffectType::Scratches, "Abrasion",
                                   1250u, 0.6f);
        saveSpec(scratches, glm::vec3(0.08f), 1.8f, 0.40f, 0.08f,
                 glm::vec3(0.6f, 0.2f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        scratches.maskDensity = 1.6f;
        auto grain = makeLayer(SurfaceEffectType::Grain, "Micro Abrasion Grain",
                               1251u, 0.45f);
        grain.spatialScale = glm::vec3(0.035f);
        list.push_back(makePreset("Fine Surface Abrasion",
            "Fine random abrasion scratches with micro-grain.",
            {scratches, grain}));
    }
    {
        auto polish = makeLayer(SurfaceEffectType::Polish, "Marble Polish",
                                1260u, 0.95f);
        saveSpec(polish, glm::vec3(0.8f), 0.9f, 0.4f, 0.24f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        polish.maskType = SurfaceEffectMaskType::Fbm;
        polish.maskWarp = 0.9f;
        polish.channels.roughness.intensity = 1.0f;
        polish.channels.normal.intensity = 0.8f;
        polish.channels.wetness.intensity = 0.2f;
        polish.tint = glm::vec3(0.85f, 0.85f, 0.82f);
        auto grain = makeLayer(SurfaceEffectType::Mineral, "Mineral Veins",
                               1261u, 0.45f);
        grain.spatialScale = glm::vec3(0.4f);
        grain.maskType = SurfaceEffectMaskType::Fbm;
        grain.channels.albedo.intensity = 0.35f;
        grain.channels.roughness.intensity = 0.3f;
        list.push_back(makePreset("Polished Marble",
            "Selective marble polish with subtle mineral veining.",
            {polish, grain}));
    }
    {
        auto ero = makeLayer(SurfaceEffectType::Erosion, "Surface Pitting",
                             1270u, 0.75f);
        saveSpec(ero, glm::vec3(0.30f), 1.1f, 0.42f, 0.14f,
                 glm::vec3(0.0f, 0.3f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        auto dirt = makeLayer(SurfaceEffectType::Dirt, "Urban Grime",
                              1271u, 0.65f);
        saveSpec(dirt, glm::vec3(0.45f), 1.2f, 0.44f, 0.16f,
                 glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        dirt.tint = glm::vec3(0.14f, 0.13f, 0.12f);
        auto cracks = makeLayer(SurfaceEffectType::Cracks, "Hairline Cracks", 1272u, 0.55f);
        saveSpec(cracks, glm::vec3(0.55f), 1.2f, 0.30f, 0.05f,
                 glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        cracks.threshold = 0.30f;
        list.push_back(makePreset("Aged Concrete",
            "Pitted concrete with urban grime and hairline cracks.",
            {ero, dirt, cracks}));
    }

    // A material-source example is appended as a 21st user-facing preset? The
    // specification lists 20 built-ins; Rusted Metal/Corroded/Worn Paint use
    // built-in response. Additional-material presets are created by the lab
    // scene with explicit material indices and by the editor.
    return list;
}

} // namespace

const std::vector<SurfaceEffectPreset>& builtInSurfaceEffectPresets() {
    static const std::vector<SurfaceEffectPreset> presets = buildPresets();
    return presets;
}

const SurfaceEffectPreset* findBuiltInSurfaceEffectPreset(const std::string& name) {
    for (const auto& p : builtInSurfaceEffectPresets())
        if (p.name == name) return &p;
    return nullptr;
}

bool applySurfaceEffectPreset(SurfaceEffectStack& stack,
                              const SurfaceEffectPreset& preset,
                              bool replaceExisting) {
    if (preset.layers.empty()) return false;
    if (replaceExisting) stack.clear();
    for (const auto& src : preset.layers) {
        SurfaceEffectLayer layer = src;
        layer.id = stack.nextId++;
        layer.enabled = true;
        layer.clamp();
        stack.layers.push_back(std::move(layer));
    }
    stack.clearPreview();
    return true;
}

bool applySurfaceEffectPreset(SurfaceEffectStack& stack, const std::string& name,
                              bool replaceExisting, std::string* error) {
    if (const auto* preset = findBuiltInSurfaceEffectPreset(name)) {
        if (error) error->clear();
        return applySurfaceEffectPreset(stack, *preset, replaceExisting);
    }
    if (error) *error = "unknown surface effect preset '" + name + "'";
    return false;
}

void SurfaceEffectPreset::writeJson(JsonWriter& w) const {
    w.beginObject();
    w.key("format"); w.string("vulkan-engine-surface-effect-preset");
    w.key("schemaVersion"); w.integer(kSchemaVersion);
    w.key("name"); w.string(name);
    w.key("description"); w.string(description);
    w.key("layers");
    w.beginArray();
    for (const auto& layer : layers) layer.writeJson(w);
    w.endArray();
    w.endObject();
}

bool SurfaceEffectPreset::readJson(const geojson::Value& node,
                                   SurfaceEffectPreset& out,
                                   std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "surface effect preset must be an object";
        return false;
    }
    int version = 0;
    if (const auto* v = node.find("schemaVersion"); v &&
        v->type == geojson::Value::Type::Number && std::isfinite(v->number))
        version = static_cast<int>(std::lround(v->number));
    if (version != kSchemaVersion) {
        if (error) *error = "unsupported surface effect preset schemaVersion";
        return false;
    }
    SurfaceEffectPreset p;
    if (const auto* v = node.find("name"); v && v->type == geojson::Value::Type::String)
        p.name = v->string;
    if (const auto* v = node.find("description"); v && v->type == geojson::Value::Type::String)
        p.description = v->string;
    const auto* arr = node.find("layers");
    if (!arr || !arr->isArray() || arr->array.empty()) {
        if (error) *error = "surface effect preset has no layers";
        return false;
    }
    if (p.name.empty()) p.name = "User Preset";
    for (const auto& ln : arr->array) {
        SurfaceEffectLayer layer;
        if (!SurfaceEffectLayer::readJson(ln, layer, error)) return false;
        p.layers.push_back(std::move(layer));
    }
    out = std::move(p);
    if (error) error->clear();
    return true;
}

bool saveSurfaceEffectPresetFile(const std::string& path,
                                 const SurfaceEffectPreset& preset,
                                 std::string* error) {
    if (preset.name.empty() || preset.layers.empty()) {
        if (error) *error = "preset is empty";
        return false;
    }
    try {
        std::filesystem::path outPath(path);
        if (outPath.has_parent_path())
            std::filesystem::create_directories(outPath.parent_path());
        std::ofstream file(path, std::ios::binary | std::ios::trunc);
        if (!file) {
            if (error) *error = "failed to open preset file for writing";
            return false;
        }
        JsonWriter w;
        preset.writeJson(w);
        file << w.str() << "\n";
        if (!file.good()) {
            if (error) *error = "failed to write preset file";
            return false;
        }
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
    if (error) error->clear();
    return true;
}

bool loadSurfaceEffectPresetFile(const std::string& path,
                                 SurfaceEffectPreset& preset,
                                 std::string* error) {
    geojson::Value doc;
    std::string parseError;
    if (!geojson::parseFile(path, doc, parseError)) {
        if (error) *error = parseError.empty() ? "failed to read preset file" : parseError;
        return false;
    }
    if (doc.isObject()) {
        if (const auto* fmt = doc.find("format"); fmt &&
            fmt->type == geojson::Value::Type::String &&
            fmt->string != "vulkan-engine-surface-effect-preset") {
            if (error) *error = "not a surface effect preset file";
            return false;
        }
    }
    return SurfaceEffectPreset::readJson(doc, preset, error);
}

std::vector<std::string> listUserSurfaceEffectPresets(const std::string& directory) {
    std::vector<std::string> paths;
    std::error_code ec;
    if (!std::filesystem::is_directory(directory, ec)) return paths;
    for (const auto& entry : std::filesystem::directory_iterator(directory, ec)) {
        if (ec) break;
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() == ".json") paths.push_back(entry.path().string());
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}
