#include "src/geometry/procedural/lab/LabDistributionStyle.hpp"

const char* labDistributionStyleName(LabDistributionStyle style) {
    switch (style) {
        case LabDistributionStyle::Smooth: return "Smooth Blend";
        case LabDistributionStyle::Organic: return "Organic Transitions";
        case LabDistributionStyle::Sharp: return "Sharp Transitions";
        case LabDistributionStyle::NoiseDriven: return "Noise-Driven Patches";
        default: return "Unknown";
    }
}
