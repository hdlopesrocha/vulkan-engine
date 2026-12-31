#include "src/world/botanical/BotanicalBarkMaterial.hpp"

#include <algorithm>

#include "src/world/trees/species/BarkType.hpp"

void BotanicalBarkMaterial::applyToSettings(
    const BotanicalBarkProfile& profile, ProceduralTextureSettings& settings) {
    settings.primaryColor = profile.matureColor;
    settings.secondaryColor = profile.youngColor;
    settings.jointColor = profile.fissureColor;
    settings.accentColor = profile.lichenColor;
    settings.roughness = std::clamp(profile.roughness, 0.02f, 1.0f);
    settings.patternScale = std::clamp(profile.fissureDensity, 1.0f, 24.0f);
    settings.patternAspect = std::clamp(1.0f / std::max(profile.plateScale, 0.1f),
                                        0.2f, 4.0f);
    settings.jointWidth = std::clamp(0.03f + 0.08f * profile.fissureDepth,
                                     0.02f, 0.25f);
    settings.jointDepth = std::clamp(profile.fissureDepth, 0.0f, 1.0f);
    settings.detailScale = std::clamp(profile.detailScale, 1.0f, 32.0f);
    settings.warp = std::clamp(profile.plateIrregularity, 0.0f, 1.5f);
    settings.fiberScale = std::clamp(profile.fissureDensity * 2.0f, 1.0f, 32.0f);
    settings.mossAmount = std::clamp(profile.mossAffinity, 0.0f, 1.0f);
    settings.accentAmount = std::clamp(std::max(profile.mossAffinity,
                                                profile.lichenAffinity),
                                       0.0f, 1.0f);
    settings.crackAmount = std::clamp(profile.fissureDepth * 0.7f, 0.0f, 1.0f);
    settings.relief = std::clamp(0.65f + 0.55f * profile.fissureDepth, 0.2f, 1.4f);
    settings.macroScale = 1.4f;
    settings.secondaryMix = std::clamp(0.25f + 0.4f * profile.plateIrregularity,
                                       0.0f, 1.0f);
    settings.jointTint = std::clamp(0.35f + 0.35f * profile.fissureDepth,
                                    0.0f, 1.0f);
    settings.colorVariation = 0.45f;
    settings.sdfEnabled = true;
    settings.technique = ProceduralCompositionTechnique::SurfaceShift;
}

void BotanicalBarkMaterial::applyAppearanceToTreeParameters(
    const BotanicalBarkProfile& bark, const BotanicalWoodProfile& wood,
    tree::TreeParameters& parameters) {
    parameters.barkMaterialBase = bark.materialBase;
    parameters.barkPrimaryColor = bark.matureColor;
    parameters.barkSecondaryColor = bark.youngColor;
    parameters.barkRoughness = std::clamp(bark.roughness, 0.0f, 1.0f);
    parameters.barkFissureDepth = std::clamp(bark.fissureDepth, 0.0f, 1.0f);
    parameters.barkFissureFrequency = std::clamp(bark.fissureDensity, 0.5f, 24.0f);
    parameters.barkPlateScale = std::clamp(bark.plateScale, 0.2f, 3.0f);
    parameters.barkCorkThickness = std::clamp(bark.corkThickness, 0.0f, 1.0f);
    parameters.barkPeeling = std::clamp(bark.peelAmount, 0.0f, 1.0f);
    if (bark.model == BotanicalBarkModel::CorkOak)
        parameters.barkType = tree::BarkType::Cork;
    else if (bark.model == BotanicalBarkModel::StrawberryTree)
        parameters.barkType = tree::BarkType::Peeling;
    else if (bark.model == BotanicalBarkModel::Olive)
        parameters.barkType = tree::BarkType::Twisted;
    else if (bark.model == BotanicalBarkModel::MaritimePine ||
             bark.model == BotanicalBarkModel::StonePine)
        parameters.barkType = tree::BarkType::ScalyPlates;
    else
        parameters.barkType = tree::BarkType::Fissured;
    // Wood profile influences only colour-facing bark parameters; exposed
    // wood is evaluated procedurally from the wood profile and never changes
    // branch topology here.
    if (wood.exposedColor.x >= 0.0f)
        parameters.barkPrimaryColor = glm::mix(parameters.barkPrimaryColor,
                                               wood.exposedColor, 0.08f);
}

void BotanicalBarkMaterial::applyMorphologyToTreeParameters(
    const BotanicalBarkProfile& bark, tree::TreeParameters& parameters) {
    parameters.trunkTwist = std::clamp(std::max(parameters.trunkTwist,
                                                bark.twist * 0.5f),
                                       0.0f, 1.5f);
    parameters.trunkKnotTendency = std::clamp(
        std::max(parameters.trunkKnotTendency, bark.knotTendency), 0.0f, 1.0f);
}

void BotanicalBarkMaterial::applyMorphologyToTreeParameters(
    const tree::BarkProfile& bark, tree::TreeParameters& parameters) {
    // Species presets already assign trunkKnotTendency from the authoritative
    // TrunkProfile; applying bark.knotTendency here would raise presets such
    // as banana (trunk 0.08, bark 0.10) and change pre-Task-24 geometry.
    parameters.trunkTwist = std::clamp(std::max(parameters.trunkTwist,
                                                bark.twist * 0.5f),
                                       0.0f, 1.5f);
}

void BotanicalBarkMaterial::applyToTreeParameters(
    const BotanicalBarkProfile& bark, const BotanicalWoodProfile& wood,
    tree::TreeParameters& parameters) {
    applyAppearanceToTreeParameters(bark, wood, parameters);
}
