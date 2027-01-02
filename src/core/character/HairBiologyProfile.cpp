#include "src/core/character/HairBiologyProfile.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <cstdlib>

#include "src/core/io/DocumentJson.hpp"

namespace {

geojson::Value numberValue(double value) {
    geojson::Value v;
    v.type = geojson::Value::Type::Number;
    v.number = value;
    return v;
}

geojson::Value objectValue() {
    geojson::Value v;
    v.type = geojson::Value::Type::Object;
    return v;
}

geojson::Value strValue(const std::string& value) {
    geojson::Value v;
    v.type = geojson::Value::Type::String;
    v.string = value;
    return v;
}

bool fail(std::string* error, const std::string& message) {
    if (error) *error = message;
    return false;
}

float clampFinite(float value, float lo, float hi, float fallback) {
    return std::isfinite(value) ? std::clamp(value, lo, hi) : fallback;
}

float defaultDensityFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal: return 0.78f;
        case HairDomain::ScalpTemporal: return 0.72f;
        case HairDomain::ScalpVertex: return 0.95f;
        case HairDomain::ScalpCrown: return 0.95f;
        case HairDomain::ScalpOccipital: return 0.92f;
        case HairDomain::Sideburns: return 0.55f;
        case HairDomain::Eyebrows: return 0.65f;
        case HairDomain::Eyelashes: return 0.55f;
        case HairDomain::Moustache: return 0.22f;
        case HairDomain::Chin: return 0.28f;
        case HairDomain::Jaw: return 0.24f;
        case HairDomain::Cheeks: return 0.16f;
        case HairDomain::Chest: return 0.28f;
        case HairDomain::Abdomen: return 0.22f;
        case HairDomain::Back: return 0.26f;
        case HairDomain::UpperArms: return 0.26f;
        case HairDomain::Forearms: return 0.32f;
        case HairDomain::Legs: return 0.30f;
        case HairDomain::DorsalHands: return 0.10f;
        case HairDomain::DorsalFeet: return 0.08f;
        case HairDomain::Count: break;
    }
    return 0.0f;
}

float defaultDiameterScaleFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital: return 1.00f;
        case HairDomain::Sideburns: return 1.08f;
        case HairDomain::Eyebrows: return 0.82f;
        case HairDomain::Eyelashes: return 0.72f;
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw: return 1.18f;
        case HairDomain::Cheeks: return 0.80f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back: return 0.82f;
        case HairDomain::UpperArms:
        case HairDomain::Forearms:
        case HairDomain::Legs: return 0.78f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet: return 0.68f;
        case HairDomain::Count: break;
    }
    return 1.0f;
}

float defaultCurlScaleFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital: return 1.00f;
        case HairDomain::Sideburns: return 0.85f;
        case HairDomain::Eyebrows: return 0.45f;
        case HairDomain::Eyelashes: return 0.55f;
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw:
        case HairDomain::Cheeks: return 1.12f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back: return 1.25f;
        case HairDomain::UpperArms:
        case HairDomain::Forearms:
        case HairDomain::Legs: return 1.05f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet: return 0.75f;
        case HairDomain::Count: break;
    }
    return 1.0f;
}

float defaultLengthScaleFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital: return 1.00f;
        case HairDomain::Sideburns: return 0.72f;
        case HairDomain::Eyebrows: return 0.85f;
        case HairDomain::Eyelashes: return 0.80f;
        case HairDomain::Moustache: return 0.80f;
        case HairDomain::Chin:
        case HairDomain::Jaw:
        case HairDomain::Cheeks: return 1.00f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back: return 1.00f;
        case HairDomain::UpperArms: return 0.80f;
        case HairDomain::Forearms: return 0.95f;
        case HairDomain::Legs: return 1.05f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet: return 0.45f;
        case HairDomain::Count: break;
    }
    return 1.0f;
}

float defaultEumelaninScaleFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital: return 1.00f;
        case HairDomain::Sideburns: return 1.02f;
        case HairDomain::Eyebrows:
        case HairDomain::Eyelashes: return 1.08f;
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw: return 1.05f;
        case HairDomain::Cheeks: return 0.82f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back: return 0.92f;
        case HairDomain::UpperArms:
        case HairDomain::Forearms:
        case HairDomain::Legs: return 0.88f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet: return 0.80f;
        case HairDomain::Count: break;
    }
    return 1.0f;
}

float defaultPheomelaninScaleFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital: return 1.00f;
        case HairDomain::Sideburns: return 1.04f;
        case HairDomain::Eyebrows:
        case HairDomain::Eyelashes: return 0.96f;
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw:
        case HairDomain::Cheeks: return 1.08f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back: return 1.03f;
        case HairDomain::UpperArms:
        case HairDomain::Forearms:
        case HairDomain::Legs: return 1.04f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet: return 0.98f;
        case HairDomain::Count: break;
    }
    return 1.0f;
}

float defaultGreyScaleFor(HairDomain domain) {
    switch (domain) {
        case HairDomain::ScalpFrontal:
        case HairDomain::ScalpTemporal:
        case HairDomain::ScalpVertex:
        case HairDomain::ScalpCrown:
        case HairDomain::ScalpOccipital: return 1.00f;
        case HairDomain::Sideburns: return 1.08f;
        case HairDomain::Eyebrows:
        case HairDomain::Eyelashes: return 1.04f;
        case HairDomain::Moustache:
        case HairDomain::Chin:
        case HairDomain::Jaw:
        case HairDomain::Cheeks: return 0.96f;
        case HairDomain::Chest:
        case HairDomain::Abdomen:
        case HairDomain::Back: return 0.90f;
        case HairDomain::UpperArms:
        case HairDomain::Forearms:
        case HairDomain::Legs: return 0.86f;
        case HairDomain::DorsalHands:
        case HairDomain::DorsalFeet: return 0.82f;
        case HairDomain::Count: break;
    }
    return 1.0f;
}

}  // namespace

HairBiologyProfile::HairBiologyProfile() {
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain domain = static_cast<HairDomain>(i);
        regionalDensity[i] = defaultDensityFor(domain);
        regionalLengthScale[i] = defaultLengthScaleFor(domain);
        regionalDiameterScale[i] = defaultDiameterScaleFor(domain);
        regionalCurlScale[i] = defaultCurlScaleFor(domain);
        regionalEumelaninScale[i] = defaultEumelaninScaleFor(domain);
        regionalPheomelaninScale[i] = defaultPheomelaninScaleFor(domain);
        regionalGreyScale[i] = defaultGreyScaleFor(domain);
    }
}

void HairBiologyProfile::sanitize() {
    variationIntensity = clampFinite(variationIntensity, 0.0f, 1.0f, 0.35f);
    pigmentation.sanitize();
    scalpDensity = clampFinite(scalpDensity, 0.0f, 1.0f, 1.0f);
    scalpLengthMm = clampFinite(scalpLengthMm, 0.5f, 400.0f, 22.0f);
    hairlineHeight = clampFinite(hairlineHeight, 0.0f, 1.0f, 0.5f);
    temporalRecession =
        clampFinite(temporalRecession, 0.0f, 1.0f, 0.25f);
    crownCoverage = clampFinite(crownCoverage, 0.0f, 1.0f, 0.85f);
    sideburnLength = clampFinite(sideburnLength, 0.0f, 1.0f, 0.5f);
    hairlineShape = clampFinite(hairlineShape, 0.0f, 1.0f, 0.5f);
    fibreDiameterMicrometres =
        clampFinite(fibreDiameterMicrometres, 15.0f, 140.0f, 70.0f);
    curlRadiusMm = clampFinite(curlRadiusMm, 3.0f, 500.0f, 45.0f);
    curlAmount = clampFinite(curlAmount, 0.0f, 1.0f, 0.25f);
    waviness = clampFinite(waviness, 0.0f, 1.0f, 0.15f);
    taper = clampFinite(taper, 0.05f, 0.95f, 0.35f);
    inclinationDegrees =
        clampFinite(inclinationDegrees, 0.0f, 88.0f, 58.0f);
    growthDirectionBias =
        clampFinite(growthDirectionBias, -1.0f, 1.0f, 0.15f);
    roughness = clampFinite(roughness, 0.0f, 1.0f, 0.34f);
    specularStrength = clampFinite(specularStrength, 0.0f, 1.0f, 0.20f);
    clumping = clampFinite(clumping, 0.0f, 1.0f, 0.28f);
    asymmetry = clampFinite(asymmetry, 0.0f, 1.0f, 0.22f);
    perStrandVariation =
        clampFinite(perStrandVariation, 0.0f, 1.0f, 0.30f);
    vellusFraction = clampFinite(vellusFraction, 0.0f, 1.0f, 0.14f);
    beardLengthMm = clampFinite(beardLengthMm, 0.3f, 80.0f, 8.0f);
    moustacheLengthMm = clampFinite(moustacheLengthMm, 0.3f, 80.0f, 6.0f);
    bodyHairLengthMm = clampFinite(bodyHairLengthMm, 0.3f, 80.0f, 11.0f);
    beardGrooming = clampFinite(beardGrooming, 0.0f, 1.0f, 0.35f);
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain d = static_cast<HairDomain>(i);
        regionalDensity[i] = clampFinite(regionalDensity[i], 0.0f, 1.0f,
                                         defaultDensityFor(d));
        regionalLengthScale[i] = clampFinite(regionalLengthScale[i], 0.15f,
                                             4.0f, defaultLengthScaleFor(d));
        regionalDiameterScale[i] = clampFinite(
            regionalDiameterScale[i], 0.35f, 2.5f, defaultDiameterScaleFor(d));
        regionalCurlScale[i] = clampFinite(regionalCurlScale[i], 0.0f, 2.5f,
                                           defaultCurlScaleFor(d));
        regionalEumelaninScale[i] = clampFinite(
            regionalEumelaninScale[i], 0.2f, 2.5f, defaultEumelaninScaleFor(d));
        regionalPheomelaninScale[i] = clampFinite(
            regionalPheomelaninScale[i], 0.2f, 2.5f,
            defaultPheomelaninScaleFor(d));
        regionalGreyScale[i] = clampFinite(regionalGreyScale[i], 0.0f, 3.0f,
                                           defaultGreyScaleFor(d));
    }
}

bool HairBiologyProfile::valid(std::string* error) const {
    auto inRange = [&](float value, float lo, float hi, const char* name) {
        if (!std::isfinite(value) || value < lo || value > hi)
            return fail(error, std::string("hair.") + name +
                                   " out of range or non-finite");
        return true;
    };
    if (!pigmentation.valid())
        return fail(error, "hair.pigmentation out of range or non-finite");
    if (!inRange(variationIntensity, 0.0f, 1.0f, "variationIntensity") ||
        !inRange(scalpDensity, 0.0f, 1.0f, "scalpDensity") ||
        !inRange(scalpLengthMm, 0.5f, 400.0f, "scalpLengthMm") ||
        !inRange(hairlineHeight, 0.0f, 1.0f, "hairlineHeight") ||
        !inRange(temporalRecession, 0.0f, 1.0f, "temporalRecession") ||
        !inRange(crownCoverage, 0.0f, 1.0f, "crownCoverage") ||
        !inRange(sideburnLength, 0.0f, 1.0f, "sideburnLength") ||
        !inRange(hairlineShape, 0.0f, 1.0f, "hairlineShape") ||
        !inRange(fibreDiameterMicrometres, 15.0f, 140.0f,
                 "fibreDiameterMicrometres") ||
        !inRange(curlRadiusMm, 3.0f, 500.0f, "curlRadiusMm") ||
        !inRange(curlAmount, 0.0f, 1.0f, "curlAmount") ||
        !inRange(waviness, 0.0f, 1.0f, "waviness") ||
        !inRange(taper, 0.05f, 0.95f, "taper") ||
        !inRange(inclinationDegrees, 0.0f, 88.0f, "inclinationDegrees") ||
        !inRange(growthDirectionBias, -1.0f, 1.0f, "growthDirectionBias") ||
        !inRange(roughness, 0.0f, 1.0f, "roughness") ||
        !inRange(specularStrength, 0.0f, 1.0f, "specularStrength") ||
        !inRange(clumping, 0.0f, 1.0f, "clumping") ||
        !inRange(asymmetry, 0.0f, 1.0f, "asymmetry") ||
        !inRange(perStrandVariation, 0.0f, 1.0f, "perStrandVariation") ||
        !inRange(vellusFraction, 0.0f, 1.0f, "vellusFraction") ||
        !inRange(beardLengthMm, 0.3f, 80.0f, "beardLengthMm") ||
        !inRange(moustacheLengthMm, 0.3f, 80.0f, "moustacheLengthMm") ||
        !inRange(bodyHairLengthMm, 0.3f, 80.0f, "bodyHairLengthMm") ||
        !inRange(beardGrooming, 0.0f, 1.0f, "beardGrooming"))
        return false;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const std::string prefix =
            std::string("regional[") + hairDomainKey(static_cast<HairDomain>(i)) +
            "].";
        if (!inRange(regionalDensity[i], 0.0f, 1.0f,
                     (prefix + "density").c_str()) ||
            !inRange(regionalLengthScale[i], 0.15f, 4.0f,
                     (prefix + "lengthScale").c_str()) ||
            !inRange(regionalDiameterScale[i], 0.35f, 2.5f,
                     (prefix + "diameterScale").c_str()) ||
            !inRange(regionalCurlScale[i], 0.0f, 2.5f,
                     (prefix + "curlScale").c_str()) ||
            !inRange(regionalEumelaninScale[i], 0.2f, 2.5f,
                     (prefix + "eumelaninScale").c_str()) ||
            !inRange(regionalPheomelaninScale[i], 0.2f, 2.5f,
                     (prefix + "pheomelaninScale").c_str()) ||
            !inRange(regionalGreyScale[i], 0.0f, 3.0f,
                     (prefix + "greyScale").c_str()))
            return false;
    }
    return true;
}

bool HairBiologyProfile::operator==(const HairBiologyProfile& other) const {
    return seed == other.seed &&
           variationIntensity == other.variationIntensity &&
           pigmentation == other.pigmentation &&
           scalpDensity == other.scalpDensity &&
           scalpLengthMm == other.scalpLengthMm &&
           hairlineHeight == other.hairlineHeight &&
           temporalRecession == other.temporalRecession &&
           crownCoverage == other.crownCoverage &&
           sideburnLength == other.sideburnLength &&
           hairlineShape == other.hairlineShape &&
           fibreDiameterMicrometres == other.fibreDiameterMicrometres &&
           curlRadiusMm == other.curlRadiusMm &&
           curlAmount == other.curlAmount && waviness == other.waviness &&
           taper == other.taper &&
           inclinationDegrees == other.inclinationDegrees &&
           growthDirectionBias == other.growthDirectionBias &&
           roughness == other.roughness &&
           specularStrength == other.specularStrength &&
           clumping == other.clumping && asymmetry == other.asymmetry &&
           perStrandVariation == other.perStrandVariation &&
           vellusFraction == other.vellusFraction &&
           beardLengthMm == other.beardLengthMm &&
           moustacheLengthMm == other.moustacheLengthMm &&
           bodyHairLengthMm == other.bodyHairLengthMm &&
           beardGrooming == other.beardGrooming &&
           regionalDensity == other.regionalDensity &&
           regionalLengthScale == other.regionalLengthScale &&
           regionalDiameterScale == other.regionalDiameterScale &&
           regionalCurlScale == other.regionalCurlScale &&
           regionalEumelaninScale == other.regionalEumelaninScale &&
           regionalPheomelaninScale == other.regionalPheomelaninScale &&
           regionalGreyScale == other.regionalGreyScale;
}

float HairBiologyProfile::domainDensity(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? std::clamp(regionalDensity[i], 0.0f, 1.0f)
                                : 0.0f;
}

float HairBiologyProfile::domainLengthScale(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? regionalLengthScale[i] : 1.0f;
}

float HairBiologyProfile::domainDiameterScale(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? regionalDiameterScale[i] : 1.0f;
}

float HairBiologyProfile::domainCurlScale(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? regionalCurlScale[i] : 1.0f;
}

float HairBiologyProfile::domainEumelaninScale(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? regionalEumelaninScale[i] : 1.0f;
}

float HairBiologyProfile::domainPheomelaninScale(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? regionalPheomelaninScale[i] : 1.0f;
}

float HairBiologyProfile::domainGreyScale(HairDomain domain) const {
    const size_t i = static_cast<size_t>(domain);
    return i < kHairDomainCount ? regionalGreyScale[i] : 1.0f;
}

float HairBiologyProfile::terminalisationFor(HairDomain domain) const {
    // Continuous vellus/terminal blend: no binary switch. vellusFraction
    // pulls every domain toward a fine, short, lightly pigmented vellus-like
    // fibre; anatomical domains retain their smooth baseline terminalisation.
    const float base = hairDomainDefaultTerminalisation(domain);
    return std::clamp(base * (1.0f - 0.85f * vellusFraction), 0.0f, 1.0f);
}

void HairBiologyProfile::estimateAverageFibre(float& outDiameterUm,
                                             float& outLengthMm) const {
    double weightSum = 0.0;
    double diameterSum = 0.0;
    double lengthSum = 0.0;
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain domain = static_cast<HairDomain>(i);
        if (hairDomainUsesExistingGeometry(domain)) continue;
        const float density = domainDensity(domain);
        if (density <= 0.0f) continue;
        const float terminal = terminalisationFor(domain);
        const float vellusDiameter = 20.0f;
        const float vellusLength = 2.4f;
        const float baseLength = hairDomainIsScalp(domain)
            ? scalpLengthMm
            : (domain == HairDomain::Sideburns
                   ? scalpLengthMm * 0.55f
                   : (domain == HairDomain::Moustache
                          ? moustacheLengthMm
                          : (hairDomainIsFacial(domain) ? beardLengthMm
                                                        : bodyHairLengthMm)));
        const float lengthMm =
            glm::mix(vellusLength, baseLength, terminal) *
            domainLengthScale(domain);
        const float diameterUm =
            glm::mix(vellusDiameter, fibreDiameterMicrometres, terminal) *
            domainDiameterScale(domain);
        const double w = density * (hairDomainIsScalp(domain)
                                        ? scalpDensity
                                        : 1.0f);
        weightSum += w;
        diameterSum += w * diameterUm;
        lengthSum += w * lengthMm;
    }
    if (weightSum <= 1.0e-6) {
        outDiameterUm = fibreDiameterMicrometres;
        outLengthMm = scalpLengthMm;
        return;
    }
    outDiameterUm = static_cast<float>(diameterSum / weightSum);
    outLengthMm = static_cast<float>(lengthSum / weightSum);
}

geojson::Value HairBiologyProfile::toJson() const {
    geojson::Value out = objectValue();
    auto setN = [&](geojson::Value& object, const char* key, float value) {
        documentJsonSetMember(object, key,
                              numberValue(value == 0.0f
                                              ? 0.0
                                              : static_cast<double>(value)));
    };
    setN(out, "algorithmVersion",
         static_cast<float>(kAlgorithmVersion));
    documentJsonSetMember(out, "seed", strValue(std::to_string(seed)));
    setN(out, "variationIntensity", variationIntensity);
    documentJsonSetMember(out, "pigmentation", pigmentation.toJson());

    geojson::Value scalp = objectValue();
    setN(scalp, "density", scalpDensity);
    setN(scalp, "lengthMm", scalpLengthMm);
    setN(scalp, "hairlineHeight", hairlineHeight);
    setN(scalp, "temporalRecession", temporalRecession);
    setN(scalp, "crownCoverage", crownCoverage);
    setN(scalp, "sideburnLength", sideburnLength);
    setN(scalp, "hairlineShape", hairlineShape);
    documentJsonSetMember(out, "scalp", std::move(scalp));

    geojson::Value fibre = objectValue();
    setN(fibre, "diameterMicrometres", fibreDiameterMicrometres);
    setN(fibre, "curlRadiusMm", curlRadiusMm);
    setN(fibre, "curlAmount", curlAmount);
    setN(fibre, "waviness", waviness);
    setN(fibre, "taper", taper);
    setN(fibre, "inclinationDegrees", inclinationDegrees);
    setN(fibre, "growthDirectionBias", growthDirectionBias);
    setN(fibre, "roughness", roughness);
    setN(fibre, "specularStrength", specularStrength);
    setN(fibre, "clumping", clumping);
    setN(fibre, "asymmetry", asymmetry);
    setN(fibre, "perStrandVariation", perStrandVariation);
    setN(fibre, "vellusFraction", vellusFraction);
    documentJsonSetMember(out, "fibre", std::move(fibre));

    geojson::Value facial = objectValue();
    setN(facial, "beardLengthMm", beardLengthMm);
    setN(facial, "moustacheLengthMm", moustacheLengthMm);
    setN(facial, "beardGrooming", beardGrooming);
    setN(facial, "bodyHairLengthMm", bodyHairLengthMm);
    documentJsonSetMember(out, "grooming", std::move(facial));

    geojson::Value regional = objectValue();
    for (size_t i = 0; i < kHairDomainCount; ++i) {
        const HairDomain domain = static_cast<HairDomain>(i);
        geojson::Value entry = objectValue();
        setN(entry, "density", regionalDensity[i]);
        setN(entry, "lengthScale", regionalLengthScale[i]);
        setN(entry, "diameterScale", regionalDiameterScale[i]);
        setN(entry, "curlScale", regionalCurlScale[i]);
        setN(entry, "eumelaninScale", regionalEumelaninScale[i]);
        setN(entry, "pheomelaninScale", regionalPheomelaninScale[i]);
        setN(entry, "greyScale", regionalGreyScale[i]);
        documentJsonSetMember(regional, hairDomainKey(domain), std::move(entry));
    }
    documentJsonSetMember(out, "regional", std::move(regional));
    return out;
}

bool HairBiologyProfile::fromJson(const geojson::Value& node,
                                   std::string* error) {
    if (!node.isObject())
        return fail(error, "anatomy hair block must be a JSON object");
    HairBiologyProfile loaded;
    bool ok = true;
    auto readFloat = [&](const geojson::Value& object, const char* key,
                         const char* label, float& target) {
        double value = 0.0;
        if (!documentJsonReadNumber(object, key, value)) return;
        if (!std::isfinite(value)) {
            ok = false;
            fail(error, std::string("anatomy hair.") + label + " must be finite");
            return;
        }
        target = static_cast<float>(value);
    };
    if (const geojson::Value* seedNode = documentJsonMember(node, "seed")) {
        if (seedNode->type == geojson::Value::Type::String) {
            char* end = nullptr;
            errno = 0;
            const unsigned long long parsed =
                std::strtoull(seedNode->string.c_str(), &end, 10);
            if (errno != 0 || !end || *end != '\0' || seedNode->string.empty())
                return fail(error, "anatomy hair.seed must be an unsigned "
                                   "decimal string");
            loaded.seed = static_cast<uint64_t>(parsed);
        } else if (seedNode->type == geojson::Value::Type::Number) {
            const double value = seedNode->number;
            if (!std::isfinite(value) || value < 0.0 ||
                value > 9007199254740992.0 || std::floor(value) != value)
                return fail(error, "anatomy hair.seed must be an unsigned "
                                   "integer");
            loaded.seed = static_cast<uint64_t>(value);
        } else {
            return fail(error, "anatomy hair.seed has invalid JSON type");
        }
    }
    double algorithmVersion = static_cast<double>(kAlgorithmVersion);
    if (documentJsonReadNumber(node, "algorithmVersion", algorithmVersion)) {
        if (!std::isfinite(algorithmVersion) ||
            algorithmVersion != static_cast<double>(kAlgorithmVersion))
            return fail(error, "anatomy hair.algorithmVersion is unsupported "
                               "(expected " +
                               std::to_string(kAlgorithmVersion) + ")");
    }
    readFloat(node, "variationIntensity", "variationIntensity",
              loaded.variationIntensity);
    if (const geojson::Value* pig = documentJsonMember(node, "pigmentation")) {
        if (!loaded.pigmentation.fromJson(*pig, error)) return false;
    }
    if (const geojson::Value* scalp = documentJsonMember(node, "scalp");
        scalp && scalp->isObject()) {
        readFloat(*scalp, "density", "scalp.density", loaded.scalpDensity);
        readFloat(*scalp, "lengthMm", "scalp.lengthMm",
                  loaded.scalpLengthMm);
        readFloat(*scalp, "hairlineHeight", "scalp.hairlineHeight",
                  loaded.hairlineHeight);
        readFloat(*scalp, "temporalRecession", "scalp.temporalRecession",
                  loaded.temporalRecession);
        readFloat(*scalp, "crownCoverage", "scalp.crownCoverage",
                  loaded.crownCoverage);
        readFloat(*scalp, "sideburnLength", "scalp.sideburnLength",
                  loaded.sideburnLength);
        readFloat(*scalp, "hairlineShape", "scalp.hairlineShape",
                  loaded.hairlineShape);
    }
    if (const geojson::Value* fibre = documentJsonMember(node, "fibre");
        fibre && fibre->isObject()) {
        readFloat(*fibre, "diameterMicrometres", "fibre.diameterMicrometres",
                  loaded.fibreDiameterMicrometres);
        readFloat(*fibre, "curlRadiusMm", "fibre.curlRadiusMm",
                  loaded.curlRadiusMm);
        readFloat(*fibre, "curlAmount", "fibre.curlAmount",
                  loaded.curlAmount);
        readFloat(*fibre, "waviness", "fibre.waviness", loaded.waviness);
        readFloat(*fibre, "taper", "fibre.taper", loaded.taper);
        readFloat(*fibre, "inclinationDegrees", "fibre.inclinationDegrees",
                  loaded.inclinationDegrees);
        readFloat(*fibre, "growthDirectionBias", "fibre.growthDirectionBias",
                  loaded.growthDirectionBias);
        readFloat(*fibre, "roughness", "fibre.roughness", loaded.roughness);
        readFloat(*fibre, "specularStrength", "fibre.specularStrength",
                  loaded.specularStrength);
        readFloat(*fibre, "clumping", "fibre.clumping", loaded.clumping);
        readFloat(*fibre, "asymmetry", "fibre.asymmetry", loaded.asymmetry);
        readFloat(*fibre, "perStrandVariation", "fibre.perStrandVariation",
                  loaded.perStrandVariation);
        readFloat(*fibre, "vellusFraction", "fibre.vellusFraction",
                  loaded.vellusFraction);
    }
    if (const geojson::Value* grooming = documentJsonMember(node, "grooming");
        grooming && grooming->isObject()) {
        readFloat(*grooming, "beardLengthMm", "grooming.beardLengthMm",
                  loaded.beardLengthMm);
        readFloat(*grooming, "moustacheLengthMm",
                  "grooming.moustacheLengthMm", loaded.moustacheLengthMm);
        readFloat(*grooming, "beardGrooming", "grooming.beardGrooming",
                  loaded.beardGrooming);
        readFloat(*grooming, "bodyHairLengthMm", "grooming.bodyHairLengthMm",
                  loaded.bodyHairLengthMm);
    }
    if (!ok) return false;
    if (const geojson::Value* regional = documentJsonMember(node, "regional")) {
        if (!regional->isObject())
            return fail(error, "anatomy hair.regional must be a JSON object");
        for (const auto& [key, entry] : regional->object) {
            if (!entry.isObject()) continue;
            HairDomain domain;
            if (!hairDomainFromKey(key.c_str(), domain)) continue;
            const size_t i = static_cast<size_t>(domain);
            const std::string prefix = "regional." + key + ".";
            readFloat(entry, "density", (prefix + "density").c_str(),
                      loaded.regionalDensity[i]);
            readFloat(entry, "lengthScale", (prefix + "lengthScale").c_str(),
                      loaded.regionalLengthScale[i]);
            readFloat(entry, "diameterScale",
                      (prefix + "diameterScale").c_str(),
                      loaded.regionalDiameterScale[i]);
            readFloat(entry, "curlScale", (prefix + "curlScale").c_str(),
                      loaded.regionalCurlScale[i]);
            readFloat(entry, "eumelaninScale",
                      (prefix + "eumelaninScale").c_str(),
                      loaded.regionalEumelaninScale[i]);
            readFloat(entry, "pheomelaninScale",
                      (prefix + "pheomelaninScale").c_str(),
                      loaded.regionalPheomelaninScale[i]);
            readFloat(entry, "greyScale", (prefix + "greyScale").c_str(),
                      loaded.regionalGreyScale[i]);
        }
    }
    if (!ok) return false;
    if (!loaded.valid(error)) return false;
    *this = loaded;
    return true;
}
