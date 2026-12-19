#include "src/app/controllers/BrushPreviewController.hpp"
#include "src/app/controllers/BrushSdfFactory.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

#include "src/geometry/sdf/composition/CompositeBrushCompiler.hpp"
#include "src/geometry/sdf/composition/CompositePrimitive.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/render/gpu/core/VulkanApp.hpp"
#include "src/render/scene/SceneRenderer.hpp"
#include "src/render/passes/brush/BrushSdfRenderer.hpp"

namespace app {

uint32_t BrushPreviewController::width() const {
    return app_ ? app_->getWidth() : 1u;
}

uint32_t BrushPreviewController::height() const {
    return app_ ? app_->getHeight() : 1u;
}

void BrushPreviewController::update(uint32_t frameIndex) {
    if (!renderer_ || !renderer_->brushRenderer) return;

    BrushEntry* entry = manager_->getSelectedEntry();
    if (!entry) {
        // No brush: zero-radius bounds disable both the preview and the
        // solid PAINT/REMOVE evaluation.
        renderer_->brushRenderer->updateParams(frameIndex, BrushEntry{}, glm::vec3(0.0f),
                                                   glm::vec3(0.0f), 0.0f,
                                                   width(), height());
        renderer_->brushRenderer->setCompositeProgram(frameIndex, nullptr);
        return;
    }

    // Sweep start = the position captured on the previous frame (the same pair
    // applyBrushToScene consumes via (*sweepStart_)).
    // Diagnostic transform override (headless composite validation): forced
    // every frame because loading a scene replaces the manager's entries.
    // VULKAN_BRUSH_SCALE (uniform) / VULKAN_BRUSH_TRANSLATE=x,y,z.
    {
        static const char* scaleEnv = std::getenv("VULKAN_BRUSH_SCALE");
        static const char* translateEnv = std::getenv("VULKAN_BRUSH_TRANSLATE");
        if (scaleEnv != nullptr) {
            entry->scale = glm::vec3(std::max(1.0f, static_cast<float>(std::atof(scaleEnv))));
        }
        if (translateEnv != nullptr) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            if (std::sscanf(translateEnv, "%f,%f,%f", &x, &y, &z) == 3) {
                entry->translate = glm::vec3(x, y, z);
            }
        }
    }

    (*sweepStart_) = entry->sweepMode ? entry->previousTranslate : entry->translate;
    const BrushSdfTarget& target = entry->interpolationTarget;
    (*targetSweepStart_) = target.sweepMode ? target.previousTranslate : target.translate;
    const glm::vec3 targetSweepStart = (*targetSweepStart_);

    if (!entry->renderEnabled) {
        // Keep the sweep state advancing for a later re-enable/apply, but
        // publish an empty zero-radius description so neither the preview
        // pass nor the solid PAINT/REMOVE intersection renders this brush.
        renderer_->brushRenderer->updateParams(frameIndex, BrushEntry{},
                                               glm::vec3(0.0f),
                                               glm::vec3(0.0f), 0.0f,
                                               width(), height());
        renderer_->brushRenderer->setCompositeProgram(frameIndex, nullptr);
        if (entry->sweepMode) entry->previousTranslate = entry->translate;
        if (entry->useInterpolation && entry->interpolationTarget.sweepMode) {
            entry->interpolationTarget.previousTranslate =
                entry->interpolationTarget.translate;
        }
        return;
    }

    // Bounding sphere: union of the current and (for sweep mode) start
    // placements, each evaluated as a non-sweep primitive with its matching
    // model so capsule-style getSphere(model) calls see the right translate.
    // (SweepSignedDistanceFunction::getSphere reuses the outer model for both
    // ends, which collapses the trail for capsule-likes — so it is not used
    // here.) Padded for the optional effect displacement like the CPU effect
    // constructors (bias += amplitude * factor). The target's current/sweep
    // bounds are merged when interpolation is enabled.
    glm::vec3 boundsCenter(entry->translate);
    float boundsRadius = glm::length(entry->scale);
    app::brush::computeBrushBounds(*entry, (*sweepStart_), boundsCenter, boundsRadius);

    // Recursive composition: compile only when the authoritative CPU model
    // changed, then upload the cached linear program to this frame's buffers.
    if (entry->useComposite && entry->composite.hasRoot()) {
        if (!cachedComposite_.isUpToDateWith(entry->composite)) {
            cachedComposite_ = compileCompositeBrush(entry->composite);
        }
        renderer_->brushRenderer->setCompositeProgram(
            frameIndex, cachedComposite_.valid ? &cachedComposite_ : nullptr);

        // Conservative preview bounds: union of every primitive's bounding
        // sphere (effects and sweeps are padded the same way as the CPU path).
        bool first = true;
        for (const CompositePrimitive& primitive : entry->composite.primitives()) {
            const float radius = glm::length(primitive.scale) +
                (primitive.useEffect ? std::abs(primitive.effectAmplitude) : 0.0f) +
                (primitive.sweepMode ? glm::distance(primitive.previousTranslate,
                                                     primitive.translate) : 0.0f);
            if (radius <= 0.0f) continue;
            if (first) {
                boundsCenter = primitive.translate;
                boundsRadius = radius;
                first = false;
                continue;
            }
            const float distance = glm::distance(boundsCenter, primitive.translate);
            if (distance + radius > boundsRadius) {
                const float outer = distance + radius;
                if (distance > 1.0e-6f)
                    boundsCenter += (primitive.translate - boundsCenter) *
                                    ((outer - boundsRadius) / distance);
                boundsRadius = outer;
            }
        }
        renderer_->brushRenderer->updateParams(frameIndex, *entry, (*sweepStart_),
                                                   boundsCenter, boundsRadius,
                                                   width(), height(), targetSweepStart);
    } else {
        renderer_->brushRenderer->setCompositeProgram(frameIndex, nullptr);
        renderer_->brushRenderer->updateParams(frameIndex, *entry, (*sweepStart_),
                                                   boundsCenter, boundsRadius,
                                                   width(), height(), targetSweepStart);
    }

    // Advance the sweep start for the next frame's trail.
    if (entry->sweepMode) entry->previousTranslate = entry->translate;
    if (entry->useInterpolation && entry->interpolationTarget.sweepMode) {
        entry->interpolationTarget.previousTranslate = entry->interpolationTarget.translate;
    }
}


} // namespace app
