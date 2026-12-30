#pragma once

#include <string>
#include <vector>

#include "src/core/character/CardiopulmonaryStructure.hpp"

// Complete Task 14 cardiopulmonary / major-vascular structure catalogue:
// four heart chambers, wall/pericardial layers, valves and support, cardiac
// conduction system, coronary arteries/veins, lung lobes/fissures, tracheo-
// bronchial hierarchy down to alveolar structures/capillaries, pleural/
// pericardial layers, pulmonary arteries/veins and connected systemic
// arterial/venous trees. Explicit parent/inlet/outlet references encode the
// pulmonary and systemic circulation chains and airway branching hierarchy.
class CardiopulmonaryCatalogue {
public:
    static std::vector<CardiopulmonaryStructure> createDefaultHuman();
    static const CardiopulmonaryStructure* find(
        const std::vector<CardiopulmonaryStructure>& structures,
        const char* id);
    static int indexOf(
        const std::vector<CardiopulmonaryStructure>& structures,
        const char* id);
    static bool validate(
        const std::vector<CardiopulmonaryStructure>& structures,
        std::string* error = nullptr);
};
