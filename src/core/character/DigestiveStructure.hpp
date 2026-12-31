#pragma once

#include <cstdint>
#include <string>

#include "src/core/character/AnatomicalLayer.hpp"
#include "src/core/character/CharacterBoneId.hpp"
#include "src/core/character/CharacterRegion.hpp"
#include "src/core/character/DigestiveStructureKind.hpp"

// One identified digestive-tract, accessory-organ or peritoneal structure.
// Explicit parent/inlet/outlet references encode tract continuity, duct
// connections and mesenteric/peritoneal attachments for validation.
struct DigestiveStructure {
    std::string id;
    std::string displayName;
    std::string description;
    DigestiveStructureKind kind = DigestiveStructureKind::MouthStructure;
    AnatomicalLayer layer = AnatomicalLayer::OralDigestive;
    CharacterRegion region = CharacterRegion::Head;
    CharacterBoneId bone = CharacterBoneId::Skull;
    // 0 midline, 1 left (+X), 2 right (-X).
    uint32_t side = 0u;
    bool deep = false;
    std::string parentId;
    std::string inletId;
    std::string outletId;
    float wallThicknessMm = 0.0f;
    bool valid() const;
};
