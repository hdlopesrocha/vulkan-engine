#pragma once

#include <glm/glm.hpp>
#include "src/ui/input/ControllerAction.hpp"
#include "src/ui/input/ControllerContext.hpp"
#include "src/core/commands/CommandManager.hpp"
#include "src/commands/camera/TranslateCameraCommand.hpp"
#include "src/commands/camera/RotateCameraCommand.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"

namespace {
    inline bool nonzero(const glm::vec3 &v) {
        return glm::abs(v.x) > 1e-12f || glm::abs(v.y) > 1e-12f || glm::abs(v.z) > 1e-12f;
    }
}

// Route the action to the camera or to the selected brush entry depending on
// the context's active page. Returns true if the brush was modified. Does
// nothing when the active page is a non-propagating (UI) page.
inline bool applyControllerAction(const ControllerContext &ctx, CommandManager *cm,
                                  Brush3dManager *brush, const ControllerAction &a) {
    if (ctx.isNoPropagate()) return false;
    if (!cm) return false;

    if (ctx.activeCategory() == PageCategory::CAMERA) {
        if (nonzero(a.translate))
            cm->queue(std::make_shared<TranslateCameraCommand>(a.translate));
        if (nonzero(a.rotateDeg))
            cm->queue(std::make_shared<RotateCameraCommand>(a.rotateDeg.x, a.rotateDeg.y, a.rotateDeg.z));
        return false;
    }

    // BRUSH category
    if (!brush) return false;
    BrushEntry *be = brush->getSelectedEntry();
    if (!be) return false;

    // Translate, rotate and scale are applied from whatever deltas are present,
    // independent of the active subpage, so the Brush > Transform subpage
    // combines all three operations at once.
    bool changed = false;
    if (nonzero(a.translate)) {
        // A directional drag segment. Time is the app clock, velocity is the
        // controller-driven world delta over the frame, and intensity is the
        // normalized controller magnitude (stick/trigger/axis).
        brushApplyTranslation(*be, a.translate, a.deltaTime,
                               a.timeSeconds, a.intensity);
        changed = true;
    }
    if (nonzero(a.rotateDeg)) {
        be->yaw += a.rotateDeg.x;
        be->pitch += a.rotateDeg.y;
        be->roll += a.rotateDeg.z;
        changed = true;
    }
    if (nonzero(a.scaleDelta)) {
        be->scale = glm::max(be->scale + a.scaleDelta, glm::vec3(0.001f));
        changed = true;
    }

    // Texture / Attribute remain on their dedicated subpages.
    const PageControl ctrl = ctx.activeControl();
    if (ctrl == PageControl::TEXTURE && a.textureDelta != 0) {
        be->materialIndex = std::max(0, be->materialIndex + a.textureDelta);
        changed = true;
    }
    if (ctrl == PageControl::ATTRIBUTE && a.attributeDelta != 0) {
        constexpr int kSdfTypeCount = 12; // keep in sync with Brush3dWidget::sdfTypeNames
        be->sdfType = (be->sdfType + a.attributeDelta) % kSdfTypeCount;
        if (be->sdfType < 0) be->sdfType += kSdfTypeCount;
        changed = true;
    }
    return changed;
}
