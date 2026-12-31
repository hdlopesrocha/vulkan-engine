#pragma once

#include <string>
#include <vector>

#include "src/core/character/DigestiveStructure.hpp"

// Complete Task 15 digestive-system catalogue: oral cavity/palate/tongue/
// dentition/gingiva/salivary glands and ducts, pharynx/constrictors,
// oesophagus segments/sphincters/GE junction, stomach regions/curvatures/
// rugae/pylorus, duodenum/jejunum/ileum and folds/villi/microvilli,
// cecum/appendix/colon/flexures/rectum/anal canal with haustra/taeniae/
// epiploic appendages, liver lobes/surfaces/porta/lobules, biliary ducts and
// gallbladder, pancreas regions/ducts, peritoneal membranes/mesenteries/
// omenta/spaces and deterministic digestive-process flow stages.
class DigestiveCatalogue {
public:
    static std::vector<DigestiveStructure> createDefaultHuman();
    static const DigestiveStructure* find(
        const std::vector<DigestiveStructure>& structures,
        const char* id);
    static int indexOf(
        const std::vector<DigestiveStructure>& structures,
        const char* id);
    static bool validate(
        const std::vector<DigestiveStructure>& structures,
        std::string* error = nullptr);
};
