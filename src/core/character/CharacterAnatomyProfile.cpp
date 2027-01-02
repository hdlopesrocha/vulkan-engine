#include "src/core/character/CharacterAnatomyProfile.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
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

double canonicalNumber(float value) {
    // Normalize negative zero so semantically equal profiles serialize and hash
    // identically.
    return value == 0.0f ? 0.0 : static_cast<double>(value);
}

void setN(geojson::Value& o, const char* key, float value) {
    documentJsonSetMember(o, key, num(canonicalNumber(value)));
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
    setN(o, "nailTransverseCurvature", hand.nailTransverseCurvature);
    setN(o, "nailLongitudinalCurvature", hand.nailLongitudinalCurvature);
    setN(o, "nailThickness", hand.nailThickness);
    setN(o, "nailFreeEdge", hand.nailFreeEdge);
    setN(o, "nailRoughness", hand.nailRoughness);
    setN(o, "nailLunulaVisibility", hand.nailLunulaVisibility);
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
    readN(*o, "nailTransverseCurvature", hand.nailTransverseCurvature);
    readN(*o, "nailLongitudinalCurvature", hand.nailLongitudinalCurvature);
    readN(*o, "nailThickness", hand.nailThickness);
    readN(*o, "nailFreeEdge", hand.nailFreeEdge);
    readN(*o, "nailRoughness", hand.nailRoughness);
    readN(*o, "nailLunulaVisibility", hand.nailLunulaVisibility);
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
    setN(o, "nailTransverseCurvature", foot.nailTransverseCurvature);
    setN(o, "nailLongitudinalCurvature", foot.nailLongitudinalCurvature);
    setN(o, "nailThickness", foot.nailThickness);
    setN(o, "nailFreeEdge", foot.nailFreeEdge);
    setN(o, "nailRoughness", foot.nailRoughness);
    setN(o, "nailLunulaVisibility", foot.nailLunulaVisibility);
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
    readN(*o, "nailTransverseCurvature", foot.nailTransverseCurvature);
    readN(*o, "nailLongitudinalCurvature", foot.nailLongitudinalCurvature);
    readN(*o, "nailThickness", foot.nailThickness);
    readN(*o, "nailFreeEdge", foot.nailFreeEdge);
    readN(*o, "nailRoughness", foot.nailRoughness);
    readN(*o, "nailLunulaVisibility", foot.nailLunulaVisibility);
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

void writeSkinRegionModifiers(geojson::Value& o,
                              const SkinRegionModifiers& m) {
    setN(o, "elasticity", m.elasticity);
    setN(o, "tension", m.tension);
    setN(o, "roughness", m.roughness);
    setN(o, "pore", m.pore);
    setN(o, "wrinkle", m.wrinkle);
    setN(o, "sss", m.sss);
    setN(o, "oiliness", m.oiliness);
    setN(o, "melanin", m.melanin);
    setN(o, "thickness", m.thickness);
    setN(o, "poreFrequency", m.poreFrequency);
    setN(o, "poreIntensity", m.poreIntensity);
    setN(o, "microNormal", m.microNormal);
    setN(o, "fineDetail", m.fineDetail);
    setN(o, "macroColour", m.macroColour);
    setN(o, "follicle", m.follicle);
    setN(o, "freckle", m.freckle);
    setN(o, "eumelanin", m.eumelanin);
    setN(o, "pheomelanin", m.pheomelanin);
    setN(o, "oxyHaemoglobin", m.oxyHaemoglobin);
    setN(o, "deoxyHaemoglobin", m.deoxyHaemoglobin);
    setN(o, "carotenoid", m.carotenoid);
}

void readSkinRegionModifiers(const geojson::Value& o,
                             SkinRegionModifiers& m) {
    readN(o, "elasticity", m.elasticity);
    readN(o, "tension", m.tension);
    readN(o, "roughness", m.roughness);
    readN(o, "pore", m.pore);
    readN(o, "wrinkle", m.wrinkle);
    readN(o, "sss", m.sss);
    readN(o, "oiliness", m.oiliness);
    readN(o, "melanin", m.melanin);
    readN(o, "thickness", m.thickness);
    readN(o, "poreFrequency", m.poreFrequency);
    readN(o, "poreIntensity", m.poreIntensity);
    readN(o, "microNormal", m.microNormal);
    readN(o, "fineDetail", m.fineDetail);
    readN(o, "macroColour", m.macroColour);
    readN(o, "follicle", m.follicle);
    readN(o, "freckle", m.freckle);
    readN(o, "eumelanin", m.eumelanin);
    readN(o, "pheomelanin", m.pheomelanin);
    readN(o, "oxyHaemoglobin", m.oxyHaemoglobin);
    readN(o, "deoxyHaemoglobin", m.deoxyHaemoglobin);
    readN(o, "carotenoid", m.carotenoid);
}

}  // namespace

CharacterAnatomyProfile::CharacterAnatomyProfile() = default;

CharacterAnatomyProfile CharacterAnatomyProfile::defaultHuman() {
    CharacterAnatomyProfile profile;
    profile.schemaVersion = CharacterAnatomySchema::kCurrentVersion;
    profile.bodyType = BodyTypePreset::Average;
    profile.proportions.applyBodyType(BodyTypePreset::Average);
    profile.fat.applyPreset(BodyTypePreset::Average);
    profile.skin = SkinParameters{};
    profile.hair = HairBiologyProfile{};
    profile.face = FacialParameters{};
    profile.leftHand = HandParameters{};
    profile.rightHand = HandParameters{};
    profile.leftFoot = FootParameters{};
    profile.rightFoot = FootParameters{};
    profile.posture = PostureParameters{};
    profile.skeletal = SkeletalMorphology{};
    profile.skeletal.applyPreset(SkeletalProfilePreset::Custom);
    profile.dental = CharacterDentalProfile{};
    profile.biomechanics = CharacterBiomechanicsProfile{};
    profile.movement = CharacterMovementProfile{};
    profile.interaction = CharacterInteractionProfile{};
    return profile;
}

void CharacterAnatomyProfile::applyBodyType(BodyTypePreset preset) {
    bodyType = preset;
    proportions.applyBodyType(preset);
    fat.applyPreset(preset);
    sanitize();
}

void CharacterAnatomyProfile::applySkeletalPreset(SkeletalProfilePreset preset) {
    skeletal.applyPreset(preset);
    proportions.height = skeletalProfileReferenceStatureMeters(preset);
    dental.sanitize();
    sanitize();
}

void CharacterAnatomyProfile::sanitize() {
    // Schema upgrade is an explicit migration step (CharacterAnatomySchema),
    // never an implicit side effect of sanitization.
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
    morphology.sanitize();
    skeletal.sanitize();
    dental.sanitize();
    biomechanics.sanitize();
    cardiopulmonary.sanitize();
    digestive.sanitize();
    movement.sanitize();
    interaction.sanitize();
    social.sanitize();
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
    muscleBellyLengthScale =
        clampFinite(muscleBellyLengthScale, 0.75f, 1.30f, 1.0f);
    musclePennationScale =
        clampFinite(musclePennationScale, 0.50f, 1.50f, 1.0f);
    muscleSkinInfluence =
        clampFinite(muscleSkinInfluence, 0.0f, 1.50f, 1.0f);
    breathingRateHz = clampFinite(breathingRateHz, 0.02f, 2.0f, 0.25f);
    breathingAmplitude = clampFinite(breathingAmplitude, 0.0f, 2.0f, 0.6f);
    heartbeatRateHz = clampFinite(heartbeatRateHz, 0.2f, 4.0f, 1.2f);
    heartbeatAmplitude = clampFinite(heartbeatAmplitude, 0.0f, 1.0f, 0.15f);
    posturalSwayAmplitude =
        clampFinite(posturalSwayAmplitude, 0.0f, 1.0f, 0.25f);
    anatomyDetail = clampFinite(anatomyDetail, 0.25f, 1.0f, 1.0f);
    if (static_cast<uint32_t>(visualizationMode) >=
        kCharacterVisualizationModeCount)
        visualizationMode = CharacterVisualizationMode::Complete;
    visibleLayerMask &= kAllAnatomicalLayersMask;
    variation.sanitize();
}

bool CharacterAnatomyProfile::validate(std::string* error) const {
    CharacterAnatomyProfile copy = *this;
    copy.sanitize();
    auto eq = [](float a, float b) { return std::abs(a - b) < 1.0e-4f; };
    if (schemaVersion != CharacterAnatomySchema::kCurrentVersion) {
        if (error) {
            *error = "anatomy profile schemaVersion " +
                     std::to_string(schemaVersion) +
                     " is not current (expected " +
                     std::to_string(CharacterAnatomySchema::kCurrentVersion) +
                     "); migrate before validation";
        }
        return false;
    }
    if (!variation.valid(error)) return false;
    if (!(copy.variation == variation)) {
        if (error) *error = "variation metadata out of range";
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
    if (!morphology.valid()) {
        if (error) *error = "morphology parameters out of range";
        return false;
    }
    if (!skeletal.valid()) {
        if (error) *error = "skeletal morphology parameters out of range";
        return false;
    }
    if (!dental.valid()) {
        if (error) *error = "dental profile parameters out of range";
        return false;
    }
    if (!biomechanics.valid()) {
        if (error) *error = "biomechanics parameters out of range";
        return false;
    }
    if (!cardiopulmonary.valid()) {
        if (error) *error = "cardiopulmonary parameters out of range";
        return false;
    }
    if (!movement.valid()) {
        if (error) *error = "movement parameters out of range";
        return false;
    }
    if (!interaction.valid()) {
        if (error) *error = "interaction parameters out of range";
        return false;
    }
    if (!social.valid()) {
        if (error) *error = "social parameters out of range";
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
        !eq(copy.muscleBellyLengthScale, muscleBellyLengthScale) ||
        !eq(copy.musclePennationScale, musclePennationScale) ||
        !eq(copy.muscleSkinInfluence, muscleSkinInfluence) ||
        !eq(copy.breathingRateHz, breathingRateHz) ||
        !eq(copy.breathingAmplitude, breathingAmplitude) ||
        !eq(copy.heartbeatRateHz, heartbeatRateHz) ||
        !eq(copy.heartbeatAmplitude, heartbeatAmplitude) ||
        !eq(copy.posturalSwayAmplitude, posturalSwayAmplitude) ||
        !eq(copy.anatomyDetail, anatomyDetail) ||
        copy.microMotionEnabled != microMotionEnabled) {
        if (error) *error = "micro-motion parameters out of range";
        return false;
    }
    if (static_cast<uint32_t>(visualizationMode) >=
        kCharacterVisualizationModeCount) {
        if (error) *error = "invalid visualization mode";
        return false;
    }
    if (!(copy.cardiopulmonary == cardiopulmonary)) {
        if (error) *error = "cardiopulmonary parameters out of range";
        return false;
    }
    if (!(copy.digestive == digestive)) {
        if (error) *error = "digestive parameters out of range";
        return false;
    }
    if (isolatedConnectiveStructure.size() > 160u) {
        if (error) *error = "isolated connective structure id too long";
        return false;
    }
    if (isolatedCardiopulmonaryStructure.size() > 160u) {
        if (error) *error = "isolated cardiopulmonary structure id too long";
        return false;
    }
    if (isolatedDigestiveStructure.size() > 160u) {
        if (error) *error = "isolated digestive structure id too long";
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
    const uint64_t bit = anatomicalLayerBit(layer);
    if (visible)
        visibleLayerMask |= bit;
    else
        visibleLayerMask &= ~bit;
    visibleLayerMask &= kAllAnatomicalLayersMask;
}

uint64_t CharacterAnatomyProfile::effectiveLayerMask() const {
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
    setN(f, "deepSubcutaneous", fat.deepSubcutaneous);
    setN(f, "superficialFraction", fat.superficialFraction);
    setN(f, "septaDensity", fat.septaDensity);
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
    geojson::Value pig = object();
    setB(pig, "useChromophoreModel",
         skin.pigmentation.useChromophoreModel);
    setN(pig, "eumelanin", skin.pigmentation.eumelanin);
    setN(pig, "pheomelanin", skin.pigmentation.pheomelanin);
    setN(pig, "oxyHaemoglobin", skin.pigmentation.oxyHaemoglobin);
    setN(pig, "deoxyHaemoglobin", skin.pigmentation.deoxyHaemoglobin);
    setN(pig, "carotenoid", skin.pigmentation.carotenoid);
    documentJsonSetMember(s, "pigmentation", std::move(pig));
    setN(s, "poreFrequency", skin.poreFrequency);
    setN(s, "poreIntensity", skin.poreIntensity);
    setN(s, "microNormalStrength", skin.microNormalStrength);
    setN(s, "fineDetailScale", skin.fineDetailScale);
    setN(s, "macroColourVariation", skin.macroColourVariation);
    setN(s, "follicleIntensity", skin.follicleIntensity);
    setN(s, "freckleIntensity", skin.freckleIntensity);
    setN(s, "stratumBasaleFraction", skin.stratumBasaleFraction);
    setN(s, "stratumSpinosumFraction", skin.stratumSpinosumFraction);
    setN(s, "stratumGranulosumFraction", skin.stratumGranulosumFraction);
    setN(s, "stratumCorneumFraction", skin.stratumCorneumFraction);
    setN(s, "lucidumThicknessMm", skin.lucidumThicknessMm);
    setN(s, "papillaryDermisFraction", skin.papillaryDermisFraction);
    setN(s, "hairFollicleDensity", skin.hairFollicleDensity);
    setN(s, "sebaceousGlandDensity", skin.sebaceousGlandDensity);
    setN(s, "eccrineGlandDensity", skin.eccrineGlandDensity);
    setN(s, "apocrineGlandDensity", skin.apocrineGlandDensity);
    // Canonical identifier-keyed region map ordered lexicographically by
    // stable region id; enum ordinals are not persisted in the new format.
    geojson::Value sregions = object();
    for (CharacterRegion region :
         CharacterAnatomySchema::canonicalRegionOrder()) {
        geojson::Value ro = object();
        writeSkinRegionModifiers(
            ro, skin.region[static_cast<size_t>(region)]);
        documentJsonSetMember(sregions, characterRegionId(region),
                              std::move(ro));
    }
    documentJsonSetMember(s, "regions", std::move(sregions));
    documentJsonSetMember(out, "skin", std::move(s));
    documentJsonSetMember(out, "hair", hair.toJson());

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
    setN(fa, "browProminence", face.browProminence);
    setN(fa, "eyeDepth", face.eyeDepth);
    setN(fa, "upperEyelashDensity", face.upperEyelashDensity);
    setN(fa, "lowerEyelashDensity", face.lowerEyelashDensity);
    setN(fa, "eyelashLength", face.eyelashLength);
    setN(fa, "eyelashThickness", face.eyelashThickness);
    setN(fa, "eyelashCurvature", face.eyelashCurvature);
    setN(fa, "eyelashVariation", face.eyelashVariation);
    setN(fa, "eyelidFoldProminence", face.eyelidFoldProminence);
    setN(fa, "eyelidMarginDefinition", face.eyelidMarginDefinition);
    setN(fa, "tearlineAppearance", face.tearlineAppearance);
    setN(fa, "noseBridgeHeight", face.noseBridgeHeight);
    setN(fa, "noseBridgeWidth", face.noseBridgeWidth);
    setN(fa, "noseTipProjection", face.noseTipProjection);
    setN(fa, "noseTipWidth", face.noseTipWidth);
    setN(fa, "noseTipRotationDeg", face.noseTipRotationDeg);
    setN(fa, "noseTipShape", face.noseTipShape);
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
    setN(fa, "chinWidth", face.chinWidth);
    setN(fa, "faceWidth", face.faceWidth);
    setN(fa, "faceHeight", face.faceHeight);
    setN(fa, "foreheadHeight", face.foreheadHeight);
    setN(fa, "cheekboneProminence", face.cheekboneProminence);
    setN(fa, "cheekFullness", face.cheekFullness);
    setN(fa, "earSize", face.earSize);
    setN(fa, "earRotationDeg", face.earRotationDeg);
    setN(fa, "earPosition", face.earPosition);
    setN(fa, "earProjection", face.earProjection);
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
    setN(fa, "speechLipContact", face.speechLipContact);
    setN(fa, "speechLabiodental", face.speechLabiodental);
    setN(fa, "speechTongueHeight", face.speechTongueHeight);
    setN(fa, "speechTongueTip", face.speechTongueTip);
    setN(fa, "speechTongueRetract", face.speechTongueRetract);
    setN(fa, "speechTongueExtension", face.speechTongueExtension);
    setN(fa, "speechTeethVisible", face.speechTeethVisible);
    geojson::Value actions = object();
    for (size_t i = 0; i < kFacialActionCount; ++i) {
        const auto action = static_cast<FacialAction>(i);
        setN(actions, facialActionKey(action), face.facialAction(action));
    }
    documentJsonSetMember(fa, "actions", std::move(actions));
    documentJsonSetMember(out, "face", std::move(fa));

    writeHand(out, "leftHand", leftHand);
    writeHand(out, "rightHand", rightHand);
    writeFoot(out, "leftFoot", leftFoot);
    writeFoot(out, "rightFoot", rightFoot);

    geojson::Value mo = object();
    setN(mo, "surfaceBlendScale", morphology.surfaceBlendScale);
    setN(mo, "surfaceContinuity", morphology.surfaceContinuity);
    setN(mo, "torsoVolume", morphology.torsoVolume);
    setN(mo, "shoulderMorphology", morphology.shoulderMorphology);
    setN(mo, "limbVolume", morphology.limbVolume);
    setN(mo, "jointDefinition", morphology.jointDefinition);
    setN(mo, "facialSoftness", morphology.facialSoftness);
    setN(mo, "handVolume", morphology.handVolume);
    setN(mo, "footVolume", morphology.footVolume);
    documentJsonSetMember(out, "morphology", std::move(mo));

    geojson::Value sk = object();
    setS(sk, "preset", skeletalProfilePresetKey(skeletal.preset));
    setN(sk, "robusticity", skeletal.robusticity);
    setN(sk, "shoulderBreadthScale", skeletal.shoulderBreadthScale);
    setN(sk, "clavicleLengthScale", skeletal.clavicleLengthScale);
    setN(sk, "thoracicWidthScale", skeletal.thoracicWidthScale);
    setN(sk, "thoracicDepthScale", skeletal.thoracicDepthScale);
    setN(sk, "ribcageLengthScale", skeletal.ribcageLengthScale);
    setN(sk, "humerusLengthScale", skeletal.humerusLengthScale);
    setN(sk, "forearmLengthScale", skeletal.forearmLengthScale);
    setN(sk, "handLengthScale", skeletal.handLengthScale);
    setN(sk, "femurLengthScale", skeletal.femurLengthScale);
    setN(sk, "tibiaLengthScale", skeletal.tibiaLengthScale);
    setN(sk, "footLengthScale", skeletal.footLengthScale);
    setN(sk, "pelvicWidthScale", skeletal.pelvicWidthScale);
    setN(sk, "pelvicDepthScale", skeletal.pelvicDepthScale);
    setN(sk, "pelvicInletApScale", skeletal.pelvicInletApScale);
    setN(sk, "pelvicInletTransverseScale", skeletal.pelvicInletTransverseScale);
    setN(sk, "subpubicAngleDeg", skeletal.subpubicAngleDeg);
    setN(sk, "iliacFlareDeg", skeletal.iliacFlareDeg);
    setN(sk, "sacrumWidthScale", skeletal.sacrumWidthScale);
    setN(sk, "sacrumLengthScale", skeletal.sacrumLengthScale);
    setN(sk, "sacrumTiltDeg", skeletal.sacrumTiltDeg);
    setN(sk, "ischialTuberositySpacingScale",
         skeletal.ischialTuberositySpacingScale);
    setN(sk, "acetabularSpacingScale", skeletal.acetabularSpacingScale);
    setN(sk, "acetabularAnteversionDeg", skeletal.acetabularAnteversionDeg);
    setN(sk, "femoralNeckAngleDeg", skeletal.femoralNeckAngleDeg);
    setN(sk, "femoralHeadScale", skeletal.femoralHeadScale);
    setN(sk, "cranialLengthScale", skeletal.cranialLengthScale);
    setN(sk, "cranialWidthScale", skeletal.cranialWidthScale);
    setN(sk, "cranialHeightScale", skeletal.cranialHeightScale);
    setN(sk, "facialWidthScale", skeletal.facialWidthScale);
    setN(sk, "facialHeightScale", skeletal.facialHeightScale);
    setN(sk, "foreheadSlopeDeg", skeletal.foreheadSlopeDeg);
    setN(sk, "browRidgeScale", skeletal.browRidgeScale);
    setN(sk, "chinProjectionScale", skeletal.chinProjectionScale);
    setN(sk, "brainLengthScale", skeletal.brainLengthScale);
    setN(sk, "brainWidthScale", skeletal.brainWidthScale);
    setN(sk, "brainHeightScale", skeletal.brainHeightScale);
    setN(sk, "brainVolumeScale", skeletal.brainVolumeScale);
    setN(sk, "asymmetry", skeletal.asymmetry);
    setN(sk, "ageYears", skeletal.ageYears);
    documentJsonSetMember(sk, "variationSeed",
                          num(static_cast<double>(skeletal.variationSeed)));
    documentJsonSetMember(out, "skeletal", std::move(sk));

    geojson::Value de = object();
    setB(de, "permanentDentition", dental.permanentDentition);
    setB(de, "primaryDentition", dental.primaryDentition);
    setB(de, "thirdMolarsPresent", dental.thirdMolarsPresent);
    documentJsonSetMember(
        de, "visibleTeethMask",
        num(static_cast<double>(dental.visibleTeethMask)));
    setN(de, "archWidthScale", dental.archWidthScale);
    setN(de, "toothSizeScale", dental.toothSizeScale);
    setN(de, "spacingScale", dental.spacingScale);
    setN(de, "rotationVariationDeg", dental.rotationVariationDeg);
    setN(de, "overjetMm", dental.overjetMm);
    setN(de, "overbiteMm", dental.overbiteMm);
    documentJsonSetMember(
        de, "variationSeed",
        num(static_cast<double>(dental.variationSeed)));
    documentJsonSetMember(out, "dental", std::move(de));

    geojson::Value bio = object();
    setN(bio, "poseActivationGain", biomechanics.poseActivationGain);
    setN(bio, "antagonistCoContraction",
         biomechanics.antagonistCoContraction);
    setN(bio, "softTissueCompliance", biomechanics.softTissueCompliance);
    setN(bio, "jointFoldStrength", biomechanics.jointFoldStrength);
    setN(bio, "skinTensionCoupling", biomechanics.skinTensionCoupling);
    setN(bio, "correctiveConstraintStrength",
         biomechanics.correctiveConstraintStrength);
    setB(bio, "automaticActivationEnabled",
         biomechanics.automaticActivationEnabled);
    setB(bio, "correctiveConstraintsEnabled",
         biomechanics.correctiveConstraintsEnabled);
    setB(bio, "articulationCouplingEnabled",
         biomechanics.articulationCouplingEnabled);
    documentJsonSetMember(out, "biomechanics", std::move(bio));

    geojson::Value cp = object();
    setB(cp, "cardiacAnimationEnabled", cardiopulmonary.cardiacAnimationEnabled);
    setB(cp, "respiratoryAnimationEnabled", cardiopulmonary.respiratoryAnimationEnabled);
    setB(cp, "circulationFlowEnabled", cardiopulmonary.circulationFlowEnabled);
    setN(cp, "cardiacPhaseOffset", cardiopulmonary.cardiacPhaseOffset);
    setN(cp, "respiratoryPhaseOffset", cardiopulmonary.respiratoryPhaseOffset);
    setN(cp, "cardiacContractionScale", cardiopulmonary.cardiacContractionScale);
    setN(cp, "respiratoryExpansionScale", cardiopulmonary.respiratoryExpansionScale);
    setN(cp, "valveExcursionScale", cardiopulmonary.valveExcursionScale);
    setN(cp, "flowSpeed", cardiopulmonary.flowSpeed);
    setN(cp, "flowPulseDensity", cardiopulmonary.flowPulseDensity);
    setN(cp, "alveolarLod", cardiopulmonary.alveolarLod);
    documentJsonSetMember(out, "cardiopulmonary", std::move(cp));

    geojson::Value dg = object();
    setB(dg, "processAnimationEnabled", digestive.processAnimationEnabled);
    setB(dg, "oralStageEnabled", digestive.oralStageEnabled);
    setB(dg, "esophagealStageEnabled", digestive.esophagealStageEnabled);
    setB(dg, "gastricStageEnabled", digestive.gastricStageEnabled);
    setB(dg, "intestinalStageEnabled", digestive.intestinalStageEnabled);
    setB(dg, "colonicStageEnabled", digestive.colonicStageEnabled);
    setB(dg, "biliaryStageEnabled", digestive.biliaryStageEnabled);
    setN(dg, "processSpeed", digestive.processSpeed);
    setN(dg, "processPhase", digestive.processPhase);
    setN(dg, "detailLod", digestive.detailLod);
    setN(dg, "distensionScale", digestive.distensionScale);
    documentJsonSetMember(out, "digestive", std::move(dg));

    geojson::Value move = object();
    setN(move, "walkSpeed", movement.walkSpeed);
    setN(move, "runSpeed", movement.runSpeed);
    setN(move, "cadenceScale", movement.cadenceScale);
    setN(move, "stepLengthScale", movement.stepLengthScale);
    setN(move, "stepWidth", movement.stepWidth);
    setN(move, "armSwingAmplitude", movement.armSwingAmplitude);
    setN(move, "pelvicMotion", movement.pelvicMotion);
    setN(move, "trunkInclinationDeg", movement.trunkInclinationDeg);
    setN(move, "headStabilization", movement.headStabilization);
    setN(move, "posturalCorrection", movement.posturalCorrection);
    setN(move, "movementVariation", movement.movementVariation);
    documentJsonSetMember(
        move, "variationSeed",
        num(static_cast<double>(movement.variationSeed)));
    setN(move, "footClearance", movement.footClearance);
    setN(move, "footContactMargin", movement.footContactMargin);
    setN(move, "groundAlignment", movement.groundAlignment);
    documentJsonSetMember(out, "movement", std::move(move));

    geojson::Value interactionJson = object();
    setN(interactionJson, "reachScale", interaction.reachScale);
    setN(interactionJson, "torsoAssist", interaction.torsoAssist);
    setN(interactionJson, "gripStrength", interaction.gripStrength);
    setN(interactionJson, "interactionStrength",
         interaction.interactionStrength);
    setN(interactionJson, "objectMassScale", interaction.objectMassScale);
    setN(interactionJson, "contactMargin", interaction.contactMargin);
    setN(interactionJson, "surfaceFriction", interaction.surfaceFriction);
    setN(interactionJson, "releaseSmoothing",
         interaction.releaseSmoothing);
    documentJsonSetMember(out, "interaction", std::move(interactionJson));

    geojson::Value socialJson = object();
    setN(socialJson, "gazeFrequency", social.gazeFrequency);
    setN(socialJson, "gestureFrequency", social.gestureFrequency);
    setN(socialJson, "conversationalDistance",
         social.conversationalDistance);
    setN(socialJson, "personalSpace", social.personalSpace);
    setN(socialJson, "headMovement", social.headMovement);
    setN(socialJson, "posturalVariation", social.posturalVariation);
    setN(socialJson, "expressionIntensity", social.expressionIntensity);
    setN(socialJson, "responseTime", social.responseTime);
    setN(socialJson, "greetingEnthusiasm", social.greetingEnthusiasm);
    setN(socialJson, "eyeContactPreference", social.eyeContactPreference);
    setN(socialJson, "blinkRate", social.blinkRate);
    setN(socialJson, "approachSpeedScale", social.approachSpeedScale);
    setN(socialJson, "interruptionSensitivity",
         social.interruptionSensitivity);
    setN(socialJson, "variationSeed",
         static_cast<float>(social.variationSeed));
    setS(socialJson, "greetingStyle",
         characterSocialGreetingStyleKey(social.greetingStyle));
    documentJsonSetMember(out, "social", std::move(socialJson));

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
    setN(out, "muscleBellyLengthScale", muscleBellyLengthScale);
    setN(out, "musclePennationScale", musclePennationScale);
    setN(out, "muscleSkinInfluence", muscleSkinInfluence);
    setN(out, "breathingRateHz", breathingRateHz);
    setN(out, "breathingAmplitude", breathingAmplitude);
    setN(out, "heartbeatRateHz", heartbeatRateHz);
    setN(out, "heartbeatAmplitude", heartbeatAmplitude);
    setN(out, "posturalSwayAmplitude", posturalSwayAmplitude);
    setN(out, "anatomyDetail", anatomyDetail);
    setB(out, "microMotionEnabled", microMotionEnabled);
    setS(out, "visualizationMode",
         characterVisualizationModeKey(visualizationMode));
    // 64-bit layer masks exceed float64 integer precision once the layer
    // count passes 53; serialize as an exact decimal string (fromJson still
    // accepts legacy numeric masks for older documents).
    setS(out, "visibleLayerMask", std::to_string(visibleLayerMask).c_str());
    if (!isolatedConnectiveStructure.empty())
        setS(out, "isolatedConnectiveStructure", isolatedConnectiveStructure.c_str());
    if (!isolatedCardiopulmonaryStructure.empty())
        setS(out, "isolatedCardiopulmonaryStructure",
             isolatedCardiopulmonaryStructure.c_str());
    if (!isolatedDigestiveStructure.empty())
        setS(out, "isolatedDigestiveStructure",
             isolatedDigestiveStructure.c_str());
    documentJsonSetMember(out, "generation", variation.toJson());
    return out;
}

bool CharacterAnatomyProfile::fromJson(const geojson::Value& input,
                                       std::string* error) {
    if (!input.isObject()) {
        if (error) *error = "anatomy profile must be a JSON object";
        return false;
    }
    // Migrate historical JSON to the current schema before interpreting any
    // fields. Unsupported/future versions fail here without touching *this.
    geojson::Value migrated;
    if (!CharacterAnatomySchema::migrateToCurrent(input, migrated, error))
        return false;
    const geojson::Value& node = migrated;
    CharacterAnatomyProfile loaded = defaultHuman();
    loaded.schemaVersion = CharacterAnatomySchema::kCurrentVersion;
    if (const geojson::Value* generation =
            documentJsonMember(node, "generation")) {
        if (!loaded.variation.fromJson(*generation, error)) return false;
    }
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
        readN(*f, "deepSubcutaneous", q.deepSubcutaneous);
        readN(*f, "superficialFraction", q.superficialFraction);
        readN(*f, "septaDensity", q.septaDensity);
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
        if (const geojson::Value* pig = documentJsonMember(*s, "pigmentation");
            pig && pig->isObject()) {
            readB(*pig, "useChromophoreModel",
                  q.pigmentation.useChromophoreModel);
            readN(*pig, "eumelanin", q.pigmentation.eumelanin);
            readN(*pig, "pheomelanin", q.pigmentation.pheomelanin);
            readN(*pig, "oxyHaemoglobin", q.pigmentation.oxyHaemoglobin);
            readN(*pig, "deoxyHaemoglobin", q.pigmentation.deoxyHaemoglobin);
            readN(*pig, "carotenoid", q.pigmentation.carotenoid);
        }
        readN(*s, "poreFrequency", q.poreFrequency);
        readN(*s, "poreIntensity", q.poreIntensity);
        readN(*s, "microNormalStrength", q.microNormalStrength);
        readN(*s, "fineDetailScale", q.fineDetailScale);
        readN(*s, "macroColourVariation", q.macroColourVariation);
        readN(*s, "follicleIntensity", q.follicleIntensity);
        readN(*s, "freckleIntensity", q.freckleIntensity);
        readN(*s, "stratumBasaleFraction", q.stratumBasaleFraction);
        readN(*s, "stratumSpinosumFraction", q.stratumSpinosumFraction);
        readN(*s, "stratumGranulosumFraction", q.stratumGranulosumFraction);
        readN(*s, "stratumCorneumFraction", q.stratumCorneumFraction);
        readN(*s, "lucidumThicknessMm", q.lucidumThicknessMm);
        readN(*s, "papillaryDermisFraction", q.papillaryDermisFraction);
        readN(*s, "hairFollicleDensity", q.hairFollicleDensity);
        readN(*s, "sebaceousGlandDensity", q.sebaceousGlandDensity);
        readN(*s, "eccrineGlandDensity", q.eccrineGlandDensity);
        readN(*s, "apocrineGlandDensity", q.apocrineGlandDensity);
        if (const geojson::Value* regions = documentJsonMember(*s, "regions");
            regions && regions->isObject()) {
            for (const auto& [regionId, ro] : regions->object) {
                if (!ro.isObject()) continue;
                CharacterRegion region;
                if (!characterRegionFromId(regionId.c_str(), region))
                    continue;
                SkinRegionModifiers& m =
                    q.region[static_cast<size_t>(region)];
                readSkinRegionModifiers(ro, m);
            }
        }
    }
    if (const geojson::Value* ha = documentJsonMember(node, "hair")) {
        if (!loaded.hair.fromJson(*ha, error)) return false;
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
        readN(*fa, "browProminence", q.browProminence);
        readN(*fa, "eyeDepth", q.eyeDepth);
        readN(*fa, "upperEyelashDensity", q.upperEyelashDensity);
        readN(*fa, "lowerEyelashDensity", q.lowerEyelashDensity);
        readN(*fa, "eyelashLength", q.eyelashLength);
        readN(*fa, "eyelashThickness", q.eyelashThickness);
        readN(*fa, "eyelashCurvature", q.eyelashCurvature);
        readN(*fa, "eyelashVariation", q.eyelashVariation);
        readN(*fa, "eyelidFoldProminence", q.eyelidFoldProminence);
        readN(*fa, "eyelidMarginDefinition", q.eyelidMarginDefinition);
        readN(*fa, "tearlineAppearance", q.tearlineAppearance);
        readN(*fa, "noseBridgeHeight", q.noseBridgeHeight);
        readN(*fa, "noseBridgeWidth", q.noseBridgeWidth);
        readN(*fa, "noseTipProjection", q.noseTipProjection);
        readN(*fa, "noseTipWidth", q.noseTipWidth);
        readN(*fa, "noseTipRotationDeg", q.noseTipRotationDeg);
        readN(*fa, "noseTipShape", q.noseTipShape);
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
        readN(*fa, "chinWidth", q.chinWidth);
        readN(*fa, "faceWidth", q.faceWidth);
        readN(*fa, "faceHeight", q.faceHeight);
        readN(*fa, "foreheadHeight", q.foreheadHeight);
        readN(*fa, "cheekboneProminence", q.cheekboneProminence);
        readN(*fa, "cheekFullness", q.cheekFullness);
        readN(*fa, "earSize", q.earSize);
        readN(*fa, "earRotationDeg", q.earRotationDeg);
        readN(*fa, "earPosition", q.earPosition);
        readN(*fa, "earProjection", q.earProjection);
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
        readN(*fa, "speechLipContact", q.speechLipContact);
        readN(*fa, "speechLabiodental", q.speechLabiodental);
        readN(*fa, "speechTongueHeight", q.speechTongueHeight);
        readN(*fa, "speechTongueTip", q.speechTongueTip);
        readN(*fa, "speechTongueRetract", q.speechTongueRetract);
        readN(*fa, "speechTongueExtension", q.speechTongueExtension);
        readN(*fa, "speechTeethVisible", q.speechTeethVisible);
        if (const geojson::Value* actions =
                documentJsonMember(*fa, "actions");
            actions && actions->isObject()) {
            for (size_t i = 0; i < kFacialActionCount; ++i) {
                const auto action = static_cast<FacialAction>(i);
                readN(*actions, facialActionKey(action), q.facialActions[i]);
            }
        }
    }
    readHand(node, "leftHand", loaded.leftHand);
    readHand(node, "rightHand", loaded.rightHand);
    readFoot(node, "leftFoot", loaded.leftFoot);
    readFoot(node, "rightFoot", loaded.rightFoot);
    if (const geojson::Value* bio = documentJsonMember(node, "biomechanics");
        bio && bio->isObject()) {
        auto& b = loaded.biomechanics;
        readN(*bio, "poseActivationGain", b.poseActivationGain);
        readN(*bio, "antagonistCoContraction", b.antagonistCoContraction);
        readN(*bio, "softTissueCompliance", b.softTissueCompliance);
        readN(*bio, "jointFoldStrength", b.jointFoldStrength);
        readN(*bio, "skinTensionCoupling", b.skinTensionCoupling);
        readN(*bio, "correctiveConstraintStrength",
              b.correctiveConstraintStrength);
        readB(*bio, "automaticActivationEnabled",
              b.automaticActivationEnabled);
        readB(*bio, "correctiveConstraintsEnabled",
              b.correctiveConstraintsEnabled);
        readB(*bio, "articulationCouplingEnabled",
              b.articulationCouplingEnabled);
    }
    if (const geojson::Value* cp = documentJsonMember(node, "cardiopulmonary");
        cp && cp->isObject()) {
        auto& c = loaded.cardiopulmonary;
        readB(*cp, "cardiacAnimationEnabled", c.cardiacAnimationEnabled);
        readB(*cp, "respiratoryAnimationEnabled", c.respiratoryAnimationEnabled);
        readB(*cp, "circulationFlowEnabled", c.circulationFlowEnabled);
        readN(*cp, "cardiacPhaseOffset", c.cardiacPhaseOffset);
        readN(*cp, "respiratoryPhaseOffset", c.respiratoryPhaseOffset);
        readN(*cp, "cardiacContractionScale", c.cardiacContractionScale);
        readN(*cp, "respiratoryExpansionScale", c.respiratoryExpansionScale);
        readN(*cp, "valveExcursionScale", c.valveExcursionScale);
        readN(*cp, "flowSpeed", c.flowSpeed);
        readN(*cp, "flowPulseDensity", c.flowPulseDensity);
        readN(*cp, "alveolarLod", c.alveolarLod);
    }
    if (const geojson::Value* dg = documentJsonMember(node, "digestive");
        dg && dg->isObject()) {
        auto& d = loaded.digestive;
        readB(*dg, "processAnimationEnabled", d.processAnimationEnabled);
        readB(*dg, "oralStageEnabled", d.oralStageEnabled);
        readB(*dg, "esophagealStageEnabled", d.esophagealStageEnabled);
        readB(*dg, "gastricStageEnabled", d.gastricStageEnabled);
        readB(*dg, "intestinalStageEnabled", d.intestinalStageEnabled);
        readB(*dg, "colonicStageEnabled", d.colonicStageEnabled);
        readB(*dg, "biliaryStageEnabled", d.biliaryStageEnabled);
        readN(*dg, "processSpeed", d.processSpeed);
        readN(*dg, "processPhase", d.processPhase);
        readN(*dg, "detailLod", d.detailLod);
        readN(*dg, "distensionScale", d.distensionScale);
    }
    if (const geojson::Value* move = documentJsonMember(node, "movement");
        move && move->isObject()) {
        auto& m = loaded.movement;
        readN(*move, "walkSpeed", m.walkSpeed);
        readN(*move, "runSpeed", m.runSpeed);
        readN(*move, "cadenceScale", m.cadenceScale);
        readN(*move, "stepLengthScale", m.stepLengthScale);
        readN(*move, "stepWidth", m.stepWidth);
        readN(*move, "armSwingAmplitude", m.armSwingAmplitude);
        readN(*move, "pelvicMotion", m.pelvicMotion);
        readN(*move, "trunkInclinationDeg", m.trunkInclinationDeg);
        readN(*move, "headStabilization", m.headStabilization);
        readN(*move, "posturalCorrection", m.posturalCorrection);
        readN(*move, "movementVariation", m.movementVariation);
        double seed = static_cast<double>(m.variationSeed);
        if (documentJsonReadNumber(*move, "variationSeed", seed)) {
            const double rounded = std::round(seed);
            if (std::isfinite(rounded) && rounded >= 0.0 &&
                rounded <= 4294967295.0)
                m.variationSeed = static_cast<uint32_t>(rounded);
        }
        readN(*move, "footClearance", m.footClearance);
        readN(*move, "footContactMargin", m.footContactMargin);
        readN(*move, "groundAlignment", m.groundAlignment);
    }
    if (const geojson::Value* inter =
            documentJsonMember(node, "interaction");
        inter && inter->isObject()) {
        auto& in = loaded.interaction;
        readN(*inter, "reachScale", in.reachScale);
        readN(*inter, "torsoAssist", in.torsoAssist);
        readN(*inter, "gripStrength", in.gripStrength);
        readN(*inter, "interactionStrength", in.interactionStrength);
        readN(*inter, "objectMassScale", in.objectMassScale);
        readN(*inter, "contactMargin", in.contactMargin);
        readN(*inter, "surfaceFriction", in.surfaceFriction);
        readN(*inter, "releaseSmoothing", in.releaseSmoothing);
    }
    if (const geojson::Value* soc = documentJsonMember(node, "social");
        soc && soc->isObject()) {
        auto& s = loaded.social;
        readN(*soc, "gazeFrequency", s.gazeFrequency);
        readN(*soc, "gestureFrequency", s.gestureFrequency);
        readN(*soc, "conversationalDistance", s.conversationalDistance);
        readN(*soc, "personalSpace", s.personalSpace);
        readN(*soc, "headMovement", s.headMovement);
        readN(*soc, "posturalVariation", s.posturalVariation);
        readN(*soc, "expressionIntensity", s.expressionIntensity);
        readN(*soc, "responseTime", s.responseTime);
        readN(*soc, "greetingEnthusiasm", s.greetingEnthusiasm);
        readN(*soc, "eyeContactPreference", s.eyeContactPreference);
        readN(*soc, "blinkRate", s.blinkRate);
        readN(*soc, "approachSpeedScale", s.approachSpeedScale);
        readN(*soc, "interruptionSensitivity", s.interruptionSensitivity);
        double seed = static_cast<double>(s.variationSeed);
        if (documentJsonReadNumber(*soc, "variationSeed", seed)) {
            const double rounded = std::round(seed);
            if (std::isfinite(rounded) && rounded >= 0.0 &&
                rounded <= 4294967295.0)
                s.variationSeed = static_cast<uint32_t>(rounded);
        }
        std::string styleKey;
        CharacterSocialGreetingStyle style;
        if (readS(*soc, "greetingStyle", styleKey) &&
            characterSocialGreetingStyleFromKey(styleKey.c_str(), style))
            s.greetingStyle = style;
    }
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
    if (const geojson::Value* mo = documentJsonMember(node, "morphology");
        mo && mo->isObject()) {
        auto& q = loaded.morphology;
        readN(*mo, "surfaceBlendScale", q.surfaceBlendScale);
        readN(*mo, "surfaceContinuity", q.surfaceContinuity);
        readN(*mo, "torsoVolume", q.torsoVolume);
        readN(*mo, "shoulderMorphology", q.shoulderMorphology);
        readN(*mo, "limbVolume", q.limbVolume);
        readN(*mo, "jointDefinition", q.jointDefinition);
        readN(*mo, "facialSoftness", q.facialSoftness);
        readN(*mo, "handVolume", q.handVolume);
        readN(*mo, "footVolume", q.footVolume);
    }
    if (const geojson::Value* sk = documentJsonMember(node, "skeletal");
        sk && sk->isObject()) {
        auto& q = loaded.skeletal;
        q.applyPreset(SkeletalProfilePreset::Custom);
        std::string presetKey;
        SkeletalProfilePreset presetValue;
        if (readS(*sk, "preset", presetKey) &&
            skeletalProfilePresetFromKey(presetKey.c_str(), presetValue)) {
            q.preset = presetValue;
            if (presetValue != SkeletalProfilePreset::Custom)
                q.applyPreset(presetValue);
        }
        readN(*sk, "robusticity", q.robusticity);
        readN(*sk, "shoulderBreadthScale", q.shoulderBreadthScale);
        readN(*sk, "clavicleLengthScale", q.clavicleLengthScale);
        readN(*sk, "thoracicWidthScale", q.thoracicWidthScale);
        readN(*sk, "thoracicDepthScale", q.thoracicDepthScale);
        readN(*sk, "ribcageLengthScale", q.ribcageLengthScale);
        readN(*sk, "humerusLengthScale", q.humerusLengthScale);
        readN(*sk, "forearmLengthScale", q.forearmLengthScale);
        readN(*sk, "handLengthScale", q.handLengthScale);
        readN(*sk, "femurLengthScale", q.femurLengthScale);
        readN(*sk, "tibiaLengthScale", q.tibiaLengthScale);
        readN(*sk, "footLengthScale", q.footLengthScale);
        readN(*sk, "pelvicWidthScale", q.pelvicWidthScale);
        readN(*sk, "pelvicDepthScale", q.pelvicDepthScale);
        readN(*sk, "pelvicInletApScale", q.pelvicInletApScale);
        readN(*sk, "pelvicInletTransverseScale",
              q.pelvicInletTransverseScale);
        readN(*sk, "subpubicAngleDeg", q.subpubicAngleDeg);
        readN(*sk, "iliacFlareDeg", q.iliacFlareDeg);
        readN(*sk, "sacrumWidthScale", q.sacrumWidthScale);
        readN(*sk, "sacrumLengthScale", q.sacrumLengthScale);
        readN(*sk, "sacrumTiltDeg", q.sacrumTiltDeg);
        readN(*sk, "ischialTuberositySpacingScale",
              q.ischialTuberositySpacingScale);
        readN(*sk, "acetabularSpacingScale", q.acetabularSpacingScale);
        readN(*sk, "acetabularAnteversionDeg", q.acetabularAnteversionDeg);
        readN(*sk, "femoralNeckAngleDeg", q.femoralNeckAngleDeg);
        readN(*sk, "femoralHeadScale", q.femoralHeadScale);
        readN(*sk, "cranialLengthScale", q.cranialLengthScale);
        readN(*sk, "cranialWidthScale", q.cranialWidthScale);
        readN(*sk, "cranialHeightScale", q.cranialHeightScale);
        readN(*sk, "facialWidthScale", q.facialWidthScale);
        readN(*sk, "facialHeightScale", q.facialHeightScale);
        readN(*sk, "foreheadSlopeDeg", q.foreheadSlopeDeg);
        readN(*sk, "browRidgeScale", q.browRidgeScale);
        readN(*sk, "chinProjectionScale", q.chinProjectionScale);
        readN(*sk, "brainLengthScale", q.brainLengthScale);
        readN(*sk, "brainWidthScale", q.brainWidthScale);
        readN(*sk, "brainHeightScale", q.brainHeightScale);
        readN(*sk, "brainVolumeScale", q.brainVolumeScale);
        readN(*sk, "asymmetry", q.asymmetry);
        readN(*sk, "ageYears", q.ageYears);
        double seed = static_cast<double>(q.variationSeed);
        if (documentJsonReadNumber(*sk, "variationSeed", seed)) {
            const double rounded = std::round(seed);
            if (std::isfinite(rounded) && rounded >= 0.0 &&
                rounded <= 4294967295.0)
                q.variationSeed = static_cast<uint32_t>(rounded);
        }
    }
    if (const geojson::Value* de = documentJsonMember(node, "dental");
        de && de->isObject()) {
        auto& q = loaded.dental;
        readB(*de, "permanentDentition", q.permanentDentition);
        readB(*de, "primaryDentition", q.primaryDentition);
        readB(*de, "thirdMolarsPresent", q.thirdMolarsPresent);
        double mask = static_cast<double>(q.visibleTeethMask);
        if (documentJsonReadNumber(*de, "visibleTeethMask", mask) &&
            std::isfinite(mask) && mask >= 0.0 && mask <= 4294967295.0)
            q.visibleTeethMask = static_cast<uint32_t>(std::llround(mask));
        readN(*de, "archWidthScale", q.archWidthScale);
        readN(*de, "toothSizeScale", q.toothSizeScale);
        readN(*de, "spacingScale", q.spacingScale);
        readN(*de, "rotationVariationDeg", q.rotationVariationDeg);
        readN(*de, "overjetMm", q.overjetMm);
        readN(*de, "overbiteMm", q.overbiteMm);
        double seed = static_cast<double>(q.variationSeed);
        if (documentJsonReadNumber(*de, "variationSeed", seed)) {
            const double rounded = std::round(seed);
            if (std::isfinite(rounded) && rounded >= 0.0 &&
                rounded <= 4294967295.0)
                q.variationSeed = static_cast<uint32_t>(rounded);
        }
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
    readN(node, "muscleBellyLengthScale", loaded.muscleBellyLengthScale);
    readN(node, "musclePennationScale", loaded.musclePennationScale);
    readN(node, "muscleSkinInfluence", loaded.muscleSkinInfluence);
    readN(node, "breathingRateHz", loaded.breathingRateHz);
    readN(node, "breathingAmplitude", loaded.breathingAmplitude);
    readN(node, "heartbeatRateHz", loaded.heartbeatRateHz);
    readN(node, "heartbeatAmplitude", loaded.heartbeatAmplitude);
    readN(node, "posturalSwayAmplitude", loaded.posturalSwayAmplitude);
    readN(node, "anatomyDetail", loaded.anatomyDetail);
    readB(node, "microMotionEnabled", loaded.microMotionEnabled);
    std::string modeKey;
    CharacterVisualizationMode mode;
    if (readS(node, "visualizationMode", modeKey) &&
        characterVisualizationModeFromKey(modeKey.c_str(), mode))
        loaded.visualizationMode = mode;
    std::string maskText;
    if (readS(node, "visibleLayerMask", maskText) && !maskText.empty()) {
        char* endPtr = nullptr;
        errno = 0;
        const unsigned long long parsed = std::strtoull(maskText.c_str(), &endPtr, 10);
        if (errno == 0 && endPtr && *endPtr == '\0')
            loaded.visibleLayerMask = static_cast<uint64_t>(parsed) &
                                      kAllAnatomicalLayersMask;
    } else {
        double maskValue = 0.0;
        if (documentJsonReadNumber(node, "visibleLayerMask", maskValue) &&
            maskValue >= 0.0)
            loaded.visibleLayerMask = static_cast<uint64_t>(maskValue) &
                                      kAllAnatomicalLayersMask;
    }
    std::string isolatedId;
    if (readS(node, "isolatedConnectiveStructure", isolatedId))
        loaded.isolatedConnectiveStructure = isolatedId;
    if (readS(node, "isolatedCardiopulmonaryStructure", isolatedId))
        loaded.isolatedCardiopulmonaryStructure = isolatedId;
    if (readS(node, "isolatedDigestiveStructure", isolatedId))
        loaded.isolatedDigestiveStructure = isolatedId;
    if (!loaded.validate(error)) return false;
    *this = std::move(loaded);
    return true;
}

std::string CharacterAnatomyProfile::canonicalJson() const {
    return documentJsonString(toJson());
}

uint64_t CharacterAnatomyProfile::contentHash() const {
    // Versioned, domain-separated FNV-1a over the canonical schema-2 JSON.
    // Legacy schema-1 positional-array hashes are intentionally not preserved:
    // the canonical representation and schema number changed, so all runtime
    // caches re-derive from the current profile/geometry content instead.
    const std::string canonical = canonicalJson();
    const std::string domain =
        "vulkan-engine.anatomy-profile.v" +
        std::to_string(CharacterAnatomySchema::kCurrentVersion) + "\n";
    uint64_t base = 1469598103934665603ull;
    auto mix = [&](const std::string& text) {
        for (unsigned char c : text) {
            base ^= c;
            base *= 1099511628211ull;
        }
    };
    mix(domain);
    mix(canonical);
    return base ^ (static_cast<uint64_t>(base >> 32u) * 0x9e3779b97f4a7c15ull);
}
