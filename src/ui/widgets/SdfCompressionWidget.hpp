#pragma once

#include <functional>
#include <memory>

#include "src/ui/widgets/Widget.hpp"

class Scene;

// Per-scene adaptive SDF compression panel: chooses the algorithm/preset,
// exposes quality, optimizer and LOD controls and reports measured stats.
class SdfCompressionWidget : public Widget {
public:
    explicit SdfCompressionWidget(std::function<Scene*()> sceneProvider);

    void render() override;

private:
    std::function<Scene*()> sceneProvider_;
};
