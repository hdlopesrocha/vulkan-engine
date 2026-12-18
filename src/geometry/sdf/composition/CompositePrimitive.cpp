#include "src/geometry/sdf/composition/CompositePrimitive.hpp"

#include "src/geometry/sdf/composition/BrushEntry.hpp"

CompositePrimitive compositePrimitiveFromEntry(const BrushEntry& entry) {
    CompositePrimitive p;
    p.sdfType = entry.sdfType;
    p.materialIndex = entry.materialIndex;
    p.scale = entry.scale;
    p.translate = entry.translate;
    p.rot = entry.rot;
    p.minSize = entry.minSize;
    p.useEffect = entry.useEffect;
    p.effectType = entry.effectType;
    p.effectAmplitude = entry.effectAmplitude;
    p.effectFrequency = entry.effectFrequency;
    p.effectThreshold = entry.effectThreshold;
    p.effectCellSize = entry.effectCellSize;
    p.effectBrightness = entry.effectBrightness;
    p.effectContrast = entry.effectContrast;
    p.capsuleA = entry.capsuleA;
    p.capsuleB = entry.capsuleB;
    p.capsuleRadius = entry.capsuleRadius;
    p.torusRadii = entry.torusRadii;
    p.taperedCylinderRadii = entry.taperedCylinderRadii;
    p.taperedCapsuleRadii = entry.taperedCapsuleRadii;
    p.prismSides = entry.prismSides;
    p.prismRadius = entry.prismRadius;
    p.prismHalfDepth = entry.prismHalfDepth;
    p.sweepMode = entry.sweepMode;
    p.previousTranslate = entry.previousTranslate;
    p.hsv = entry.hsv;
    p.svgPath = entry.svgPath;
    p.svgTintFromFill = entry.svgTintFromFill;
    return p;
}
