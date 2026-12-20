#include "src/commands/animation/AnimationCommandFactory.hpp"

#include "src/core/animation/AnimationJson.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"

namespace {
geojson::Value object() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}
geojson::Value number(double n) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = n;
    return v;
}
geojson::Value stringValue(const std::string& s) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = s;
    return v;
}
geojson::Value vec3(const glm::vec3& v) {
    geojson::Value a;
    a.type = geojson::Value::Type::Array;
    a.array.push_back(number(v.x));
    a.array.push_back(number(v.y));
    a.array.push_back(number(v.z));
    return a;
}
void set(geojson::Value& o, const char* key, geojson::Value value) {
    animationJsonSetMember(o, key, std::move(value));
}
} // namespace

AnimationCommand AnimationCommandFactory::make(const std::string& type,
                                               const std::string& target,
                                               const geojson::Value& parameters,
                                               double timeSeconds,
                                               int64_t frameIndex,
                                               uint64_t sequence,
                                               const std::string& description,
                                               const std::string& group,
                                               uint64_t seed) {
    AnimationCommand cmd;
    cmd.type = type;
    cmd.target = target;
    cmd.parameters = parameters.isObject() ? parameters : object();
    cmd.timeSeconds = timeSeconds;
    cmd.frameIndex = frameIndex;
    cmd.sequence = sequence;
    cmd.description = description;
    cmd.group = group;
    cmd.randomSeed = seed;
    return cmd;
}

AnimationCommand AnimationCommandFactory::createBrush(const std::string& brushId,
                                                      const BrushEntry& entry,
                                                      double timeSeconds,
                                                      int64_t frameIndex,
                                                      uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "entry", brushEntryToJson(entry));
    return make("CreateBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Create brush " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::editBrush(const std::string& brushId,
                                                    const BrushEntry& entry,
                                                    double timeSeconds,
                                                    int64_t frameIndex,
                                                    uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "entry", brushEntryToJson(entry));
    return make("EditBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Edit brush " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::moveBrush(const std::string& brushId,
                                                    const glm::vec3& position,
                                                    double timeSeconds,
                                                    int64_t frameIndex,
                                                    uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "position", vec3(position));
    return make("MoveBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Move brush " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::moveBrushBy(const std::string& brushId,
                                                      const glm::vec3& delta,
                                                      double timeSeconds,
                                                      int64_t frameIndex,
                                                      uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "delta", vec3(delta));
    return make("MoveBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Move brush " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::rotateBrush(const std::string& brushId,
                                                      float yawDeg, float pitchDeg,
                                                      float rollDeg,
                                                      double timeSeconds,
                                                      int64_t frameIndex,
                                                      uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "yaw", number(yawDeg));
    set(p, "pitch", number(pitchDeg));
    set(p, "roll", number(rollDeg));
    return make("RotateBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Rotate brush " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::scaleBrush(const std::string& brushId,
                                                     const glm::vec3& scale,
                                                     double timeSeconds,
                                                     int64_t frameIndex,
                                                     uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "scale", vec3(scale));
    return make("ScaleBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Scale brush " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::setBrushOperation(const std::string& brushId,
                                                            int brushMode,
                                                            int targetLayer,
                                                            double timeSeconds,
                                                            int64_t frameIndex,
                                                            uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "brushMode", number(brushMode));
    set(p, "targetLayer", number(targetLayer));
    return make("SetBrushOperation", brushId, p, timeSeconds, frameIndex, sequence,
                "Set brush operation " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::setBrushFalloff(const std::string& brushId,
                                                          float minSize, bool useEffect,
                                                          int effectType,
                                                          float effectAmplitude,
                                                          float effectFrequency,
                                                          double timeSeconds,
                                                          int64_t frameIndex,
                                                          uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "minSize", number(minSize));
    {
        geojson::Value b;
        b.type = geojson::Value::Type::Bool;
        b.boolean = useEffect;
        set(p, "useEffect", std::move(b));
    }
    set(p, "effectType", number(effectType));
    set(p, "effectAmplitude", number(effectAmplitude));
    set(p, "effectFrequency", number(effectFrequency));
    return make("SetBrushFalloff", brushId, p, timeSeconds, frameIndex, sequence,
                "Set brush falloff " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::setBrushMaterial(const std::string& brushId,
                                                           int materialIndex,
                                                           const glm::vec3& hsv,
                                                           float opacity,
                                                           double timeSeconds,
                                                           int64_t frameIndex,
                                                           uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "materialIndex", number(materialIndex));
    set(p, "hsv", vec3(hsv));
    set(p, "opacity", number(opacity));
    return make("SetBrushMaterial", brushId, p, timeSeconds, frameIndex, sequence,
                "Set brush material " + brushId, "Brush");
}

AnimationCommand AnimationCommandFactory::applyBrush(const std::string& brushId,
                                                     const BrushEntry& entry,
                                                     const glm::vec3& sweepStart,
                                                     double timeSeconds,
                                                     int64_t frameIndex,
                                                     uint64_t sequence,
                                                     uint64_t seed) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    set(p, "entry", brushEntryToJson(entry));
    set(p, "sweepStart", vec3(sweepStart));
    set(p, "targetLayer", number(entry.targetLayer));
    set(p, "operation", number(entry.brushMode));
    set(p, "seed", stringValue(std::to_string(seed)));
    return make("ApplyBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Apply brush " + brushId, "Brush", seed);
}

AnimationCommand AnimationCommandFactory::removeBrush(const std::string& brushId,
                                                      double timeSeconds,
                                                      int64_t frameIndex,
                                                      uint64_t sequence) {
    geojson::Value p = object();
    set(p, "brushId", stringValue(brushId));
    return make("RemoveBrush", brushId, p, timeSeconds, frameIndex, sequence,
                "Remove brush " + brushId, "Brush");
}
