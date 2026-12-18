#include "src/ui/input/KeyboardPublisher.hpp"
#include "src/core/commands/CommandManager.hpp"
#include "src/core/math/Camera.hpp"

#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include "src/commands/camera/TranslateCameraCommand.hpp"
#include "src/commands/camera/RotateCameraCommand.hpp"
#include "src/commands/app/CloseWindowCommand.hpp"
#include "src/commands/app/ToggleFullscreenCommand.hpp"
#include "src/commands/brush/ApplyBrushCommand.hpp"
#include "src/ui/input/ControllerManager.hpp"
#include "src/ui/input/ControllerContext.hpp"
#include "src/ui/input/ControllerAction.hpp"
#include "src/ui/input/ControllerInput.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/geometry/sdf/composition/BrushEntry.hpp"
#include <algorithm>

// Returns true on the rising edge of a key press (press, not held).
static bool edgePressed(GLFWwindow* w, int key, bool& prev) {
    bool now = glfwGetKey(w, key) == GLFW_PRESS;
    bool pressed = now && !prev;
    prev = now;
    return pressed;
}

void KeyboardPublisher::update(GLFWwindow* window, CommandManager* commandManager, const Camera& cam, float deltaTime, ControllerManager* controllerManager, Brush3dManager* brushManager, bool flipRotation) {
    if (!window || !commandManager || !controllerManager) return;

    ControllerContext& kctx = controllerManager->keyboardContext;
    const ControllerParameters& cp = *controllerManager->getParameters();

    // Use Camera's configured speeds so UI changes in CameraWidget take effect.
    float velocity = cam.speed * deltaTime;
    float angDeg = glm::degrees(cam.angularSpeedRad) * deltaTime;
    float rotSign = flipRotation ? -1.0f : 1.0f;

    // Translate acceleration: exponential ramp matching the wiimote nunchuk.
    // Ramp runs while any translate key (WASD/QE) is held, resets when idle.
    bool anyTranslate = glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS
                     || glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS
                     || glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS
                     || glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS
                     || glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS
                     || glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS;
    if (anyTranslate) {
        translateTimer += deltaTime;
    } else {
        translateTimer = 0.0f;
    }
    float translateAccel = (std::exp(translateTimer) - 1.0f) / (std::exp(1.0f) - 1.0f);

    // ---- Map raw keys into a controller-agnostic action based on active page ----
    ControllerAction action;
    action.deltaTime = deltaTime;
    action.timeSeconds = static_cast<float>(glfwGetTime());
    action.intensity = 1.0f;
    glm::vec3 forward = cam.getForward();
    glm::vec3 up = cam.getUp();
    glm::vec3 right = cam.getRight();

    const PageCategory cat = kctx.activeCategory();
    const PageControl ctrl = kctx.activeControl();

    if (cat == PageCategory::CAMERA) {
        float vel = velocity * translateAccel;
        // Camera: WASD/QE translate and H/F/G/T/R/Y rotate are always active,
        // matching the original single-camera-page behaviour. On the Brush page,
        // translate (WASD/QE), rotate (H/F/G/T/R/Y) and scale (J/U, K/I, L/O) are
        // all always active so they work together; the Brush subpage only gates
        // the texture/attribute controls, and the mouse controller.
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) action.translate += forward * vel;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) action.translate -= forward * vel;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) action.translate += right * vel;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) action.translate -= right * vel;
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) action.translate += up * vel;
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) action.translate -= up * vel;
        if (glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS) action.rotateDeg.x += rotSign * -angDeg;
        if (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS) action.rotateDeg.x += rotSign *  angDeg;
        if (glfwGetKey(window, GLFW_KEY_G) == GLFW_PRESS) action.rotateDeg.y += rotSign * -angDeg;
        if (glfwGetKey(window, GLFW_KEY_T) == GLFW_PRESS) action.rotateDeg.y += rotSign *  angDeg;
        if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) action.rotateDeg.z += rotSign * -angDeg;
        if (glfwGetKey(window, GLFW_KEY_Y) == GLFW_PRESS) action.rotateDeg.z += rotSign *  angDeg;
    } else { // BRUSH
        float mSpeed = cp.cameraMoveSpeed * deltaTime;
        float aSpeed = cp.cameraAngularSpeedDeg * deltaTime;

        // Rotation (H/F/G/T/R/Y) is always active on the brush, exactly like the
        // camera, so the brush orients the same way regardless of subpage.
        if (glfwGetKey(window, GLFW_KEY_H) == GLFW_PRESS) action.rotateDeg.x += rotSign * -aSpeed;
        if (glfwGetKey(window, GLFW_KEY_F) == GLFW_PRESS) action.rotateDeg.x += rotSign *  aSpeed;
        if (glfwGetKey(window, GLFW_KEY_G) == GLFW_PRESS) action.rotateDeg.y += rotSign * -aSpeed;
        if (glfwGetKey(window, GLFW_KEY_T) == GLFW_PRESS) action.rotateDeg.y += rotSign *  aSpeed;
        if (glfwGetKey(window, GLFW_KEY_R) == GLFW_PRESS) action.rotateDeg.z += rotSign * -aSpeed;
        if (glfwGetKey(window, GLFW_KEY_Y) == GLFW_PRESS) action.rotateDeg.z += rotSign *  aSpeed;

        // Scale (J/U = X, K/I = Y, L/O = Z) is always active on the brush.
        if (glfwGetKey(window, GLFW_KEY_J) == GLFW_PRESS) action.scaleDelta.x += 0.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_U) == GLFW_PRESS) action.scaleDelta.x -= 0.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_K) == GLFW_PRESS) action.scaleDelta.y += 0.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_I) == GLFW_PRESS) action.scaleDelta.y -= 0.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_L) == GLFW_PRESS) action.scaleDelta.z += 0.5f * deltaTime;
        if (glfwGetKey(window, GLFW_KEY_O) == GLFW_PRESS) action.scaleDelta.z -= 0.5f * deltaTime;

        // Translation (WASD/QE) is always active on the brush, so translate,
        // rotate and scale all work together on the same Brush page.
        float msp = mSpeed * translateAccel;
        if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) action.translate += forward * msp;
        if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) action.translate -= forward * msp;
        if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) action.translate += right * msp;
        if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) action.translate -= right * msp;
        if (glfwGetKey(window, GLFW_KEY_E) == GLFW_PRESS) action.translate += up * msp;
        if (glfwGetKey(window, GLFW_KEY_Q) == GLFW_PRESS) action.translate -= up * msp;

        // Texture / Attribute subpages keep their own keys so they don't clash
        // with the always-active WASD/QE translate or H/F/G/T/R/Y rotate.
        if (ctrl == PageControl::TEXTURE) {
            if (glfwGetKey(window, GLFW_KEY_LEFT_BRACKET) == GLFW_PRESS) action.textureDelta -= 1;
            if (glfwGetKey(window, GLFW_KEY_RIGHT_BRACKET) == GLFW_PRESS) action.textureDelta += 1;
        } else if (ctrl == PageControl::ATTRIBUTE) {
            if (glfwGetKey(window, GLFW_KEY_Z) == GLFW_PRESS) action.attributeDelta -= 1;
            if (glfwGetKey(window, GLFW_KEY_X) == GLFW_PRESS) action.attributeDelta += 1;
        }
    }

    applyControllerAction(kctx, commandManager, brushManager, action);

    // Toggle fullscreen: F11 on key-down
    if (edgePressed(window, GLFW_KEY_F11, f11Prev)) {
        commandManager->queue(std::make_shared<ToggleFullscreenCommand>());
    }
    // Close window: ESC on key-down
    if (edgePressed(window, GLFW_KEY_ESCAPE, escPrev)) {
        commandManager->queue(std::make_shared<CloseWindowCommand>());
    }

    // Apply brush to scene: SPACE on key-down (only on Brush page)
    if (edgePressed(window, GLFW_KEY_SPACE, spacePrev) && cat == PageCategory::BRUSH) {
        commandManager->queue(std::make_shared<ApplyBrushCommand>());
    }

}
