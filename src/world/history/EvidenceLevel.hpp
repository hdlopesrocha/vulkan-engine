#pragma once

#include <string>

// Historical evidence strength attached to every time/place/style assertion.
// Documented = written/epigraphic/securely attributed; Archaeological =
// excavation/survey/standing-building phasing; Comparative = inference from
// well-documented parallels; Plausible = reconstruction within known
// constraints; Speculative = explicitly invented/uncertain variation.
enum class EvidenceLevel {
    Unspecified = 0,
    Documented,
    Archaeological,
    Comparative,
    Plausible,
    Speculative
};

const char* evidenceLevelName(EvidenceLevel level);
EvidenceLevel evidenceLevelFromName(const std::string& name);
