#pragma once

#include <string>
#include <vector>

#include "src/core/character/AnatomicalPassage.hpp"

// Deterministic catalogue of major human anatomical passages (carpal tunnel,
// cubital tunnel, flexor/extensor retinacular regions, axillary passage,
// inguinal canal, femoral triangle, adductor canal, popliteal fossa, tarsal
// tunnel and plantar passages) used by connective-tissue clearance tests and
// future nerve/vessel reconstruction.
class AnatomicalPassageCatalogue {
public:
    static std::vector<AnatomicalPassage> createDefaultHuman();
    static const AnatomicalPassage* find(
        const std::vector<AnatomicalPassage>& passages, const char* id);
    static bool validate(const std::vector<AnatomicalPassage>& passages,
                         std::string* error = nullptr);
};
