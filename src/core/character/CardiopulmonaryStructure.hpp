#pragma once

#include <cstdint>
#include <string>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CardiopulmonaryStructureKind.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"

// One identified cardiopulmonary, airway or major-vascular structure. The
// catalogue provides explicit parent/flow connectivity so tests can verify
// the complete pulmonary and systemic circulation chains and lobar/bronchial
// hierarchy independently of rendering.
struct CardiopulmonaryStructure {
    std::string id;
    std::string displayName;
    std::string description;
    CardiopulmonaryStructureKind kind = CardiopulmonaryStructureKind::HeartChamber;
    AnatomicalLayer layer = AnatomicalLayer::HeartMyocardium;
    CharacterRegion region = CharacterRegion::Thorax;
    CharacterBoneId bone = CharacterBoneId::Chest;
    // 0 midline, 1 left (+X), 2 right (-X).
    uint32_t side = 0u;
    bool deep = false;
    std::string parentId;
    std::string inletId;
    std::string outletId;
    float wallThicknessMm = 0.0f;
    bool valid() const;
};
