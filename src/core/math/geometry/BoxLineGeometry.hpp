#pragma once
#include "src/core/math/geometry/Geometry.hpp"
#include "src/core/math/geometry/BoundingBox.hpp"

class BoxLineGeometry : public Geometry {
public:
    BoxLineGeometry(const BoundingBox &box);
};

 
