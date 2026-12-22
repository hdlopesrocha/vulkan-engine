#include "src/core/character/CharacterGaitParameters.hpp"

#include <cmath>

bool CharacterGaitParameters::valid() const {
    return std::isfinite(speed) && speed > 0.0f &&
           std::isfinite(cycleSeconds) && cycleSeconds > 0.05f &&
           std::isfinite(stanceFraction) && stanceFraction > 0.3f &&
           stanceFraction < 0.85f &&
           std::isfinite(startZ) &&
           std::isfinite(footLift) && footLift >= 0.0f &&
           std::isfinite(heelStrikePitch) && std::isfinite(toeOffPitch) &&
           std::isfinite(pelvisBaseOffset) && std::isfinite(pelvisBob) &&
           std::isfinite(pelvisSway) && std::isfinite(pelvisYaw) &&
           std::isfinite(pelvisRoll) && std::isfinite(spineLean) &&
           std::isfinite(spineCounterYaw) && std::isfinite(chestCounterYaw) &&
           std::isfinite(armSwing) && std::isfinite(armAbduction) &&
           std::isfinite(elbowBaseFlex) && std::isfinite(elbowSwingFlex) &&
           std::isfinite(wristSwing) && std::isfinite(headStabilization) &&
           std::isfinite(stanceWidth) && stanceWidth > 0.0f;
}
