#include "src/core/character/CharacterAnatomyProfile.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value num(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value boolean(bool value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Bool;
    v.boolean = value;
    return v;
}

geojson::Value str(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

geojson::Value object() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value array() {
    geojson::Value v;
    v.type = geojson::Value::Type::Array;
    return v;
}

void setN(geojson::Value& o, const char* key, float value) {
    documentJsonSetMember(o, key, num(static_cast<double>(value)));
}

void setB(geojson::Value& o, const char* key, bool value) {
    documentJsonSetMember(o, key, boolean(value));
}

void setS(geojson::Value& o, const char* key, const char* value) {
    documentJsonSetMember(o, key, str(value ? value : ""));
}

bool readN(const geojson::Value& o, const char* key, float& out) {
    double v = 0.0;
    if (!documentJsonReadNumber(o, key, v)) return false;
    out = static_cast<float>(v);
    return true;
}

bool readB(const geojson::Value& o, const char* key, bool& out) {
    return documentJsonReadBool(o, key, out);
}

bool readS(const geojson::Value& o, const char* key, std::string& out) {
    return documentJsonReadString(o, key, out);
}

void writeHand(geojson::Value& parent, const char* key,
               const HandParameters& hand) {
    geojson::Value o = object();
    setN(o, "palmWidth", hand.palmWidth);
    setN(o, "palmLength", hand.palmLength);
    setN(o, "palmThickness", hand.palmThickness);
    setN(o, "thenarVolume", hand.thenarVolume);
    setN(o, "hypothenarVolume", hand.hypothenarVolume);
    setN(o, "thumbOpposition", hand.thumbOpposition);
    setN(o, "thumbRotationDeg", hand.thumbRotationDeg);
    setN(o, "tendonVisibility", hand.tendonVisibility);
    setN(o, "nailLength", hand.nailLength);
    setN(o, "nailWidth", hand.nailWidth);
    setN(o, "creaseDepth", hand.creaseDepth);
    setS(o, "gesture", handGestureKey(hand.gesture));
    geojson::Value fingers = array();
    for (const FingerParameters& f : hand.fingers) {
        geojson::Value fo = object();
        setN(fo, "lengthScale", f.lengthScale);
        setN(fo, "thickness", f.thickness);
        setN(fo, "proximalCurl", f.proximalCurl);
        setN(fo, "middleCurl", f.middleCurl);
        setN(fo, "distalCurl", f.distalCurl);
        setN(fo, "spreadDeg", f.spreadDeg);
        fingers.array.push_back(std::move(fo));
    }
    documentJsonSetMember(o, "fingers", std::move(fingers));
    documentJsonSetMember(parent, key, std::move(o));
}

void readHand(const geojson::Value& parent, const char* key,
              HandParameters& hand) {
    const geojson::Value* o = documentJsonMember(parent, key);
    if (!o || !o->isObject()) return;
    readN(*o, "palmWidth", hand.palmWidth);
    readN(*o, "palmLength", hand.palmLength);
    readN(*o, "palmThickness", hand.palmThickness);
    readN(*o, "thenarVolume", hand.thenarVolume);
    readN(*o, "hypothenarVolume", hand.hypothenarVolume);
    readN(*o, "thumbOpposition", hand.thumbOpposition);
    readN(*o, "thumbRotationDeg", hand.thumbRotationDeg);
    readN(*o, "tendonVisibility", hand.tendonVisibility);
    readN(*o, "nailLength", hand.nailLength);
    readN(*o, "nailWidth", hand.nailWidth);
    readN(*o, "creaseDepth", hand.creaseDepth);
    std::string gesture;
    HandGesture parsed;
    if (readS(*o, "gesture", gesture) &&
        handGestureFromKey(gesture.c_str(), parsed))
        hand.gesture = parsed;
    if (const geojson::Value* fingers = documentJsonMember(*o, "fingers");
        fingers && fingers->isArray()) {
        for (size_t i = 0; i < hand.fingers.size() && i < fingers->array.size();
             ++i) {
            const geojson::Value& fo = fingers->array[i];
            if (!fo.isObject()) continue;
            FingerParameters& f = hand.fingers[i];
            readN(fo, "lengthScale", f.lengthScale);
            readN(fo, "thickness", f.thickness);
            readN(fo, "proximalCurl", f.proximalCurl);
            readN(fo, "middleCurl", f.middleCurl);
            readN(fo, "distalCurl", f.distalCurl);
            readN(fo, "spreadDeg", f.spreadDeg);
        }
    }
}

void writeFoot(geojson::Value& parent, const char* key,
               const FootParameters& foot) {
    geojson::Value o = object();
    setN(o, "lengthScale", foot.lengthScale);
    setN(o, "widthScale", foot.widthScale);
    setN(o, "archHeight", foot.archHeight);
    setN(o, "heelWidth", foot.heelWidth);
    setN(o, "heelProjection", foot.heelProjection);
    setN(o, "ankleAlignmentDeg", foot.ankleAlignmentDeg);
    setN(o, "nailLength", foot.nailLength);
    setN(o, "nailWidth", foot.nailWidth);
    auto writeArray = [&](const char* name, auto getter) {
        geojson::Value arr = array();
        for (size_t i = 0; i < 5; ++i) arr.array.push_back(num(getter(i)));
        documentJsonSetMember(o, name, std::move(arr));
    };
    writeArray("toeLengthScale", [&](size_t i) { return foot.toeLengthScale[i]; });
    writeArray("toeCurl", [&](size_t i) { return foot.toeCurl[i]; });
    writeArray("toeSpreadDeg", [&](size_t i) { return foot.toeSpreadDeg[i]; });
    documentJsonSetMember(parent, key, std::move(o));
}

void readFoot(const geojson::Value& parent, const char* key,
              FootParameters& foot) {
    const geojson::Value* o = documentJsonMember(parent, key);
    if (!o || !o->isObject()) return;
    readN(*o, "lengthScale", foot.lengthScale);
    readN(*o, "widthScale", foot.widthScale);
    readN(*o, "archHeight", foot.archHeight);
    readN(*o, "heelWidth", foot.heelWidth);
    readN(*o, "heelProjection", foot.heelProjection);
    readN(*o, "ankleAlignmentDeg", foot.ankleAlignmentDeg);
    readN(*o, "nailLength", foot.nailLength);
    readN(*o, "nailWidth", foot.nailWidth);
    auto readArray = [&](const char* name, auto setter) {
        if (const geojson::Value* arr = documentJsonMember(*o, name);
            arr && arr->isArray()) {
            for (size_t i = 0; i < 5 && i < arr->array.size(); ++i) {
                if (arr->array[i].type == geojson::Value::Type::Number)
                    setter(i, static_cast<float>(arr->array[i].number));
            }
        }
    };
    readArray("toeLengthScale",
              [&](size_t i, float v) { foot.toeLengthScale[i] = v; });
    readArray("toeCurl", [&](size_t i, float v) { foot.toeCurl[i] = v; });
    readArray("toeSpreadDeg",
              [&](size_t i, float v) { foot.toeSpreadDeg[i] = v; });
}

}  // namespace

CharacterAnatomyProfile::CharacterAnatomyProfile() = default;

CharacterAnatomyProfile CharacterAnatomyProfile::defaultHuman() {
    CharacterAnatomyProfile profile;
    profile.bodyType = BodyTypePreset::Average;
    profile.proportions.applyBodyType(BodyTypePreset::Average);
    profile.fat.applyPreset(BodyTypePreset::Average);
    profile.skin = SkinParameters{};
    profile.face = FacialParameters{};
    profile.leftHand = HandParameters{};
    profile.rightHand = HandParameters{};
    profile.leftFoot = FootParameters{};
    profile.rightFoot = FootParameters{};
    profile.posture = PostureParameters{};
    return profile;
}

void CharacterAnatomyProfile::applyBodyType(BodyTypePreset preset) {
    bodyType = preset;
    proportions.applyBodyType(preset);
    fat.applyPreset(preset);
    sanitize();
}

void CharacterAnatomyProfile::sanitize() {
    if (schemaVersion == 0 || schemaVersion > 16) schemaVersion = 1;
    if (static_cast<uint32_t>(bodyType) >= kBodyTypePresetCount)
        bodyType = BodyTypePreset::Average;
    proportions.sanitize();
    proportions.bodyType = bodyType;
    fat.sanitize();
    skin.sanitize();
    face.sanitize();
    leftHand.sanitize();
    rightHand.sanitize();
    leftFoot.sanitize();
    rightFoot.sanitize();
    posture.sanitize();
    auto clampFinite = [](float v, float lo, float hi, float fallback) {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
    };
    auto sanitizeMap = [&](std::map<std::string, float>& map, float lo,
                           float hi, float fallback) {
        for (auto& [key, value] : map) {
            (void)key;
            value = clampFinite(value, lo, hi, fallback);
        }
    };
    sanitizeMap(muscleVolumeOverrides, 0.2f, 3.0f, 1.0f);
    sanitizeMap(muscleRadiusOverrides, 0.2f, 3.0f, 1.0f);
    sanitizeMap(muscleContractionOverrides, 0.0f, 0.8f, 0.30f);
    muscleTone = clampFinite(muscleTone, 0.0f, 1.0f, 0.5f);
    restingMuscleActivation =
        clampFinite(restingMuscleActivation, 0.0f, 1.0f, 0.06f);
    breathingRateHz = clampFinite(breathingRateHz, 0.02f, 2.0f, 0.25f);
    breathingAmplitude = clampFinite(breathingAmplitude, 0.0f, 2.0f, 0.6f);
    heartbeatRateHz = clampFinite(heartbeatRateHz, 0.2f, 4.0f, 1.2f);
    heartbeatAmplitude = clampFinite(heartbeatAmplitude, 0.0f, 1.0f, 0.15f);
    posturalSwayAmplitude =
        clampFinite(posturalSwayAmplitude, 0.0f, 1.0f, 0.25f);
    if (static_cast<uint32_t>(visualizationMode) >=
        kCharacterVisualizationModeCount)
        visualizationMode = CharacterVisualizationMode::Complete;
    visibleLayerMask &= kAllAnatomicalLayersMask;
}

bool CharacterAnatomyProfile::validate(std::string* error) const {
    CharacterAnatomyProfile copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    if (schemaVersion == 0 || schemaVersion > 16) {
        if (error) *error = "anatomy profile schemaVersion out of range";
        return false;
    }
    if (static_cast<uint32_t>(bodyType) >= kBodyTypePresetCount) {
        if (error) *error = "invalid body type preset";
        return false;
    }
    if (!proportions.valid()) {
        if (error) *error = "body proportions out of range";
        return false;
    }
    if (!fat.valid()) {
        if (error) *error = "fat distribution out of range";
        return false;
    }
    if (!skin.valid()) {
        if (error) *error = "skin parameters out of range";
        return false;
    }
    if (!face.valid()) {
        if (error) *error = "facial parameters out of range";
        return false;
    }
    if (!leftHand.valid() || !rightHand.valid()) {
        if (error) *error = "hand parameters out of range";
        return false;
    }
    if (!leftFoot.valid() || !rightFoot.valid()) {
        if (error) *error = "foot parameters out of range";
        return false;
    }
    if (!posture.valid()) {
        if (error) *error = "posture parameters out of range";
        return false;
    }
    if (copy.muscleVolumeOverrides != muscleVolumeOverrides ||
        copy.muscleRadiusOverrides != muscleRadiusOverrides ||
        copy.muscleContractionOverrides != muscleContractionOverrides) {
        if (error) *error = "muscle override values out of range";
        return false;
    }
    if (!eq(copy.muscleTone, muscleTone) ||
        !eq(copy.restingMuscleActivation, restingMuscleActivation) ||
        !eq(copy.breathingRateHz, breathingRateHz) ||
        !eq(copy.breathingAmplitude, breathingAmplitude) ||
        !eq(copy.heartbeatRateHz, heartbeatRateHz) ||
        !eq(copy.heartbeatAmplitude, heartbeatAmplitude) ||
        !eq(copy.posturalSwayAmplitude, posturalSwayAmplitude) ||
        copy.microMotionEnabled != microMotionEnabled) {
        if (error) *error = "micro-motion parameters out of range";
        return false;
    }
    if (static_cast<uint32_t>(visualizationMode) >=
        kCharacterVisualizationModeCount) {
        if (error) *error = "invalid visualization mode";
        return false;
    }
    return true;
}

float CharacterAnatomyProfile::muscleVolumeScaleFor(const std::string& id,
                                                    float fallback) const {
    const auto it = muscleVolumeOverrides.find(id);
    return it != muscleVolumeOverrides.end() ? it->second : fallback;
}

float CharacterAnatomyProfile::muscleRadiusScaleFor(
    const std::string& id) const {
    const auto it = muscleRadiusOverrides.find(id);
    return it != muscleRadiusOverrides.end() ? it->second : 1.0f;
}

float CharacterAnatomyProfile::muscleContractionRangeFor(
    const std::string& id, float fallback) const {
    const auto it = muscleContractionOverrides.find(id);
    return it != muscleContractionOverrides.end() ? it->second : fallback;
}

bool CharacterAnatomyProfile::layerVisible(AnatomicalLayer layer) const {
    return (visibleLayerMask & anatomicalLayerBit(layer)) != 0u;
}

void CharacterAnatomyProfile::setLayerVisible(AnatomicalLayer layer,
                                              bool visible) {
    const uint32_t bit = anatomicalLayerBit(layer);
    if (visible)
        visibleLayerMask |= bit;
    else
        visibleLayerMask &= ~bit;
    visibleLayerMask &= kAllAnatomicalLayersMask;
}

uint32_t CharacterAnatomyProfile::effectiveLayerMask() const {
    return characterVisualizationLayerMask(visualizationMode) &
           visibleLayerMask & kAllAnatomicalLayersMask;
}

geojson::Value CharacterAnatomyProfile::toJson() const {
    geojson::Value out = object();
    setN(out, "schemaVersion", static_cast<float>(schemaVersion));
    setS(out, "bodyType", bodyTypePresetKey(bodyType));

    geojson::Value p = object();
    setN(p, "height", proportions.height);
    setN(p, "shoulderWidth", proportions.shoulderWidth);
    setN(p, "chestWidth", proportions.chestWidth);
    setN(p, "chestDepth", proportions.chestDepth);
    setN(p, "waistWidth", proportions.waistWidth);
    setN(p, "waistDepth", proportions.waistDepth);
    setN(p, "hipWidth", proportions.hipWidth);
    setN(p, "hipDepth", proportions.hipDepth);
    setN(p, "armLengthScale", proportions.armLengthScale);
    setN(p, "legLengthScale", proportions.legLengthScale);
    setN(p, "upperArmScale", proportions.upperArmScale);
    setN(p, "forearmScale", proportions.forearmScale);
    setN(p, "thighScale", proportions.thighScale);
    setN(p, "calfScale", proportions.calfScale);
    setN(p, "muscleVolumeScale", proportions.muscleVolumeScale);
    setN(p, "shoulderHeightAsymmetry", proportions.shoulderHeightAsymmetry);
    setN(p, "armLengthAsymmetry", proportions.armLengthAsymmetry);
    setN(p, "legLengthAsymmetry", proportions.legLengthAsymmetry);
    setN(p, "muscleVolumeAsymmetry", proportions.muscleVolumeAsymmetry);
    setN(p, "facialAsymmetry", proportions.facialAsymmetry);
    setN(p, "naturalAsymmetry", proportions.naturalAsymmetry);
    setB(p, "symmetryEditing", proportions.symmetryEditing);
    documentJsonSetMember(out, "proportions", std::move(p));

    geojson::Value f = object();
    setN(f, "overallBodyFat", fat.overallBodyFat);
    setN(f, "subcutaneous", fat.subcutaneous);
    setN(f, "visceral", fat.visceral);
    setN(f, "facialBuccal", fat.facialBuccal);
    setN(f, "facialMalar", fat.facialMalar);
    setN(f, "neck", fat.neck);
    setN(f, "chest", fat.chest);
    setN(f, "back", fat.back);
    setN(f, "abdominal", fat.abdominal);
    setN(f, "flank", fat.flank);
    setN(f, "hip", fat.hip);
    setN(f, "gluteal", fat.gluteal);
    setN(f, "thigh", fat.thigh);
    setN(f, "arm", fat.arm);
    setN(f, "calf", fat.calf);
    setN(f, "aroundJoints", fat.aroundJoints);
    setN(f, "asymmetry", fat.asymmetry);
    documentJsonSetMember(out, "fat", std::move(f));

    geojson::Value s = object();
    setN(s, "epidermisThicknessMm", skin.epidermisThicknessMm);
    setN(s, "dermisThicknessMm", skin.dermisThicknessMm);
    setN(s, "elasticity", skin.elasticity);
    setN(s, "tension", skin.tension);
    setN(s, "roughness", skin.roughness);
    setN(s, "poreSize", skin.poreSize);
    setN(s, "wrinkleDepth", skin.wrinkleDepth);
    setN(s, "sssStrength", skin.sssStrength);
    setN(s, "oiliness", skin.oiliness);
    setN(s, "melanin", skin.melanin);
    geojson::Value sregions = array();
    for (const SkinRegionModifiers& m : skin.region) {
        geojson::Value ro = object();
        setN(ro, "elasticity", m.elasticity);
        setN(ro, "tension", m.tension);
        setN(ro, "roughness", m.roughness);
        setN(ro, "pore", m.pore);
        setN(ro, "wrinkle", m.wrinkle);
        setN(ro, "sss", m.sss);
        setN(ro, "oiliness", m.oiliness);
        setN(ro, "melanin", m.melanin);
        sregions.array.push_back(std::move(ro));
    }
    documentJsonSetMember(s, "regions", std::move(sregions));
    documentJsonSetMember(out, "skin", std::move(s));

    geojson::Value fa = object();
    setN(fa, "eyeSize", face.eyeSize);
    setN(fa, "eyeSpacing", face.eyeSpacing);
    setN(fa, "eyeSocketDepth", face.eyeSocketDepth);
    setN(fa, "irisSize", face.irisSize);
    setN(fa, "pupilSize", face.pupilSize);
    setN(fa, "gazeYawDeg", face.gazeYawDeg);
    setN(fa, "gazePitchDeg", face.gazePitchDeg);
    setN(fa, "eyelidOpenLeft", face.eyelidOpenLeft);
    setN(fa, "eyelidOpenRight", face.eyelidOpenRight);
    setN(fa, "browHeight", face.browHeight);
    setN(fa, "browArch", face.browArch);
    setN(fa, "browThickness", face.browThickness);
    setN(fa, "noseBridgeHeight", face.noseBridgeHeight);
    setN(fa, "noseBridgeWidth", face.noseBridgeWidth);
    setN(fa, "noseTipProjection", face.noseTipProjection);
    setN(fa, "noseTipWidth", face.noseTipWidth);
    setN(fa, "noseTipRotationDeg", face.noseTipRotationDeg);
    setN(fa, "nostrilWidth", face.nostrilWidth);
    setN(fa, "nostrilFlare", face.nostrilFlare);
    setN(fa, "cartilageThickness", face.cartilageThickness);
    setN(fa, "upperLipThickness", face.upperLipThickness);
    setN(fa, "lowerLipThickness", face.lowerLipThickness);
    setN(fa, "philtrumDepth", face.philtrumDepth);
    setN(fa, "mouthWidth", face.mouthWidth);
    setN(fa, "mouthOpen", face.mouthOpen);
    setN(fa, "jawWidth", face.jawWidth);
    setN(fa, "chinProjection", face.chinProjection);
    setN(fa, "chinHeight", face.chinHeight);
    setN(fa, "cheekboneProminence", face.cheekboneProminence);
    setN(fa, "cheekFullness", face.cheekFullness);
    setN(fa, "earSize", face.earSize);
    setN(fa, "earRotationDeg", face.earRotationDeg);
    setN(fa, "earPosition", face.earPosition);
    setN(fa, "buccalFat", face.buccalFat);
    setN(fa, "malarFat", face.malarFat);
    setN(fa, "asymmetry", face.asymmetry);
    setN(fa, "frontalis", face.frontalis);
    setN(fa, "temporalis", face.temporalis);
    setN(fa, "orbicularisOculi", face.orbicularisOculi);
    setN(fa, "zygomaticusMajor", face.zygomaticusMajor);
    setN(fa, "zygomaticusMinor", face.zygomaticusMinor);
    setN(fa, "risorius", face.risorius);
    setN(fa, "buccinator", face.buccinator);
    setN(fa, "masseter", face.masseter);
    setN(fa, "orbicularisOris", face.orbicularisOris);
    setN(fa, "mentalis", face.mentalis);
    setN(fa, "depressorAnguliOris", face.depressorAnguliOris);
    setN(fa, "nasalis", face.nasalis);
    setN(fa, "platysma", face.platysma);
    setN(fa, "blinkLeft", face.blinkLeft);
    setN(fa, "blinkRight", face.blinkRight);
    setN(fa, "jawOpen", face.jawOpen);
    setN(fa, "squint", face.squint);
    setN(fa, "speak", face.speak);
    setN(fa, "chew", face.chew);
    documentJsonSetMember(out, "face", std::move(fa));

    writeHand(out, "leftHand", leftHand);
    writeHand(out, "rightHand", rightHand);
    writeFoot(out, "leftFoot", leftFoot);
    writeFoot(out, "rightFoot", rightFoot);

    geojson::Value po = object();
    setN(po, "forwardHeadDeg", posture.forwardHeadDeg);
    setN(po, "roundedShouldersDeg", posture.roundedShouldersDeg);
    setN(po, "thoracicKyphosisDeg", posture.thoracicKyphosisDeg);
    setN(po, "lumbarLordosisDeg", posture.lumbarLordosisDeg);
    setN(po, "pelvicTiltDeg", posture.pelvicTiltDeg);
    setN(po, "kneeValgusDeg", posture.kneeValgusDeg);
    setN(po, "footRotationDeg", posture.footRotationDeg);
    setN(po, "shoulderDropAsymmetryDeg", posture.shoulderDropAsymmetryDeg);
    documentJsonSetMember(out, "posture", std::move(po));

    auto writeMap = [&](const char* key,
                        const std::map<std::string, float>& map) {
        geojson::Value obj = object();
        for (const auto& [id, value] : map) {
            documentJsonSetMember(obj, id,
                                  num(static_cast<double>(value)));
        }
        documentJsonSetMember(out, key, std::move(obj));
    };
    writeMap("muscleVolumeOverrides", muscleVolumeOverrides);
    writeMap("muscleRadiusOverrides", muscleRadiusOverrides);
    writeMap("muscleContractionOverrides", muscleContractionOverrides);
    setN(out, "muscleTone", muscleTone);
    setN(out, "restingMuscleActivation", restingMuscleActivation);
    setN(out, "breathingRateHz", breathingRateHz);
    setN(out, "breathingAmplitude", breathingAmplitude);
    setN(out, "heartbeatRateHz", heartbeatRateHz);
    setN(out, "heartbeatAmplitude", heartbeatAmplitude);
    setN(out, "posturalSwayAmplitude", posturalSwayAmplitude);
    setB(out, "microMotionEnabled", microMotionEnabled);
    setS(out, "visualizationMode",
         characterVisualizationModeKey(visualizationMode));
    setN(out, "visibleLayerMask",
         static_cast<float>(visibleLayerMask));
    return out;
}

bool CharacterAnatomyProfile::fromJson(const geojson::Value& node,
                                       std::string* error) {
    if (!node.isObject()) {
        if (error) *error = "anatomy profile must be a JSON object";
        return false;
    }
    CharacterAnatomyProfile loaded = defaultHuman();
    float schema = 1.0f;
    if (readN(node, "schemaVersion", schema) && schema >= 1.0f)
        loaded.schemaVersion = static_cast<uint32_t>(schema);
    std::string bodyTypeKey;
    BodyTypePreset parsedBodyType;
    if (readS(node, "bodyType", bodyTypeKey) &&
        bodyTypePresetFromKey(bodyTypeKey.c_str(), parsedBodyType))
        loaded.bodyType = parsedBodyType;
    if (const geojson::Value* p = documentJsonMember(node, "proportions");
        p && p->isObject()) {
        auto& q = loaded.proportions;
        readN(*p, "height", q.height);
        readN(*p, "shoulderWidth", q.shoulderWidth);
        readN(*p, "chestWidth", q.chestWidth);
        readN(*p, "chestDepth", q.chestDepth);
        readN(*p, "waistWidth", q.waistWidth);
        readN(*p, "waistDepth", q.waistDepth);
        readN(*p, "hipWidth", q.hipWidth);
        readN(*p, "hipDepth", q.hipDepth);
        readN(*p, "armLengthScale", q.armLengthScale);
        readN(*p, "legLengthScale", q.legLengthScale);
        readN(*p, "upperArmScale", q.upperArmScale);
        readN(*p, "forearmScale", q.forearmScale);
        readN(*p, "thighScale", q.thighScale);
        readN(*p, "calfScale", q.calfScale);
        readN(*p, "muscleVolumeScale", q.muscleVolumeScale);
        readN(*p, "shoulderHeightAsymmetry", q.shoulderHeightAsymmetry);
        readN(*p, "armLengthAsymmetry", q.armLengthAsymmetry);
        readN(*p, "legLengthAsymmetry", q.legLengthAsymmetry);
        readN(*p, "muscleVolumeAsymmetry", q.muscleVolumeAsymmetry);
        readN(*p, "facialAsymmetry", q.facialAsymmetry);
        readN(*p, "naturalAsymmetry", q.naturalAsymmetry);
        readB(*p, "symmetryEditing", q.symmetryEditing);
    }
    if (const geojson::Value* f = documentJsonMember(node, "fat");
        f && f->isObject()) {
        auto& q = loaded.fat;
        readN(*f, "overallBodyFat", q.overallBodyFat);
        readN(*f, "subcutaneous", q.subcutaneous);
        readN(*f, "visceral", q.visceral);
        readN(*f, "facialBuccal", q.facialBuccal);
        readN(*f, "facialMalar", q.facialMalar);
        readN(*f, "neck", q.neck);
        readN(*f, "chest", q.chest);
        readN(*f, "back", q.back);
        readN(*f, "abdominal", q.abdominal);
        readN(*f, "flank", q.flank);
        readN(*f, "hip", q.hip);
        readN(*f, "gluteal", q.gluteal);
        readN(*f, "thigh", q.thigh);
        readN(*f, "arm", q.arm);
        readN(*f, "calf", q.calf);
        readN(*f, "aroundJoints", q.aroundJoints);
        readN(*f, "asymmetry", q.asymmetry);
    }
    if (const geojson::Value* s = documentJsonMember(node, "skin");
        s && s->isObject()) {
        auto& q = loaded.skin;
        readN(*s, "epidermisThicknessMm", q.epidermisThicknessMm);
        readN(*s, "dermisThicknessMm", q.dermisThicknessMm);
        readN(*s, "elasticity", q.elasticity);
        readN(*s, "tension", q.tension);
        readN(*s, "roughness", q.roughness);
        readN(*s, "poreSize", q.poreSize);
        readN(*s, "wrinkleDepth", q.wrinkleDepth);
        readN(*s, "sssStrength", q.sssStrength);
        readN(*s, "oiliness", q.oiliness);
        readN(*s, "melanin", q.melanin);
        if (const geojson::Value* regions = documentJsonMember(*s, "regions");
            regions && regions->isArray()) {
            for (size_t i = 0; i < kCharacterRegionCount &&
                               i < regions->array.size();
                 ++i) {
                const geojson::Value& ro = regions->array[i];
                if (!ro.isObject()) continue;
                SkinRegionModifiers& m = q.region[i];
                readN(ro, "elasticity", m.elasticity);
                readN(ro, "tension", m.tension);
                readN(ro, "roughness", m.roughness);
                readN(ro, "pore", m.pore);
                readN(ro, "wrinkle", m.wrinkle);
                readN(ro, "sss", m.sss);
                readN(ro, "oiliness", m.oiliness);
                readN(ro, "melanin", m.melanin);
            }
        }
    }
    if (const geojson::Value* fa = documentJsonMember(node, "face");
        fa && fa->isObject()) {
        auto& q = loaded.face;
        readN(*fa, "eyeSize", q.eyeSize);
        readN(*fa, "eyeSpacing", q.eyeSpacing);
        readN(*fa, "eyeSocketDepth", q.eyeSocketDepth);
        readN(*fa, "irisSize", q.irisSize);
        readN(*fa, "pupilSize", q.pupilSize);
        readN(*fa, "gazeYawDeg", q.gazeYawDeg);
        readN(*fa, "gazePitchDeg", q.gazePitchDeg);
        readN(*fa, "eyelidOpenLeft", q.eyelidOpenLeft);
        readN(*fa, "eyelidOpenRight", q.eyelidOpenRight);
        readN(*fa, "browHeight", q.browHeight);
        readN(*fa, "browArch", q.browArch);
        readN(*fa, "browThickness", q.browThickness);
        readN(*fa, "noseBridgeHeight", q.noseBridgeHeight);
        readN(*fa, "noseBridgeWidth", q.noseBridgeWidth);
        readN(*fa, "noseTipProjection", q.noseTipProjection);
        readN(*fa, "noseTipWidth", q.noseTipWidth);
        readN(*fa, "noseTipRotationDeg", q.noseTipRotationDeg);
        readN(*fa, "nostrilWidth", q.nostrilWidth);
        readN(*fa, "nostrilFlare", q.nostrilFlare);
        readN(*fa, "cartilageThickness", q.cartilageThickness);
        readN(*fa, "upperLipThickness", q.upperLipThickness);
        readN(*fa, "lowerLipThickness", q.lowerLipThickness);
        readN(*fa, "philtrumDepth", q.philtrumDepth);
        readN(*fa, "mouthWidth", q.mouthWidth);
        readN(*fa, "mouthOpen", q.mouthOpen);
        readN(*fa, "jawWidth", q.jawWidth);
        readN(*fa, "chinProjection", q.chinProjection);
        readN(*fa, "chinHeight", q.chinHeight);
        readN(*fa, "cheekboneProminence", q.cheekboneProminence);
        readN(*fa, "cheekFullness", q.cheekFullness);
        readN(*fa, "earSize", q.earSize);
        readN(*fa, "earRotationDeg", q.earRotationDeg);
        readN(*fa, "earPosition", q.earPosition);
        readN(*fa, "buccalFat", q.buccalFat);
        readN(*fa, "malarFat", q.malarFat);
        readN(*fa, "asymmetry", q.asymmetry);
        readN(*fa, "frontalis", q.frontalis);
        readN(*fa, "temporalis", q.temporalis);
        readN(*fa, "orbicularisOculi", q.orbicularisOculi);
        readN(*fa, "zygomaticusMajor", q.zygomaticusMajor);
        readN(*fa, "zygomaticusMinor", q.zygomaticusMinor);
        readN(*fa, "risorius", q.risorius);
        readN(*fa, "buccinator", q.buccinator);
        readN(*fa, "masseter", q.masseter);
        readN(*fa, "orbicularisOris", q.orbicularisOris);
        readN(*fa, "mentalis", q.mentalis);
        readN(*fa, "depressorAnguliOris", q.depressorAnguliOris);
        readN(*fa, "nasalis", q.nasalis);
        readN(*fa, "platysma", q.platysma);
        readN(*fa, "blinkLeft", q.blinkLeft);
        readN(*fa, "blinkRight", q.blinkRight);
        readN(*fa, "jawOpen", q.jawOpen);
        readN(*fa, "squint", q.squint);
        readN(*fa, "speak", q.speak);
        readN(*fa, "chew", q.chew);
    }
    readHand(node, "leftHand", loaded.leftHand);
    readHand(node, "rightHand", loaded.rightHand);
    readFoot(node, "leftFoot", loaded.leftFoot);
    readFoot(node, "rightFoot", loaded.rightFoot);
    if (const geojson::Value* po = documentJsonMember(node, "posture");
        po && po->isObject()) {
        auto& q = loaded.posture;
        readN(*po, "forwardHeadDeg", q.forwardHeadDeg);
        readN(*po, "roundedShouldersDeg", q.roundedShouldersDeg);
        readN(*po, "thoracicKyphosisDeg", q.thoracicKyphosisDeg);
        readN(*po, "lumbarLordosisDeg", q.lumbarLordosisDeg);
        readN(*po, "pelvicTiltDeg", q.pelvicTiltDeg);
        readN(*po, "kneeValgusDeg", q.kneeValgusDeg);
        readN(*po, "footRotationDeg", q.footRotationDeg);
        readN(*po, "shoulderDropAsymmetryDeg", q.shoulderDropAsymmetryDeg);
    }
    auto readMap = [&](const char* key, std::map<std::string, float>& map) {
        const geojson::Value* obj = documentJsonMember(node, key);
        if (!obj || !obj->isObject()) return;
        for (const auto& [id, value] : obj->object) {
            if (value.type == geojson::Value::Type::Number)
                map[id] = static_cast<float>(value.number);
        }
    };
    readMap("muscleVolumeOverrides", loaded.muscleVolumeOverrides);
    readMap("muscleRadiusOverrides", loaded.muscleRadiusOverrides);
    readMap("muscleContractionOverrides", loaded.muscleContractionOverrides);
    readN(node, "muscleTone", loaded.muscleTone);
    readN(node, "restingMuscleActivation", loaded.restingMuscleActivation);
    readN(node, "breathingRateHz", loaded.breathingRateHz);
    readN(node, "breathingAmplitude", loaded.breathingAmplitude);
    readN(node, "heartbeatRateHz", loaded.heartbeatRateHz);
    readN(node, "heartbeatAmplitude", loaded.heartbeatAmplitude);
    readN(node, "posturalSwayAmplitude", loaded.posturalSwayAmplitude);
    readB(node, "microMotionEnabled", loaded.microMotionEnabled);
    std::string modeKey;
    CharacterVisualizationMode mode;
    if (readS(node, "visualizationMode", modeKey) &&
        characterVisualizationModeFromKey(modeKey.c_str(), mode))
        loaded.visualizationMode = mode;
    float maskValue = 0.0f;
    if (readN(node, "visibleLayerMask", maskValue) && maskValue >= 0.0f)
        loaded.visibleLayerMask = static_cast<uint32_t>(maskValue) &
                                  kAllAnatomicalLayersMask;
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

uint64_t CharacterAnatomyProfile::contentHash() const {
    const geojson::Value json = toJson();
    const uint64_t base = documentJsonHash(json);
    return base ^ (static_cast<uint64_t>(base >> 32u) * 0x9e3779b97f4a7c15ull);
}
