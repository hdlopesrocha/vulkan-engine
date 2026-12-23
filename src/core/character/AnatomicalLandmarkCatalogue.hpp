#pragma once

#include <string>
#include <vector>

#include "src/core/character/AnatomicalLandmark.hpp"
#include "src/core/character/CharacterSkeleton.hpp"

// Deterministic anatomical landmark catalogue: bony landmarks, joint centres,
// knuckles and muscle/tendon insertions with stable keys.
class AnatomicalLandmarkCatalogue {
public:
    static std::vector<AnatomicalLandmark> createDefaultHuman(
        const CharacterSkeleton& skeleton);
    static const AnatomicalLandmark* find(
        const std::vector<AnatomicalLandmark>& landmarks, const char* key);
    static bool validate(const std::vector<AnatomicalLandmark>& landmarks,
                         std::string* error = nullptr);
};
