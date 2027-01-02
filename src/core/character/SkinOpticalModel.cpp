#include "src/core/character/SkinOpticalModel.hpp"

#include <algorithm>
#include <cmath>

#include "src/core/character/SkinParameters.hpp"

namespace {

constexpr std::array<float, SkinOpticalModel::kBandCount> kEumelaninShape{
    1.3231298123f, 1.0f, 0.7557837415f, 0.5712090638f, 0.4317105234f};
constexpr std::array<float, SkinOpticalModel::kBandCount> kPheomelaninShape{
    1.5449630590f, 1.0f, 0.6472646671f, 0.4189515492f, 0.2711725350f};
constexpr std::array<float, SkinOpticalModel::kBandCount> kOxyShape{
    1.4602938442f, 0.4866282314f, 1.0f, 0.0743909243f, 0.0085549563f};
constexpr std::array<float, SkinOpticalModel::kBandCount> kDeoxyShape{
    1.9338725380f, 0.3905863851f, 1.0f, 0.2747921815f, 0.0702111885f};
constexpr std::array<float, SkinOpticalModel::kBandCount> kCarotenoidShape{
    1.0f, 0.2354866619f, 0.0098702235f, 0.0052919971f, 0.0039942322f};
constexpr std::array<float, SkinOpticalModel::kBandCount> kScatteringWeight{
    1.7111111f, 1.54f, 1.4f, 1.2831169f, 1.1846154f};
constexpr std::array<std::array<float, SkinOpticalModel::kBandCount>, 3>
    kSpectralToLinearSrgb{{
        {0.04117386f, -0.29209351f, 0.02698411f, 0.83469213f, 0.38924341f},
        {-0.06161750f, 0.34972922f, 0.60551937f, 0.13275580f, -0.02638689f},
        {0.89244281f, 0.20923113f, -0.06363221f, -0.03345236f, -0.00458937f},
    }};

float clampFinite(float value, float lo, float hi) {
    if (!std::isfinite(value)) return lo;
    return std::clamp(value, lo, hi);
}

}  // namespace

const std::array<float, SkinOpticalModel::kBandCount>&
SkinOpticalModel::eumelaninShape() {
    return kEumelaninShape;
}

const std::array<float, SkinOpticalModel::kBandCount>&
SkinOpticalModel::pheomelaninShape() {
    return kPheomelaninShape;
}

const std::array<float, SkinOpticalModel::kBandCount>&
SkinOpticalModel::oxyHaemoglobinShape() {
    return kOxyShape;
}

const std::array<float, SkinOpticalModel::kBandCount>&
SkinOpticalModel::deoxyHaemoglobinShape() {
    return kDeoxyShape;
}

const std::array<float, SkinOpticalModel::kBandCount>&
SkinOpticalModel::carotenoidShape() {
    return kCarotenoidShape;
}

const std::array<std::array<float, SkinOpticalModel::kBandCount>, 3>&
SkinOpticalModel::spectralToLinearSrgb() {
    return kSpectralToLinearSrgb;
}

SkinDerivedAppearance SkinOpticalModel::evaluate(
    float eumelanin, float pheomelanin, float oxyHaemoglobin,
    float deoxyHaemoglobin, float carotenoid, float epidermisMm,
    float dermisMm, float totalThicknessMm, float freckleLoad,
    float palmSoleMask, float vascularMask, float macroWave,
    float microWave) {
    float e = clampFinite(eumelanin, 0.0f, 1.5f);
    float p = clampFinite(pheomelanin, 0.0f, 1.5f);
    float o = clampFinite(oxyHaemoglobin, 0.0f, 1.5f);
    float d = clampFinite(deoxyHaemoglobin, 0.0f, 1.5f);
    float c = clampFinite(carotenoid, 0.0f, 1.5f);
    const float freckle = clampFinite(freckleLoad, 0.0f, 1.0f);
    const float palm = clampFinite(palmSoleMask, 0.0f, 1.0f);
    const float vascular = clampFinite(vascularMask, 0.0f, 1.0f);
    const float macro = clampFinite(macroWave, -1.0f, 1.0f);
    const float micro = clampFinite(microWave, -1.0f, 1.0f);
    const float epi = clampFinite(epidermisMm, 0.02f, 0.30f);
    const float derm = clampFinite(dermisMm, 0.4f, 4.0f);
    const float total = clampFinite(totalThicknessMm, 0.1f, 12.0f);
    const float thicknessScale = clampFinite(
        total / std::max((epi + derm) * kTotalThicknessScaleReference, 0.05f),
        0.35f, 2.5f);
    const float pathE = clampFinite(
        epi / kReferenceEpidermisMm * thicknessScale, 0.25f, 4.0f);
    const float pathD = clampFinite(
        derm / kReferenceDermisMm * thicknessScale, 0.25f, 4.0f);

    e = std::max(0.0f, e + freckle * 0.35f) * (1.0f - 0.25f * palm) *
        (1.0f + 0.04f * macro);
    p = p * (1.0f - 0.25f * palm) * (1.0f + 0.03f * macro);
    o = o * (1.0f + 0.10f * vascular) * (1.0f + 0.05f * macro);
    d = d * (1.0f + 0.08f * vascular) * (1.0f + 0.05f * macro);
    c = c * (1.0f - 0.08f * palm) * (1.0f + 0.02f * macro);
    const float baseK = kBaseAbsorption * (1.0f + 0.15f * palm) *
                        (1.0f + 0.06f * macro) * (1.0f + 0.025f * micro);
    const float scatterScale = 1.0f + 0.25f * palm;

    std::array<float, kBandCount> reflectance{};
    for (size_t i = 0; i < kBandCount; ++i) {
        const float absorption =
            baseK +
            kEumelaninGain * pathE * (e * kEumelaninShape[i] +
                                      p * kPheomelaninRelative *
                                          kPheomelaninShape[i]) +
            kHaemoglobinGain * pathD *
                (o * kOxyHaemoglobinRelative * kOxyShape[i] +
                 d * kDeoxyShape[i]) +
            kCarotenoidGain * pathE * c * kCarotenoidShape[i];
        const float scattering =
            kScatteringReference * kScatteringWeight[i] * scatterScale;
        const float a = std::max(absorption / scattering, 0.0f);
        const float r = 1.0f + a - std::sqrt(a * a + 2.0f * a);
        reflectance[i] = clampFinite(r, 0.0f, 1.0f);
    }

    glm::vec3 linear(0.0f);
    for (size_t band = 0; band < kBandCount; ++band) {
        linear.r += kSpectralToLinearSrgb[0][band] * reflectance[band];
        linear.g += kSpectralToLinearSrgb[1][band] * reflectance[band];
        linear.b += kSpectralToLinearSrgb[2][band] * reflectance[band];
    }
    linear.r = clampFinite(linear.r, 0.0f, 1.0f);
    linear.g = clampFinite(linear.g, 0.0f, 1.0f);
    linear.b = clampFinite(linear.b, 0.0f, 1.0f);

    SkinDerivedAppearance out;
    out.linearRgb = linear;
    out.undertone = classifyUndertone(linear, &out.warmth, &out.saturation);
    return out;
}

SkinDerivedAppearance SkinOpticalModel::evaluate(const SkinParameters& skin,
                                                 CharacterRegion region,
                                                 float freckleLoad) {
    if (!skin.pigmentation.useChromophoreModel) {
        SkinDerivedAppearance legacy =
            evaluateLegacyScalar(skin.regionMelanin(region));
        return legacy;
    }
    return evaluate(skin.regionEumelanin(region),
                    skin.regionPheomelanin(region),
                    skin.regionOxyHaemoglobin(region),
                    skin.regionDeoxyHaemoglobin(region),
                    skin.regionCarotenoid(region),
                    skin.epidermisThicknessMm, skin.dermisThicknessMm,
                    skin.totalThicknessMm(region), freckleLoad);
}

SkinDerivedAppearance SkinOpticalModel::evaluateLegacyScalar(float melanin) {
    const float m = clampFinite(melanin, 0.0f, 1.0f);
    const float melaninLow = std::clamp(m * 2.0f, 0.0f, 1.0f);
    const float melaninHigh =
        std::clamp(m * 2.0f - 1.0f, 0.0f, 1.0f);
    glm::vec3 linear =
        glm::mix(glm::vec3(0.64f, 0.47f, 0.38f),
                 glm::vec3(0.36f, 0.235f, 0.175f), melaninLow);
    linear = glm::mix(linear, glm::vec3(0.135f, 0.082f, 0.058f),
                      melaninHigh);
    SkinDerivedAppearance out;
    out.linearRgb = linear;
    out.undertone = classifyUndertone(linear, &out.warmth, &out.saturation);
    return out;
}

SkinUndertoneClass SkinOpticalModel::classifyUndertone(
    const glm::vec3& linearRgb, float* outWarmth, float* outSaturation) {
    const glm::vec3 rgb = glm::max(linearRgb, glm::vec3(0.0f));
    const float sum = std::max(rgb.r + rgb.g + rgb.b, 1.0e-6f);
    const float warmth = clampFinite((rgb.r - rgb.b) / sum, -1.0f, 1.0f);
    const float maxC = std::max(rgb.r, std::max(rgb.g, rgb.b));
    const float minC = std::min(rgb.r, std::min(rgb.g, rgb.b));
    const float saturation = clampFinite((maxC - minC) / std::max(maxC, 1.0e-6f),
                                         0.0f, 1.0f);
    const float greenishRedBalance =
        clampFinite((rgb.g - 0.5f * (rgb.r + rgb.b)) / sum, -1.0f, 1.0f);
    if (outWarmth) *outWarmth = warmth;
    if (outSaturation) *outSaturation = saturation;
    if (saturation < 0.06f) return SkinUndertoneClass::Neutral;
    if (greenishRedBalance > 0.025f && warmth > 0.04f &&
        saturation > 0.12f)
        return SkinUndertoneClass::Olive;
    if (warmth > 0.13f) return SkinUndertoneClass::Warm;
    if (warmth < 0.045f) return SkinUndertoneClass::Cool;
    return SkinUndertoneClass::Neutral;
}
