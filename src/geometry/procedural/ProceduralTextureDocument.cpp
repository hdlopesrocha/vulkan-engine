#include "src/geometry/procedural/ProceduralTextureDocument.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value jstr(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
geojson::Value jnum(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}
geojson::Value jbool(bool b) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = b;
    return v;
}

void writeVec3(geojson::Value& obj, const char* key, const glm::vec3& value) {
    documentJsonSetMember(obj, key, documentJsonVec3(value));
}

geojson::Value settingsToJson(const ProceduralTextureSettings& s) {
    geojson::Value o = jobject();
    documentJsonSetMember(o, "subtype", jnum(s.subtype));
    documentJsonSetMember(o, "seed", jnum(s.seed));
    writeVec3(o, "primaryColor", s.primaryColor);
    writeVec3(o, "secondaryColor", s.secondaryColor);
    writeVec3(o, "jointColor", s.jointColor);
    writeVec3(o, "accentColor", s.accentColor);
    documentJsonSetMember(o, "colorVariation", jnum(s.colorVariation));
    documentJsonSetMember(o, "secondaryMix", jnum(s.secondaryMix));
    documentJsonSetMember(o, "jointTint", jnum(s.jointTint));
    documentJsonSetMember(o, "accentAmount", jnum(s.accentAmount));
    documentJsonSetMember(o, "patternScale", jnum(s.patternScale));
    documentJsonSetMember(o, "patternAspect", jnum(s.patternAspect));
    documentJsonSetMember(o, "jointWidth", jnum(s.jointWidth));
    documentJsonSetMember(o, "jointDepth", jnum(s.jointDepth));
    documentJsonSetMember(o, "detailScale", jnum(s.detailScale));
    documentJsonSetMember(o, "warp", jnum(s.warp));
    documentJsonSetMember(o, "erosion", jnum(s.erosion));
    documentJsonSetMember(o, "bumpAmplitude", jnum(s.bumpAmplitude));
    documentJsonSetMember(o, "grainScale", jnum(s.grainScale));
    documentJsonSetMember(o, "porosity", jnum(s.porosity));
    documentJsonSetMember(o, "crackAmount", jnum(s.crackAmount));
    documentJsonSetMember(o, "mossAmount", jnum(s.mossAmount));
    documentJsonSetMember(o, "strataScale", jnum(s.strataScale));
    documentJsonSetMember(o, "bevel", jnum(s.bevel));
    documentJsonSetMember(o, "edgeWear", jnum(s.edgeWear));
    documentJsonSetMember(o, "relief", jnum(s.relief));
    documentJsonSetMember(o, "roughness", jnum(s.roughness));
    documentJsonSetMember(o, "shininess", jnum(s.shininess));
    documentJsonSetMember(o, "metallic", jnum(s.metallic));
    documentJsonSetMember(o, "wetness", jnum(s.wetness));
    documentJsonSetMember(o, "aoStrength", jnum(s.aoStrength));
    documentJsonSetMember(o, "microDetail", jnum(s.microDetail));
    documentJsonSetMember(o, "roughnessVariation", jnum(s.roughnessVariation));
    documentJsonSetMember(o, "glaze", jnum(s.glaze));
    documentJsonSetMember(o, "macroScale", jnum(s.macroScale));
    documentJsonSetMember(o, "fiberScale", jnum(s.fiberScale));
    documentJsonSetMember(o, "cellJitter", jnum(s.cellJitter));
    documentJsonSetMember(o, "hueJitter", jnum(s.hueJitter));
    documentJsonSetMember(o, "primaryFraction", jnum(s.primaryFraction));
    documentJsonSetMember(o, "secondaryFraction", jnum(s.secondaryFraction));
    documentJsonSetMember(o, "jointFraction", jnum(s.jointFraction));
    documentJsonSetMember(o, "accentFraction", jnum(s.accentFraction));
    documentJsonSetMember(o, "organicBlend", jnum(s.organicBlend));
    documentJsonSetMember(o, "sdfRelief", jnum(s.sdfRelief));
    documentJsonSetMember(o, "sdfEnabled", jbool(s.sdfEnabled));
    documentJsonSetMember(o, "technique", jnum(static_cast<uint32_t>(s.technique)));
    // Continuous 3D coordinate controls (optional in older documents).
    documentJsonSetMember(o, "coordinateSpace",
                          jnum(static_cast<uint32_t>(s.coordinateSpace)));
    documentJsonSetMember(o, "coordinateFrequency", jnum(s.coordinateFrequency));
    writeVec3(o, "coordinateOrigin", s.coordinateOrigin);
    documentJsonSetMember(o, "coordinateYawDeg", jnum(s.coordinateYawDeg));
    // True-SDF multi-scale displacement controls.
    documentJsonSetMember(o, "displacementPositive", jnum(s.displacementPositive));
    documentJsonSetMember(o, "displacementNegative", jnum(s.displacementNegative));
    documentJsonSetMember(o, "displacementStrength", jnum(s.displacementStrength));
    documentJsonSetMember(o, "displacementDetailScale",
                          jnum(s.displacementDetailScale));
    documentJsonSetMember(o, "displacementNoiseIntensity",
                          jnum(s.displacementNoiseIntensity));
    documentJsonSetMember(o, "displacementScales",
                          jnum(s.displacementScales));
    documentJsonSetMember(o, "displacementInfluence",
                          jnum(s.displacementInfluence));
    return o;
}

ProceduralTextureFamily familyFromString(const std::string& text) {
    // Accept both the compact enum names and the authored display names
    // (e.g. "Organic / Crystal") emitted by `proceduralTextureFamilyName`.
    for (uint32_t i = 0; i < kProceduralTextureFamilyCount; ++i) {
        const auto family = static_cast<ProceduralTextureFamily>(i);
        if (text == proceduralTextureFamilyName(family)) return family;
    }
    if (text == "Tile") return ProceduralTextureFamily::Tile;
    if (text == "Metal") return ProceduralTextureFamily::Metal;
    if (text == "Coating") return ProceduralTextureFamily::Coating;
    if (text == "Organic") return ProceduralTextureFamily::Organic;
    return ProceduralTextureFamily::Count;
}

bool readFloat(const geojson::Value& obj, const char* key, float& out,
               const std::string& ctx, std::string* error) {
    double value = 0.0;
    if (!documentJsonReadNumber(obj, key, value) || !std::isfinite(value)) {
        if (error) *error = ctx + "." + key + " must be a finite number";
        return false;
    }
    out = static_cast<float>(value);
    return true;
}

bool readUInt(const geojson::Value& obj, const char* key, uint32_t& out,
              const std::string& ctx, std::string* error) {
    double value = 0.0;
    if (!documentJsonReadNumber(obj, key, value) || value < 0.0 ||
        std::floor(value) != value || value > 4294967295.0) {
        if (error) *error = ctx + "." + key + " must be a uint32";
        return false;
    }
    out = static_cast<uint32_t>(value);
    return true;
}

bool readBool(const geojson::Value& obj, const char* key, bool& out,
              const std::string& ctx, std::string* error) {
    if (!documentJsonReadBool(obj, key, out)) {
        if (error) *error = ctx + "." + key + " must be a bool";
        return false;
    }
    return true;
}

bool readVec3(const geojson::Value& obj, const char* key, glm::vec3& out,
              const std::string& ctx, std::string* error) {
    if (!documentJsonReadVec3(documentJsonMember(obj, key), out)) {
        if (error) *error = ctx + "." + key + " must be a vec3";
        return false;
    }
    return true;
}

// Optional fields keep older .vkprocedural files readable with safe defaults.
bool readFloatOptional(const geojson::Value& obj, const char* key, float& out,
                       const std::string& ctx, std::string* error) {
    if (!documentJsonMember(obj, key)) return true;
    return readFloat(obj, key, out, ctx, error);
}

bool readUIntOptional(const geojson::Value& obj, const char* key, uint32_t& out,
                      const std::string& ctx, std::string* error) {
    if (!documentJsonMember(obj, key)) return true;
    return readUInt(obj, key, out, ctx, error);
}

bool readVec3Optional(const geojson::Value& obj, const char* key, glm::vec3& out,
                      const std::string& ctx, std::string* error) {
    if (!documentJsonMember(obj, key)) return true;
    return readVec3(obj, key, out, ctx, error);
}

bool settingsFromJson(const geojson::Value& o, ProceduralTextureSettings& s,
                      const std::string& ctx, std::string* error) {
    uint32_t subtype = 0, seed = 0, technique = 0;
    if (!readUInt(o, "subtype", subtype, ctx, error) ||
        !readUInt(o, "seed", seed, ctx, error) ||
        !readVec3(o, "primaryColor", s.primaryColor, ctx, error) ||
        !readVec3(o, "secondaryColor", s.secondaryColor, ctx, error) ||
        !readVec3(o, "jointColor", s.jointColor, ctx, error) ||
        !readVec3(o, "accentColor", s.accentColor, ctx, error) ||
        !readFloat(o, "colorVariation", s.colorVariation, ctx, error) ||
        !readFloat(o, "secondaryMix", s.secondaryMix, ctx, error) ||
        !readFloat(o, "jointTint", s.jointTint, ctx, error) ||
        !readFloat(o, "accentAmount", s.accentAmount, ctx, error) ||
        !readFloat(o, "patternScale", s.patternScale, ctx, error) ||
        !readFloat(o, "patternAspect", s.patternAspect, ctx, error) ||
        !readFloat(o, "jointWidth", s.jointWidth, ctx, error) ||
        !readFloat(o, "jointDepth", s.jointDepth, ctx, error) ||
        !readFloat(o, "detailScale", s.detailScale, ctx, error) ||
        !readFloat(o, "warp", s.warp, ctx, error) ||
        !readFloat(o, "erosion", s.erosion, ctx, error) ||
        !readFloat(o, "bumpAmplitude", s.bumpAmplitude, ctx, error) ||
        !readFloat(o, "grainScale", s.grainScale, ctx, error) ||
        !readFloat(o, "porosity", s.porosity, ctx, error) ||
        !readFloat(o, "crackAmount", s.crackAmount, ctx, error) ||
        !readFloat(o, "mossAmount", s.mossAmount, ctx, error) ||
        !readFloat(o, "strataScale", s.strataScale, ctx, error) ||
        !readFloat(o, "bevel", s.bevel, ctx, error) ||
        !readFloat(o, "edgeWear", s.edgeWear, ctx, error) ||
        !readFloat(o, "relief", s.relief, ctx, error) ||
        !readFloat(o, "roughness", s.roughness, ctx, error) ||
        !readFloat(o, "shininess", s.shininess, ctx, error) ||
        !readFloat(o, "metallic", s.metallic, ctx, error) ||
        !readFloat(o, "wetness", s.wetness, ctx, error) ||
        !readFloat(o, "aoStrength", s.aoStrength, ctx, error) ||
        !readFloat(o, "microDetail", s.microDetail, ctx, error) ||
        !readFloat(o, "roughnessVariation", s.roughnessVariation, ctx, error) ||
        !readFloat(o, "glaze", s.glaze, ctx, error) ||
        !readFloat(o, "macroScale", s.macroScale, ctx, error) ||
        !readFloat(o, "fiberScale", s.fiberScale, ctx, error) ||
        !readFloat(o, "cellJitter", s.cellJitter, ctx, error) ||
        !readFloat(o, "hueJitter", s.hueJitter, ctx, error) ||
        !readFloat(o, "primaryFraction", s.primaryFraction, ctx, error) ||
        !readFloat(o, "secondaryFraction", s.secondaryFraction, ctx, error) ||
        !readFloat(o, "jointFraction", s.jointFraction, ctx, error) ||
        !readFloat(o, "accentFraction", s.accentFraction, ctx, error) ||
        !readFloat(o, "organicBlend", s.organicBlend, ctx, error) ||
        !readFloat(o, "sdfRelief", s.sdfRelief, ctx, error) ||
        !readBool(o, "sdfEnabled", s.sdfEnabled, ctx, error) ||
        !readUInt(o, "technique", technique, ctx, error))
        return false;
    s.subtype = subtype;
    s.seed = seed;
    s.technique = static_cast<ProceduralCompositionTechnique>(technique);

    uint32_t coordinateSpace = static_cast<uint32_t>(s.coordinateSpace);
    uint32_t displacementScales = s.displacementScales;
    if (!readUIntOptional(o, "coordinateSpace", coordinateSpace, ctx, error) ||
        !readFloatOptional(o, "coordinateFrequency", s.coordinateFrequency, ctx, error) ||
        !readVec3Optional(o, "coordinateOrigin", s.coordinateOrigin, ctx, error) ||
        !readFloatOptional(o, "coordinateYawDeg", s.coordinateYawDeg, ctx, error) ||
        !readFloatOptional(o, "displacementPositive", s.displacementPositive, ctx, error) ||
        !readFloatOptional(o, "displacementNegative", s.displacementNegative, ctx, error) ||
        !readFloatOptional(o, "displacementStrength", s.displacementStrength, ctx, error) ||
        !readFloatOptional(o, "displacementDetailScale", s.displacementDetailScale, ctx, error) ||
        !readFloatOptional(o, "displacementNoiseIntensity", s.displacementNoiseIntensity, ctx, error) ||
        !readUIntOptional(o, "displacementScales", displacementScales, ctx, error) ||
        !readFloatOptional(o, "displacementInfluence", s.displacementInfluence, ctx, error))
        return false;
    if (coordinateSpace >= kProceduralCoordinateSpaceCount) {
        if (error) *error = ctx + ".coordinateSpace is out of range";
        return false;
    }
    s.coordinateSpace = static_cast<ProceduralCoordinateSpace>(coordinateSpace);
    s.displacementScales = std::clamp(displacementScales, 1u, 4u);
    s.coordinateFrequency = std::clamp(s.coordinateFrequency, 0.05f, 32.0f);
    s.displacementPositive = std::clamp(s.displacementPositive, 0.0f, 2.0f);
    s.displacementNegative = std::clamp(s.displacementNegative, 0.0f, 2.0f);
    s.displacementStrength = std::clamp(s.displacementStrength, 0.0f, 1.5f);
    s.displacementDetailScale = std::clamp(s.displacementDetailScale, 0.25f, 3.36f);
    s.displacementNoiseIntensity = std::clamp(s.displacementNoiseIntensity, 0.0f, 1.0f);
    s.displacementInfluence = std::clamp(s.displacementInfluence, 0.0f, 1.0f);
    return true;
}

}  // namespace

bool ProceduralTextureDocument::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (formatVersion != kFormatVersion)
        return fail("procedural document version unsupported");
    if (entries.empty()) return fail("procedural textures must not be empty");
    for (size_t i = 0; i < entries.size(); ++i) {
        const ProceduralTextureEntry& e = entries[i];
        const std::string ctx = "textures[" + std::to_string(i) + "]";
        if (e.name.empty()) return fail(ctx + ".name is empty");
        if (e.family == ProceduralTextureFamily::Count)
            return fail(ctx + ".family is invalid");
        if (e.baseIndex != static_cast<uint32_t>(i))
            return fail(ctx + ".baseIndex must match array index");
        if (static_cast<uint32_t>(e.settings.technique) >=
            static_cast<uint32_t>(ProceduralCompositionTechnique::Count)) {
            return fail(ctx + ".technique is out of range");
        }
    }
    return true;
}

std::string ProceduralTextureDocument::serialize() const {
    geojson::Value root = jobject();
    documentJsonSetMember(root, "format", jstr(kFormatIdentifier));
    documentJsonSetMember(root, "version", jnum(kFormatVersion));
    geojson::Value meta = jobject();
    documentJsonSetMember(meta, "name", jstr(name));
    if (!description.empty()) documentJsonSetMember(meta, "description", jstr(description));
    documentJsonSetMember(meta, "engineVersion", jstr(engineVersion));
    documentJsonSetMember(root, "metadata", meta);
    geojson::Value list;
    list.type = geojson::Value::Type::Array;
    for (const ProceduralTextureEntry& e : entries) {
        geojson::Value o = jobject();
        documentJsonSetMember(o, "name", jstr(e.name));
        documentJsonSetMember(o, "baseIndex", jnum(e.baseIndex));
        documentJsonSetMember(o, "family", jstr(proceduralTextureFamilyName(e.family)));
        documentJsonSetMember(o, "familyId", jnum(static_cast<uint32_t>(e.family)));
        geojson::Value settings = settingsToJson(e.settings);
        for (auto& [key, value] : settings.object)
            documentJsonSetMember(o, key, value);
        list.array.push_back(std::move(o));
    }
    documentJsonSetMember(root, "textures", list);
    return documentJsonString(root);
}

bool ProceduralTextureDocument::deserialize(const std::string& json,
                                            std::string* error) {
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(json, root, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    if (!root.isObject()) {
        if (error) *error = "procedural document root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(root, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized procedural document format";
        return false;
    }
    double version = kFormatVersion;
    if (const geojson::Value* v = documentJsonMember(root, "version")) {
        if (!documentJsonIsFiniteNumber(*v) || std::floor(v->number) != v->number ||
            v->number < 1.0) {
            if (error) *error = "procedural document version is invalid";
            return false;
        }
        version = v->number;
    }
    if (version > kFormatVersion) {
        if (error) *error = "procedural document version is newer than supported";
        return false;
    }
    ProceduralTextureDocument loaded;
    if (const geojson::Value* meta = documentJsonMember(root, "metadata");
        meta && meta->isObject()) {
        documentJsonReadString(*meta, "name", loaded.name);
        documentJsonReadString(*meta, "description", loaded.description);
        documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    }
    const geojson::Value* list = documentJsonMember(root, "textures");
    if (!list || !list->isArray()) {
        if (error) *error = "procedural document requires 'textures' array";
        return false;
    }
    for (size_t i = 0; i < list->array.size(); ++i) {
        const geojson::Value& node = list->array[i];
        const std::string ctx = "textures[" + std::to_string(i) + "]";
        if (!node.isObject()) {
            if (error) *error = ctx + " must be an object";
            return false;
        }
        ProceduralTextureEntry entry;
        if (!documentJsonReadString(node, "name", entry.name)) {
            if (error) *error = ctx + ".name is required";
            return false;
        }
        if (!readUInt(node, "baseIndex", entry.baseIndex, ctx, error)) return false;
        std::string familyName;
        if (documentJsonReadString(node, "family", familyName)) {
            entry.family = familyFromString(familyName);
            if (entry.family == ProceduralTextureFamily::Count) {
                if (error) *error = ctx + ".family is unknown";
                return false;
            }
        } else {
            uint32_t familyId = 0;
            if (!readUInt(node, "familyId", familyId, ctx, error) ||
                familyId >= kProceduralTextureFamilyCount) {
                if (error) *error = ctx + ".familyId is invalid";
                return false;
            }
            entry.family = static_cast<ProceduralTextureFamily>(familyId);
        }
        if (!settingsFromJson(node, entry.settings, ctx, error)) {
            if (error) *error = ctx + ": " + *error;
            return false;
        }
        loaded.entries.push_back(std::move(entry));
    }
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

bool ProceduralTextureDocument::saveToFile(const std::string& path,
                                           std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "cannot open procedural file for writing: " + path;
            return false;
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.put('\n');
        if (!out) {
            if (error) *error = "failed writing procedural file: " + path;
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool ProceduralTextureDocument::loadFromFile(const std::string& path,
                                             std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open procedural file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    ProceduralTextureDocument loaded;
    if (!loaded.deserialize(contents.str(), error)) return false;
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}

const ProceduralTextureEntry* ProceduralTextureDocument::find(
    uint32_t baseIndex) const {
    for (const ProceduralTextureEntry& e : entries)
        if (e.baseIndex == baseIndex) return &e;
    return nullptr;
}

const ProceduralTextureEntry* ProceduralTextureDocument::findByName(
    const std::string& entryName) const {
    for (const ProceduralTextureEntry& e : entries)
        if (e.name == entryName) return &e;
    return nullptr;
}

std::string ProceduralTextureDocument::resolvePath(const std::string& configured) {
    namespace fs = std::filesystem;
    if (configured.empty()) return {};
    auto exists = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_regular_file(p, ec) && !ec;
    };
    const fs::path path(configured);
    if (path.is_absolute() || exists(path))
        return path.lexically_normal().generic_string();
    const fs::path candidates[] = {
        fs::path("bin") / path,
        fs::path("..") / path,
        fs::path("..") / fs::path("..") / path,
        fs::path("..") / fs::path("assets") / "materials" / path.filename(),
        fs::path("..") / fs::path("..") / fs::path("assets") / "materials" / path.filename(),
        fs::path("assets") / "materials" / path.filename(),
    };
    for (const fs::path& candidate : candidates) {
        if (exists(candidate)) return candidate.lexically_normal().generic_string();
    }
    return path.lexically_normal().generic_string();
}

const ProceduralTextureDocument& ProceduralTextureDocument::builtin() {
    static const ProceduralTextureDocument document = [] {
        const std::string path = resolvePath("assets/materials/scene.vkprocedural");
        ProceduralTextureDocument loaded;
        std::string error;
        if (!loaded.loadFromFile(path, &error)) {
            std::fprintf(stderr,
                         "[ProceduralTextureDocument] cannot load %s: %s\n",
                         path.c_str(), error.c_str());
        }
        return loaded;
    }();
    return document;
}
