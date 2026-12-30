#pragma once

#include <string>

// Six-slot semantic material identity metadata. Slots hold canonical
// `organ.species-slug` keys only; resolved brush integers never live here.
// An all-empty binding means no semantic binding is present (legacy
// compatibility only).
struct BotanicalMaterialBinding {
    std::string trunkBark;
    std::string branchBark;
    std::string rootBark;
    std::string exposedRoot;
    std::string deadwood;
    std::string detailWood;

    bool empty() const;
    bool validate(std::string* error = nullptr) const;
    bool operator==(const BotanicalMaterialBinding&) const = default;
};
