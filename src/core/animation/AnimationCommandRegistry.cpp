#include "src/core/animation/AnimationCommandRegistry.hpp"

#include <algorithm>
#include <cmath>
#include <set>
#include <string_view>

#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationSceneRecipe.hpp"

namespace {

bool requireObject(const geojson::Value& params, std::string* error) {
    if (!params.isObject()) {
        if (error) *error = "parameters must be a JSON object";
        return false;
    }
    return true;
}
bool requireString(const geojson::Value& params, const char* key,
                   std::string& out, std::string* error,
                   const std::string& context = std::string()) {
    if (!animationJsonReadString(params, key, out) || out.empty()) {
        if (error) *error = context + " requires non-empty string parameter '" + key + "'";
        return false;
    }
    return true;
}
bool requireBrushEntry(const geojson::Value& params, const char* key,
                       const std::string& context, std::string* error) {
    const auto* entry = animationJsonMember(params, key);
    if (!entry || !entry->isObject()) {
        if (error) *error = context + " requires object parameter '" + key + "' (complete BrushEntry snapshot)";
        return false;
    }
    if (!animationJsonMember(*entry, "sdfType") ||
        !animationJsonMember(*entry, "brushMode")) {
        if (error) *error = context + " brush entry snapshot is incomplete (missing sdfType/brushMode)";
        return false;
    }
    return true;
}
geojson::Value enrichCommandParameters(const AnimationCommand& command) {
    geojson::Value params = command.parameters;
    if (!params.isObject()) {
        params = geojson::Value{};
        params.type = geojson::Value::Type::Object;
    }
    auto setString = [&](const char* key, const std::string& value) {
        if (!animationJsonMember(params, key) && !value.empty()) {
            geojson::Value v;
            v.type = geojson::Value::Type::String;
            v.string = value;
            animationJsonSetMember(params, key, std::move(v));
        }
    };
    auto setNumber = [&](const char* key, double value) {
        if (!animationJsonMember(params, key)) {
            geojson::Value v;
            v.type = geojson::Value::Type::Number;
            v.number = value;
            animationJsonSetMember(params, key, std::move(v));
        }
    };
    setString("commandId", command.id);
    setString("commandType", command.type);
    setString("target", command.target);
    setNumber("time", command.timeSeconds);
    setNumber("frame", static_cast<double>(command.frameIndex));
    setNumber("sequence", static_cast<double>(command.sequence));
    if (!animationJsonMember(params, "seed")) {
        geojson::Value seed;
        seed.type = geojson::Value::Type::String;
        seed.string = std::to_string(command.randomSeed);
        animationJsonSetMember(params, "seed", std::move(seed));
    }
    return params;
}
template <typename Fn>
AnimationCommandRegistry::Executor makeExecutor(Fn fn) {
    return [fn](AnimationSceneHost& host, const AnimationCommand& cmd,
                std::string* error) {
        return fn(host, cmd, enrichCommandParameters(cmd), error);
    };
}
AnimationCommandRegistry::Validator makeValidator(
        std::function<bool(const geojson::Value&, std::string*)> fn) {
    return [fn](const AnimationCommand& cmd, std::string* error) {
        if (!cmd.validBasic(error)) return false;
        if (!requireObject(cmd.parameters, error)) return false;
        return fn(cmd.parameters, error);
    };
}

} // namespace

AnimationCommandRegistry::AnimationCommandRegistry() = default;

void AnimationCommandRegistry::registerCommand(Entry entry) {
    if (entry.type.empty()) return;
    if (entry.displayName.empty()) entry.displayName = entry.type;
    if (entry.schemaVersion == 0) entry.schemaVersion = 1;
    for (Entry& existing : entries_) {
        if (existing.type == entry.type) {
            existing = std::move(entry);
            return;
        }
    }
    entries_.push_back(std::move(entry));
}

bool AnimationCommandRegistry::unregisterCommand(const std::string& type) {
    for (auto it = entries_.begin(); it != entries_.end(); ++it) {
        if (it->type == type) { entries_.erase(it); return true; }
    }
    return false;
}

const AnimationCommandRegistry::Entry* AnimationCommandRegistry::find(
        const std::string& type) const {
    for (const Entry& e : entries_) if (e.type == type) return &e;
    return nullptr;
}

bool AnimationCommandRegistry::migrateCommand(AnimationCommand& command,
                                              std::string* error) const {
    const Entry* entry = find(command.type);
    if (!entry) {
        if (error) *error = "unsupported command type: " + command.type;
        return false;
    }
    if (command.schemaVersion == 0) command.schemaVersion = 1;
    if (command.schemaVersion > entry->schemaVersion) {
        if (error) *error = "unsupported schema version " +
            std::to_string(command.schemaVersion) + " for command type " +
            command.type + " (supported: " + std::to_string(entry->schemaVersion) + ")";
        return false;
    }
    if (command.schemaVersion < entry->schemaVersion) {
        if (entry->migrate) {
            if (!entry->migrate(command, error)) return false;
            command.schemaVersion = entry->schemaVersion;
        } else {
            // Forward-compatible upgrade: older shape is accepted if valid.
            command.schemaVersion = entry->schemaVersion;
        }
    }
    return true;
}

bool AnimationCommandRegistry::validateCommand(const AnimationCommand& command,
                                               std::string* error) const {
    const Entry* entry = find(command.type);
    if (!entry) {
        if (error) *error = "unsupported command type: " + command.type;
        return false;
    }
    if (command.schemaVersion > entry->schemaVersion) {
        if (error) *error = "unsupported schema version " +
            std::to_string(command.schemaVersion) + " for command type " +
            command.type + " (supported: " + std::to_string(entry->schemaVersion) + ")";
        return false;
    }
    if (!command.validBasic(error)) return false;
    if (entry->validate) return entry->validate(command, error);
    return true;
}

bool AnimationCommandRegistry::executeCommand(const AnimationCommand& command,
                                              AnimationSceneHost& host,
                                              std::string* error) const {
    const Entry* entry = find(command.type);
    if (!entry) {
        if (error) *error = "unsupported command type: " + command.type;
        return false;
    }
    if (command.schemaVersion > entry->schemaVersion) {
        if (error) *error = "unsupported schema version " +
            std::to_string(command.schemaVersion) + " for command type " + command.type;
        return false;
    }
    if (!entry->execute) {
        if (error) *error = "command type has no executor: " + command.type;
        return false;
    }
    return entry->execute(host, command, error);
}

std::vector<std::string> AnimationCommandRegistry::types() const {
    std::vector<std::string> out;
    out.reserve(entries_.size());
    for (const Entry& e : entries_) out.push_back(e.type);
    return out;
}

std::vector<std::string> AnimationCommandRegistry::categories() const {
    std::set<std::string> unique;
    for (const Entry& e : entries_) unique.insert(e.category);
    return std::vector<std::string>(unique.begin(), unique.end());
}

AnimationCommandRegistry AnimationCommandRegistry::withBuiltins() {
    AnimationCommandRegistry r;
    r.registerBuiltins();
    return r;
}

void AnimationCommandRegistry::registerBuiltins() {
    auto add = [&](const char* type, const char* display, const char* category,
                   bool reversible, Validator validator, Executor executor,
                   Migrator migrator = Migrator{}) {
        Entry e;
        e.type = type;
        e.displayName = display;
        e.category = category;
        e.schemaVersion = 1;
        e.reversible = reversible;
        e.validate = std::move(validator);
        e.execute = std::move(executor);
        e.migrate = std::move(migrator);
        registerCommand(std::move(e));
    };
    auto simple = [](std::string error) {
        return [error = std::move(error)](const geojson::Value&, std::string* e) {
            if (e) *e = "parameter validation failed";
            return false;
        };
    };
    (void)simple;

    // ── Scene / construction ─────────────────────────────────────────────
    add("CreateScene", "Create Scene", "Scene", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            const auto* recipe = animationJsonMember(p, "recipe");
            if (!recipe) {
                if (e) *e = "CreateScene requires a 'recipe' object";
                return false;
            }
            AnimationSceneRecipe parsed;
            if (!AnimationSceneRecipe::readJson(*recipe, parsed, e)) return false;
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            const auto* recipe = animationJsonMember(p, "recipe");
            AnimationSceneRecipe parsed;
            if (!recipe || !AnimationSceneRecipe::readJson(*recipe, parsed, e)) return false;
            return h.hostReset(parsed, e);
        }));
    add("ConfigureScene", "Configure Scene", "Scene", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "properties") &&
                !animationJsonMember(p, "sceneConfiguration") && p.object.empty()) {
                if (e) *e = "ConfigureScene parameters are empty";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            return h.hostConfigureScene("scene", p, e);
        }));
    add("GenerateTerrain", "Generate Terrain", "Scene", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "seed") && !animationJsonMember(p, "generator") &&
                !animationJsonMember(p, "algorithm") && !animationJsonMember(p, "parameters")) {
                if (e) *e = "GenerateTerrain requires generator/parameters/seed";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            return h.hostConfigureScene("terrain", p, e);
        }));

    // ── Layers ───────────────────────────────────────────────────────────
    auto layerValidator = [](bool needId, const char* name) {
        return makeValidator([needId, name](const geojson::Value& p, std::string* e) {
            if (needId) {
                std::string id;
                return requireString(p, "layerId", id, e, name);
            }
            return true;
        });
    };
    add("AddLayer", "Add Layer", "Layer", true, layerValidator(true, "AddLayer"),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "layerId", id, e, "AddLayer")) return false;
            return h.hostLayerOperation("add", id, p, e);
        }));
    add("RemoveLayer", "Remove Layer", "Layer", true, layerValidator(true, "RemoveLayer"),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "layerId", id, e, "RemoveLayer")) return false;
            return h.hostLayerOperation("remove", id, p, e);
        }));
    add("ConfigureLayer", "Configure Layer", "Layer", true, layerValidator(true, "ConfigureLayer"),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "layerId", id, e, "ConfigureLayer")) return false;
            return h.hostLayerOperation("configure", id, p, e);
        }));

    // ── Objects / vegetation / water / roads / structures ────────────────
    auto objectOp = [&](const char* type, const char* display, const char* op,
                        bool needId, const char* idKey) {
        add(type, display, "Object", true,
            makeValidator([needId, type, idKey](const geojson::Value& p, std::string* e) {
                if (needId) {
                    std::string id;
                    return requireString(p, idKey, id, e, type);
                }
                return true;
            }),
            makeExecutor([op, idKey](AnimationSceneHost& h, const AnimationCommand& cmd,
                                     const geojson::Value& p, std::string* e) {
                std::string id;
                if (animationJsonReadString(p, idKey, id) && id.empty()) id.clear();
                if (id.empty() && !cmd.target.empty()) id = cmd.target;
                if (std::string_view(op) == "create" && id.empty()) {
                    if (e) *e = "CreateObject requires non-empty objectId";
                    return false;
                }
                if (id.empty() && !std::string_view(op).empty()) {
                    // Generated operations may synthesize an id from params;
                    // host validates when required.
                }
                return h.hostObjectOperation(op, id, p, e);
            }));
    };
    objectOp("CreateObject", "Create Object", "create", true, "objectId");
    objectOp("TransformObject", "Transform Object", "transform", true, "objectId");
    objectOp("SetObjectMaterial", "Set Object Material", "set_material", true, "objectId");
    objectOp("SetObjectVisibility", "Set Object Visibility", "set_visibility", true, "objectId");
    objectOp("DeleteObject", "Delete Object", "delete", true, "objectId");
    objectOp("AddVegetation", "Add Vegetation", "add_vegetation", false, "objectId");
    objectOp("AddWaterBody", "Add Water Body", "add_water", false, "objectId");
    objectOp("AddRoad", "Add Road", "add_road", false, "objectId");
    objectOp("AddProceduralStructure", "Add Procedural Structure", "add_procedural_structure", false, "objectId");

    add("ConfigureMaterial", "Configure Material", "Material", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            std::string id;
            return requireString(p, "materialId", id, e, "ConfigureMaterial");
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand& cmd,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "materialId", id, e, "ConfigureMaterial")) return false;
            (void)cmd;
            return h.hostMaterialOperation("configure", id, p, e);
        }));

    // ── Brush commands ───────────────────────────────────────────────────
    auto brushValidator = [](const char* type, bool needEntry,
                             std::function<bool(const geojson::Value&, std::string*)> extra = {}) {
        return makeValidator([type, needEntry, extra](const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, type)) return false;
            if (needEntry && !requireBrushEntry(p, "entry", type, e)) return false;
            return extra ? extra(p, e) : true;
        });
    };
    add("CreateBrush", "Create Brush", "Brush", true,
        brushValidator("CreateBrush", true),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "CreateBrush")) return false;
            return h.hostBrushOperation("create", id, p, e);
        }));
    add("EditBrush", "Edit Brush", "Brush", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "EditBrush")) return false;
            if (!animationJsonMember(p, "entry") && !animationJsonMember(p, "changes") &&
                !animationJsonMember(p, "patch")) {
                if (e) *e = "EditBrush requires entry/changes/patch object";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "EditBrush")) return false;
            return h.hostBrushOperation("edit", id, p, e);
        }));
    add("MoveBrush", "Move Brush", "Brush", true,
        brushValidator("MoveBrush", false, [](const geojson::Value& p, std::string* e) {
            const bool hasPos = animationJsonMember(p, "position") || animationJsonMember(p, "translate") ||
                                animationJsonMember(p, "delta") || animationJsonMember(p, "offset");
            if (!hasPos) {
                if (e) *e = "MoveBrush requires position/translate/delta/offset";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "MoveBrush")) return false;
            return h.hostBrushOperation("move", id, p, e);
        }));
    add("RotateBrush", "Rotate Brush", "Brush", true,
        brushValidator("RotateBrush", false, [](const geojson::Value& p, std::string* e) {
            const bool hasRot = animationJsonMember(p, "rotation") || animationJsonMember(p, "rot") ||
                                animationJsonMember(p, "euler") || animationJsonMember(p, "yaw") ||
                                animationJsonMember(p, "pitch") || animationJsonMember(p, "roll") ||
                                animationJsonMember(p, "delta");
            if (!hasRot) {
                if (e) *e = "RotateBrush requires rotation/rot/euler/yaw/pitch/roll/delta";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "RotateBrush")) return false;
            return h.hostBrushOperation("rotate", id, p, e);
        }));
    add("ScaleBrush", "Scale Brush", "Brush", true,
        brushValidator("ScaleBrush", false, [](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "scale") && !animationJsonMember(p, "factor")) {
                if (e) *e = "ScaleBrush requires scale or factor";
                return false;
            }
            if (const auto* f = animationJsonMember(p, "factor")) {
                if (!animationJsonIsFiniteNumber(*f) || f->number <= 0.0) {
                    if (e) *e = "ScaleBrush factor must be positive";
                    return false;
                }
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "ScaleBrush")) return false;
            return h.hostBrushOperation("scale", id, p, e);
        }));
    auto brushPropertyValidator = [](const char* type, std::initializer_list<const char*> keys) {
        std::vector<std::string> keyList;
        for (const char* key : keys) keyList.emplace_back(key);
        return makeValidator([type, keyList = std::move(keyList)](const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, type)) return false;
            bool any = false;
            for (const std::string& key : keyList)
                if (animationJsonMember(p, key.c_str())) { any = true; break; }
            if (!any) {
                if (e) *e = std::string(type) + " requires at least one brush property parameter";
                return false;
            }
            return true;
        });
    };
    add("SetBrushOperation", "Set Brush Operation", "Brush", true,
        brushPropertyValidator("SetBrushOperation", {"sdfType", "brushMode", "operation", "targetLayer", "materialIndex"}),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "SetBrushOperation")) return false;
            return h.hostBrushOperation("set_operation", id, p, e);
        }));
    add("SetBrushFalloff", "Set Brush Falloff", "Brush", true,
        brushPropertyValidator("SetBrushFalloff", {"minSize", "falloff", "effect", "useEffect",
            "effectType", "effectAmplitude", "effectFrequency", "effectThreshold", "effectCellSize"}),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "SetBrushFalloff")) return false;
            return h.hostBrushOperation("set_falloff", id, p, e);
        }));
    add("SetBrushMaterial", "Set Brush Material", "Brush", true,
        brushPropertyValidator("SetBrushMaterial", {"materialIndex", "textureMixerId", "hsv",
            "opacity", "textureMixerBlend", "svgPath", "useSecondarySdf"}),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "SetBrushMaterial")) return false;
            return h.hostBrushOperation("set_material", id, p, e);
        }));
    add("ApplyBrush", "Apply Brush", "Brush", false,
        brushValidator("ApplyBrush", true),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "ApplyBrush")) return false;
            return h.hostBrushOperation("apply", id, p, e);
        }));
    add("RemoveBrush", "Remove Brush", "Brush", false,
        brushValidator("RemoveBrush", false),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            std::string id;
            if (!requireString(p, "brushId", id, e, "RemoveBrush")) return false;
            return h.hostBrushOperation("remove", id, p, e);
        }));

    // ── Environment / weather ────────────────────────────────────────────
    auto envCommand = [&](const char* type, const char* display, const char* op,
                          Validator validator = Validator{}) {
        add(type, display, "Environment", true,
            validator ? validator : makeValidator([](const geojson::Value&, std::string*) {
                return true;
            }),
            makeExecutor([op](AnimationSceneHost& h, const AnimationCommand& cmd,
                              const geojson::Value& p, std::string* e) {
                std::string target = cmd.target;
                if (target.empty()) animationJsonReadString(p, "target", target);
                if (target.empty()) animationJsonReadString(p, "lightId", target);
                if (target.empty()) target = "default";
                return h.hostEnvironmentOperation(op, target, p, e);
            }));
    };
    envCommand("ConfigureLight", "Configure Light", "configure_light");
    envCommand("ConfigureSun", "Configure Sun", "configure_sun");
    envCommand("ConfigureMoon", "Configure Moon", "configure_moon");
    envCommand("ConfigureSky", "Configure Sky", "configure_sky");
    envCommand("ConfigureAtmosphere", "Configure Atmosphere", "configure_atmosphere");
    envCommand("ConfigureFog", "Configure Fog", "configure_fog");
    envCommand("ConfigureSnow", "Configure Snow", "configure_snow");
    envCommand("ConfigureClouds", "Configure Clouds", "configure_clouds");
    envCommand("ConfigureWind", "Configure Wind", "configure_wind");
    envCommand("ConfigureWeather", "Configure Weather", "configure_weather");
    envCommand("ConfigureWater", "Configure Water", "configure_water");
    envCommand("SetWeatherPreset", "Set Weather Preset", "set_weather_preset",
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "preset") && !animationJsonMember(p, "value")) {
                if (e) *e = "SetWeatherPreset requires preset";
                return false;
            }
            return true;
        }));
    envCommand("SetWeatherEnabled", "Set Weather Enabled", "set_weather_enabled",
        makeValidator([](const geojson::Value& p, std::string* e) {
            bool enabled = true;
            if (!animationJsonMember(p, "enabled") && !animationJsonMember(p, "value")) {
                if (e) *e = "SetWeatherEnabled requires enabled";
                return false;
            }
            if (const auto* v = animationJsonMember(p, "enabled")) {
                if (v->type != geojson::Value::Type::Bool) {
                    if (e) *e = "SetWeatherEnabled enabled must be bool";
                    return false;
                }
                enabled = v->boolean;
            } else if (const auto* valueNode = animationJsonMember(p, "value")) {
                if (valueNode->type != geojson::Value::Type::Bool) {
                    if (e) *e = "SetWeatherEnabled value must be bool";
                    return false;
                }
                enabled = valueNode->boolean;
            }
            (void)enabled; return true;
        }));
    envCommand("SetTimeOfDay", "Set Time Of Day", "set_time_of_day",
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "timeOfDay") && !animationJsonMember(p, "value")) {
                if (e) *e = "SetTimeOfDay requires timeOfDay";
                return false;
            }
            return true;
        }));
    envCommand("SetSeason", "Set Season", "set_season",
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "season") && !animationJsonMember(p, "value")) {
                if (e) *e = "SetSeason requires season";
                return false;
            }
            return true;
        }));

    // ── Render / camera / property ───────────────────────────────────────
    add("ConfigureRenderSettings", "Configure Render Settings", "Render", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (p.object.empty()) {
                if (e) *e = "ConfigureRenderSettings parameters are empty";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            return h.hostRenderOperation("configure_render", p, e);
        }));
    add("SetCameraPose", "Set Camera Pose", "Camera", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            const bool hasOrientation = animationJsonMember(p, "orientation") != nullptr ||
                animationJsonMember(p, "rotation") != nullptr ||
                animationJsonMember(p, "target") != nullptr;
            if (!animationJsonMember(p, "position") || !hasOrientation) {
                if (e) *e = "SetCameraPose requires position and orientation/rotation/target";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand&,
                        const geojson::Value& p, std::string* e) {
            return h.hostCameraOperation("set_pose", p, e);
        }));
    add("SetProperty", "Set Property", "Property", true,
        makeValidator([](const geojson::Value& p, std::string* e) {
            if (!animationJsonMember(p, "value") && !animationJsonMember(p, "property") &&
                !animationJsonMember(p, "target")) {
                if (e) *e = "SetProperty requires target/property and value";
                return false;
            }
            return true;
        }),
        makeExecutor([](AnimationSceneHost& h, const AnimationCommand& cmd,
                        const geojson::Value& p, std::string* e) {
            std::string target = cmd.target;
            if (target.empty()) animationJsonReadString(p, "property", target);
            if (target.empty()) animationJsonReadString(p, "target", target);
            if (target.empty()) {
                if (e) *e = "SetProperty requires non-empty target/property";
                return false;
            }
            return h.hostPropertyOperation("set", target, p, e);
        }));
}
