#include "CompositePrimitive.hpp"

#include "../../types/BrushEntry.hpp"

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

BrushEntry brushEntryFromCompositePrimitive(const CompositePrimitive& primitive) {
    BrushEntry entry;
    entry.sdfType = primitive.sdfType;
    entry.materialIndex = primitive.materialIndex;
    entry.scale = primitive.scale;
    entry.translate = primitive.translate;
    entry.rot = primitive.rot;
    entry.minSize = primitive.minSize;
    entry.useEffect = primitive.useEffect;
    entry.effectType = primitive.effectType;
    entry.effectAmplitude = primitive.effectAmplitude;
    entry.effectFrequency = primitive.effectFrequency;
    entry.effectThreshold = primitive.effectThreshold;
    entry.effectCellSize = primitive.effectCellSize;
    entry.effectBrightness = primitive.effectBrightness;
    entry.effectContrast = primitive.effectContrast;
    entry.capsuleA = primitive.capsuleA;
    entry.capsuleB = primitive.capsuleB;
    entry.capsuleRadius = primitive.capsuleRadius;
    entry.torusRadii = primitive.torusRadii;
    entry.taperedCylinderRadii = primitive.taperedCylinderRadii;
    entry.taperedCapsuleRadii = primitive.taperedCapsuleRadii;
    entry.prismSides = primitive.prismSides;
    entry.prismRadius = primitive.prismRadius;
    entry.prismHalfDepth = primitive.prismHalfDepth;
    entry.sweepMode = primitive.sweepMode;
    entry.previousTranslate = primitive.previousTranslate;
    entry.hsv = primitive.hsv;
    entry.svgPath = primitive.svgPath;
    entry.svgTintFromFill = primitive.svgTintFromFill;
    return entry;
}
