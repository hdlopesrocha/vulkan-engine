#include "src/app/controllers/AgentJsonHelpers.hpp"

#include <algorithm>
#include <cmath>

#include "src/server/AgentApi.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/core/types/SecondarySdfPattern.hpp"
#include "src/world/layers/Layer.hpp"
#include "src/render/scene/SceneRenderer.hpp"

namespace app::agent_helpers {

agentjson::Value agentVec3(const glm::vec3& v) {
    agentjson::Value out = agentjson::Value::array();
    out.push(agentjson::Value(v.x));
    out.push(agentjson::Value(v.y));
    out.push(agentjson::Value(v.z));
    return out;
}

agentjson::Value agentQuat(const glm::quat& q) {
    agentjson::Value out = agentjson::Value::array();
    out.push(agentjson::Value(q.x));
    out.push(agentjson::Value(q.y));
    out.push(agentjson::Value(q.z));
    out.push(agentjson::Value(q.w));
    return out;
}

bool agentReadNumber(const agentjson::Value& value, float& out) {
    if (!value.isNumber()) return false;
    out = static_cast<float>(value.asNumber());
    return true;
}

bool agentReadVec3(const agentjson::Value* value, glm::vec3& out) {
    if (!value) return false;
    if (value->isArray()) {
        const auto& items = value->items();
        if (items.size() < 3) return false;
        float x = 0.0f, y = 0.0f, z = 0.0f;
        if (!agentReadNumber(items[0], x) || !agentReadNumber(items[1], y) ||
            !agentReadNumber(items[2], z))
            return false;
        out = glm::vec3(x, y, z);
        return true;
    }
    if (value->isObject()) {
        const agentjson::Value* x = value->find("x");
        const agentjson::Value* y = value->find("y");
        const agentjson::Value* z = value->find("z");
        float fx = 0.0f, fy = 0.0f, fz = 0.0f;
        if (!x || !y || !z || !agentReadNumber(*x, fx) || !agentReadNumber(*y, fy) ||
            !agentReadNumber(*z, fz))
            return false;
        out = glm::vec3(fx, fy, fz);
        return true;
    }
    return false;
}

bool agentReadQuat(const agentjson::Value* value, glm::quat& out) {
    if (!value) return false;
    if (!value->isArray() || value->items().size() < 4) return false;
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
    if (!agentReadNumber(value->items()[0], x) || !agentReadNumber(value->items()[1], y) ||
        !agentReadNumber(value->items()[2], z) || !agentReadNumber(value->items()[3], w))
        return false;
    out = glm::quat(w, x, y, z);
    return true;
}

bool agentBoolish(const agentjson::Value* value, bool fallback) {
    if (!value) return fallback;
    if (value->isBool()) return value->asBool();
    if (value->isNumber()) return value->asNumber() != 0.0;
    return fallback;
}

std::string agentLower(std::string text) {
    for (char& c : text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

agentjson::Value agentOkResult(const agentjson::Value& command) {
    agentjson::Value out = agentjson::Value::object();
    out["ok"] = agentjson::Value(true);
    if (const agentjson::Value* id = command.find("id")) out["id"] = *id;
    return out;
}

agentjson::Value agentErrorResult(const agentjson::Value& command, const std::string& message) {
    agentjson::Value out = agentjson::Value::object();
    out["ok"] = agentjson::Value(false);
    out["error"] = agentjson::Value(message);
    if (const agentjson::Value* id = command.find("id")) out["id"] = *id;
    return out;
}

std::string agentErrorJson(const std::string& message,
                           const std::string& idJson) {
    agentjson::Value out = agentjson::Value::object();
    out["ok"] = agentjson::Value(false);
    out["error"] = agentjson::Value(message);
    if (!idJson.empty()) out["id"] = agentjson::Value(idJson);
    return agentjson::dump(out);
}

// Camera orientation whose local -Z axis looks from `eye` toward `target`.
glm::quat agentLookAtQuat(const glm::vec3& eye, const glm::vec3& target,
                          const glm::vec3& upHint) {
    glm::vec3 forward = target - eye;
    if (glm::dot(forward, forward) < 1.0e-12f) return glm::quat(1, 0, 0, 0);
    forward = glm::normalize(forward);
    glm::vec3 up = upHint;
    if (glm::dot(up, up) < 1.0e-12f) up = glm::vec3(0.0f, 1.0f, 0.0f);
    if (std::fabs(glm::dot(forward, glm::normalize(up))) > 0.999f) {
        up = std::fabs(forward.y) > 0.9f ? glm::vec3(0.0f, 0.0f, 1.0f)
                                         : glm::vec3(0.0f, 1.0f, 0.0f);
    }
    up = glm::normalize(up);
    const glm::vec3 right = glm::normalize(glm::cross(forward, up));
    const glm::vec3 trueUp = glm::cross(right, forward);
    const glm::mat3 basis(right, trueUp, -forward);
    return glm::normalize(glm::quat_cast(basis));
}

agentjson::Value agentLayerJson(const Layer& layer, size_t index, const SceneRenderer* renderer) {
    agentjson::Value out = agentjson::Value::object();
    out["index"] = agentjson::Value(static_cast<double>(index));
    out["id"] = agentjson::Value(static_cast<double>(layer.id()));
    out["name"] = agentjson::Value(layer.name());
    out["enabled"] = agentjson::Value(layer.enabled());
    {
        const std::shared_ptr<const LayerImpostor> impostor = layer.impostor();
        out["impostor"] = agentjson::Value(
            impostor ? static_cast<double>(impostor->instances.size()) : 0.0);
        out["impostorEnabled"] = agentjson::Value(layer.impostorEnabled());
    }
    const LayerRendererType rendererType = layer.renderer();
    out["renderer"] = agentjson::Value(rendererType == LayerRendererType::Water ? "water"
                                       : rendererType == LayerRendererType::Video ? "video"
                                                                                  : "solid");
    out["rendererIndex"] = agentjson::Value(static_cast<double>(rendererType));
    out["hasOctree"] = agentjson::Value(layer.hasOctree());
    out["chunks"] = agentjson::Value(
        renderer ? static_cast<double>(renderer->getLayerModelCount(layer.id())) : 0.0);
    return out;
}

agentjson::Value agentBrushJson(const BrushEntry& e, int index, bool selected) {
    agentjson::Value out = agentjson::Value::object();
    out["index"] = agentjson::Value(static_cast<double>(index));
    out["selected"] = agentjson::Value(selected);
    out["sdfType"] = agentjson::Value(static_cast<double>(e.sdfType));
    out["mode"] = agentjson::Value(e.brushMode == 1 ? "remove"
                                     : e.brushMode == 2 ? "paint"
                                                        : "add");
    out["brushMode"] = agentjson::Value(static_cast<double>(e.brushMode));
    out["layer"] = agentjson::Value(static_cast<double>(e.targetLayer));
    out["materialIndex"] = agentjson::Value(static_cast<double>(e.materialIndex));
    out["textureMixer"] = agentjson::Value(static_cast<double>(e.textureMixerId));
    out["textureMixerBlend"] = agentjson::Value(e.textureMixerBlend);
    out["position"] = agentVec3(e.translate);
    out["scale"] = agentVec3(e.scale);
    out["minSize"] = agentjson::Value(e.minSize);
    out["renderEnabled"] = agentjson::Value(e.renderEnabled);
    out["opacity"] = agentjson::Value(e.opacity);
    out["hsv"] = agentVec3(e.hsv);
    out["sweepMode"] = agentjson::Value(e.sweepMode);
    out["previousPosition"] = agentVec3(e.previousTranslate);
    out["prismSides"] = agentjson::Value(static_cast<double>(e.prismSides));
    out["prismRadius"] = agentjson::Value(e.prismRadius);
    out["prismHalfDepth"] = agentjson::Value(e.prismHalfDepth);
    return out;
}

bool agentApplyBrushFields(const agentjson::Value& src, BrushEntry& e, std::string& error) {
    const agentjson::Value* sdfType = src.find("sdfType");
    if (sdfType && sdfType->isNumber())
        e.sdfType = std::clamp(static_cast<int>(sdfType->asNumber()), 0, 12);
    if (const agentjson::Value* prismSides = src.find("prismSides"))
        if (prismSides->isNumber())
            e.prismSides = std::clamp(static_cast<int>(prismSides->asNumber()), 3, 256);
    if (const agentjson::Value* prismRadius = src.find("prismRadius"))
        if (prismRadius->isNumber())
            e.prismRadius = std::max(static_cast<float>(prismRadius->asNumber()), 1.0e-4f);
    if (const agentjson::Value* prismHalfDepth = src.find("prismHalfDepth"))
        if (prismHalfDepth->isNumber())
            e.prismHalfDepth = std::max(static_cast<float>(prismHalfDepth->asNumber()), 1.0e-4f);

    const agentjson::Value* mode = src.find("mode");
    if (const agentjson::Value* brushMode = src.find("brushMode")) mode = brushMode;
    if (mode) {
        if (mode->isString()) {
            const std::string name = agentLower(mode->asString());
            if (name == "add") e.brushMode = 0;
            else if (name == "remove" || name == "subtract") e.brushMode = 1;
            else if (name == "paint") e.brushMode = 2;
            else {
                error = "mode must be add, remove or paint";
                return false;
            }
        } else if (mode->isNumber()) {
            e.brushMode = std::clamp(static_cast<int>(mode->asNumber()), 0, 2);
        }
    }

    if (const agentjson::Value* layer = src.find("layer"))
        if (layer->isNumber()) e.targetLayer = static_cast<int>(layer->asNumber());
    if (const agentjson::Value* layer = src.find("targetLayer"))
        if (layer->isNumber()) e.targetLayer = static_cast<int>(layer->asNumber());
    if (const agentjson::Value* material = src.find("materialIndex"))
        if (material->isNumber()) e.materialIndex = static_cast<int>(material->asNumber());
    if (const agentjson::Value* material = src.find("material"))
        if (material->isNumber()) e.materialIndex = static_cast<int>(material->asNumber());
    if (const agentjson::Value* mixer = src.find("textureMixer"))
        if (mixer->isNumber()) e.textureMixerId = static_cast<int>(mixer->asNumber());
    if (const agentjson::Value* blend = src.find("textureMixerBlend"))
        if (blend->isNumber())
            e.textureMixerBlend = glm::clamp(static_cast<float>(blend->asNumber()), 0.0f, 1.0f);

    const agentjson::Value* position = src.find("position");
    if (!position) position = src.find("translate");
    if (position) {
        glm::vec3 v;
        if (!agentReadVec3(position, v)) {
            error = "position must be [x,y,z]";
            return false;
        }
        e.translate = v;
    }

    const agentjson::Value* previous = src.find("previousPosition");
    if (!previous) previous = src.find("previousTranslate");
    if (!previous) previous = src.find("from");
    if (previous) {
        glm::vec3 v;
        if (!agentReadVec3(previous, v)) {
            error = "previousPosition must be [x,y,z]";
            return false;
        }
        e.previousTranslate = v;
    }

    if (const agentjson::Value* scale = src.find("scale")) {
        if (scale->isNumber()) {
            e.scale = glm::vec3(static_cast<float>(scale->asNumber()));
        } else {
            glm::vec3 v;
            if (!agentReadVec3(scale, v)) {
                error = "scale must be a number or [x,y,z]";
                return false;
            }
            e.scale = v;
        }
    }
    if (const agentjson::Value* radius = src.find("radius"))
        if (radius->isNumber()) e.scale = glm::vec3(static_cast<float>(radius->asNumber()));

    if (const agentjson::Value* minSize = src.find("minSize"))
        if (minSize->isNumber()) e.minSize = std::max(0.01f, static_cast<float>(minSize->asNumber()));
    if (const agentjson::Value* renderEnabled = src.find("renderEnabled"))
        e.renderEnabled = agentBoolish(renderEnabled, e.renderEnabled);
    else if (const agentjson::Value* render = src.find("render"))
        e.renderEnabled = agentBoolish(render, e.renderEnabled);
    if (const agentjson::Value* opacity = src.find("opacity"))
        if (opacity->isNumber()) e.opacity = glm::clamp(static_cast<float>(opacity->asNumber()), 0.0f, 1.0f);
    if (const agentjson::Value* hsv = src.find("hsv")) {
        glm::vec3 v;
        if (agentReadVec3(hsv, v)) e.hsv = v;
    }
    if (const agentjson::Value* sweep = src.find("sweepMode"))
        e.sweepMode = agentBoolish(sweep, e.sweepMode);
    if (const agentjson::Value* useInterp = src.find("useInterpolation"))
        e.useInterpolation = agentBoolish(useInterp, e.useInterpolation);
    if (const agentjson::Value* factor = src.find("interpolationFactor"))
        if (factor->isNumber())
            e.interpolationFactor = glm::clamp(static_cast<float>(factor->asNumber()), 0.0f, 1.0f);
    if (const agentjson::Value* useEffect = src.find("useEffect"))
        e.useEffect = agentBoolish(useEffect, e.useEffect);
    if (const agentjson::Value* effectType = src.find("effectType"))
        if (effectType->isNumber())
            e.effectType = std::clamp(static_cast<int>(effectType->asNumber()), 0, 5);
    if (const agentjson::Value* amplitude = src.find("effectAmplitude"))
        if (amplitude->isNumber()) e.effectAmplitude = static_cast<float>(amplitude->asNumber());
    if (const agentjson::Value* frequency = src.find("effectFrequency"))
        if (frequency->isNumber()) e.effectFrequency = static_cast<float>(frequency->asNumber());
    if (const agentjson::Value* threshold = src.find("effectThreshold"))
        if (threshold->isNumber()) e.effectThreshold = static_cast<float>(threshold->asNumber());
    if (const agentjson::Value* cell = src.find("effectCellSize"))
        if (cell->isNumber()) e.effectCellSize = static_cast<float>(cell->asNumber());
    if (const agentjson::Value* useSecondary = src.find("useSecondarySdf"))
        e.useSecondarySdf = agentBoolish(useSecondary, e.useSecondarySdf);
    if (const agentjson::Value* secondaryType = src.find("secondarySdfType"))
        if (secondaryType->isNumber())
            e.secondarySdfType = std::clamp(
                static_cast<int>(secondaryType->asNumber()), 0,
                secondary_sdf::kCount - 1);
    if (const agentjson::Value* secondaryDisp = src.find("secondarySdfDisplacement"))
        if (secondaryDisp->isNumber())
            e.secondarySdfDisplacement = static_cast<float>(secondaryDisp->asNumber());
    if (const agentjson::Value* secondaryRepeat = src.find("secondarySdfRepeat"))
        if (secondaryRepeat->isNumber())
            e.secondarySdfRepeat = static_cast<float>(secondaryRepeat->asNumber());
    if (const agentjson::Value* yaw = src.find("yaw"))
        if (yaw->isNumber()) e.yaw = static_cast<float>(yaw->asNumber());
    if (const agentjson::Value* pitch = src.find("pitch"))
        if (pitch->isNumber()) e.pitch = static_cast<float>(pitch->asNumber());
    if (const agentjson::Value* roll = src.find("roll"))
        if (roll->isNumber()) e.roll = static_cast<float>(roll->asNumber());
    if (const agentjson::Value* svg = src.find("svgPath"))
        if (svg->isString()) e.svgPath = svg->asString();
    return true;
}


} // namespace app::agent_helpers
