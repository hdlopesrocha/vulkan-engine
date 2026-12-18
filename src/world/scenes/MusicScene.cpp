#include "src/world/scenes/MusicScene.hpp"

namespace {
MusicScene::Capsule makeCapsule(glm::vec3 a, glm::vec3 b, float radius, int pattern) {
    MusicScene::Capsule c;
    c.a = a;
    c.b = b;
    c.radius = radius;
    c.pattern = pattern;
    return c;
}
} // namespace

const std::array<MusicScene::Capsule, MusicScene::kCapsuleCount>&
MusicScene::capsules() {
    static const std::array<Capsule, kCapsuleCount> kCapsules = {
        makeCapsule({-260.0f,  80.0f, -180.0f}, {260.0f,  80.0f, -180.0f}, 30.0f, 1),
        makeCapsule({-240.0f, 160.0f,  -60.0f}, {240.0f, 160.0f,  -60.0f}, 26.0f, 2),
        makeCapsule({-220.0f, 240.0f,   60.0f}, {220.0f, 240.0f,   60.0f}, 22.0f, 3),
        makeCapsule({-200.0f, 120.0f,  180.0f}, {200.0f, 120.0f,  180.0f}, 28.0f, 4),
        makeCapsule({   0.0f, 200.0f, -260.0f}, {  0.0f, 200.0f,  260.0f}, 24.0f, 5),
        makeCapsule({-140.0f, 300.0f,    0.0f}, {140.0f, 300.0f,    0.0f}, 20.0f, 8),
        makeCapsule({   0.0f,  60.0f,  -80.0f}, {  0.0f,  60.0f,   80.0f}, 32.0f, 9),
    };
    return kCapsules;
}

SceneCameraPose MusicScene::cameraPose() {
    return makeSceneCameraPose(glm::vec3(0.0f, 260.0f, 950.0f),
                               0.0f, -13.0f, 0.0f);
}
