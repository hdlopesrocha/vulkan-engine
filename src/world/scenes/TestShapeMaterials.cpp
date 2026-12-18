#include "src/world/scenes/TestShapeMaterials.hpp"

#include "src/geometry/materials/SceneMaterialTable.hpp"
#include "src/world/trees/TreeShapeCatalog.hpp"

namespace {

bool isVideoShape(TestShape shape) {
    return shape == TestShape::VideoCube ||
           (shape >= TestShape::VideoSphere1 && shape <= TestShape::VideoSphere3) ||
           (shape >= TestShape::VideoCube1 && shape <= TestShape::VideoCube3);
}

bool isMultiMaterialShape(TestShape shape) {
    return shape == TestShape::GrassSandSphere ||
           shape == TestShape::CompositeBlend;
}

}  // namespace

int testShapeMaterialRoleCount(TestShape shape) {
    if (isVideoShape(shape)) return 0;
    if (isMultiMaterialShape(shape)) return 2;
    return 1;
}

TestShapeMaterialRole testShapeMaterialRole(TestShape shape, int role) {
    if (isMultiMaterialShape(shape)) {
        if (role == 0) return {"Material A (Grass blend)", 3};
        return {"Material B (Sand blend)", 8};
    }
    if (role != 0) return {"Main texture", 7};

    if (shape >= TestShape::DirectionalSphereTriangles &&
        shape <= TestShape::DirectionalSphereRidged) {
        return {"Main texture", 7};
    }
    if (shape == TestShape::SdfGivenCube) {
        return {"Main texture", 6};
    }
    if (isTreeShape(shape)) {
        return {"Bark texture", kSceneLayerBark006};
    }
    switch (shape) {
        case TestShape::Torus:
            return {"Main texture", 3};
        case TestShape::Cylinder:
        case TestShape::HexagonalPrism:
            return {"Main texture", 4};
        case TestShape::TaperedCylinder:
        case TestShape::TaperedCapsule:
        case TestShape::SvgExtrusion:
        case TestShape::Extrude:
        case TestShape::Revolve:
        case TestShape::RevolveX:
        case TestShape::RevolvedVesica:
        case TestShape::CappedTorus:
            return {"Main texture", 11};
        case TestShape::Mirror:
            return {"Main texture", 6};
        case TestShape::PerlinDistort:
        case TestShape::PerlinCarve:
        case TestShape::RidgedNoiseDistort:
        case TestShape::RidgedNoiseCarve:
        case TestShape::SineDistort:
        case TestShape::VoronoiDistort:
        case TestShape::VoronoiDistortInverse:
            return {"Main texture", 15};
        case TestShape::SweptOctrahedron:
            return {"Main texture", 16};
        default:
            return {"Main texture", 7};
    }
}
