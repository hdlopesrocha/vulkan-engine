#include "src/server/AnimationEditorApi.hpp"
#include "src/core/settings/document/SettingsDocument.hpp"
#include "src/core/settings/document/SettingsDocumentKind.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <set>
#include <sstream>

#include "src/server/AgentApi.hpp"
#include "src/server/Value.hpp"
#include "src/core/animation/AnimationCommand.hpp"
#include "src/core/animation/AnimationCommandLog.hpp"
#include "src/core/animation/AnimationCommandRegistry.hpp"
#include "src/core/animation/AnimationJson.hpp"
#include "src/core/animation/AnimationProject.hpp"
#include "src/core/animation/AnimationPropertyRegistry.hpp"
#include "src/core/io/GeoJsonValue.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include "src/geometry/sdf/composition/BrushEntryJson.hpp"

namespace {

using agentjson::Value;

Value jObj() { return Value::object(); }
Value jArr() { return Value::array(); }
Value jStr(const std::string& s) { return Value(s); }
Value jNum(double v) { return Value(v); }
Value jBool(bool v) { return Value(v); }

Value parseLiteral(const char* text, const char* what) {
    std::string error;
    Value value = agentjson::parse(text, error);
    if (!error.empty()) {
        std::cerr << "[AnimationEditorApi] internal schema JSON error in " << what
                  << ": " << error << "\n";
        return Value::object();
    }
    return value;
}

Value errorResponse(const Value& command, const std::string& message) {
    Value out = jObj();
    out["ok"] = jBool(false);
    out["error"] = jStr(message);
    if (const Value* id = command.find("id")) out["id"] = *id;
    if (const Value* cmd = command.find("cmd")) out["cmd"] = *cmd;
    return out;
}

Value okResponse(const Value& command) {
    Value out = jObj();
    out["ok"] = jBool(true);
    if (const Value* id = command.find("id")) out["id"] = *id;
    if (const Value* cmd = command.find("cmd")) out["cmd"] = *cmd;
    return out;
}

Value parseCommandProject(const Value& command, bool& present, std::string& error) {
    present = false;
    if (const Value* p = command.find("project")) {
        if (p->isObject()) { present = true; return *p; }
        if (p->isString()) {
            Value parsed = agentjson::parse(p->asString(), error);
            if (!error.empty()) return Value();
            if (!parsed.isObject()) { error = "project string is not a JSON object"; return Value(); }
            present = true;
            return parsed;
        }
        error = "project must be a JSON object";
        return Value();
    }
    if (const Value* pj = command.find("projectJson")) {
        if (pj->isString()) {
            Value parsed = agentjson::parse(pj->asString(), error);
            if (!error.empty()) return Value();
            if (!parsed.isObject()) { error = "projectJson is not a JSON object"; return Value(); }
            present = true;
            return parsed;
        }
    }
    error = "missing project";
    return Value();
}

// Pretty JSON writer for saved `.vkanim` documents (sorted keys, 2-space
// indentation). Keeps unknown fields exactly as preserved in the raw object.
void prettyDumpValue(const Value& value, std::string& out, int indent) {
    auto nl = [&](int level) {
        out.push_back('\n');
        out.append(static_cast<size_t>(level) * 2, ' ');
    };
    switch (value.type()) {
        case Value::Type::Null: out += "null"; break;
        case Value::Type::Bool: out += value.asBool() ? "true" : "false"; break;
        case Value::Type::Number: {
            // Reuse the compact writer for deterministic number formatting.
            out += agentjson::dump(value);
            break;
        }
        case Value::Type::String: out += agentjson::dump(value); break;
        case Value::Type::Array: {
            if (value.items().empty()) { out += "[]"; break; }
            out.push_back('[');
            bool first = true;
            for (const Value& item : value.items()) {
                if (!first) out.push_back(',');
                first = false;
                nl(indent + 1);
                prettyDumpValue(item, out, indent + 1);
            }
            nl(indent);
            out.push_back(']');
            break;
        }
        case Value::Type::Object: {
            if (value.fields().empty()) { out += "{}"; break; }
            out.push_back('{');
            bool first = true;
            for (const auto& [key, item] : value.fields()) {
                if (!first) out.push_back(',');
                first = false;
                nl(indent + 1);
                out += agentjson::dump(Value(key));
                out += ": ";
                prettyDumpValue(item, out, indent + 1);
            }
            nl(indent);
            out.push_back('}');
            break;
        }
    }
}

std::string prettyDump(const Value& value) {
    std::string out;
    out.reserve(4096);
    prettyDumpValue(value, out, 0);
    out.push_back('\n');
    return out;
}

std::string extractCommandIdFromError(const std::string& message) {
    const std::string marker = "command '";
    const size_t pos = message.find(marker);
    if (pos == std::string::npos) return {};
    const size_t start = pos + marker.size();
    const size_t end = message.find('\'', start);
    if (end == std::string::npos) return {};
    return message.substr(start, end - start);
}

std::string lowerString(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

Value loadRegistrySchema() {
    static Value cached;
    if (cached.isObject()) return cached;

    static const char* kFieldsJson = R"JSON({
      "CreateScene": [
        {"key":"recipe","label":"Scene Recipe","type":"json","group":"Recipe","required":true,"help":"AnimationSceneRecipe JSON object (no octree/GPU payloads)."}
      ],
      "ConfigureScene": [
        {"key":"properties","label":"Scene Properties","type":"json","group":"Configuration"},
        {"key":"sceneConfiguration","label":"Scene Configuration","type":"json","group":"Configuration"},
        {"key":"camera","label":"Camera","type":"json","group":"Camera"},
        {"key":"renderSettings","label":"Render Settings","type":"json","group":"Render"}
      ],
      "GenerateTerrain": [
        {"key":"seed","label":"Seed","type":"string","group":"Terrain"},
        {"key":"generator","label":"Generator","type":"string","group":"Terrain"},
        {"key":"algorithm","label":"Algorithm","type":"string","group":"Terrain"},
        {"key":"parameters","label":"Parameters","type":"json","group":"Terrain"}
      ],
      "AddLayer": [
        {"key":"layerId","label":"Layer ID","type":"string","group":"Layer","required":true},
        {"key":"name","label":"Name","type":"string","group":"Layer"},
        {"key":"renderer","label":"Renderer","type":"enum","group":"Layer","options":[{"value":"Solid","label":"Solid"},{"value":"Water","label":"Water"},{"value":"Video","label":"Video"}],"default":"Solid"},
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Layer","default":true}
      ],
      "RemoveLayer": [
        {"key":"layerId","label":"Layer ID","type":"string","group":"Layer","required":true}
      ],
      "ConfigureLayer": [
        {"key":"layerId","label":"Layer ID","type":"string","group":"Layer","required":true},
        {"key":"name","label":"Name","type":"string","group":"Layer"},
        {"key":"layerName","label":"Layer Name","type":"string","group":"Layer"},
        {"key":"renderer","label":"Renderer","type":"enum","group":"Layer","options":[{"value":"Solid","label":"Solid"},{"value":"Water","label":"Water"},{"value":"Video","label":"Video"}]},
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Layer"},
        {"key":"visible","label":"Visible","type":"boolean","group":"Layer"}
      ],
      "CreateObject": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object","required":true},
        {"key":"name","label":"Name","type":"string","group":"Object"},
        {"key":"kind","label":"Kind","type":"string","group":"Object"},
        {"key":"position","label":"Position","type":"vec3","group":"Transform"},
        {"key":"rotation","label":"Rotation","type":"quat","group":"Transform"},
        {"key":"scale","label":"Scale","type":"vec3","group":"Transform"}
      ],
      "TransformObject": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object","required":true},
        {"key":"position","label":"Position","type":"vec3","group":"Transform"},
        {"key":"rotation","label":"Rotation","type":"quat","group":"Transform"},
        {"key":"scale","label":"Scale","type":"vec3","group":"Transform"}
      ],
      "SetObjectMaterial": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object","required":true},
        {"key":"materialId","label":"Material ID","type":"string","group":"Material"},
        {"key":"material","label":"Material","type":"string","group":"Material"}
      ],
      "SetObjectVisibility": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object","required":true},
        {"key":"visible","label":"Visible","type":"boolean","group":"Object"},
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Object"}
      ],
      "DeleteObject": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object","required":true}
      ],
      "AddVegetation": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object"},
        {"key":"kind","label":"Kind","type":"string","group":"Vegetation"},
        {"key":"count","label":"Count","type":"integer","group":"Vegetation"},
        {"key":"position","label":"Position","type":"vec3","group":"Transform"},
        {"key":"radius","label":"Radius","type":"number","group":"Vegetation"}
      ],
      "AddWaterBody": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object"},
        {"key":"level","label":"Water Level","type":"number","group":"Water"},
        {"key":"position","label":"Position","type":"vec3","group":"Transform"},
        {"key":"size","label":"Size","type":"vec3","group":"Transform"}
      ],
      "AddRoad": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object"},
        {"key":"points","label":"Points","type":"json","group":"Road"},
        {"key":"width","label":"Width","type":"number","group":"Road"}
      ],
      "AddProceduralStructure": [
        {"key":"objectId","label":"Object ID","type":"string","group":"Object"},
        {"key":"structure","label":"Structure","type":"string","group":"Structure"},
        {"key":"seed","label":"Seed","type":"integer","group":"Structure"},
        {"key":"position","label":"Position","type":"vec3","group":"Transform"},
        {"key":"scale","label":"Scale","type":"vec3","group":"Transform"}
      ],
      "ConfigureMaterial": [
        {"key":"materialId","label":"Material ID","type":"string","group":"Material","required":true},
        {"key":"roughness","label":"Roughness","type":"number","group":"Material","min":0,"max":1,"step":0.01},
        {"key":"metallic","label":"Metallic","type":"number","group":"Material","min":0,"max":1,"step":0.01},
        {"key":"color","label":"Color","type":"vec3","group":"Material"},
        {"key":"emission","label":"Emission","type":"number","group":"Material","min":0}
      ],
      "CreateBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"entry","label":"Brush Entry Snapshot","type":"brushEntry","group":"Brush","required":true}
      ],
      "EditBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"entry","label":"Brush Entry Snapshot","type":"brushEntry","group":"Brush"},
        {"key":"changes","label":"Changes Patch","type":"json","group":"Advanced"},
        {"key":"patch","label":"Patch","type":"json","group":"Advanced"}
      ],
      "MoveBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"position","label":"Position","type":"vec3","group":"Transform"},
        {"key":"translate","label":"Translate","type":"vec3","group":"Transform"},
        {"key":"delta","label":"Delta","type":"vec3","group":"Transform"},
        {"key":"offset","label":"Offset","type":"vec3","group":"Transform"}
      ],
      "RotateBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"rotation","label":"Rotation Quaternion [w,x,y,z]","type":"quat","group":"Transform"},
        {"key":"rot","label":"Rot Quaternion [w,x,y,z]","type":"quat","group":"Transform"},
        {"key":"euler","label":"Euler [yaw,pitch,roll]","type":"vec3","group":"Transform"},
        {"key":"yaw","label":"Yaw (deg)","type":"number","group":"Transform"},
        {"key":"pitch","label":"Pitch (deg)","type":"number","group":"Transform"},
        {"key":"roll","label":"Roll (deg)","type":"number","group":"Transform"},
        {"key":"delta","label":"Relative Euler","type":"boolean","group":"Transform","default":false}
      ],
      "ScaleBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"scale","label":"Scale","type":"vec3","group":"Transform"},
        {"key":"factor","label":"Factor","type":"number","group":"Transform","min":0.0001,"step":0.1}
      ],
      "SetBrushOperation": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"sdfType","label":"SDF Type","type":"enum","group":"Operation","options":[{"value":0,"label":"Sphere"},{"value":1,"label":"Box"},{"value":2,"label":"Capsule"},{"value":3,"label":"Octahedron"},{"value":4,"label":"Pyramid"},{"value":5,"label":"Torus"},{"value":6,"label":"Cone"},{"value":7,"label":"Cylinder"},{"value":8,"label":"Tapered Cylinder"},{"value":9,"label":"Tapered Capsule"},{"value":10,"label":"SVG Extrusion"},{"value":11,"label":"Tetrahedron"},{"value":12,"label":"Prism"}]},
        {"key":"brushMode","label":"Brush Mode","type":"enum","group":"Operation","options":[{"value":0,"label":"Add"},{"value":1,"label":"Remove"},{"value":2,"label":"Paint"}]},
        {"key":"operation","label":"Operation Name","type":"enum","group":"Operation","options":[{"value":"add","label":"Add"},{"value":"remove","label":"Remove"},{"value":"paint","label":"Paint"}]},
        {"key":"targetLayer","label":"Target Layer","type":"integer","group":"Operation"},
        {"key":"materialIndex","label":"Material Index","type":"integer","group":"Material"}
      ],
      "SetBrushFalloff": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"minSize","label":"Min Size","type":"number","group":"Falloff","min":0.01},
        {"key":"useEffect","label":"Use Effect","type":"boolean","group":"Effect"},
        {"key":"effectType","label":"Effect Type","type":"enum","group":"Effect","options":[{"value":0,"label":"Perlin Distort"},{"value":1,"label":"Perlin Carve"},{"value":2,"label":"Sine Distort"},{"value":3,"label":"Voronoi Carve"},{"value":4,"label":"Ridged Noise Distort"},{"value":5,"label":"Ridged Noise Carve"}]},
        {"key":"effectAmplitude","label":"Effect Amplitude","type":"number","group":"Effect"},
        {"key":"effectFrequency","label":"Effect Frequency","type":"number","group":"Effect"},
        {"key":"effectThreshold","label":"Effect Threshold","type":"number","group":"Effect"},
        {"key":"effectCellSize","label":"Effect Cell Size","type":"number","group":"Effect","min":0.01}
      ],
      "SetBrushMaterial": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"materialIndex","label":"Material Index","type":"integer","group":"Material"},
        {"key":"textureMixerId","label":"Texture Mixer ID","type":"integer","group":"Material"},
        {"key":"textureMixerBlend","label":"Texture Mixer Blend","type":"number","group":"Material","min":0,"max":1,"step":0.01},
        {"key":"hsv","label":"HSV","type":"vec3","group":"Material"},
        {"key":"opacity","label":"Opacity","type":"number","group":"Material","min":0,"max":1,"step":0.01},
        {"key":"svgPath","label":"SVG Path","type":"string","group":"Material"},
        {"key":"useSecondarySdf","label":"Use Secondary SDF","type":"boolean","group":"Secondary SDF"}
      ],
      "ApplyBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true},
        {"key":"entry","label":"Applied Brush Entry Snapshot","type":"brushEntry","group":"Brush","required":true},
        {"key":"sweepStart","label":"Sweep Start","type":"vec3","group":"Transform"},
        {"key":"targetLayer","label":"Target Layer","type":"integer","group":"Operation"},
        {"key":"seed","label":"Seed","type":"string","group":"Operation"}
      ],
      "RemoveBrush": [
        {"key":"brushId","label":"Brush ID","type":"string","group":"Identity","required":true}
      ],
      "ConfigureLight": [
        {"key":"direction","label":"Direction","type":"vec3","group":"Sun"},
        {"key":"color","label":"Color","type":"vec3","group":"Sun"},
        {"key":"intensity","label":"Intensity","type":"number","group":"Sun","min":0},
        {"key":"azimuth","label":"Azimuth (deg)","type":"number","group":"Sun"},
        {"key":"elevation","label":"Elevation (deg)","type":"number","group":"Sun"},
        {"key":"azimuthDeg","label":"Azimuth (deg)","type":"number","group":"Sun"},
        {"key":"elevationDeg","label":"Elevation (deg)","type":"number","group":"Sun"}
      ],
      "ConfigureSun": [
        {"key":"direction","label":"Direction","type":"vec3","group":"Sun"},
        {"key":"color","label":"Color","type":"vec3","group":"Sun"},
        {"key":"intensity","label":"Intensity","type":"number","group":"Sun","min":0},
        {"key":"azimuth","label":"Azimuth (deg)","type":"number","group":"Sun"},
        {"key":"elevation","label":"Elevation (deg)","type":"number","group":"Sun"},
        {"key":"azimuthDeg","label":"Azimuth (deg)","type":"number","group":"Sun"},
        {"key":"elevationDeg","label":"Elevation (deg)","type":"number","group":"Sun"}
      ],
      "ConfigureMoon": [
        {"key":"brightness","label":"Brightness","type":"number","group":"Moon","min":0},
        {"key":"azimuthDeg","label":"Azimuth (deg)","type":"number","group":"Moon"},
        {"key":"elevationDeg","label":"Elevation (deg)","type":"number","group":"Moon"},
        {"key":"orbitPhaseDeg","label":"Orbit Phase (deg)","type":"number","group":"Moon"},
        {"key":"orbitSpeed","label":"Orbit Speed","type":"number","group":"Moon"},
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Moon"}
      ],
      "ConfigureSky": [
        {"key":"horizonColor","label":"Horizon Color","type":"vec3","group":"Sky"},
        {"key":"zenithColor","label":"Zenith Color","type":"vec3","group":"Sky"},
        {"key":"warmth","label":"Warmth","type":"number","group":"Sky","min":0,"max":1,"step":0.01},
        {"key":"exponent","label":"Exponent","type":"number","group":"Sky"},
        {"key":"sunFlare","label":"Sun Flare","type":"number","group":"Sky","min":0},
        {"key":"starIntensity","label":"Star Intensity","type":"number","group":"Night Sky","min":0},
        {"key":"milkyWayIntensity","label":"Milky Way Intensity","type":"number","group":"Night Sky","min":0},
        {"key":"starMapEnabled","label":"Star Map Enabled","type":"boolean","group":"Night Sky"},
        {"key":"moonBrightness","label":"Moon Brightness","type":"number","group":"Moon","min":0},
        {"key":"moonEnabled","label":"Moon Enabled","type":"boolean","group":"Moon"},
        {"key":"auroraIntensity","label":"Aurora Intensity","type":"number","group":"Aurora","min":0},
        {"key":"auroraEnabled","label":"Aurora Enabled","type":"boolean","group":"Aurora"}
      ],
      "ConfigureAtmosphere": [
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Atmosphere"},
        {"key":"density","label":"Density","type":"number","group":"Atmosphere","min":0},
        {"key":"distanceDensity","label":"Distance Density","type":"number","group":"Atmosphere","min":0},
        {"key":"scatteringScale","label":"Scattering Scale","type":"number","group":"Atmosphere","min":0},
        {"key":"sunScattering","label":"Sun Scattering","type":"number","group":"Atmosphere","min":0},
        {"key":"ambientTinting","label":"Ambient Tinting","type":"number","group":"Atmosphere","min":0},
        {"key":"noiseStrength","label":"Noise Strength","type":"number","group":"Atmosphere","min":0},
        {"key":"color","label":"Color","type":"vec3","group":"Atmosphere"},
        {"key":"fogColor","label":"Fog Color","type":"vec3","group":"Atmosphere"}
      ],
      "ConfigureFog": [
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Fog"},
        {"key":"density","label":"Density","type":"number","group":"Fog","min":0},
        {"key":"distanceDensity","label":"Distance Density","type":"number","group":"Fog","min":0},
        {"key":"scatteringScale","label":"Scattering Scale","type":"number","group":"Fog","min":0},
        {"key":"sunScattering","label":"Sun Scattering","type":"number","group":"Fog","min":0},
        {"key":"ambientTinting","label":"Ambient Tinting","type":"number","group":"Fog","min":0},
        {"key":"noiseStrength","label":"Noise Strength","type":"number","group":"Fog","min":0},
        {"key":"color","label":"Color","type":"vec3","group":"Fog"},
        {"key":"fogColor","label":"Fog Color","type":"vec3","group":"Fog"}
      ],
      "ConfigureSnow": [
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Snow"},
        {"key":"amount","label":"Amount","type":"number","group":"Snow","min":0},
        {"key":"temperatureC","label":"Temperature (C)","type":"number","group":"Snow"},
        {"key":"maxHeight","label":"Max Height","type":"number","group":"Snow","min":0},
        {"key":"meltTempC","label":"Melt Temp (C)","type":"number","group":"Snow"},
        {"key":"freezeTempC","label":"Freeze Temp (C)","type":"number","group":"Snow"},
        {"key":"slopeStart","label":"Slope Start","type":"number","group":"Snow"},
        {"key":"slopeFull","label":"Slope Full","type":"number","group":"Snow"}
      ],
      "ConfigureClouds": [
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Clouds"},
        {"key":"lowCoverage","label":"Low Coverage","type":"number","group":"Clouds","min":0,"max":1,"step":0.01},
        {"key":"midCoverage","label":"Mid Coverage","type":"number","group":"Clouds","min":0,"max":1,"step":0.01},
        {"key":"highCoverage","label":"High Coverage","type":"number","group":"Clouds","min":0,"max":1,"step":0.01},
        {"key":"coverage","label":"Coverage","type":"number","group":"Clouds","min":0,"max":1,"step":0.01},
        {"key":"densityScale","label":"Density Scale","type":"number","group":"Clouds","min":0},
        {"key":"timeScale","label":"Time Scale","type":"number","group":"Clouds","min":0,"max":1,"step":0.01},
        {"key":"windResponse","label":"Wind Response","type":"number","group":"Clouds","min":0,"max":10,"step":0.1},
        {"key":"exposure","label":"Exposure","type":"number","group":"Clouds","min":0,"max":4,"step":0.01},
        {"key":"shadowStrength","label":"Shadow Strength","type":"number","group":"Clouds","min":0},
        {"key":"cloudTint","label":"Cloud Tint","type":"vec3","group":"Clouds"},
        {"key":"tint","label":"Tint","type":"vec3","group":"Clouds"}
      ],
      "ConfigureWind": [
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Wind"},
        {"key":"speed","label":"Speed","type":"number","group":"Wind","min":0},
        {"key":"amplitude","label":"Amplitude","type":"number","group":"Wind","min":0},
        {"key":"fbmAmplitude","label":"fBm Amplitude","type":"number","group":"Wind","min":0},
        {"key":"strength","label":"Strength","type":"number","group":"Wind","min":0},
        {"key":"fbmFrequency","label":"fBm Frequency","type":"number","group":"Wind","min":0},
        {"key":"fbmSeed","label":"fBm Seed","type":"number","group":"Wind"},
        {"key":"gustStrength","label":"Gust Strength","type":"number","group":"Wind","min":0},
        {"key":"turbulence","label":"Turbulence","type":"number","group":"Wind","min":0}
      ],
      "ConfigureWeather": [
        {"key":"preset","label":"Preset","type":"enum","group":"Weather","options":[{"value":"Clear","label":"Clear"},{"value":"PartlyCloudy","label":"Partly Cloudy"},{"value":"Overcast","label":"Overcast"},{"value":"Rain","label":"Rain"},{"value":"Storm","label":"Storm"},{"value":"Fog","label":"Fog"},{"value":"Snow","label":"Snow"}]},
        {"key":"season","label":"Season","type":"enum","group":"Weather","options":[{"value":"Spring","label":"Spring"},{"value":"Summer","label":"Summer"},{"value":"Autumn","label":"Autumn"},{"value":"Winter","label":"Winter"}]},
        {"key":"timeOfDay","label":"Time of Day","type":"enum","group":"Weather","options":[{"value":"Dawn","label":"Dawn"},{"value":"Morning","label":"Morning"},{"value":"Noon","label":"Noon"},{"value":"Afternoon","label":"Afternoon"},{"value":"Sunset","label":"Sunset"},{"value":"Night","label":"Night"}]},
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Weather"},
        {"key":"transitionSeconds","label":"Transition Seconds","type":"number","group":"Weather","min":0}
      ],
      "ConfigureWater": [
        {"key":"waterColor","label":"Water Color","type":"vec3","group":"Water"},
        {"key":"color","label":"Color","type":"vec3","group":"Water"},
        {"key":"waveAmplitude","label":"Wave Amplitude","type":"number","group":"Water","min":0},
        {"key":"waveSpeed","label":"Wave Speed","type":"number","group":"Water","min":0},
        {"key":"wavePeriod","label":"Wave Period","type":"number","group":"Water","min":0},
        {"key":"refractionStrength","label":"Refraction Strength","type":"number","group":"Water"},
        {"key":"fresnelPower","label":"Fresnel Power","type":"number","group":"Water"},
        {"key":"transparency","label":"Transparency","type":"number","group":"Water","min":0,"max":1,"step":0.01},
        {"key":"reflectionStrength","label":"Reflection Strength","type":"number","group":"Water","min":0},
        {"key":"tintShoreFadeDepth","label":"Shore Fade Depth","type":"number","group":"Water","min":0}
      ],
      "SetWeatherPreset": [
        {"key":"preset","label":"Preset","type":"enum","group":"Weather","options":[{"value":"Clear","label":"Clear"},{"value":"PartlyCloudy","label":"Partly Cloudy"},{"value":"Overcast","label":"Overcast"},{"value":"Rain","label":"Rain"},{"value":"Storm","label":"Storm"},{"value":"Fog","label":"Fog"},{"value":"Snow","label":"Snow"}]},
        {"key":"value","label":"Preset Value","type":"string","group":"Weather"}
      ],
      "SetWeatherEnabled": [
        {"key":"enabled","label":"Enabled","type":"boolean","group":"Weather"},
        {"key":"value","label":"Enabled Value","type":"boolean","group":"Weather"}
      ],
      "SetTimeOfDay": [
        {"key":"timeOfDay","label":"Time of Day","type":"enum","group":"Weather","options":[{"value":"Dawn","label":"Dawn"},{"value":"Morning","label":"Morning"},{"value":"Noon","label":"Noon"},{"value":"Afternoon","label":"Afternoon"},{"value":"Sunset","label":"Sunset"},{"value":"Night","label":"Night"}]},
        {"key":"value","label":"Time Value","type":"string","group":"Weather"}
      ],
      "SetSeason": [
        {"key":"season","label":"Season","type":"enum","group":"Weather","options":[{"value":"Spring","label":"Spring"},{"value":"Summer","label":"Summer"},{"value":"Autumn","label":"Autumn"},{"value":"Winter","label":"Winter"}]},
        {"key":"value","label":"Season Value","type":"string","group":"Weather"}
      ],
      "ConfigureRenderSettings": [
        {"key":"exposure","label":"Cloud Exposure","type":"number","group":"Render","min":0,"max":4,"step":0.01},
        {"key":"cloudCoverage","label":"Cloud Coverage","type":"number","group":"Render","min":0,"max":1,"step":0.01}
      ],
      "SetCameraPose": [
        {"key":"position","label":"Position","type":"vec3","group":"Camera","required":true},
        {"key":"orientation","label":"Orientation [w,x,y,z]","type":"quat","group":"Camera"},
        {"key":"rotation","label":"Rotation [w,x,y,z]","type":"quat","group":"Camera"},
        {"key":"target","label":"Look-At Target","type":"vec3","group":"Camera"},
        {"key":"fov","label":"FOV (deg)","type":"number","group":"Camera","min":5,"max":170,"step":0.1},
        {"key":"fovY","label":"FOV Y (deg)","type":"number","group":"Camera","min":5,"max":170,"step":0.1}
      ],
      "SetProperty": [
        {"key":"property","label":"Property","type":"string","group":"Property","required":true},
        {"key":"target","label":"Target","type":"string","group":"Property"},
        {"key":"value","label":"Value","type":"json","group":"Property","required":true}
      ]
    })JSON";

    static const char* kDefaultsJson = R"JSON({
      "CreateScene": {"recipe":{"sceneType":"empty","sceneName":"Scene","worldSize":128,"chunkSize":32,"seed":"0","sceneConfiguration":{},"terrainConfiguration":{},"initialEnvironment":{},"proceduralSeeds":{},"materials":{},"dynamicLayers":[],"objects":[],"assets":[],"requiredFeatures":[],"dependencyVersions":{}}},
      "ConfigureScene": {"properties":{}},
      "GenerateTerrain": {"seed":"1","algorithm":"classic-fbm"},
      "AddLayer": {"layerId":"layer_1","name":"Layer 1","renderer":"Solid","enabled":true},
      "RemoveLayer": {"layerId":"layer_1"},
      "ConfigureLayer": {"layerId":"layer_1","name":"Layer 1","renderer":"Solid","enabled":true},
      "CreateObject": {"objectId":"object_1","name":"Object 1"},
      "TransformObject": {"objectId":"object_1","position":[0,0,0],"rotation":[1,0,0,0],"scale":[1,1,1]},
      "SetObjectMaterial": {"objectId":"object_1","materialId":"1"},
      "SetObjectVisibility": {"objectId":"object_1","visible":true},
      "DeleteObject": {"objectId":"object_1"},
      "AddVegetation": {"kind":"grass","count":100,"position":[0,0,0],"radius":32},
      "AddWaterBody": {"level":0,"position":[0,0,0],"size":[64,1,64]},
      "AddRoad": {"points":[],"width":4},
      "AddProceduralStructure": {"structure":"rock","seed":1,"position":[0,0,0],"scale":[1,1,1]},
      "ConfigureMaterial": {"materialId":"1","roughness":0.5,"metallic":0},
      "CreateBrush": {"brushId":"brush_001"},
      "EditBrush": {"brushId":"brush_001"},
      "MoveBrush": {"brushId":"brush_001","position":[0,0,0]},
      "RotateBrush": {"brushId":"brush_001","yaw":0,"pitch":0,"roll":0},
      "ScaleBrush": {"brushId":"brush_001","scale":[64,64,64]},
      "SetBrushOperation": {"brushId":"brush_001","brushMode":0,"targetLayer":0},
      "SetBrushFalloff": {"brushId":"brush_001","minSize":30,"useEffect":false,"effectType":0,"effectAmplitude":48,"effectFrequency":0.003},
      "SetBrushMaterial": {"brushId":"brush_001","materialIndex":0,"hsv":[0,0.5,0.5],"opacity":0.5},
      "ApplyBrush": {"brushId":"brush_001","sweepStart":[0,0,0]},
      "RemoveBrush": {"brushId":"brush_001"},
      "ConfigureLight": {"intensity":1},
      "ConfigureSun": {"azimuth":225,"elevation":35,"intensity":1},
      "ConfigureMoon": {"brightness":1.1,"enabled":true},
      "ConfigureSky": {"warmth":0.5},
      "ConfigureAtmosphere": {"density":0.002,"distanceDensity":0.00005},
      "ConfigureFog": {"enabled":true,"density":0.002},
      "ConfigureSnow": {"enabled":false,"amount":0},
      "ConfigureClouds": {"enabled":true,"coverage":0.5},
      "ConfigureWind": {"enabled":true,"speed":1,"amplitude":8},
      "ConfigureWater": {"waveAmplitude":2,"waveSpeed":1},
      "ConfigureWeather": {"preset":"PartlyCloudy","season":"Summer","timeOfDay":"Afternoon"},
      "SetWeatherPreset": {"preset":"Clear"},
      "SetWeatherEnabled": {"enabled":true},
      "SetTimeOfDay": {"timeOfDay":"Afternoon"},
      "SetSeason": {"season":"Summer"},
      "ConfigureRenderSettings": {"exposure":1,"cloudCoverage":0.5},
      "SetCameraPose": {"position":[0,0,0],"orientation":[1,0,0,0],"fov":60},
      "SetProperty": {"property":"custom.property","value":0}
    })JSON";

    static const char* kBrushEntrySchemaJson = R"JSON([
      {"key":"sdfType","label":"SDF Type","type":"enum","group":"Primitive","options":[{"value":0,"label":"Sphere"},{"value":1,"label":"Box"},{"value":2,"label":"Capsule"},{"value":3,"label":"Octahedron"},{"value":4,"label":"Pyramid"},{"value":5,"label":"Torus"},{"value":6,"label":"Cone"},{"value":7,"label":"Cylinder"},{"value":8,"label":"Tapered Cylinder"},{"value":9,"label":"Tapered Capsule"},{"value":10,"label":"SVG Extrusion"},{"value":11,"label":"Tetrahedron"},{"value":12,"label":"Prism"}]},
      {"key":"brushMode","label":"Brush Mode","type":"enum","group":"Primitive","options":[{"value":0,"label":"Add"},{"value":1,"label":"Remove"},{"value":2,"label":"Paint"}]},
      {"key":"targetLayer","label":"Target Layer","type":"integer","group":"Primitive"},
      {"key":"materialIndex","label":"Material Index","type":"integer","group":"Material"},
      {"key":"textureMixerId","label":"Texture Mixer ID","type":"integer","group":"Material"},
      {"key":"textureMixerBrush","label":"Texture Mixer Brush","type":"integer","group":"Material"},
      {"key":"textureMixerBlend","label":"Texture Mixer Blend","type":"number","group":"Material","min":0,"max":1,"step":0.01},
      {"key":"scale","label":"Scale","type":"vec3","group":"Transform"},
      {"key":"translate","label":"Position","type":"vec3","group":"Transform"},
      {"key":"yaw","label":"Yaw (deg)","type":"number","group":"Transform"},
      {"key":"pitch","label":"Pitch (deg)","type":"number","group":"Transform"},
      {"key":"roll","label":"Roll (deg)","type":"number","group":"Transform"},
      {"key":"rot","label":"Rotation [w,x,y,z]","type":"quat","group":"Transform"},
      {"key":"minSize","label":"Min Size","type":"number","group":"Sampling","min":0.01},
      {"key":"useEffect","label":"Use Effect","type":"boolean","group":"Effect"},
      {"key":"effectType","label":"Effect Type","type":"enum","group":"Effect","options":[{"value":0,"label":"Perlin Distort"},{"value":1,"label":"Perlin Carve"},{"value":2,"label":"Sine Distort"},{"value":3,"label":"Voronoi Carve"},{"value":4,"label":"Ridged Noise Distort"},{"value":5,"label":"Ridged Noise Carve"}]},
      {"key":"effectAmplitude","label":"Effect Amplitude","type":"number","group":"Effect"},
      {"key":"effectFrequency","label":"Effect Frequency","type":"number","group":"Effect"},
      {"key":"effectThreshold","label":"Effect Threshold","type":"number","group":"Effect"},
      {"key":"effectCellSize","label":"Effect Cell Size","type":"number","group":"Effect","min":0.01},
      {"key":"effectBrightness","label":"Effect Brightness","type":"number","group":"Effect"},
      {"key":"effectContrast","label":"Effect Contrast","type":"number","group":"Effect"},
      {"key":"capsuleA","label":"Capsule A","type":"vec3","group":"Shape"},
      {"key":"capsuleB","label":"Capsule B","type":"vec3","group":"Shape"},
      {"key":"capsuleRadius","label":"Capsule Radius","type":"number","group":"Shape","min":0.001},
      {"key":"torusRadii","label":"Torus Radii","type":"vec2","group":"Shape"},
      {"key":"taperedCylinderRadii","label":"Tapered Cylinder Radii","type":"vec2","group":"Shape"},
      {"key":"taperedCapsuleRadii","label":"Tapered Capsule Radii","type":"vec2","group":"Shape"},
      {"key":"prismSides","label":"Prism Sides","type":"integer","group":"Shape","min":3,"max":256},
      {"key":"prismRadius","label":"Prism Radius","type":"number","group":"Shape","min":0.0001},
      {"key":"prismHalfDepth","label":"Prism Half Depth","type":"number","group":"Shape","min":0.0001},
      {"key":"sweepMode","label":"Sweep Mode","type":"boolean","group":"Sweep"},
      {"key":"previousTranslate","label":"Previous Position","type":"vec3","group":"Sweep"},
      {"key":"renderEnabled","label":"Render Enabled","type":"boolean","group":"Display"},
      {"key":"opacity","label":"Opacity","type":"number","group":"Display","min":0,"max":1,"step":0.01},
      {"key":"hsv","label":"HSV","type":"vec3","group":"Display"},
      {"key":"svgPath","label":"SVG Path","type":"string","group":"SVG"},
      {"key":"svgTintFromFill","label":"SVG Tint From Fill","type":"boolean","group":"SVG"},
      {"key":"useSecondarySdf","label":"Use Secondary SDF","type":"boolean","group":"Secondary SDF"},
      {"key":"secondarySdfType","label":"Secondary SDF Type","type":"enum","group":"Secondary SDF","options":[{"value":0,"label":"Texture"},{"value":1,"label":"Triangular Scales"},{"value":2,"label":"Hexagonal Scales"},{"value":3,"label":"Perlin Noise"},{"value":4,"label":"Voronoi Cells"},{"value":5,"label":"Tetrahedron"},{"value":6,"label":"Cube"},{"value":7,"label":"Octahedron"},{"value":8,"label":"Dodecahedron"},{"value":9,"label":"Icosahedron"},{"value":10,"label":"Sphere"},{"value":11,"label":"Cone"},{"value":12,"label":"Cylinder"},{"value":13,"label":"Stellated Icosahedron"},{"value":14,"label":"Ridged Noise"}]},
      {"key":"secondarySdfOperation","label":"Secondary SDF Operation","type":"enum","group":"Secondary SDF","options":[{"value":"displace","label":"Displace"},{"value":"union","label":"Union"},{"value":"intersection","label":"Intersection"},{"value":"subtraction","label":"Subtraction"}]},
      {"key":"secondarySdfDisplacement","label":"Displacement","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfRepeat","label":"Repeat","type":"number","group":"Secondary SDF","min":0.001},
      {"key":"secondarySdfSegmentTime","label":"Segment Time","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfVelocity","label":"Velocity","type":"vec3","group":"Secondary SDF"},
      {"key":"secondarySdfIntensity","label":"Intensity","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfRadius","label":"Radius","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfHeight","label":"Height","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfTopRadius","label":"Top Radius","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfVariation","label":"Variation","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfAxis","label":"Axis","type":"vec3","group":"Secondary SDF"},
      {"key":"secondarySdfAxisMode","label":"Axis Mode","type":"integer","group":"Secondary SDF"},
      {"key":"secondarySdfCaps","label":"Caps","type":"boolean","group":"Secondary SDF"},
      {"key":"secondarySdfTargetType","label":"Target Type","type":"integer","group":"Secondary SDF"},
      {"key":"secondarySdfBlend","label":"Blend","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfBlendEasing","label":"Blend Easing","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfBlendRamp","label":"Blend Ramp","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfBlendRampOffset","label":"Blend Ramp Offset","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfBlendRampLength","label":"Blend Ramp Length","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfTargetRadius","label":"Target Radius","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfTargetHeight","label":"Target Height","type":"number","group":"Secondary SDF"},
      {"key":"secondarySdfTargetTopRadius","label":"Target Top Radius","type":"number","group":"Secondary SDF"},
      {"key":"useInterpolation","label":"Use Interpolation","type":"boolean","group":"Interpolation"},
      {"key":"interpolationFactor","label":"Interpolation Factor","type":"number","group":"Interpolation","min":0,"max":1,"step":0.01},
      {"key":"useComposite","label":"Use Composite","type":"boolean","group":"Composite"}
    ])JSON";

    Value fieldsAndDefaults = jObj();
    Value fields = parseLiteral(kFieldsJson, "command fields");
    Value defaults = parseLiteral(kDefaultsJson, "command defaults");
    Value brushEntrySchema = parseLiteral(kBrushEntrySchemaJson, "brush entry schema");

    BrushEntry defaultEntry;
    Value defaultEntryJson = parseLiteral(animationJsonString(brushEntryToJson(defaultEntry)).c_str(),
                                          "brush entry defaults");
    for (const char* type : {"CreateBrush", "EditBrush", "ApplyBrush"}) {
        Value defaultsForType = fields.isObject() && defaults.find(type) ? *defaults.find(type) : jObj();
        defaultsForType["entry"] = defaultEntryJson;
        defaults[type] = defaultsForType;
    }

    cached = jObj();
    cached["commandFields"] = fields;
    cached["commandDefaults"] = defaults;
    cached["brushEntryDefaults"] = defaultEntryJson;
    cached["brushEntrySchema"] = brushEntrySchema;
    return cached;
}

Value renderSettingsFieldsJson() {
    static const char* kJson = R"JSON([
      {"key":"outputMode","label":"Output Mode","type":"enum","group":"Output","options":[{"value":"image_sequence","label":"Image Sequence"},{"value":"mp4","label":"MP4"}]},
      {"key":"imageFormat","label":"Image Format","type":"enum","group":"Output","options":[{"value":"png","label":"PNG"},{"value":"exr","label":"EXR"}]},
      {"key":"videoCodec","label":"Video Codec","type":"enum","group":"Output","options":[{"value":"h264","label":"H.264"},{"value":"h265","label":"H.265"}]},
      {"key":"streamingEncode","label":"Streaming Encode","type":"boolean","group":"Output"},
      {"key":"keepImageSequence","label":"Keep Image Sequence","type":"boolean","group":"Output"},
      {"key":"width","label":"Width","type":"integer","group":"Resolution","min":1,"max":16384},
      {"key":"height","label":"Height","type":"integer","group":"Resolution","min":1,"max":16384},
      {"key":"qualityPreset","label":"Quality Preset","type":"enum","group":"Quality","options":[{"value":"Preview","label":"Preview"},{"value":"Standard","label":"Standard"},{"value":"high_quality","label":"High Quality"},{"value":"Ultra","label":"Ultra"},{"value":"Custom","label":"Custom"}]},
      {"key":"temporalSamples","label":"Temporal Samples","type":"integer","group":"Quality","min":1,"max":16},
      {"key":"motionBlur","label":"Motion Blur","type":"boolean","group":"Quality"},
      {"key":"shutterAngleDeg","label":"Shutter Angle (deg)","type":"number","group":"Quality","min":0,"max":360},
      {"key":"frameRangeAll","label":"All Frames","type":"boolean","group":"Frames"},
      {"key":"frameStart","label":"Frame Start","type":"integer","group":"Frames","min":-1},
      {"key":"frameEnd","label":"Frame End","type":"integer","group":"Frames","min":-1},
      {"key":"outputDirectory","label":"Output Directory","type":"string","group":"Paths"},
      {"key":"videoPath","label":"Video Path","type":"string","group":"Paths"},
      {"key":"manifestPath","label":"Manifest Path","type":"string","group":"Paths"},
      {"key":"encoderQueueCapacity","label":"Encoder Queue Capacity","type":"integer","group":"Pipeline","min":1},
      {"key":"readbackRingSize","label":"Readback Ring Size","type":"integer","group":"Pipeline","min":1,"max":3},
      {"key":"resume","label":"Resume","type":"boolean","group":"Pipeline"},
      {"key":"overwriteExisting","label":"Overwrite Existing","type":"boolean","group":"Pipeline"},
      {"key":"cacheEnabled","label":"Cache Enabled","type":"boolean","group":"Pipeline"},
      {"key":"crf","label":"CRF","type":"integer","group":"Encoding","min":0,"max":51},
      {"key":"bitrateKbps","label":"Bitrate (kbps)","type":"integer","group":"Encoding","min":0},
      {"key":"preset","label":"Encoder Preset","type":"string","group":"Encoding"},
      {"key":"audioEnabled","label":"Audio Enabled","type":"boolean","group":"Audio"},
      {"key":"audioBitrateKbps","label":"Audio Bitrate (kbps)","type":"integer","group":"Audio","min":1},
      {"key":"debugPass","label":"Debug Pass","type":"integer","group":"Debug","min":0},
      {"key":"overrideRaycastPixelSize","label":"Override Raycast Pixel Size","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideSdfMaxSteps","label":"Override SDF Max Steps","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideSdfSmokeSamples","label":"Override SDF Smoke Samples","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideShadowMaxSteps","label":"Override Shadow Max Steps","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideVegetationRenderScalePercent","label":"Override Vegetation Scale (%)","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideCloudRaymarchSteps","label":"Override Cloud Raymarch Steps","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideCloudLightSteps","label":"Override Cloud Light Steps","type":"integer","group":"Overrides","min":-1},
      {"key":"overrideReflections","label":"Override Reflections","type":"integer","group":"Overrides","min":-1,"max":1},
      {"key":"overrideRefractions","label":"Override Refractions","type":"integer","group":"Overrides","min":-1,"max":1},
      {"key":"overrideShadows","label":"Override Shadows","type":"integer","group":"Overrides","min":-1,"max":1},
      {"key":"overrideClouds","label":"Override Clouds","type":"integer","group":"Overrides","min":-1,"max":1},
      {"key":"overrideVegetation","label":"Override Vegetation","type":"integer","group":"Overrides","min":-1,"max":1},
      {"key":"overrideRayMarching","label":"Override Ray Marching","type":"integer","group":"Overrides","min":-1,"max":1}
    ])JSON";
    return parseLiteral(kJson, "render settings fields");
}

Value cameraConfigFieldsJson() {
    static const char* kJson = R"JSON([
      {"key":"up","label":"Up Vector","type":"vec3","group":"Rig"},
      {"key":"sensorHeightMm","label":"Sensor Height (mm)","type":"number","group":"Lens","min":0.001},
      {"key":"defaultFocalLengthMm","label":"Default Focal Length (mm)","type":"number","group":"Lens","min":0.001},
      {"key":"defaultFovDegrees","label":"Default FOV (deg)","type":"number","group":"Lens","min":1,"max":179},
      {"key":"useFocalLength","label":"Use Focal Length","type":"boolean","group":"Lens"},
      {"key":"lookAtTargetActive","label":"Look-At Target Active","type":"boolean","group":"Orientation"},
      {"key":"autoOrientAlongSpline","label":"Auto Orient Along Spline","type":"boolean","group":"Orientation"},
      {"key":"bankInTurns","label":"Bank In Turns","type":"boolean","group":"Orientation"},
      {"key":"bankStrength","label":"Bank Strength","type":"number","group":"Orientation","min":0,"max":1,"step":0.01},
      {"key":"showPath","label":"Show Path","type":"boolean","group":"Display"}
    ])JSON";
    return parseLiteral(kJson, "camera config fields");
}

Value enumOptions() {
    Value enums = jObj();
    auto names = [](std::initializer_list<const char*> items) {
        Value a = jArr();
        for (const char* s : items) a.push(jStr(s));
        return a;
    };
    enums["valueTypes"] = names({"float", "vec2", "vec3", "vec4", "color", "quat", "bool", "int"});
    enums["interpolationModes"] = names({"constant", "linear", "smoothstep", "ease_in", "ease_out",
                                         "ease_in_out", "cubic_bezier", "hermite", "catmull_rom", "inherit"});
    enums["extrapolationModes"] = names({"hold", "linear", "loop", "ping_pong"});
    enums["modifierTypes"] = names({"sine", "oscillation", "perlin_noise", "fbm", "circular",
                                    "spring_damping", "smooth_random", "deterministic_random"});
    enums["modifierBlends"] = names({"add", "multiply", "replace"});
    enums["sequenceTransitionTypes"] = names({"cut", "crossfade"});
    enums["outputModes"] = names({"image_sequence", "mp4"});
    enums["imageFormats"] = names({"png", "exr"});
    enums["videoCodecs"] = names({"h264", "h265"});
    enums["renderQualityPresets"] = names({"Preview", "Standard", "high_quality", "Ultra", "Custom"});
    enums["weatherPresets"] = names({"Clear", "PartlyCloudy", "Overcast", "Rain", "Storm", "Fog", "Snow"});
    enums["seasons"] = names({"Spring", "Summer", "Autumn", "Winter"});
    enums["timeOfDay"] = names({"Dawn", "Morning", "Noon", "Afternoon", "Sunset", "Night"});
    enums["secondarySdfOperations"] = names({"displace", "union", "intersection", "subtraction"});
    enums["brushOperations"] = names({"add", "remove", "paint"});
    enums["renderSettingsFields"] = renderSettingsFieldsJson();
    enums["cameraConfigFields"] = cameraConfigFieldsJson();
    return enums;
}

} // namespace

AnimationEditorApi::AnimationEditorApi(std::string projectRoot) {
    if (!projectRoot.empty()) {
        std::error_code ec;
        root_ = std::filesystem::weakly_canonical(projectRoot, ec);
        if (ec) root_ = std::filesystem::path(projectRoot);
    } else if (const char* env = std::getenv("VULKAN_ANIMATION_PROJECTS_DIR"); env && *env) {
        root_ = std::filesystem::path(env);
    } else {
        root_ = detectRoot();
    }
}

void AnimationEditorApi::setRenderCallbacks(RenderCallbacks callbacks) {
    std::lock_guard<std::mutex> lock(mutex_);
    callbacks_ = std::move(callbacks);
}

std::filesystem::path AnimationEditorApi::detectRoot() const {
    std::error_code ec;
    std::filesystem::path cur = std::filesystem::current_path(ec);
    if (ec) return std::filesystem::path(".");
    std::filesystem::path p = cur;
    for (int i = 0; i < 6; ++i) {
        if (std::filesystem::exists(p / ".git", ec) ||
            (std::filesystem::exists(p / SettingsDocument::loadActive().directory(
                    SettingsDocumentKind::Scene), ec) &&
             std::filesystem::exists(p / "src/server/web", ec))) {
            return p;
        }
        if (!p.has_parent_path() || p.parent_path() == p) break;
        p = p.parent_path();
    }
    return cur;
}

std::filesystem::path AnimationEditorApi::resolveInputPath(const std::string& path,
                                                           bool forSave) const {
    if (path.empty()) return {};
    std::error_code ec;
    std::filesystem::path p(path);
    if (p.is_absolute()) return p.lexically_normal();
    if (!forSave) {
        if (std::filesystem::exists(p, ec))
            return std::filesystem::absolute(p, ec).lexically_normal();
        std::filesystem::path r = root_ / p;
        if (std::filesystem::exists(r, ec)) return r.lexically_normal();
        if (p.parent_path().empty()) {
            std::filesystem::path library = root_ / SettingsDocument::loadActive().directory(SettingsDocumentKind::Animation) / p;
            if (std::filesystem::exists(library, ec)) return library.lexically_normal();
            std::filesystem::path legacy = root_ / "output" / "animations" / p;
            if (std::filesystem::exists(legacy, ec)) return legacy.lexically_normal();
        }
        return r.lexically_normal();
    }
    std::filesystem::path r;
    if (p.parent_path().empty()) r = root_ / SettingsDocument::loadActive().directory(SettingsDocumentKind::Animation) / p;
    else r = root_ / p;
    return r.lexically_normal();
}

std::string AnimationEditorApi::displayPath(const std::filesystem::path& path) const {
    std::error_code ec;
    const std::filesystem::path rootCanon = std::filesystem::weakly_canonical(root_, ec);
    const std::filesystem::path pathCanon = std::filesystem::weakly_canonical(path, ec);
    if (!ec && !rootCanon.empty() && !pathCanon.empty()) {
        const std::string rs = rootCanon.generic_string();
        const std::string ps = pathCanon.generic_string();
        if (ps.size() > rs.size() && ps.compare(0, rs.size(), rs) == 0 && ps[rs.size()] == '/')
            return ps.substr(rs.size() + 1);
    }
    return path.generic_string();
}

std::filesystem::path AnimationEditorApi::jobRoot() const {
    return root_ / "logs" / "animation-graph" / "jobs";
}

bool AnimationEditorApi::isAnimationCommand(const std::string& payload) const {
    std::string error;
    const Value parsed = agentjson::parse(payload, error);
    if (!error.empty() || !parsed.isObject()) return false;
    const std::string cmd = parsed.getString("cmd");
    return cmd.rfind("animation.", 0) == 0;
}

std::string AnimationEditorApi::registryJson() {
    Value out = jObj();
    out["formatVersion"] = jNum(2);

    const Value schema = loadRegistrySchema();
    const Value fields = *schema.find("commandFields");
    const Value defaults = *schema.find("commandDefaults");

    AnimationCommandRegistry registry = AnimationCommandRegistry::withBuiltins();
    Value commands = jArr();
    for (const AnimationCommandRegistry::Entry& entry : registry.entries()) {
        Value c = jObj();
        c["type"] = jStr(entry.type);
        c["displayName"] = jStr(entry.displayName);
        c["category"] = jStr(entry.category);
        c["schemaVersion"] = jNum(static_cast<double>(entry.schemaVersion));
        c["reversible"] = jBool(entry.reversible);
        const Value* fieldList = fields.find(entry.type);
        c["fields"] = fieldList && fieldList->isArray() ? *fieldList : jArr();
        const Value* defaultParams = defaults.find(entry.type);
        c["defaults"] = defaultParams && defaultParams->isObject() ? *defaultParams : jObj();
        commands.push(std::move(c));
    }

    Value categories = jArr();
    for (const std::string& cat : registry.categories()) categories.push(jStr(cat));

    AnimationPropertyRegistry propertyRegistry;
    propertyRegistry.registerBuiltins();
    Value properties = jArr();
    for (const AnimationPropertyDescriptor& d : propertyRegistry.descriptors()) {
        Value p = jObj();
        p["id"] = jStr(d.id);
        p["displayName"] = jStr(d.displayName);
        p["category"] = jStr(d.category);
        p["valueType"] = jStr(animationValueTypeName(d.type));
        p["defaultInterpolation"] = jStr(interpolationModeName(d.defaultInterpolation));
        p["hasRange"] = jBool(d.hasRange);
        p["minValue"] = jNum(d.minValue);
        p["maxValue"] = jNum(d.maxValue);
        p["supported"] = jBool(d.supported);
        p["note"] = jStr(d.note);
        properties.push(std::move(p));
    }

    out["commands"] = std::move(commands);
    out["categories"] = std::move(categories);
    out["properties"] = std::move(properties);
    const Value enums = enumOptions();
    out["enums"] = enums;
    out["brushEntrySchema"] = *schema.find("brushEntrySchema");
    out["brushEntryDefaults"] = *schema.find("brushEntryDefaults");
    // Additional editor field metadata that is not a command/property registry.
    const Value renderFields = renderSettingsFieldsJson();
    out["renderSettingsFields"] = renderFields;
    out["cameraConfigFields"] = cameraConfigFieldsJson();
    const Value* modifierTypes = enums.find("modifierTypes");
    out["modifierTypes"] = modifierTypes ? *modifierTypes : jArr();
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleText(const std::string& payload) {
    std::string parseError;
    const Value command = agentjson::parse(payload, parseError);
    if (!parseError.empty() || !command.isObject())
        return agentjson::dump(errorResponse(Value(), parseError.empty() ? "command must be a JSON object" : parseError));
    const std::string name = command.getString("cmd");
    if (name.rfind("animation.", 0) != 0)
        return agentjson::dump(errorResponse(command, "unknown command: " + name));
    try {
        return handleCommand(command);
    } catch (const std::exception& e) {
        return agentjson::dump(errorResponse(command, std::string("animation API failed: ") + e.what()));
    } catch (...) {
        return agentjson::dump(errorResponse(command, "animation API failed"));
    }
}

std::string AnimationEditorApi::handleCommand(const agentjson::Value& command) {
    const std::string name = command.getString("cmd");
    if (name == "animation.registry") return handleRegistry(command);
    if (name == "animation.project.new") return handleProjectNew(command);
    if (name == "animation.projects.list") return handleProjectsList(command);
    if (name == "animation.project.load") return handleProjectLoad(command);
    if (name == "animation.project.save") return handleProjectSave(command);
    if (name == "animation.project.validate") return handleProjectValidate(command);
    if (name == "animation.render.start") return handleRenderStart(command);
    if (name == "animation.render.status") return handleRenderStatus(command);
    if (name == "animation.render.cancel") return handleRenderCancel(command);
    return agentjson::dump(errorResponse(command, "unknown animation command: " + name));
}

std::string AnimationEditorApi::handleRegistry(const agentjson::Value& command) {
    Value out = okResponse(command);
    std::string err;
    const Value parsed = agentjson::parse(registryJson(), err);
    if (!err.empty() || !parsed.isObject())
        return agentjson::dump(errorResponse(command, "failed to build registry metadata"));
    for (const auto& [key, value] : parsed.fields()) out[key] = value;
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleProjectNew(const agentjson::Value& command) {
    AnimationProject project;
    project.ensureDefaultSequence();
    project.sequences[0].durationSeconds = project.durationSeconds;
    project.sequences[0].renderSettings = project.renderSettings;
    project.sceneRecipe.sceneType = "referenced";
    const std::string raw = project.serialize();
    std::string error;
    const Value parsed = agentjson::parse(raw, error);
    if (!error.empty())
        return agentjson::dump(errorResponse(command, "failed to serialize new project: " + error));
    Value out = okResponse(command);
    out["project"] = parsed;
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleProjectsList(const agentjson::Value& command) {
    Value projects = jArr();
    std::vector<std::filesystem::path> dirs;
    if (const char* env = std::getenv("VULKAN_ANIMATION_PROJECTS_DIR"); env && *env)
        dirs.emplace_back(env);
    else {
        dirs.push_back(root_ / SettingsDocument::loadActive().directory(SettingsDocumentKind::Animation));
        dirs.push_back(root_ / "output" / "animations");
        dirs.push_back(root_ / "output");
    }
    std::set<std::filesystem::path> seen;
    std::error_code ec;
    for (const auto& dir : dirs) {
        if (!std::filesystem::is_directory(dir, ec)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (ec) break;
            if (!entry.is_regular_file(ec)) continue;
            const std::filesystem::path p = entry.path();
            if (lowerString(p.extension().string()) !=
                settingsDocumentKindExtension(SettingsDocumentKind::Animation))
                continue;
            const std::filesystem::path canon = std::filesystem::weakly_canonical(p, ec);
            if (!seen.insert(canon).second) continue;
            Value item = jObj();
            item["path"] = jStr(displayPath(p));
            item["sizeBytes"] = jNum(static_cast<double>(std::filesystem::file_size(p, ec)));
            std::string name = p.stem().string();
            std::ifstream in(p, std::ios::binary);
            if (in) {
                std::ostringstream ss;
                ss << in.rdbuf();
                std::string parseError;
                const Value doc = agentjson::parse(ss.str(), parseError);
                if (parseError.empty() && doc.isObject()) {
                    if (const Value* meta = doc.find("metadata"); meta && meta->isObject()) {
                        const std::string n = meta->getString("name");
                        if (!n.empty()) name = n;
                    } else {
                        const std::string n = doc.getString("name");
                        if (!n.empty()) name = n;
                    }
                }
            }
            item["name"] = jStr(name);
            projects.push(std::move(item));
        }
    }
    Value out = okResponse(command);
    out["projects"] = std::move(projects);
    out["root"] = jStr(root_.generic_string());
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleProjectLoad(const agentjson::Value& command) {
    const std::string pathInput = command.getString("path");
    if (pathInput.empty()) return agentjson::dump(errorResponse(command, "path is required"));
    const std::filesystem::path path = resolveInputPath(pathInput, false);
    std::error_code ec;
    if (!std::filesystem::is_regular_file(path, ec))
        return agentjson::dump(errorResponse(command, "project file not found: " + pathInput));
    std::ifstream in(path, std::ios::binary);
    if (!in) return agentjson::dump(errorResponse(command, "cannot open project file: " + pathInput));
    std::ostringstream ss;
    ss << in.rdbuf();
    const std::string raw = ss.str();

    AnimationProject model;
    std::string validationError;
    if (!model.deserialize(raw, &validationError))
        return agentjson::dump(errorResponse(command, "project validation failed: " + validationError));

    std::string parseError;
    const Value project = agentjson::parse(raw, parseError);
    if (!parseError.empty() || !project.isObject())
        return agentjson::dump(errorResponse(command, "project JSON parse failed: " + parseError));

    Value out = okResponse(command);
    out["path"] = jStr(displayPath(path));
    out["project"] = project;
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleProjectSave(const agentjson::Value& command) {
    const std::string pathInput = command.getString("path");
    if (pathInput.empty()) return agentjson::dump(errorResponse(command, "path is required"));
    bool present = false;
    std::string projectError;
    const Value project = parseCommandProject(command, present, projectError);
    if (!present) return agentjson::dump(errorResponse(command, projectError.empty() ? "missing project" : projectError));

    const std::string raw = agentjson::dump(project);
    const std::filesystem::path path = resolveInputPath(pathInput, true);
    ValidationResult validation;
    if (!validateProjectDocument(raw, path.generic_string(), false, validation))
        return agentjson::dump(errorResponse(command, "project validation failed"));
    if (!validation.valid) {
        Value out = errorResponse(command, "project validation failed");
        Value errors = jArr();
        for (const auto& issue : validation.errors) {
            Value e = jObj();
            e["message"] = jStr(issue.message);
            if (!issue.commandId.empty()) e["commandId"] = jStr(issue.commandId);
            errors.push(std::move(e));
        }
        out["errors"] = std::move(errors);
        return agentjson::dump(out);
    }

    std::error_code ec;
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path(), ec);
    const std::string text = prettyDump(project);
    const std::filesystem::path tmp = path.string() + ".tmp";
    {
        std::ofstream outFile(tmp, std::ios::binary | std::ios::trunc);
        if (!outFile) return agentjson::dump(errorResponse(command, "cannot open file for writing: " + pathInput));
        outFile.write(text.data(), static_cast<std::streamsize>(text.size()));
        outFile.flush();
        if (!outFile) return agentjson::dump(errorResponse(command, "failed writing project file: " + pathInput));
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::filesystem::remove(path, ec);
        ec.clear();
        std::filesystem::rename(tmp, path, ec);
    }
    if (ec) {
        std::filesystem::remove(tmp, ec);
        return agentjson::dump(errorResponse(command, "failed to move project file into place: " + pathInput));
    }
    Value out = okResponse(command);
    out["path"] = jStr(displayPath(path));
    out["valid"] = jBool(true);
    return agentjson::dump(out);
}

bool AnimationEditorApi::validateProjectDocument(const std::string& rawJson,
                                                  const std::string& projectPath,
                                                  bool checkAssets,
                                                  ValidationResult& out) const {
    out = ValidationResult{};
    geojson::Value root;
    std::string parseError;
    if (!geojson::parse(rawJson, root, parseError)) {
        out.valid = false;
        out.errors.push_back({"JSON parse error: " + parseError, {}});
        return true;
    }
    if (!root.isObject()) {
        out.valid = false;
        out.errors.push_back({"project root must be a JSON object", {}});
        return true;
    }

    AnimationProject model;
    std::string err;
    const bool parsed = model.deserialize(rawJson, &err);
    if (parsed) {
        std::string validateError;
        if (!model.validate(&validateError, &out.warnings)) {
            out.valid = false;
            out.errors.push_back({validateError, extractCommandIdFromError(validateError)});
        }
        if (checkAssets) {
            std::string base = "";
            if (!projectPath.empty()) {
                std::filesystem::path p(projectPath);
                if (p.has_parent_path()) base = p.parent_path().string();
            }
            if (base.empty()) base = (root_ / SettingsDocument::loadActive().directory(SettingsDocumentKind::Animation)).string();
            std::string assetError;
            if (!model.validateAssetAvailability(base, &assetError, &out.warnings)) {
                out.valid = false;
                out.errors.push_back({assetError, {}});
            }
        }
        return true;
    }

    out.valid = false;
    const std::string baseError = err;

    // Detailed command diagnostics from the actual registry validators so the
    // graph can attach errors to specific command nodes even when the full
    // project deserialize rejects the document.
    AnimationCommandRegistry registry = AnimationCommandRegistry::withBuiltins();
    double fps = 30.0;
    double duration = 10.0;
    const geojson::Value* rate = root.find("frameRate");
    if (!rate) {
        if (const auto* timeline = root.find("timeline")) rate = timeline->find("frameRate");
    }
    if (rate) {
        const auto* num = rate->find("numerator");
        const auto* den = rate->find("denominator");
        if (num && den && num->type == geojson::Value::Type::Number &&
            den->type == geojson::Value::Type::Number && den->number > 0.0)
            fps = num->number / den->number;
    }
    if (const auto* d = root.find("duration"); d && d->type == geojson::Value::Type::Number)
        duration = d->number;
    const geojson::Value* logNode = root.find("commandLog");
    if (logNode && logNode->isObject()) {
        AnimationCommandLog log;
        std::string logReadError;
        if (AnimationCommandLog::readJson(*logNode, log, &logReadError)) {
            const auto* commands = logNode->find("commands");
            if (commands && commands->isArray()) {
                for (const geojson::Value& cn : commands->array) {
                    AnimationCommand cmd;
                    std::string readErr;
                    if (!AnimationCommand::readJson(cn, cmd, &readErr)) {
                        std::string id;
                        if (const auto* idv = cn.find("id"); idv && idv->type == geojson::Value::Type::String)
                            id = idv->string;
                        out.errors.push_back({"command '" + id + "': " + readErr, id});
                        if (!id.empty()) out.commandErrors[id] = readErr;
                        continue;
                    }
                    std::string cmdErr;
                    if (!registry.validateCommand(cmd, &cmdErr)) {
                        const std::string msg = "command '" + cmd.id + "' (" + cmd.type + "): " + cmdErr;
                        out.errors.push_back({msg, cmd.id});
                        out.commandErrors[cmd.id] = cmdErr;
                    }
                    const double frames = cmd.timeSeconds * fps;
                    if (std::fabs(static_cast<double>(cmd.frameIndex) - std::round(frames)) > 1.000001) {
                        const std::string msg = "command '" + cmd.id + "' frame/time mismatch";
                        out.errors.push_back({msg, cmd.id});
                        out.commandErrors[cmd.id] = "frame/time mismatch";
                    }
                }
            }
            // Missing dependency diagnostics must be collected independently of
            // AnimationCommandLog::validate (which returns on the first error).
            std::set<std::string> commandIds;
            for (const AnimationCommand& c : log.commands) commandIds.insert(c.id);
            for (const AnimationCommand& c : log.commands) {
                for (const std::string& dep : c.dependencies) {
                    if (dep == c.id) {
                        const std::string msg = "command '" + c.id + "' depends on itself";
                        out.errors.push_back({msg, c.id});
                        out.commandErrors[c.id] = "command depends on itself";
                    } else if (!commandIds.count(dep)) {
                        const std::string msg = "command '" + c.id + "' depends on missing command '" + dep + "'";
                        out.errors.push_back({msg, c.id});
                        out.commandErrors[c.id] = "depends on missing command '" + dep + "'";
                    }
                }
            }
            std::string logErr;
            std::vector<std::string> warnings;
            const bool logOk = log.validate(registry, fps, duration, &logErr, &warnings);
            if (!logOk) {
                const std::string cid = extractCommandIdFromError(logErr);
                if (!cid.empty()) {
                    if (out.commandErrors.find(cid) == out.commandErrors.end())
                        out.commandErrors[cid] = logErr;
                } else if (logErr.find("cycle") != std::string::npos) {
                    for (const AnimationCommand& c : log.commands) {
                        if (!c.dependencies.empty() && out.commandErrors.find(c.id) == out.commandErrors.end())
                            out.commandErrors[c.id] = "dependency cycle detected";
                    }
                    out.errors.push_back({logErr, {}});
                } else {
                    out.errors.push_back({logErr, {}});
                }
            }
            // Cycle diagnostics can also be produced by executionOrder even when
            // log.validate stopped on an earlier per-command error.
            std::vector<const AnimationCommand*> order;
            std::string orderErr;
            if (!log.executionOrder(order, &orderErr, false) &&
                orderErr.find("cycle") != std::string::npos) {
                bool already = false;
                for (const auto& issue : out.errors)
                    if (issue.message.find("cycle") != std::string::npos) already = true;
                if (!already) out.errors.push_back({orderErr, {}});
                for (const AnimationCommand& c : log.commands) {
                    if (!c.dependencies.empty() && out.commandErrors.find(c.id) == out.commandErrors.end())
                        out.commandErrors[c.id] = "dependency cycle detected";
                }
            }
            for (const std::string& warning : warnings) out.warnings.push_back(warning);
        } else {
            out.errors.push_back({logReadError, extractCommandIdFromError(logReadError)});
        }
    }
    if (!baseError.empty()) {
        const std::string cid = extractCommandIdFromError(baseError);
        const bool alreadyDetailed = !cid.empty() && out.commandErrors.count(cid) > 0;
        if (!alreadyDetailed) out.errors.push_back({baseError, cid});
    }
    return true;
}

std::string AnimationEditorApi::handleProjectValidate(const agentjson::Value& command) {
    bool present = false;
    std::string projectError;
    const Value project = parseCommandProject(command, present, projectError);
    if (!present) return agentjson::dump(errorResponse(command, projectError.empty() ? "missing project" : projectError));
    const std::string path = command.getString("path");
    const std::string raw = agentjson::dump(project);
    ValidationResult validation;
    validateProjectDocument(raw, path.empty() ? std::string() : resolveInputPath(path, false).generic_string(),
                            true, validation);
    Value out = okResponse(command);
    out["valid"] = jBool(validation.valid);
    Value errors = jArr();
    for (const auto& issue : validation.errors) {
        Value e = jObj();
        e["message"] = jStr(issue.message);
        if (!issue.commandId.empty()) e["commandId"] = jStr(issue.commandId);
        errors.push(std::move(e));
    }
    Value warnings = jArr();
    for (const std::string& warning : validation.warnings) warnings.push(jStr(warning));
    Value commandErrors = jObj();
    for (const auto& [id, message] : validation.commandErrors) commandErrors[id] = jStr(message);
    out["errors"] = std::move(errors);
    out["warnings"] = std::move(warnings);
    out["commandErrors"] = std::move(commandErrors);
    return agentjson::dump(out);
}

std::string AnimationEditorApi::jobJson(const RenderJob& job, const std::string& requestId) const {
    (void)requestId;
    Value j = jObj();
    j["id"] = jStr(job.id);
    j["state"] = jStr(job.state);
    j["active"] = jBool(job.active);
    j["progress"] = jNum(job.progress);
    j["currentFrame"] = jNum(job.currentFrame);
    j["totalFrames"] = jNum(job.totalFrames);
    j["submittedFrames"] = jNum(static_cast<double>(job.submittedFrames));
    j["encodedFrames"] = jNum(static_cast<double>(job.encodedFrames));
    j["failedFrames"] = jNum(static_cast<double>(job.failedFrames));
    j["mp4Progress"] = jNum(job.mp4Progress);
    j["mp4Total"] = jNum(job.mp4Total);
    j["elapsedSeconds"] = jNum(job.elapsedSeconds);
    j["estimatedRemainingSeconds"] = jNum(job.estimatedRemainingSeconds);
    j["statusMessage"] = jStr(job.statusMessage);
    j["error"] = jStr(job.error);
    j["videoAvailable"] = jBool(job.videoAvailable);
    if (job.videoAvailable) {
        j["videoUrl"] = jStr("/animation/video?job=" + job.id);
        j["videoPath"] = jStr(job.videoPath);
    }
    j["outputDirectory"] = jStr(displayPath(job.outputDirectory));
    return agentjson::dump(j);
}

void AnimationEditorApi::updateJobFromStatus(const AnimationEditorRenderStatus& status,
                                             RenderJob& job) const {
    job.currentFrame = status.currentFrame;
    job.totalFrames = status.totalFrames;
    job.submittedFrames = status.submittedFrames;
    job.encodedFrames = status.encodedFrames;
    job.failedFrames = status.failedFrames;
    job.mp4Progress = status.mp4Progress;
    job.mp4Total = status.mp4Total;
    job.elapsedSeconds = status.elapsedSeconds;
    job.estimatedRemainingSeconds = status.estimatedRemainingSeconds;
    job.statusMessage = status.statusMessage;
    job.error = status.error;
    if (status.totalFrames > 0) {
        if (status.state == "encoding" && status.mp4Total > 0)
            job.progress = std::clamp(static_cast<double>(status.mp4Progress) /
                                      static_cast<double>(status.mp4Total), 0.0, 1.0);
        else
            job.progress = std::clamp(static_cast<double>(std::max<uint64_t>(status.encodedFrames, status.submittedFrames)) /
                                      static_cast<double>(status.totalFrames), 0.0, 1.0);
    } else {
        job.progress = 0.0;
    }
    if (!status.videoPath.empty()) job.videoPath = status.videoPath;
    job.videoAvailable = false;
    if (status.state == "failed") {
        job.state = "failed";
        job.active = false;
        if (job.error.empty()) job.error = status.error.empty() ? "render failed" : status.error;
        return;
    }
    if (status.state == "cancelled") {
        job.state = "cancelled";
        job.active = false;
        job.error.clear();
        return;
    }
    if (status.state == "completed") {
        std::error_code ec;
        if (!job.videoPath.empty() && std::filesystem::is_regular_file(job.videoPath, ec) &&
            std::filesystem::file_size(job.videoPath, ec) > 0) {
            job.state = "completed";
            job.active = false;
            job.videoAvailable = true;
            job.progress = 1.0;
        } else {
            // The frontend must not see a completed/available video before the
            // actual rendered file exists; keep waiting for the next poll.
            job.state = "rendering";
            job.active = true;
            job.statusMessage = "Waiting for rendered video file...";
        }
        return;
    }
    if (status.state == "idle") {
        if (job.cancelRequested) {
            job.state = "cancelled";
            job.active = false;
            job.error.clear();
        } else {
            job.state = "idle";
            job.active = false;
        }
        return;
    }
    job.state = status.state.empty() ? "rendering" : status.state;
    job.active = true;
}

void AnimationEditorApi::updateRenderStatus(const AnimationEditorRenderStatus& status) {
    std::lock_guard<std::mutex> lock(mutex_);
    lastStatus_ = status;
    if (activeJobId_.empty()) return;
    auto it = jobs_.find(activeJobId_);
    if (it == jobs_.end()) return;
    RenderJob& job = it->second;
    if (job.state == "failed" || job.state == "cancelled" ||
        (job.state == "completed" && job.videoAvailable)) return;
    updateJobFromStatus(status, job);
}

bool AnimationEditorApi::isRenderBusy() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (activeJobId_.empty()) return false;
    auto it = jobs_.find(activeJobId_);
    if (it == jobs_.end()) return false;
    return it->second.active || it->second.state == "rendering" || it->second.state == "encoding";
}

std::string AnimationEditorApi::handleRenderStart(const agentjson::Value& command) {
    if (!hasRenderBackend())
        return agentjson::dump(errorResponse(command,
            "animation rendering requires the Vulkan app (bin/app --serve); this server is CPU-only"));
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!activeJobId_.empty()) {
            auto it = jobs_.find(activeJobId_);
            if (it != jobs_.end() && (it->second.active || it->second.state == "rendering" ||
                                      it->second.state == "encoding"))
                return agentjson::dump(errorResponse(command, "a render is already in progress (job " + activeJobId_ + ")"));
        }
    }

    bool present = false;
    std::string projectError;
    Value project = parseCommandProject(command, present, projectError);
    if (!present) return agentjson::dump(errorResponse(command, projectError.empty() ? "missing project" : projectError));

    const std::string sourcePathInput = command.getString("path");
    const std::filesystem::path sourcePath = sourcePathInput.empty()
        ? std::filesystem::path() : resolveInputPath(sourcePathInput, false);
    const std::string sourcePathStr = sourcePath.empty() ? std::string() : sourcePath.generic_string();

    const std::string rawForValidation = agentjson::dump(project);
    ValidationResult validation;
    validateProjectDocument(rawForValidation, sourcePathStr, true, validation);
    if (!validation.valid) {
        Value out = errorResponse(command, "project validation failed");
        Value errors = jArr();
        for (const auto& issue : validation.errors) {
            Value e = jObj();
            e["message"] = jStr(issue.message);
            if (!issue.commandId.empty()) e["commandId"] = jStr(issue.commandId);
            errors.push(std::move(e));
        }
        out["errors"] = std::move(errors);
        return agentjson::dump(out);
    }

    std::string jobId;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobId = "job_" + std::to_string(nextJobCounter_++) + "_" +
            std::to_string(static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count()));
    }
    const std::filesystem::path jobDir = jobRoot() / jobId;
    std::error_code ec;
    std::filesystem::create_directories(jobDir, ec);
    if (ec)
        return agentjson::dump(errorResponse(command, "cannot create render job directory: " + ec.message()));

    // Override MP4 output settings on the job copy while preserving user
    // resolution/fps/quality/codec and every other project field.
    auto overrideSettings = [&](Value& settings) {
        if (!settings.isObject()) settings = jObj();
        settings["outputMode"] = jStr("mp4");
        settings["outputDirectory"] = jStr(jobDir.generic_string());
        settings["videoPath"] = jStr("render.mp4");
        settings["manifestPath"] = jStr("manifest.json");
        settings["streamingEncode"] = jBool(false);
        settings["keepImageSequence"] = jBool(false);
        settings["frameRangeAll"] = jBool(true);
        settings["frameStart"] = jNum(-1);
        settings["frameEnd"] = jNum(-1);
        settings["resume"] = jBool(false);
        settings["overwriteExisting"] = jBool(true);
        settings["cacheEnabled"] = jBool(false);
    };
    if (const Value* projectSettings = project.find("renderSettings")) {
        Value copy = *projectSettings;
        overrideSettings(copy);
        project["renderSettings"] = copy;
    } else {
        Value settings = jObj();
        settings["width"] = jNum(1280);
        settings["height"] = jNum(720);
        overrideSettings(settings);
        project["renderSettings"] = settings;
    }
    int activeSequenceIndex = 0;
    if (const Value* active = project.find("activeSequence"); active && active->isNumber())
        activeSequenceIndex = static_cast<int>(active->asNumber());
    Value& sequences = project["sequences"];
    if (sequences.isArray() && !sequences.items().empty()) {
        if (activeSequenceIndex < 0 || activeSequenceIndex >= static_cast<int>(sequences.items().size()))
            activeSequenceIndex = 0;
        Value& seq = sequences.items()[static_cast<size_t>(activeSequenceIndex)];
        if (seq.isObject()) {
            Value settings = seq.find("renderSettings") ? *seq.find("renderSettings") : jObj();
            if (!settings.isObject()) settings = jObj();
            // Inherit project dimensions when a sequence omitted them.
            const Value* projSettings = project.find("renderSettings");
            for (const char* key : {"width", "height"}) {
                if (!settings.find(key) && projSettings && projSettings->find(key))
                    settings[key] = *projSettings->find(key);
            }
            overrideSettings(settings);
            seq["renderSettings"] = settings;
        }
    }

    // Write the temporary job project next to the source project when known so
    // relative asset paths resolve against the original project directory;
    // otherwise prefer the assets/animations library, then the legacy
    // output/animations directory, then the job directory.
    std::filesystem::path baseDir = jobDir;
    if (!sourcePath.empty() && sourcePath.has_parent_path() &&
        std::filesystem::is_directory(sourcePath.parent_path(), ec))
        baseDir = sourcePath.parent_path();
    else if (std::filesystem::is_directory(root_ / SettingsDocument::loadActive().directory(SettingsDocumentKind::Animation), ec))
        baseDir = root_ / SettingsDocument::loadActive().directory(SettingsDocumentKind::Animation);
    else if (std::filesystem::is_directory(root_ / "output" / "animations", ec))
        baseDir = root_ / "output" / "animations";
    const std::filesystem::path jobProjectPath = baseDir / (".animation-editor-" + jobId + ".vkanim");
    {
        std::ofstream outFile(jobProjectPath, std::ios::binary | std::ios::trunc);
        if (!outFile)
            return agentjson::dump(errorResponse(command, "cannot write job project file"));
        const std::string text = agentjson::dump(project);
        outFile.write(text.data(), static_cast<std::streamsize>(text.size()));
        outFile.flush();
        if (!outFile) {
            std::filesystem::remove(jobProjectPath, ec);
            return agentjson::dump(errorResponse(command, "failed writing job project file"));
        }
    }

    std::string startError;
    bool started = false;
    {
        RenderCallbacks callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callbacks = callbacks_;
        }
        started = callbacks.start ? callbacks.start(jobProjectPath.generic_string(), &startError) : false;
    }
    std::filesystem::remove(jobProjectPath, ec);
    if (!started) {
        return agentjson::dump(errorResponse(command,
            startError.empty() ? "existing animation renderer rejected the request" : startError));
    }

    RenderJob job;
    job.id = jobId;
    job.sourcePath = sourcePathStr;
    job.jobProjectPath = jobProjectPath.generic_string();
    job.outputDirectory = jobDir.generic_string();
    job.videoPath = (jobDir / "render.mp4").generic_string();
    job.state = "rendering";
    job.active = true;
    job.cancelRequested = false;
    job.statusMessage = "Starting offline render...";
    {
        std::lock_guard<std::mutex> lock(mutex_);
        jobs_[jobId] = job;
        activeJobId_ = jobId;
        cancelRequested_.store(false, std::memory_order_relaxed);
        lastStatus_ = AnimationEditorRenderStatus{};
        lastStatus_.state = "rendering";
        lastStatus_.active = true;
        lastStatus_.outputDirectory = job.outputDirectory;
        lastStatus_.videoPath = job.videoPath;
    }
    Value out = okResponse(command);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        std::string parseError;
        const Value jobValue = agentjson::parse(jobJson(jobs_[jobId], ""), parseError);
        out["job"] = parseError.empty() ? jobValue : jObj();
    }
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleRenderStatus(const agentjson::Value& command) {
    const std::string jobId = command.getString("jobId");
    if (jobId.empty()) return agentjson::dump(errorResponse(command, "jobId is required"));
    {
        RenderCallbacks callbacks;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            callbacks = callbacks_;
        }
        if (callbacks.status) {
            AnimationEditorRenderStatus status;
            std::string error;
            if (callbacks.status(status, &error)) updateRenderStatus(status);
        }
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = jobs_.find(jobId);
    if (it == jobs_.end())
        return agentjson::dump(errorResponse(command, "render job not found: " + jobId));
    // Refresh from the latest published snapshot if it belongs to the active job.
    if (jobId == activeJobId_ && it->second.active)
        updateJobFromStatus(lastStatus_, it->second);
    Value out = okResponse(command);
    std::string err;
    const Value jobValue = agentjson::parse(jobJson(it->second, ""), err);
    if (!err.empty()) out["job"] = jObj();
    else out["job"] = jobValue;
    return agentjson::dump(out);
}

std::string AnimationEditorApi::handleRenderCancel(const agentjson::Value& command) {
    const std::string jobId = command.getString("jobId");
    if (jobId.empty()) return agentjson::dump(errorResponse(command, "jobId is required"));
    RenderCallbacks callbacks;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto it = jobs_.find(jobId);
        if (it == jobs_.end())
            return agentjson::dump(errorResponse(command, "render job not found: " + jobId));
        it->second.cancelRequested = true;
        callbacks = callbacks_;
        cancelRequested_.store(true, std::memory_order_relaxed);
    }
    if (callbacks.cancel) callbacks.cancel();
    Value out = okResponse(command);
    out["jobId"] = jStr(jobId);
    out["cancelRequested"] = jBool(true);
    return agentjson::dump(out);
}

bool AnimationEditorApi::resolveVideo(const std::string& query, std::string& filePath,
                                      std::string& contentType, std::string& error, int& status) {
    std::string jobId;
    size_t pos = 0;
    while (pos <= query.size()) {
        const size_t amp = query.find('&', pos);
        const std::string part = query.substr(pos, amp == std::string::npos ? std::string::npos : amp - pos);
        const size_t eq = part.find('=');
        if (eq != std::string::npos && part.substr(0, eq) == "job") {
            jobId = part.substr(eq + 1);
            break;
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    if (jobId.empty()) {
        status = 400;
        error = "job query parameter is required";
        return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = jobs_.find(jobId);
    if (it == jobs_.end()) {
        status = 404;
        error = "render job not found";
        return false;
    }
    const RenderJob& job = it->second;
    if (job.state != "completed" || !job.videoAvailable) {
        status = 409;
        error = "rendered video is not available yet (state=" + job.state + ")";
        return false;
    }
    std::error_code ec;
    if (job.videoPath.empty() || !std::filesystem::is_regular_file(job.videoPath, ec) ||
        std::filesystem::file_size(job.videoPath, ec) == 0) {
        status = 404;
        error = "rendered video file is missing";
        return false;
    }
    filePath = job.videoPath;
    contentType = "video/mp4";
    status = 200;
    error.clear();
    return true;
}

