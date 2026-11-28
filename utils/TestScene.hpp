#pragma once

#include "TestShape.hpp"
#include "SceneCameraPose.hpp"

// One selected TestShape rendered at the world origin. The loader stamps only
// this shape; the camera frames it from +Z.
class TestScene {
public:
    explicit TestScene(TestShape shape = TestShape::Octrahedron) : shape_(shape) {}

    TestShape shape() const { return shape_; }
    void setShape(TestShape shape) { shape_ = shape; }

    static SceneCameraPose cameraPose() {
        // 128-unit object: a ~150-unit eye distance fills the 60-degree view.
        return makeSceneCameraPose(glm::vec3(0.0f, 14.0f, 150.0f),
                                   0.0f, -5.0f, 0.0f);
    }

private:
    TestShape shape_ = TestShape::Octrahedron;
};
