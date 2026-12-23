#pragma once

#include <string>
#include <vector>

#include "src/core/character/CharacterAnatomyProfile.hpp"
#include "src/core/character/CharacterValidationCamera.hpp"

// Validation data for the anatomy subsystem: standard inspection camera
// views (front/back/left/right/three-quarter/top/face/hands/feet close-ups)
// and profile/skeleton sanity checks used by tests and editor buttons.
class CharacterAnatomyValidation {
public:
    static std::vector<CharacterValidationCamera> cameraViews();
    static const CharacterValidationCamera* findCamera(const char* key);
    static bool validateProfile(const CharacterAnatomyProfile& profile,
                                std::string* error = nullptr);
    static bool validateCamera(const CharacterValidationCamera& camera,
                               std::string* error = nullptr);
};
