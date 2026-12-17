#include "ProceduralSdfNodeOp.hpp"

#include <cstring>

namespace {

struct OpMeta {
    ProceduralSdfNodeOp op;
    const char* name;
    const char* category;
    const char* description;
};

const OpMeta kOps[] = {
    {ProceduralSdfNodeOp::Transform, "Transform", "Domain",
     "Translate, rotate, scale and warp the local cell coordinate."},
    {ProceduralSdfNodeOp::Repeat, "Repeat", "Domain",
     "Integer lattice / staggered / hex / radial repetition of following primitives."},
    {ProceduralSdfNodeOp::Instance, "Instance", "Domain",
     "Repeated instancing with per-cell jitter and variation."},
    {ProceduralSdfNodeOp::ResetDomain, "ResetDomain", "Domain",
     "Reset the domain stack to identity."},
    {ProceduralSdfNodeOp::Sphere, "Sphere", "Primitive",
     "Periodic signed-distance sphere."},
    {ProceduralSdfNodeOp::RoundBox, "RoundBox", "Primitive",
     "Rounded box solid; core of blocks, slabs and panels."},
    {ProceduralSdfNodeOp::Box, "Box", "Primitive",
     "Sharp box solid."},
    {ProceduralSdfNodeOp::Ellipsoid, "Ellipsoid", "Primitive",
     "Conservative ellipsoid solid for pebbles, clods and cells."},
    {ProceduralSdfNodeOp::Capsule, "Capsule", "Primitive",
     "Capsule along an axis; ridges, roots, bars and fibres."},
    {ProceduralSdfNodeOp::Cylinder, "Cylinder", "Primitive",
     "Capped cylinder solid."},
    {ProceduralSdfNodeOp::Cone, "Cone", "Primitive",
     "Tapered truncated cone with independent radii."},
    {ProceduralSdfNodeOp::Torus, "Torus", "Primitive",
     "Ring torus for knots, rims and curved tiles."},
    {ProceduralSdfNodeOp::HexPrism, "HexPrism", "Primitive",
     "Hexagonal prism for hex tiles, armour and honeycomb cells."},
    {ProceduralSdfNodeOp::Pebble, "Pebble", "Primitive",
     "Rounded irregular pebble with angularity and warp."},
    {ProceduralSdfNodeOp::Crystal, "Crystal", "Primitive",
     "Faceted crystal prism with tilted facets."},
    {ProceduralSdfNodeOp::Brick, "Brick", "Primitive",
     "Brick/block solid with bevel and per-cell mortar inset."},
    {ProceduralSdfNodeOp::Plank, "Plank", "Primitive",
     "Elongated rounded plank solid with anisotropic dimensions."},
    {ProceduralSdfNodeOp::Blade, "Blade", "Primitive",
     "Curved tapered grass/card blade."},
    {ProceduralSdfNodeOp::Leaf, "Leaf", "Primitive",
     "Flattened leaf-card ellipsoid with bend."},
    {ProceduralSdfNodeOp::FracturedSolid, "FracturedSolid", "Primitive",
     "Faceted fractured rock/chunk solid."},
    {ProceduralSdfNodeOp::NoisePerlin, "NoisePerlin", "Noise",
     "Periodic 3D gradient Perlin noise."},
    {ProceduralSdfNodeOp::NoiseFbm, "NoiseFbm", "Noise",
     "Periodic 3D fractal Brownian motion displacement."},
    {ProceduralSdfNodeOp::NoiseRidged, "NoiseRidged", "Noise",
     "Periodic ridged multifractal displacement."},
    {ProceduralSdfNodeOp::NoiseTurbulence, "NoiseTurbulence", "Noise",
     "Periodic turbulence displacement."},
    {ProceduralSdfNodeOp::NoiseWorley, "NoiseWorley", "Noise",
     "Periodic Worley distance field / crack network."},
    {ProceduralSdfNodeOp::NoiseVoronoi, "NoiseVoronoi", "Noise",
     "Periodic Voronoi cell field with edge and hash outputs."},
    {ProceduralSdfNodeOp::NoiseDirectional, "NoiseDirectional", "Noise",
     "Anisotropic directional streaks (grain, brushed metal, flow)."},
    {ProceduralSdfNodeOp::NoiseAnisotropic, "NoiseAnisotropic", "Noise",
     "Stretched anisotropic fBm noise."},
    {ProceduralSdfNodeOp::NoiseWave, "NoiseWave", "Noise",
     "Analytic integer-harmonic periodic wave."},
    {ProceduralSdfNodeOp::CsgUnion, "CsgUnion", "CSG",
     "Boolean union of two node results with explicit owner material."},
    {ProceduralSdfNodeOp::CsgSmoothUnion, "CsgSmoothUnion", "CSG",
     "Smooth boolean union with blend radius."},
    {ProceduralSdfNodeOp::CsgIntersection, "CsgIntersection", "CSG",
     "Boolean intersection of two node results."},
    {ProceduralSdfNodeOp::CsgSmoothIntersection, "CsgSmoothIntersection", "CSG",
     "Smooth boolean intersection with blend radius."},
    {ProceduralSdfNodeOp::CsgSubtraction, "CsgSubtraction", "CSG",
     "Carve inputB out of inputA."},
    {ProceduralSdfNodeOp::CsgSmoothSubtraction, "CsgSmoothSubtraction", "CSG",
     "Smooth carve of inputB out of inputA."},
    {ProceduralSdfNodeOp::CsgMaterialUnion, "CsgMaterialUnion", "CSG",
     "Material-aware smooth union preserving per-node material identity."},
    {ProceduralSdfNodeOp::Displace, "Displace", "Displacement",
     "Displace inputA SDF by a periodic field or reference."},
    {ProceduralSdfNodeOp::Strata, "Strata", "Displacement",
     "Geological strata bands and bedding recesses."},
    {ProceduralSdfNodeOp::Terrace, "Terrace", "Displacement",
     "Quantized terraces / stepped elevation."},
    {ProceduralSdfNodeOp::Fracture, "Fracture", "Displacement",
     "Voronoi fracture grooves and chunk boundaries."},
    {ProceduralSdfNodeOp::Erosion, "Erosion", "Displacement",
     "Weathering erosion of edges and surface relief."},
    {ProceduralSdfNodeOp::RealismWeathering, "RealismWeathering", "Realism",
     "Broad weathering, staining and surface aging."},
    {ProceduralSdfNodeOp::RealismMoss, "RealismMoss", "Realism",
     "Moss / lichen growth in recessed and low areas."},
    {ProceduralSdfNodeOp::RealismCracks, "RealismCracks", "Realism",
     "Crack network with joint colour and darkening."},
    {ProceduralSdfNodeOp::RealismPuddles, "RealismPuddles", "Realism",
     "Standing water in low basins with flattened reflective surface."},
    {ProceduralSdfNodeOp::RealismWetFilm, "RealismWetFilm", "Realism",
     "Thin moisture film, crevice water and gloss response."},
    {ProceduralSdfNodeOp::RealismRust, "RealismRust", "Realism",
     "Rust patches, pitting and oxidized material."},
    {ProceduralSdfNodeOp::RealismCorrosion, "RealismCorrosion", "Realism",
     "Corrosion pits and mineral bloom."},
    {ProceduralSdfNodeOp::RealismInclusions, "RealismInclusions", "Realism",
     "Embedded inclusions with their own material."},
    {ProceduralSdfNodeOp::RealismSediment, "RealismSediment", "Realism",
     "Sediment / dust accumulation in depressions."},
    {ProceduralSdfNodeOp::RealismDirectionalWear, "RealismDirectionalWear", "Realism",
     "Directional wear, grain streaks and flow marks."},
    {ProceduralSdfNodeOp::RealismEdgeWear, "RealismEdgeWear", "Realism",
     "Exposed edge wear and brightened rims."},
    {ProceduralSdfNodeOp::RealismManufacturingDefects, "RealismManufacturingDefects",
     "Realism", "Chips, scratches, seams and manufacturing defects."},
    {ProceduralSdfNodeOp::RealismCavityDirt, "RealismCavityDirt", "Realism",
     "Dirt accumulation in cavities and joints."},
    {ProceduralSdfNodeOp::RealismLava, "RealismLava", "Realism",
     "Glowing molten fissures on a crust (non-water fluid)."},
    {ProceduralSdfNodeOp::RealismMineral, "RealismMineral", "Realism",
     "Mineral veins, crystal glints and faceting."},
    {ProceduralSdfNodeOp::MaterialTint, "MaterialTint", "Material",
     "Blend an independent material slot over the input result."},
};

const OpMeta* metaFor(ProceduralSdfNodeOp op) {
    for (const OpMeta& m : kOps) {
        if (m.op == op) return &m;
    }
    return nullptr;
}

}  // namespace

const char* proceduralSdfNodeOpName(ProceduralSdfNodeOp op) {
    const OpMeta* m = metaFor(op);
    return m ? m->name : "Unknown";
}

const char* proceduralSdfNodeOpCategory(ProceduralSdfNodeOp op) {
    const OpMeta* m = metaFor(op);
    return m ? m->category : "Unknown";
}

const char* proceduralSdfNodeOpDescription(ProceduralSdfNodeOp op) {
    const OpMeta* m = metaFor(op);
    return m ? m->description : "";
}

bool proceduralSdfNodeOpFromName(const char* name, ProceduralSdfNodeOp& out) {
    if (!name) return false;
    for (const OpMeta& m : kOps) {
        if (std::strcmp(m.name, name) == 0) {
            out = m.op;
            return true;
        }
    }
    return false;
}

bool proceduralSdfNodeOpIsDomain(ProceduralSdfNodeOp op) {
    return op == ProceduralSdfNodeOp::Transform ||
           op == ProceduralSdfNodeOp::Repeat ||
           op == ProceduralSdfNodeOp::Instance ||
           op == ProceduralSdfNodeOp::ResetDomain;
}

bool proceduralSdfNodeOpIsPrimitive(ProceduralSdfNodeOp op) {
    return op >= ProceduralSdfNodeOp::Sphere &&
           op <= ProceduralSdfNodeOp::FracturedSolid;
}

bool proceduralSdfNodeOpIsNoise(ProceduralSdfNodeOp op) {
    return op >= ProceduralSdfNodeOp::NoisePerlin &&
           op <= ProceduralSdfNodeOp::NoiseWave;
}

bool proceduralSdfNodeOpIsCsg(ProceduralSdfNodeOp op) {
    return op >= ProceduralSdfNodeOp::CsgUnion &&
           op <= ProceduralSdfNodeOp::CsgMaterialUnion;
}

bool proceduralSdfNodeOpIsDisplacement(ProceduralSdfNodeOp op) {
    return op >= ProceduralSdfNodeOp::Displace &&
           op <= ProceduralSdfNodeOp::Erosion;
}

bool proceduralSdfNodeOpIsRealism(ProceduralSdfNodeOp op) {
    return op >= ProceduralSdfNodeOp::RealismWeathering &&
           op <= ProceduralSdfNodeOp::RealismMineral;
}

bool proceduralSdfNodeOpIsMaterial(ProceduralSdfNodeOp op) {
    return op == ProceduralSdfNodeOp::MaterialTint;
}

int proceduralSdfNodeOpRequiredInputs(ProceduralSdfNodeOp op) {
    if (proceduralSdfNodeOpIsDomain(op) || proceduralSdfNodeOpIsPrimitive(op))
        return 0;
    if (proceduralSdfNodeOpIsCsg(op)) return 2;
    if (op == ProceduralSdfNodeOp::NoisePerlin ||
        op == ProceduralSdfNodeOp::NoiseFbm ||
        op == ProceduralSdfNodeOp::NoiseRidged ||
        op == ProceduralSdfNodeOp::NoiseTurbulence ||
        op == ProceduralSdfNodeOp::NoiseWorley ||
        op == ProceduralSdfNodeOp::NoiseVoronoi ||
        op == ProceduralSdfNodeOp::NoiseDirectional ||
        op == ProceduralSdfNodeOp::NoiseAnisotropic ||
        op == ProceduralSdfNodeOp::NoiseWave)
        return 0;
    return 1;
}

bool proceduralSdfNodeOpOptionalInput(ProceduralSdfNodeOp op) {
    return proceduralSdfNodeOpIsNoise(op);
}

const char* proceduralSdfNodeParamName(ProceduralSdfNodeOp op, int bank,
                                       int component) {
    static const char* kVec[4] = {"x", "y", "z", "w"};
    if (component < 0 || component >= 4) return "?";
    const char* suffix = kVec[component];
    if (proceduralSdfNodeOpIsDomain(op)) {
        if (op == ProceduralSdfNodeOp::Transform) {
            static const char* namesA[4] = {"Offset X", "Offset Y", "Offset Z", "Scale"};
            static const char* namesB[4] = {"Rot X", "Rot Y", "Rot Z", "Warp"};
            return bank == 0 ? namesA[component] : namesB[component];
        }
        if (op == ProceduralSdfNodeOp::Repeat) {
            static const char* namesA[4] = {"Repeat X", "Repeat Y", "Repeat Z", "Jitter"};
            static const char* namesB[4] = {"Stagger", "Mode", "Phase", "Seed"};
            return bank == 0 ? namesA[component] : namesB[component];
        }
        if (op == ProceduralSdfNodeOp::Instance) {
            static const char* namesA[4] = {"Instances X", "Instances Y", "Instances Z", "Variation"};
            static const char* namesB[4] = {"Offset", "Mode", "Phase", "Seed"};
            return bank == 0 ? namesA[component] : namesB[component];
        }
    }
    if (proceduralSdfNodeOpIsPrimitive(op)) {
        static const char* namesA[4] = {"Size X / Radius", "Size Y / Radius", "Size Z", "Roundness / Height"};
        static const char* namesB[4] = {"Aspect / Sides", "Tilt / Bend", "Offset Z", "Seed / Phase"};
        return bank == 0 ? namesA[component] : namesB[component];
    }
    if (proceduralSdfNodeOpIsNoise(op)) {
        static const char* namesA[4] = {"Frequency X", "Frequency Y", "Frequency Z", "Amplitude"};
        static const char* namesB[4] = {"Octaves / Jitter", "Stretch / Detail", "Bias / Width", "Seed"};
        return bank == 0 ? namesA[component] : namesB[component];
    }
    if (proceduralSdfNodeOpIsCsg(op)) {
        static const char* namesA[4] = {"Blend Radius", "Material Sharpness", "Relief Weight", "Bias"};
        static const char* namesB[4] = {"Detail", "Roughness Blend", "Wetness Blend", "Seed"};
        return bank == 0 ? namesA[component] : namesB[component];
    }
    if (proceduralSdfNodeOpIsDisplacement(op) || proceduralSdfNodeOpIsRealism(op) ||
        proceduralSdfNodeOpIsMaterial(op)) {
        static const char* namesA[4] = {"Strength", "Frequency / Scale", "Width / Threshold", "Seed / Offset"};
        static const char* namesB[4] = {"Anisotropy", "Detail / Bias", "Height Bias", "Mask / Sharpness"};
        return bank == 0 ? namesA[component] : namesB[component];
    }
    (void)op;
    return suffix;
}
