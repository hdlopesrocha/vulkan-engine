#include "src/world/trees/document/FoliageDocument.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "src/core/io/DocumentJson.hpp"
#include "src/core/io/JsonWriter.hpp"

namespace {

geojson::Value jobject() {
    geojson::Value value;
    value.type = geojson::Value::Type::Object;
    return value;
}

geojson::Value jstr(const std::string& text) {
    geojson::Value value;
    value.type = geojson::Value::Type::String;
    value.string = text;
    return value;
}

geojson::Value jnum(double value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Number;
    node.number = value;
    return node;
}

geojson::Value jbool(bool value) {
    geojson::Value node;
    node.type = geojson::Value::Type::Bool;
    node.boolean = value;
    return node;
}

bool readNumber(const geojson::Value& obj, const char* key, float& out,
                const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) {
        if (error) *error = context + " missing '" + key + "'";
        return false;
    }
    if (!documentJsonIsFiniteNumber(*node)) {
        if (error) *error = context + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}

bool readInt(const geojson::Value& obj, const char* key, int& out,
             const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) {
        if (error) *error = context + " missing '" + key + "'";
        return false;
    }
    if (!documentJsonIsFiniteNumber(*node) ||
        std::floor(node->number) != node->number) {
        if (error) *error = context + "." + key + " must be an integer";
        return false;
    }
    out = static_cast<int>(node->number);
    return true;
}

bool readBool(const geojson::Value& obj, const char* key, bool& out,
              const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) {
        if (error) *error = context + " missing '" + key + "'";
        return false;
    }
    if (node->type != geojson::Value::Type::Bool) {
        if (error) *error = context + "." + key + " must be a bool";
        return false;
    }
    out = node->boolean;
    return true;
}

bool readVec3(const geojson::Value& obj, const char* key, glm::vec3& out,
              const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node || !documentJsonReadVec3(node, out)) {
        if (error) *error = context + "." + key + " must be a vec3";
        return false;
    }
    return true;
}

bool readOptionalNumber(const geojson::Value& obj, const char* key, float& out,
                        const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node)) {
        if (error) *error = context + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(node->number);
    return true;
}

bool readOptionalInt(const geojson::Value& obj, const char* key, int& out,
                     const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonIsFiniteNumber(*node) ||
        std::floor(node->number) != node->number) {
        if (error) *error = context + "." + key + " must be an integer";
        return false;
    }
    out = static_cast<int>(node->number);
    return true;
}

bool readOptionalBool(const geojson::Value& obj, const char* key, bool& out,
                      const std::string& context, std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (node->type != geojson::Value::Type::Bool) {
        if (error) *error = context + "." + key + " must be a bool";
        return false;
    }
    out = node->boolean;
    return true;
}

bool readOptionalVec3(const geojson::Value& obj, const char* key,
                      glm::vec3& out, const std::string& context,
                      std::string* error) {
    const geojson::Value* node = documentJsonMember(obj, key);
    if (!node) return true;
    if (!documentJsonReadVec3(node, out)) {
        if (error) *error = context + "." + key + " must be a vec3";
        return false;
    }
    return true;
}

}  // namespace

geojson::Value FoliageDocument::toJson() const {
    const tree::FoliageParameters& f = parameters;
    geojson::Value root = jobject();
    documentJsonSetMember(root, "format", jstr(kFormatIdentifier));
    documentJsonSetMember(root, "version", jnum(kFormatVersion));
    geojson::Value meta = jobject();
    documentJsonSetMember(meta, "name", jstr(name));
    if (!description.empty()) documentJsonSetMember(meta, "description", jstr(description));
    documentJsonSetMember(meta, "engineVersion", jstr(engineVersion));
    documentJsonSetMember(root, "metadata", meta);

    geojson::Value p = jobject();
    documentJsonSetMember(p, "enabled", jbool(f.enabled));
    documentJsonSetMember(p, "materialIndex", jnum(f.materialIndex));
    documentJsonSetMember(p, "density", jnum(f.density));
    documentJsonSetMember(p, "minDepthFraction", jnum(f.minDepthFraction));
    documentJsonSetMember(p, "minBranchOrder", jnum(f.minBranchOrder));
    documentJsonSetMember(p, "size", jnum(f.size));
    documentJsonSetMember(p, "sizeJitter", jnum(f.sizeJitter));
    documentJsonSetMember(p, "lengthScale", jnum(f.lengthScale));
    documentJsonSetMember(p, "widthScale", jnum(f.widthScale));
    documentJsonSetMember(p, "thickness", jnum(f.thickness));
    documentJsonSetMember(p, "outwardOffset", jnum(f.outwardOffset));
    documentJsonSetMember(p, "surfaceOnly", jbool(f.surfaceOnly));
    documentJsonSetMember(p, "surfaceThreshold", jnum(f.surfaceThreshold));
    documentJsonSetMember(p, "maxClusters", jnum(f.maxClusters));
    documentJsonSetMember(p, "seed", jnum(f.seed));
    documentJsonSetMember(p, "architecture", jnum(static_cast<int>(f.architecture)));
    documentJsonSetMember(p, "distribution", jnum(static_cast<int>(f.distribution)));
    documentJsonSetMember(p, "whorlCount", jnum(f.whorlCount));
    documentJsonSetMember(p, "whorlSpacing", jnum(f.whorlSpacing));
    documentJsonSetMember(p, "alongBranchSpacing", jnum(f.alongBranchSpacing));
    documentJsonSetMember(p, "clusterRadius", jnum(f.clusterRadius));
    documentJsonSetMember(p, "clusterGroupCount", jnum(f.clusterGroupCount));
    documentJsonSetMember(p, "orientationVariation", jnum(f.orientationVariation));
    documentJsonSetMember(p, "droop", jnum(f.droop));
    documentJsonSetMember(p, "windResponse", jnum(f.windResponse));
    documentJsonSetMember(p, "seasonalDrop", jnum(f.seasonalDrop));
    documentJsonSetMember(p, "autumnColor", documentJsonVec3(f.autumnColor));
    documentJsonSetMember(p, "autumnMix", jnum(f.autumnMix));
    documentJsonSetMember(p, "shape", jnum(static_cast<int>(f.shape)));
    documentJsonSetMember(p, "bump", jnum(static_cast<int>(f.bump)));
    documentJsonSetMember(p, "bumpFrequency", jnum(f.bumpFrequency));
    documentJsonSetMember(p, "bumpAmplitude", jnum(f.bumpAmplitude));
    documentJsonSetMember(p, "bumpRotationDeg", jnum(f.bumpRotationDeg));
    documentJsonSetMember(p, "primaryColor", documentJsonVec3(f.primaryColor));
    documentJsonSetMember(p, "secondaryColor", documentJsonVec3(f.secondaryColor));
    documentJsonSetMember(p, "colorNoiseFrequency", jnum(f.colorNoiseFrequency));
    documentJsonSetMember(p, "colorVariation", jnum(f.colorVariation));
    documentJsonSetMember(p, "marginSerration", jnum(f.marginSerration));
    documentJsonSetMember(p, "tipPointedness", jnum(f.tipPointedness));
    documentJsonSetMember(p, "leafCurvature", jnum(f.leafCurvature));
    documentJsonSetMember(p, "midribDepth", jnum(f.midribDepth));
    documentJsonSetMember(p, "veinDensity", jnum(f.veinDensity));
    documentJsonSetMember(p, "compoundLeaflets", jnum(f.compoundLeaflets));
    documentJsonSetMember(p, "innerDensity", jnum(f.innerDensity));
    documentJsonSetMember(p, "outerDensity", jnum(f.outerDensity));
    documentJsonSetMember(p, "sunDensity", jnum(f.sunDensity));
    documentJsonSetMember(p, "shadowDensity", jnum(f.shadowDensity));
    documentJsonSetMember(p, "orientationTilt", jnum(f.orientationTilt));
    documentJsonSetMember(p, "clusterOverlap", jnum(f.clusterOverlap));
    documentJsonSetMember(p, "leafAttachAngleDeg", jnum(f.leafAttachAngleDeg));
    documentJsonSetMember(p, "youngColor", documentJsonVec3(f.youngColor));
    documentJsonSetMember(p, "oldColor", documentJsonVec3(f.oldColor));
    documentJsonSetMember(p, "sunColor", documentJsonVec3(f.sunColor));
    documentJsonSetMember(p, "shadowColor", documentJsonVec3(f.shadowColor));
    documentJsonSetMember(p, "springColor", documentJsonVec3(f.springColor));
    documentJsonSetMember(p, "winterColor", documentJsonVec3(f.winterColor));
    documentJsonSetMember(p, "springDensityScale", jnum(f.springDensityScale));
    documentJsonSetMember(p, "autumnDensityScale", jnum(f.autumnDensityScale));
    documentJsonSetMember(p, "winterDensityScale", jnum(f.winterDensityScale));
    documentJsonSetMember(p, "evergreen", jbool(f.evergreen));
    documentJsonSetMember(root, "foliage", p);
    return root;
}

bool FoliageDocument::fromJson(const geojson::Value& node,
                               std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "foliage root must be an object";
        return false;
    }
    std::string format;
    if (!documentJsonReadString(node, "format", format) ||
        format != kFormatIdentifier) {
        if (error) *error = "unrecognized foliage format";
        return false;
    }
    double version = kFormatVersion;
    const geojson::Value* versionNode = documentJsonMember(node, "version");
    if (versionNode) {
        if (!documentJsonIsFiniteNumber(*versionNode) ||
            std::floor(versionNode->number) != versionNode->number ||
            versionNode->number < 1.0) {
            if (error) *error = "foliage version is invalid";
            return false;
        }
        version = versionNode->number;
    }
    if (version > kFormatVersion) {
        if (error) *error = "foliage version is newer than supported";
        return false;
    }
    FoliageDocument loaded;
    if (const geojson::Value* meta = documentJsonMember(node, "metadata");
        meta && meta->isObject()) {
        documentJsonReadString(*meta, "name", loaded.name);
        documentJsonReadString(*meta, "description", loaded.description);
        documentJsonReadString(*meta, "engineVersion", loaded.engineVersion);
    }
    const geojson::Value* p = documentJsonMember(node, "foliage");
    if (!p || !p->isObject()) {
        if (error) *error = "foliage: missing 'foliage' object";
        return false;
    }
    tree::FoliageParameters& f = loaded.parameters;
    const std::string ctx = "foliage";
    int architecture = 0, distribution = 0, shape = 0, bump = 0;
    if (!readBool(*p, "enabled", f.enabled, ctx, error) ||
        !readInt(*p, "materialIndex", f.materialIndex, ctx, error) ||
        !readNumber(*p, "density", f.density, ctx, error) ||
        !readNumber(*p, "minDepthFraction", f.minDepthFraction, ctx, error) ||
        !readInt(*p, "minBranchOrder", f.minBranchOrder, ctx, error) ||
        !readNumber(*p, "size", f.size, ctx, error) ||
        !readNumber(*p, "sizeJitter", f.sizeJitter, ctx, error) ||
        !readNumber(*p, "lengthScale", f.lengthScale, ctx, error) ||
        !readNumber(*p, "widthScale", f.widthScale, ctx, error) ||
        !readNumber(*p, "thickness", f.thickness, ctx, error) ||
        !readNumber(*p, "outwardOffset", f.outwardOffset, ctx, error) ||
        !readBool(*p, "surfaceOnly", f.surfaceOnly, ctx, error) ||
        !readNumber(*p, "surfaceThreshold", f.surfaceThreshold, ctx, error) ||
        !readInt(*p, "maxClusters", f.maxClusters, ctx, error) ||
        !readInt(*p, "seed", f.seed, ctx, error) ||
        !readInt(*p, "architecture", architecture, ctx, error) ||
        !readInt(*p, "distribution", distribution, ctx, error) ||
        !readInt(*p, "whorlCount", f.whorlCount, ctx, error) ||
        !readNumber(*p, "whorlSpacing", f.whorlSpacing, ctx, error) ||
        !readNumber(*p, "alongBranchSpacing", f.alongBranchSpacing, ctx, error) ||
        !readNumber(*p, "clusterRadius", f.clusterRadius, ctx, error) ||
        !readInt(*p, "clusterGroupCount", f.clusterGroupCount, ctx, error) ||
        !readNumber(*p, "orientationVariation", f.orientationVariation, ctx, error) ||
        !readNumber(*p, "droop", f.droop, ctx, error) ||
        !readNumber(*p, "windResponse", f.windResponse, ctx, error) ||
        !readNumber(*p, "seasonalDrop", f.seasonalDrop, ctx, error) ||
        !readVec3(*p, "autumnColor", f.autumnColor, ctx, error) ||
        !readNumber(*p, "autumnMix", f.autumnMix, ctx, error) ||
        !readInt(*p, "shape", shape, ctx, error) ||
        !readInt(*p, "bump", bump, ctx, error) ||
        !readNumber(*p, "bumpFrequency", f.bumpFrequency, ctx, error) ||
        !readNumber(*p, "bumpAmplitude", f.bumpAmplitude, ctx, error) ||
        !readNumber(*p, "bumpRotationDeg", f.bumpRotationDeg, ctx, error) ||
        !readVec3(*p, "primaryColor", f.primaryColor, ctx, error) ||
        !readVec3(*p, "secondaryColor", f.secondaryColor, ctx, error) ||
        !readNumber(*p, "colorNoiseFrequency", f.colorNoiseFrequency, ctx, error) ||
        !readNumber(*p, "colorVariation", f.colorVariation, ctx, error) ||
        !readOptionalNumber(*p, "marginSerration", f.marginSerration, ctx, error) ||
        !readOptionalNumber(*p, "tipPointedness", f.tipPointedness, ctx, error) ||
        !readOptionalNumber(*p, "leafCurvature", f.leafCurvature, ctx, error) ||
        !readOptionalNumber(*p, "midribDepth", f.midribDepth, ctx, error) ||
        !readOptionalNumber(*p, "veinDensity", f.veinDensity, ctx, error) ||
        !readOptionalInt(*p, "compoundLeaflets", f.compoundLeaflets, ctx, error) ||
        !readOptionalNumber(*p, "innerDensity", f.innerDensity, ctx, error) ||
        !readOptionalNumber(*p, "outerDensity", f.outerDensity, ctx, error) ||
        !readOptionalNumber(*p, "sunDensity", f.sunDensity, ctx, error) ||
        !readOptionalNumber(*p, "shadowDensity", f.shadowDensity, ctx, error) ||
        !readOptionalNumber(*p, "orientationTilt", f.orientationTilt, ctx, error) ||
        !readOptionalNumber(*p, "clusterOverlap", f.clusterOverlap, ctx, error) ||
        !readOptionalNumber(*p, "leafAttachAngleDeg", f.leafAttachAngleDeg, ctx, error) ||
        !readOptionalVec3(*p, "youngColor", f.youngColor, ctx, error) ||
        !readOptionalVec3(*p, "oldColor", f.oldColor, ctx, error) ||
        !readOptionalVec3(*p, "sunColor", f.sunColor, ctx, error) ||
        !readOptionalVec3(*p, "shadowColor", f.shadowColor, ctx, error) ||
        !readOptionalVec3(*p, "springColor", f.springColor, ctx, error) ||
        !readOptionalVec3(*p, "winterColor", f.winterColor, ctx, error) ||
        !readOptionalNumber(*p, "springDensityScale", f.springDensityScale, ctx, error) ||
        !readOptionalNumber(*p, "autumnDensityScale", f.autumnDensityScale, ctx, error) ||
        !readOptionalNumber(*p, "winterDensityScale", f.winterDensityScale, ctx, error) ||
        !readOptionalBool(*p, "evergreen", f.evergreen, ctx, error)) {
        if (error) *error = "foliage: " + *error;
        return false;
    }
    f.architecture = static_cast<tree::FoliageArchitecture>(architecture);
    f.distribution = static_cast<tree::FoliageDistributionMode>(distribution);
    f.shape = static_cast<tree::FoliageShape>(shape);
    f.bump = static_cast<tree::FoliageBump>(bump);
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

bool FoliageDocument::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (formatVersion != kFormatVersion)
        return fail("foliage version unsupported");
    if (name.empty()) return fail("metadata.name is empty");
    const tree::FoliageParameters& f = parameters;
    if (f.materialIndex < 0) return fail("materialIndex must be non-negative");
    if (!std::isfinite(f.density) || f.density < 0.0f || f.density > 1.0f)
        return fail("density must be in [0,1]");
    if (!std::isfinite(f.size) || f.size <= 0.0f)
        return fail("size must be positive");
    if (!std::isfinite(f.maxClusters) || f.maxClusters < 1)
        return fail("maxClusters must be >= 1");
    if (static_cast<int>(f.architecture) < 0 ||
        static_cast<int>(f.architecture) >= static_cast<int>(tree::FoliageArchitecture::Count))
        return fail("architecture out of range");
    if (static_cast<int>(f.distribution) < 0 ||
        static_cast<int>(f.distribution) >= static_cast<int>(tree::FoliageDistributionMode::Count))
        return fail("distribution out of range");
    if (static_cast<int>(f.shape) < 0 ||
        static_cast<int>(f.shape) >= static_cast<int>(tree::FoliageShape::Count))
        return fail("shape out of range");
    if (static_cast<int>(f.bump) < 0 ||
        static_cast<int>(f.bump) >= static_cast<int>(tree::FoliageBump::Count))
        return fail("bump out of range");
    if (f.marginSerration < 0.0f || f.marginSerration > 1.0f ||
        f.tipPointedness < 0.0f || f.tipPointedness > 1.0f ||
        f.leafCurvature < 0.0f || f.leafCurvature > 1.0f ||
        f.midribDepth < 0.0f || f.midribDepth > 1.0f ||
        f.veinDensity < 0.0f || f.veinDensity > 1.0f ||
        f.compoundLeaflets < 1 || f.compoundLeaflets > 32)
        return fail("leaf morphology controls out of range");
    if (f.innerDensity < 0.0f || f.innerDensity > 2.0f ||
        f.outerDensity < 0.0f || f.outerDensity > 2.0f ||
        f.sunDensity < 0.0f || f.sunDensity > 2.0f ||
        f.shadowDensity < 0.0f || f.shadowDensity > 2.0f ||
        f.orientationTilt < -1.5f || f.orientationTilt > 1.5f ||
        f.clusterOverlap < 0.0f || f.clusterOverlap > 1.0f ||
        f.leafAttachAngleDeg < 0.0f || f.leafAttachAngleDeg > 89.0f)
        return fail("foliage orientation/density controls out of range");
    if (f.springDensityScale < 0.0f || f.springDensityScale > 1.0f ||
        f.autumnDensityScale < 0.0f || f.autumnDensityScale > 1.0f ||
        f.winterDensityScale < 0.0f || f.winterDensityScale > 1.0f)
        return fail("seasonal density scales out of range");
    return true;
}

std::string FoliageDocument::serialize() const {
    return documentJsonString(toJson());
}

bool FoliageDocument::deserialize(const std::string& json, std::string* error) {
    geojson::Value node;
    std::string parseError;
    if (!geojson::parse(json, node, parseError)) {
        if (error) *error = "JSON parse error: " + parseError;
        return false;
    }
    return fromJson(node, error);
}

bool FoliageDocument::saveToFile(const std::string& path,
                                 std::string* error) const {
    try {
        const std::filesystem::path p(path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        const std::string text = serialize();
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) {
            if (error) *error = "cannot open foliage file for writing: " + path;
            return false;
        }
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.put('\n');
        if (!out) {
            if (error) *error = "failed writing foliage file: " + path;
            return false;
        }
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

bool FoliageDocument::loadFromFile(const std::string& path, std::string* error) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        if (error) *error = "cannot open foliage file: " + path;
        return false;
    }
    std::ostringstream contents;
    contents << in.rdbuf();
    FoliageDocument loaded;
    if (!loaded.deserialize(contents.str(), error)) return false;
    loaded.sourcePath = path;
    *this = std::move(loaded);
    return true;
}
