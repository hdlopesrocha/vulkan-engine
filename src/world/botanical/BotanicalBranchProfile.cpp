#include "src/world/botanical/BotanicalBranchProfile.hpp"

#include <algorithm>
#include <cmath>
#include <initializer_list>

#include "src/core/io/DocumentJson.hpp"
#include "src/world/trees/TreeSeason.hpp"
#include "src/world/trees/TreeGrowthStrategy.hpp"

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

bool readFloat(const geojson::Value& node, const char* key, float& out,
               const std::string& ctx, std::string* error) {
    const geojson::Value* v = documentJsonMember(node, key);
    if (!v) return true;
    if (!documentJsonIsFiniteNumber(*v)) {
        if (error) *error = ctx + "." + key + " must be finite";
        return false;
    }
    out = static_cast<float>(v->number);
    return true;
}

} // namespace

bool BotanicalBranchProfile::validate(std::string* error) const {
    auto fail = [&](const std::string& message) {
        if (error) *error = message;
        return false;
    };
    if (speciesId.empty()) return fail("branch profile speciesId is empty");
    if (scientificName.empty())
        return fail("branch profile scientificName is empty");
    if (model == BotanicalBranchModel::Count)
        return fail("branch model out of range");
    const std::initializer_list<float> values = {
        trunkHeight, trunkRadius, trunkLean, crownRadius, crownHeight,
        crownAsymmetry, apicalDominance, whorlSpacing, suppression,
        lightResponse, waterResponse, droopResponse, twist, knots};
    for (float value : values) {
        if (!std::isfinite(value))
            return fail("branch profile contains non-finite value");
    }
    if (trunkHeight <= 0.05f || trunkHeight > 4.0f || trunkRadius <= 0.001f ||
        crownRadius <= 0.05f || crownRadius > 4.0f || crownHeight <= 0.05f ||
        maxTotalNodes < 8 || maxTotalNodes > 50000)
        return fail("branch profile dimensions/cap out of range");
    for (std::size_t i = 0; i < kBotanicalBranchLevelCount; ++i) {
        const BotanicalBranchLevelParameters& p = levels[i];
        const std::initializer_list<float> lv = {
            p.length, p.radiusRatio, p.taper, p.curvature, p.angleDeg,
            p.angleVariationDeg, p.azimuthJitterDeg, p.droop, p.attachmentMin,
            p.attachmentMax, p.upwardBias, p.emergenceAge};
        for (float v : lv) {
            if (!std::isfinite(v))
                return fail("branch level parameter non-finite");
        }
        if ((i != static_cast<std::size_t>(BotanicalBranchLevel::Trunk) &&
             p.length <= 0.001f) ||
            p.radiusRatio < 0.0f || p.taper <= 0.0f ||
            p.taper > 1.2f || p.angleDeg < 0.0f || p.angleDeg > 120.0f ||
            p.attachmentMin < 0.0f || p.attachmentMax > 1.0f ||
            p.attachmentMin > p.attachmentMax || p.children < 0 ||
            p.children > 64)
            return fail("branch level parameter out of range");
    }
    return true;
}

void BotanicalBranchProfile::applyToTreeParameters(
    tree::TreeParameters& parameters) const {
    // Branch architecture edits only structural/growth/crown inputs; foliage,
    // roots, bark and reproductive blocks are untouched.
    parameters.trunkInitialHeight = std::clamp(trunkHeight, 0.05f, 3.0f);
    parameters.trunkCurvature = std::clamp(trunkLean + twist * 0.25f, 0.0f, 0.8f);
    parameters.trunkTwist = std::clamp(twist * 0.55f, 0.0f, 1.5f);
    parameters.crownCenterY = std::clamp(trunkHeight + crownHeight * 0.55f,
                                         0.2f, 3.0f);
    parameters.crownRadiusXZ = std::clamp(crownRadius, 0.08f, 2.0f);
    parameters.crownRadiusY = std::clamp(crownHeight * 0.75f, 0.08f, 1.8f);
    parameters.crownAsymmetry = glm::vec2(crownAsymmetry, -crownAsymmetry * 0.4f);
    parameters.branching.maxBranchOrder =
        std::clamp(static_cast<int>(kBotanicalBranchLevelCount) - 1, 1, 4);
    parameters.branching.branchingFrequency =
        std::clamp(0.55f + 0.35f * levels[static_cast<int>(BotanicalBranchLevel::Primary)].children / 8.0f,
                   0.1f, 1.0f);
    parameters.branching.branchAngleDeg =
        std::clamp(levels[static_cast<int>(BotanicalBranchLevel::Primary)].angleDeg,
                   8.0f, 86.0f);
    parameters.branching.branchAngleVariationDeg =
        std::clamp(levels[static_cast<int>(BotanicalBranchLevel::Primary)].angleVariationDeg,
                   0.0f, 45.0f);
    parameters.branching.branchCurvature =
        std::clamp(levels[static_cast<int>(BotanicalBranchLevel::Secondary)].curvature,
                   0.0f, 1.0f);
    parameters.branching.branchLengthScale =
        std::clamp(levels[static_cast<int>(BotanicalBranchLevel::Primary)].length / 0.5f,
                   0.25f, 2.5f);
    parameters.branching.branchLengthVariation =
        std::clamp(levels[static_cast<int>(BotanicalBranchLevel::Primary)].angleVariationDeg / 50.0f,
                   0.0f, 0.6f);
    parameters.branching.apicalDominance = std::clamp(apicalDominance, 0.0f, 1.0f);
    parameters.branching.lateralBranching =
        std::clamp(axillaryBranching ? 0.7f + lightResponse * 0.5f : 0.5f,
                   0.2f, 1.8f);
    parameters.branching.orderDistributionBias =
        std::clamp((basitony ? 0.35f : 0.0f) + (acrotony ? -0.35f : 0.0f) +
                       whorled * 0.15f - plagiotropic * 0.15f,
                   -0.8f, 0.8f);
    parameters.branching.splitProbability =
        std::clamp(suppression * 0.25f + levels[static_cast<int>(BotanicalBranchLevel::Tertiary)].children / 64.0f,
                   0.0f, 0.5f);
    parameters.rootRadius = std::clamp(trunkRadius, 0.005f, 0.5f);
    parameters.growth.strategy = tree::TreeGrowthStrategy::SpaceColonization;
    parameters.growth.upwardBias = std::clamp(
        levels[static_cast<int>(BotanicalBranchLevel::Trunk)].upwardBias * 0.4f,
        0.0f, 0.4f);
    parameters.growth.segmentLength = std::clamp(
        levels[static_cast<int>(BotanicalBranchLevel::Primary)].length * 0.16f,
        0.02f, 0.25f);
    parameters.growth.influenceRadius = std::clamp(crownRadius * 0.55f, 0.1f, 1.5f);
    parameters.growth.killRadius = std::clamp(trunkRadius * 1.8f, 0.03f, 0.4f);
}

geojson::Value BotanicalBranchProfile::toJson() const {
    geojson::Value obj = jobject();
    documentJsonSetMember(obj, "speciesId", jstr(speciesId));
    documentJsonSetMember(obj, "scientificName", jstr(scientificName));
    documentJsonSetMember(obj, "legacySpeciesId",
                          jnum(static_cast<int>(legacySpecies)));
    documentJsonSetMember(obj, "model", jstr(botanicalBranchModelKey(model)));
    documentJsonSetMember(obj, "trunkHeight", jnum(trunkHeight));
    documentJsonSetMember(obj, "trunkRadius", jnum(trunkRadius));
    documentJsonSetMember(obj, "trunkLean", jnum(trunkLean));
    documentJsonSetMember(obj, "crownRadius", jnum(crownRadius));
    documentJsonSetMember(obj, "crownHeight", jnum(crownHeight));
    documentJsonSetMember(obj, "crownAsymmetry", jnum(crownAsymmetry));
    documentJsonSetMember(obj, "apicalDominance", jnum(apicalDominance));
    documentJsonSetMember(obj, "axillaryBranching", jbool(axillaryBranching));
    documentJsonSetMember(obj, "whorled", jbool(whorled));
    documentJsonSetMember(obj, "whorlSize", jnum(whorlSize));
    documentJsonSetMember(obj, "whorlSpacing", jnum(whorlSpacing));
    documentJsonSetMember(obj, "plagiotropic", jbool(plagiotropic));
    documentJsonSetMember(obj, "acrotony", jbool(acrotony));
    documentJsonSetMember(obj, "basitony", jbool(basitony));
    documentJsonSetMember(obj, "suppression", jnum(suppression));
    documentJsonSetMember(obj, "lightResponse", jnum(lightResponse));
    documentJsonSetMember(obj, "waterResponse", jnum(waterResponse));
    documentJsonSetMember(obj, "droopResponse", jnum(droopResponse));
    documentJsonSetMember(obj, "twist", jnum(twist));
    documentJsonSetMember(obj, "knots", jnum(knots));
    documentJsonSetMember(obj, "maxTotalNodes", jnum(maxTotalNodes));
    geojson::Value levelsNode;
    levelsNode.type = geojson::Value::Type::Array;
    for (const auto& p : levels) {
        geojson::Value l = jobject();
        documentJsonSetMember(l, "length", jnum(p.length));
        documentJsonSetMember(l, "radiusRatio", jnum(p.radiusRatio));
        documentJsonSetMember(l, "taper", jnum(p.taper));
        documentJsonSetMember(l, "curvature", jnum(p.curvature));
        documentJsonSetMember(l, "angleDeg", jnum(p.angleDeg));
        documentJsonSetMember(l, "angleVariationDeg", jnum(p.angleVariationDeg));
        documentJsonSetMember(l, "azimuthJitterDeg", jnum(p.azimuthJitterDeg));
        documentJsonSetMember(l, "droop", jnum(p.droop));
        documentJsonSetMember(l, "attachmentMin", jnum(p.attachmentMin));
        documentJsonSetMember(l, "attachmentMax", jnum(p.attachmentMax));
        documentJsonSetMember(l, "upwardBias", jnum(p.upwardBias));
        documentJsonSetMember(l, "children", jnum(p.children));
        documentJsonSetMember(l, "emergenceAge", jnum(p.emergenceAge));
        levelsNode.array.push_back(std::move(l));
    }
    documentJsonSetMember(obj, "levels", std::move(levelsNode));
    return obj;
}

bool BotanicalBranchProfile::fromJson(const geojson::Value& node,
                                      std::string* error) {
    if (node.type != geojson::Value::Type::Object) {
        if (error) *error = "branch profile must be an object";
        return false;
    }
    if (!documentJsonReadString(node, "speciesId", speciesId) ||
        speciesId.empty()) {
        if (error) *error = "branch profile speciesId missing";
        return false;
    }
    if (!documentJsonReadString(node, "scientificName", scientificName) ||
        scientificName.empty()) {
        if (error) *error = "branch profile scientificName missing";
        return false;
    }
    double legacy = static_cast<int>(legacySpecies);
    if (documentJsonReadNumber(node, "legacySpeciesId", legacy) &&
        std::isfinite(legacy)) {
        legacySpecies = static_cast<tree::TreeSpeciesId>(static_cast<int>(legacy));
    }
    std::string modelKey;
    if (!documentJsonReadString(node, "model", modelKey) ||
        !botanicalBranchModelFromKey(modelKey.c_str(), model)) {
        if (error) *error = "branch profile model invalid";
        return false;
    }
    const std::string ctx = "branch." + speciesId;
    if (!readFloat(node, "trunkHeight", trunkHeight, ctx, error) ||
        !readFloat(node, "trunkRadius", trunkRadius, ctx, error) ||
        !readFloat(node, "trunkLean", trunkLean, ctx, error) ||
        !readFloat(node, "crownRadius", crownRadius, ctx, error) ||
        !readFloat(node, "crownHeight", crownHeight, ctx, error) ||
        !readFloat(node, "crownAsymmetry", crownAsymmetry, ctx, error) ||
        !readFloat(node, "apicalDominance", apicalDominance, ctx, error) ||
        !readFloat(node, "whorlSpacing", whorlSpacing, ctx, error) ||
        !readFloat(node, "suppression", suppression, ctx, error) ||
        !readFloat(node, "lightResponse", lightResponse, ctx, error) ||
        !readFloat(node, "waterResponse", waterResponse, ctx, error) ||
        !readFloat(node, "droopResponse", droopResponse, ctx, error) ||
        !readFloat(node, "twist", twist, ctx, error) ||
        !readFloat(node, "knots", knots, ctx, error))
        return false;
    auto readBool = [&](const char* key, bool& out) -> bool {
        const geojson::Value* v = documentJsonMember(node, key);
        if (!v) return true;
        if (v->type != geojson::Value::Type::Bool) {
            if (error) *error = ctx + "." + key + " must be bool";
            return false;
        }
        out = v->boolean;
        return true;
    };
    if (!readBool("axillaryBranching", axillaryBranching) ||
        !readBool("whorled", whorled) || !readBool("plagiotropic", plagiotropic) ||
        !readBool("acrotony", acrotony) || !readBool("basitony", basitony))
        return false;
    if (const geojson::Value* w = documentJsonMember(node, "whorlSize")) {
        if (!documentJsonIsFiniteNumber(*w) || std::floor(w->number) != w->number) {
            if (error) *error = ctx + ".whorlSize must be integer";
            return false;
        }
        whorlSize = static_cast<int>(w->number);
    }
    if (const geojson::Value* cap = documentJsonMember(node, "maxTotalNodes")) {
        if (!documentJsonIsFiniteNumber(*cap) ||
            std::floor(cap->number) != cap->number) {
            if (error) *error = ctx + ".maxTotalNodes must be integer";
            return false;
        }
        maxTotalNodes = static_cast<int>(cap->number);
    }
    if (const geojson::Value* arr = documentJsonMember(node, "levels")) {
        if (arr->type != geojson::Value::Type::Array ||
            arr->array.size() != kBotanicalBranchLevelCount) {
            if (error) *error = ctx + ".levels must contain all branch levels";
            return false;
        }
        for (std::size_t i = 0; i < kBotanicalBranchLevelCount; ++i) {
            const geojson::Value& l = arr->array[i];
            auto& p = levels[i];
            if (!readFloat(l, "length", p.length, ctx, error) ||
                !readFloat(l, "radiusRatio", p.radiusRatio, ctx, error) ||
                !readFloat(l, "taper", p.taper, ctx, error) ||
                !readFloat(l, "curvature", p.curvature, ctx, error) ||
                !readFloat(l, "angleDeg", p.angleDeg, ctx, error) ||
                !readFloat(l, "angleVariationDeg", p.angleVariationDeg, ctx, error) ||
                !readFloat(l, "azimuthJitterDeg", p.azimuthJitterDeg, ctx, error) ||
                !readFloat(l, "droop", p.droop, ctx, error) ||
                !readFloat(l, "attachmentMin", p.attachmentMin, ctx, error) ||
                !readFloat(l, "attachmentMax", p.attachmentMax, ctx, error) ||
                !readFloat(l, "upwardBias", p.upwardBias, ctx, error) ||
                !readFloat(l, "emergenceAge", p.emergenceAge, ctx, error))
                return false;
            if (const geojson::Value* ch = documentJsonMember(l, "children")) {
                if (!documentJsonIsFiniteNumber(*ch) ||
                    std::floor(ch->number) != ch->number) {
                    if (error) *error = ctx + ".children must be integer";
                    return false;
                }
                p.children = static_cast<int>(ch->number);
            }
        }
    }
    return validate(error);
}
