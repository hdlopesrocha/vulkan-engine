#pragma once

#include <algorithm>

#include "src/core/types/TestTextConfig.hpp"
#include "src/core/types/TestShape.hpp"
#include "src/world/scenes/SceneCameraPose.hpp"
#include "src/world/trees/TreeShapeCatalog.hpp"

// One selected TestShape rendered at the world origin. The loader stamps only
// this shape; the camera frames it from +Z.
class TestScene {
public:
    explicit TestScene(TestShape shape = TestShape::Cube) : shape_(shape) {}

    TestShape shape() const { return shape_; }
    void setShape(TestShape shape) { shape_ = shape; }

    static SceneCameraPose cameraPose(
        TestShape shape, const TestTextConfig& text = TestTextConfig{}) {
        // The single text glyph is centred at the origin; frame the requested
        // world dimensions instead of the fixed catalogue box.
        if (shape == TestShape::Text) {
            const float h = std::max(text.heightMeters, 0.1f);
            const float w = (text.widthMeters > 0.0f)
                ? text.widthMeters : h * 1.3f;
            const float extent = std::max(std::max(h, w), text.depthMeters);
            return makeSceneCameraPose(
                glm::vec3(0.0f, extent * 0.1f, std::max(150.0f, extent * 2.2f)),
                0.0f, -5.0f, 0.0f);
        }
        // Most shapes fit the 128-unit catalogue box: a ~150-unit eye
        // distance fills the 60-degree view with a small margin. The swept
        // octahedron stacks a second copy above the centre (y in [-64,192]),
        // so it needs a taller frame.
        if (shape == TestShape::SweptOctrahedron) {
            return makeSceneCameraPose(glm::vec3(0.0f, 64.0f, 290.0f),
                                       0.0f, -4.0f, 0.0f);
        }
        // The plain Cube uses a three-quarter view so its three visible faces
        // make loaded/procedural texture comparison immediately readable. The
        // slightly lower aim centres the full 128 m box (the camera sits above
        // its top face, so a look-at-origin frame clips the bottom corner).
        if (shape == TestShape::Cube) {
            return makeSceneCameraPose(glm::vec3(120.0f, 100.0f, 150.0f),
                                       38.7f, -30.7f, 0.0f);
        }
        // The analytic video cubes need a three-quarter view; the default
        // head-on frame would show only the front face.
        if (shape >= TestShape::VideoCube1 && shape <= TestShape::VideoCube3) {
            return makeSceneCameraPose(glm::vec3(120.0f, 100.0f, 150.0f),
                                       38.7f, -27.5f, 0.0f);
        }
        // A chopped cube's corner spans the cube diagonal (~1.7x the face
        // size), so the 128-unit frame is too tight for the rock.
        if (shape == TestShape::Rock) {
            return makeSceneCameraPose(glm::vec3(0.0f, 24.0f, 220.0f),
                                       0.0f, -6.0f, 0.0f);
        }
        // The generated trees fill the box vertically (root on the bottom
        // face, crown up to +59) and reach ~46 units sideways.
        if (isTreeShape(shape)) {
            return makeSceneCameraPose(glm::vec3(0.0f, 10.0f, 205.0f),
                                       0.0f, -3.0f, 0.0f);
        }
        return makeSceneCameraPose(glm::vec3(0.0f, 14.0f, 150.0f),
                                   0.0f, -5.0f, 0.0f);
    }

private:
    TestShape shape_ = TestShape::Cube;
};
