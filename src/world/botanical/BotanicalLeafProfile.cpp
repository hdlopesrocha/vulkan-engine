#include "src/world/botanical/BotanicalLeafProfile.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"

namespace {

float clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }

float rawShape(BotanicalLeafShape shape, float t, float power,
               float lobes, float lobeDepth) {
    const float u = clamp01(t);
    const float e = 1.0f - u;
    const float p = std::max(0.15f, power);
    switch (shape) {
        case BotanicalLeafShape::Elliptic:
            return std::pow(std::max(0.0f, std::sin(3.14159265f * u)), p);
        case BotanicalLeafShape::Lanceolate:
            return std::pow(std::max(0.0f, u), 0.55f * p) *
                   std::pow(std::max(0.0f, e), 0.85f * p) * 2.55f;
        case BotanicalLeafShape::Ovate:
            return std::pow(std::max(0.0f, u), 0.45f * p) *
                   std::pow(std::max(0.0f, e), 1.10f * p) * 2.55f;
        case BotanicalLeafShape::Cordate:
            return std::pow(std::max(0.0f, u), 0.34f * p) *
                   std::pow(std::max(0.0f, e), 0.92f * p) *
                   (1.0f + 0.30f * std::sin(3.14159265f * u)) * 2.30f;
        case BotanicalLeafShape::Lobed:
        case BotanicalLeafShape::Palmate: {
            const float base =
                std::pow(std::max(0.0f, std::sin(3.14159265f * u)), p);
            const float wave =
                std::cos(6.2831853f * std::max(1.0f, lobes) * (u - 0.5f));
            return clamp01(base * (1.0f + lobeDepth * 0.45f * wave));
        }
        case BotanicalLeafShape::Serrated:
            return std::pow(std::max(0.0f, std::sin(3.14159265f * u)), p) *
                   (0.96f + 0.04f * std::sin(u * 6.2831853f * 4.0f));
        case BotanicalLeafShape::Needle:
            return clamp01(std::pow(std::max(0.0f, std::sin(3.14159265f * u)),
                                    0.12f) *
                           (1.0f - 0.15f * u));
        case BotanicalLeafShape::Scale:
            return clamp01(std::pow(std::max(0.0f, u), 0.35f) *
                           std::pow(std::max(0.0f, e), 0.45f) * 1.85f);
        case BotanicalLeafShape::Triangular:
            return clamp01(std::pow(std::max(0.0f, u), 0.22f) *
                           std::pow(std::max(0.0f, e), 0.85f) * 1.70f);
        default:
            return std::pow(std::max(0.0f, std::sin(3.14159265f * u)), p);
    }
}

glm::vec3 mix3(glm::vec3 a, glm::vec3 b, float t) {
    return glm::clamp(glm::mix(a, b, clamp01(t)), glm::vec3(0.0f),
                      glm::vec3(1.0f));
}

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

bool readFloat(const geojson::Value& node, const char* key, float& out,
               const std::string& ctx, std::string* error) {
    const geojson::Value* value = documentJsonMember(node, key);
    if (!value) return true;
    if (!documentJsonIsFiniteNumber(*value)) {
        if (error) *error = ctx + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(value->number);
    return true;
}

} // namespace

float BotanicalLeafProfile::halfWidthAt(float t) const {
    const float u = clamp01(t);
    if (u <= 0.0f || u >= 1.0f) return 0.0f;
    float w = rawShape(shape, u, shapePower, lobeCount, lobeDepth);
    if (shape == BotanicalLeafShape::Lobed ||
        shape == BotanicalLeafShape::Palmate) {
        // Keep lobes inside the leaf silhouette while preserving base/tip.
        w *= 1.0f - 0.25f * lobeDepth * std::fabs(std::cos(u * 3.14159265f));
    }
    if (shape == BotanicalLeafShape::Cordate) {
        // Basal notch: narrow slit near petiole attachment.
        w *= 1.0f - 0.35f * std::exp(-u * 14.0f);
    }
    return std::clamp(w, 0.0f, 1.0f);
}

float BotanicalLeafProfile::marginOffsetAt(float t) const {
    if (margin == BotanicalLeafMargin::Entire) return 0.0f;
    const float u = clamp01(t);
    if (u <= 0.0f || u >= 1.0f) return 0.0f;
    const float base = clamp01(marginDepth);
    if (margin == BotanicalLeafMargin::Undulate)
        return base * (0.5f + 0.5f * std::sin(u * 6.2831853f *
                                             std::max(1.0f, marginFrequency * 0.22f)));
    if (margin == BotanicalLeafMargin::Rolled)
        return base * (0.35f + 0.65f * u);
    if (margin == BotanicalLeafMargin::Ciliate)
        return base * 0.35f * (0.5f + 0.5f * std::sin(u * 6.2831853f *
                                                     std::max(2.0f, marginFrequency)));
    const float teeth = std::abs(std::sin(u * 3.14159265f *
                                          std::max(2.0f, marginFrequency * 0.5f)));
    if (margin == BotanicalLeafMargin::Dentate)
        return base * std::pow(teeth, 0.65f);
    return base * teeth; // Serrate
}

glm::vec3 BotanicalLeafProfile::colorAt(float seasonProgress,
                                        tree::TreeSeason season,
                                        float drying) const {
    const float year = seasonProgress - std::floor(seasonProgress);
    const float dry = clamp01(drying);
    glm::vec3 color = upperColor;
    if (year >= budStart && year < emergenceStart) {
        color = mix3(upperColor, youngColor,
                     clamp01((year - budStart) / std::max(0.001f,
                                                           emergenceStart - budStart)));
    } else if (year >= emergenceStart && year < fullStart) {
        color = mix3(youngColor, upperColor,
                     clamp01((year - emergenceStart) /
                             std::max(0.001f, fullStart - emergenceStart)));
    } else if (year >= senescenceStart) {
        if (evergreen) {
            const float aut = clamp01((year - senescenceStart) /
                                      std::max(0.001f, 1.0f - senescenceStart));
            color = mix3(upperColor, mix3(upperColor, autumnColor, 0.25f),
                         aut * 0.35f);
        } else {
            const float aut = clamp01((year - senescenceStart) /
                                      std::max(0.001f, dropStart - senescenceStart));
            color = mix3(upperColor, autumnColor, aut * 0.85f);
            if (year >= dropStart)
                color = mix3(color, senescenceColor,
                             clamp01((year - dropStart) /
                                     std::max(0.001f, dropEnd - dropStart)));
        }
    }
    switch (season) {
        case tree::TreeSeason::Spring:
            color = mix3(color, youngColor, 0.32f);
            break;
        case tree::TreeSeason::Autumn:
            color = mix3(color, autumnColor,
                         evergreen ? 0.10f : 0.42f);
            break;
        case tree::TreeSeason::Winter:
            color = mix3(color, evergreen ? lowerColor : senescenceColor,
                         evergreen ? 0.12f : 0.55f);
            break;
        case tree::TreeSeason::Summer:
        default:
            break;
    }
    color = mix3(color, dryColor, dry * 0.7f);
    return mix3(color, lowerColor, 0.0f);
}

bool BotanicalLeafProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (id.empty()) return fail("leaf profile id is empty");
    if (scientificName.empty()) return fail("leaf profile scientificName is empty");
    if (shape == BotanicalLeafShape::Count) return fail("leaf shape out of range");
    if (margin == BotanicalLeafMargin::Count) return fail("leaf margin out of range");
    if (phyllotaxis == BotanicalPhyllotaxis::Count)
        return fail("leaf phyllotaxis out of range");
    const std::initializer_list<float> values = {
        length, width, shapePower, shapeVariation, lobeCount, lobeDepth,
        marginDepth, marginFrequency, tipPointedness, baseTaper, petioleLength,
        petioleAngleDeg, curvature, droop, thickness, leafAngleDeg,
        phyllotaxisAngleDeg, clusterRadius, clusterDensity, surfaceRoughness,
        waxiness, hairiness, translucency, veinAngleDeg, veinVisibility,
        midribWidth, midribDepth, budStart, emergenceStart, fullStart,
        senescenceStart, dropStart, dropEnd, winterRetention};
    for (float value : values) {
        if (!std::isfinite(value)) return fail("leaf profile has non-finite value");
    }
    if (length <= 0.0f || width <= 0.0f || length > 2.0f || width > 2.0f)
        return fail("leaf dimensions out of range");
    if (thickness < 0.0f || thickness > 1.0f ||
        surfaceRoughness < 0.0f || surfaceRoughness > 1.0f ||
        waxiness < 0.0f || waxiness > 1.0f ||
        hairiness < 0.0f || hairiness > 1.0f ||
        translucency < 0.0f || translucency > 1.0f ||
        marginDepth < 0.0f || marginDepth > 1.0f ||
        clusterDensity < 0.0f || clusterDensity > 1.0f ||
        shapePower <= 0.0f || lobeCount < 0.0f || lobeCount > 16.0f ||
        leavesPerCluster < 1 || needleBundleCount < 1 ||
        leavesPerCluster > 512 || needleBundleCount > 32)
        return fail("leaf profile parameter outside range");
    for (float v : {budStart, emergenceStart, fullStart, senescenceStart,
                    dropStart, dropEnd}) {
        if (v < 0.0f || v >= 1.0f)
            return fail("leaf seasonal window must be in [0,1)");
    }
    const glm::vec3 colors[] = {upperColor, lowerColor, youngColor, autumnColor,
                                senescenceColor, dryColor, veinColor};
    for (const glm::vec3& c : colors) {
        for (int i = 0; i < 3; ++i)
            if (!std::isfinite(c[i]) || c[i] < 0.0f || c[i] > 1.0f)
                return fail("leaf profile colour out of [0,1]");
    }
    return true;
}

void BotanicalLeafProfile::applyToFoliage(tree::FoliageParameters& f) const {
    // Mapping onto the existing foliage layer only; geometry/topology and
    // other TreeParameters blocks are never touched here.
    switch (shape) {
        case BotanicalLeafShape::Needle:
            f.architecture = tree::FoliageArchitecture::Needles;
            f.shape = tree::FoliageShape::Needle;
            f.distribution = tree::FoliageDistributionMode::Whorl;
            break;
        case BotanicalLeafShape::Scale:
            f.architecture = tree::FoliageArchitecture::Scale;
            f.shape = tree::FoliageShape::Needle;
            f.distribution = tree::FoliageDistributionMode::Whorl;
            break;
        case BotanicalLeafShape::Palmate:
            f.architecture = tree::FoliageArchitecture::Broadleaf;
            f.shape = tree::FoliageShape::Palmate;
            f.distribution = tree::FoliageDistributionMode::Cluster;
            break;
        case BotanicalLeafShape::Lobed:
            f.architecture = tree::FoliageArchitecture::Broadleaf;
            f.shape = tree::FoliageShape::Lobed;
            f.distribution = tree::FoliageDistributionMode::Cluster;
            break;
        case BotanicalLeafShape::Cordate:
            f.architecture = tree::FoliageArchitecture::Broadleaf;
            f.shape = tree::FoliageShape::Cordate;
            f.distribution = tree::FoliageDistributionMode::Cluster;
            break;
        case BotanicalLeafShape::Lanceolate:
            f.architecture = tree::FoliageArchitecture::NarrowLeaves;
            f.shape = tree::FoliageShape::Lanceolate;
            f.distribution = tree::FoliageDistributionMode::Cluster;
            break;
        case BotanicalLeafShape::Triangular:
            f.architecture = tree::FoliageArchitecture::Broadleaf;
            f.shape = tree::FoliageShape::Lanceolate;
            f.distribution = tree::FoliageDistributionMode::Terminal;
            break;
        case BotanicalLeafShape::Serrated:
            f.architecture = tree::FoliageArchitecture::Broadleaf;
            f.shape = tree::FoliageShape::Serrated;
            f.distribution = tree::FoliageDistributionMode::Cluster;
            break;
        case BotanicalLeafShape::Elliptic:
        case BotanicalLeafShape::Ovate:
        default:
            f.architecture = tree::FoliageArchitecture::Broadleaf;
            f.shape = tree::FoliageShape::Elliptic;
            f.distribution = tree::FoliageDistributionMode::Terminal;
            break;
    }
    if (phyllotaxis == BotanicalPhyllotaxis::Whorled ||
        phyllotaxis == BotanicalPhyllotaxis::Fascicle ||
        phyllotaxis == BotanicalPhyllotaxis::ScaleImbricate) {
        f.distribution = tree::FoliageDistributionMode::Whorl;
        f.whorlCount = std::max(1, needleBundleCount);
    } else if (phyllotaxis == BotanicalPhyllotaxis::Opposite) {
        f.distribution = tree::FoliageDistributionMode::Cluster;
        f.clusterGroupCount = std::max(2, leavesPerCluster / 3);
    } else {
        f.clusterGroupCount = std::max(1, leavesPerCluster / 4);
    }
    f.marginSerration = margin == BotanicalLeafMargin::Entire ? 0.0f
                                                              : marginDepth;
    f.tipPointedness = tipPointedness;
    f.leafCurvature = curvature;
    f.midribDepth = midribDepth;
    f.veinDensity = veinVisibility;
    f.compoundLeaflets = 1;
    f.orientationTilt = glm::radians(droop * 22.0f);
    f.leafAttachAngleDeg = leafAngleDeg;
    f.droop = droop;
    f.clusterRadius = std::max(f.clusterRadius, clusterRadius);
    f.clusterOverlap = 1.0f - clamp01(clusterDensity);
    f.primaryColor = upperColor;
    f.secondaryColor = lowerColor;
    f.youngColor = youngColor;
    f.oldColor = autumnColor;
    f.sunColor = glm::clamp(upperColor * 1.15f + glm::vec3(0.03f), 0.0f, 1.0f);
    f.shadowColor = glm::clamp(lowerColor * 0.62f, 0.0f, 1.0f);
    f.springColor = youngColor;
    f.autumnColor = autumnColor;
    f.winterColor = evergreen ? lowerColor : senescenceColor;
    f.evergreen = evergreen;
    f.seasonalDrop = evergreen ? 0.0f : 1.0f;
    f.autumnMix = evergreen ? 0.15f : 0.75f;
    f.winterDensityScale = evergreen ? clamp01(winterRetention) : 0.0f;
    f.springDensityScale = 0.86f;
    f.autumnDensityScale = evergreen ? 0.90f : 0.78f;
    f.colorVariation = clamp01(0.35f + 0.45f * shapeVariation);
    // Foliage-layer density follows cluster density without touching growth.
    f.density = clamp01(clusterDensity);
}

void BotanicalLeafProfile::applyToTreeParameters(
    tree::TreeParameters& parameters) const {
    applyToFoliage(parameters.foliage);
    // Only the foliage layer is changed; trunk, branches, roots, bark and
    // reproductive feature fields remain untouched.
}

geojson::Value BotanicalLeafProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "id", jstr(id));
    documentJsonSetMember(obj, "scientificName", jstr(scientificName));
    documentJsonSetMember(obj, "commonName", jstr(commonName));
    documentJsonSetMember(obj, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    documentJsonSetMember(obj, "shape", jstr(botanicalLeafShapeKey(shape)));
    documentJsonSetMember(obj, "margin", jstr(botanicalLeafMarginKey(margin)));
    documentJsonSetMember(obj, "phyllotaxis",
                          jstr(botanicalPhyllotaxisKey(phyllotaxis)));
    auto fnum = [&](const char* key, float v) {
        documentJsonSetMember(obj, key, jnum(v));
    };
    fnum("length", length); fnum("width", width);
    fnum("shapePower", shapePower); fnum("shapeVariation", shapeVariation);
    fnum("lobeCount", lobeCount); fnum("lobeDepth", lobeDepth);
    fnum("marginDepth", marginDepth); fnum("marginFrequency", marginFrequency);
    fnum("tipPointedness", tipPointedness); fnum("baseTaper", baseTaper);
    fnum("petioleLength", petioleLength);
    fnum("petioleAngleDeg", petioleAngleDeg);
    fnum("curvature", curvature); fnum("droop", droop);
    fnum("thickness", thickness); fnum("leafAngleDeg", leafAngleDeg);
    fnum("phyllotaxisAngleDeg", phyllotaxisAngleDeg);
    documentJsonSetMember(obj, "leavesPerCluster", jnum(leavesPerCluster));
    documentJsonSetMember(obj, "needleBundleCount", jnum(needleBundleCount));
    fnum("clusterRadius", clusterRadius); fnum("clusterDensity", clusterDensity);
    fnum("surfaceRoughness", surfaceRoughness); fnum("waxiness", waxiness);
    fnum("hairiness", hairiness); fnum("translucency", translucency);
    documentJsonSetMember(obj, "evergreen", jbool(evergreen));
    documentJsonSetMember(obj, "secondaryVeinCount", jnum(secondaryVeinCount));
    fnum("veinAngleDeg", veinAngleDeg); fnum("veinVisibility", veinVisibility);
    fnum("midribWidth", midribWidth); fnum("midribDepth", midribDepth);
    documentJsonSetMember(obj, "upperColor", documentJsonVec3(upperColor));
    documentJsonSetMember(obj, "lowerColor", documentJsonVec3(lowerColor));
    documentJsonSetMember(obj, "youngColor", documentJsonVec3(youngColor));
    documentJsonSetMember(obj, "autumnColor", documentJsonVec3(autumnColor));
    documentJsonSetMember(obj, "senescenceColor",
                          documentJsonVec3(senescenceColor));
    documentJsonSetMember(obj, "dryColor", documentJsonVec3(dryColor));
    documentJsonSetMember(obj, "veinColor", documentJsonVec3(veinColor));
    fnum("budStart", budStart); fnum("emergenceStart", emergenceStart);
    fnum("fullStart", fullStart); fnum("senescenceStart", senescenceStart);
    fnum("dropStart", dropStart); fnum("dropEnd", dropEnd);
    fnum("winterRetention", winterRetention);
    return obj;
}

bool BotanicalLeafProfile::fromJson(const geojson::Value& node,
                                    std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "leaf profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "id", id) || id.empty()) {
        if (error) *error = "leaf profile id missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "leaf profile scientificName missing";
        return false;
    }
    documentJsonReadString(node, "commonName", commonName);
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy)) {
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    }
    std::string shapeKey, marginKey, phyllotaxisKey;
    if (!documentJsonReadString(node, "shape", shapeKey) ||
        !botanicalLeafShapeFromKey(shapeKey.c_str(), shape)) {
        if (error) *error = "leaf profile shape invalid";
        return false;
    }
    if (!documentJsonReadString(node, "margin", marginKey) ||
        !botanicalLeafMarginFromKey(marginKey.c_str(), margin)) {
        if (error) *error = "leaf profile margin invalid";
        return false;
    }
    if (!documentJsonReadString(node, "phyllotaxis", phyllotaxisKey) ||
        !botanicalPhyllotaxisFromKey(phyllotaxisKey.c_str(), phyllotaxis)) {
        if (error) *error = "leaf profile phyllotaxis invalid";
        return false;
    }
    const std::string ctx = "leaf." + id;
    auto fnum = [&](const char* key, float& v) {
        return readFloat(node, key, v, ctx, error);
    };
    auto inum = [&](const char* key, int& v) -> bool {
        const geojson::Value* x = documentJsonMember(node, key);
        if (!x) return true;
        if (!documentJsonIsFiniteNumber(*x) || std::floor(x->number) != x->number) {
            if (error) *error = ctx + "." + key + " must be integer";
            return false;
        }
        v = static_cast<int>(x->number);
        return true;
    };
    auto color = [&](const char* key, glm::vec3& c) -> bool {
        const geojson::Value* x = documentJsonMember(node, key);
        if (!x) return true;
        if (!documentJsonReadVec3(x, c)) {
            if (error) *error = ctx + "." + key + " must be vec3";
            return false;
        }
        return true;
    };
    if (!fnum("length", length) || !fnum("width", width) ||
        !fnum("shapePower", shapePower) ||
        !fnum("shapeVariation", shapeVariation) ||
        !fnum("lobeCount", lobeCount) || !fnum("lobeDepth", lobeDepth) ||
        !fnum("marginDepth", marginDepth) ||
        !fnum("marginFrequency", marginFrequency) ||
        !fnum("tipPointedness", tipPointedness) ||
        !fnum("baseTaper", baseTaper) ||
        !fnum("petioleLength", petioleLength) ||
        !fnum("petioleAngleDeg", petioleAngleDeg) ||
        !fnum("curvature", curvature) || !fnum("droop", droop) ||
        !fnum("thickness", thickness) || !fnum("leafAngleDeg", leafAngleDeg) ||
        !fnum("phyllotaxisAngleDeg", phyllotaxisAngleDeg) ||
        !inum("leavesPerCluster", leavesPerCluster) ||
        !inum("needleBundleCount", needleBundleCount) ||
        !fnum("clusterRadius", clusterRadius) ||
        !fnum("clusterDensity", clusterDensity) ||
        !fnum("surfaceRoughness", surfaceRoughness) ||
        !fnum("waxiness", waxiness) || !fnum("hairiness", hairiness) ||
        !fnum("translucency", translucency) ||
        !inum("secondaryVeinCount", secondaryVeinCount) ||
        !fnum("veinAngleDeg", veinAngleDeg) ||
        !fnum("veinVisibility", veinVisibility) ||
        !fnum("midribWidth", midribWidth) || !fnum("midribDepth", midribDepth) ||
        !fnum("budStart", budStart) ||
        !fnum("emergenceStart", emergenceStart) ||
        !fnum("fullStart", fullStart) ||
        !fnum("senescenceStart", senescenceStart) ||
        !fnum("dropStart", dropStart) || !fnum("dropEnd", dropEnd) ||
        !fnum("winterRetention", winterRetention) ||
        !color("upperColor", upperColor) || !color("lowerColor", lowerColor) ||
        !color("youngColor", youngColor) || !color("autumnColor", autumnColor) ||
        !color("senescenceColor", senescenceColor) ||
        !color("dryColor", dryColor) || !color("veinColor", veinColor))
        return false;
    if (const geojson::Value* e = documentJsonMember(node, "evergreen")) {
        if (e->type != geojson::Value::Type::Bool) {
            if (error) *error = "leaf evergreen must be bool";
            return false;
        }
        evergreen = e->boolean;
    }
    return validate(error);
}
