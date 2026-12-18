#pragma once

#include <memory>
#include <string>
#include <vector>
#include <GLFW/glfw3.h>
#include "src/ui/input/ControllerContext.hpp"
#include "src/ui/input/Brush3dManager.hpp"
#include "src/ui/widgets/RadialMenu.hpp"

class CommandManager;
class NunchukPublisher;
class GamepadPublisher;
class ControllerManager;
class Brush3dManager;
class TextureArrayManager;
namespace lighting { class DirectionalLight; }

// Controller-agnostic radial menu input handler.
// Encapsulates toggle detection, input routing, and ring interaction
// for all input sources (keyboard, gamepad, nunchuk, mouse).
class RadialMenuHandler {
public:
    enum class LabelRingKind { CONTROL, PAINT, DRAG, HSV, SHAPE };

    RadialMenuHandler(
        GLFWwindow* window,
        CommandManager* commandManager,
        RadialMenu* radialMenu,
        NunchukPublisher* nunchuk,
        GamepadPublisher* gamepad,
        ControllerManager* controllerManager,
        Brush3dManager* brushManager,
        TextureArrayManager* textureArrayManager,
        lighting::DirectionalLight* light
    );

    // Rebinds the radial Light page to the active scene's primary directional
    // light (null when the scene has none).
    void setLight(lighting::DirectionalLight* light) { light_ = light; }

    // Process radial menu toggle and input for the current frame.
    // Returns true if the radial menu is visible (callers should suppress
    // normal input when this returns true).
    bool update(uint32_t loadedTextureLayers);

    // Build and set the page tree on the radial menu.
    void setupPages();

private:
    // Detect toggle inputs (Home key, middle mouse, nunchuk Home, gamepad Start).
    void detectToggle();
    // Feed the correct input vector based on which controller is connected.
    void feedInputVector();
    // Queue a SetPageCommand for all controllers.
    void queueSetPageEvent(PageCategory cat, PageControl ctrl, BrushControlMode bm);

    GLFWwindow* window_;
    CommandManager* commandManager_;
    RadialMenu* menu_;
    NunchukPublisher* nunchuk_;
    GamepadPublisher* gamepad_;
    ControllerManager* cm_;
    Brush3dManager* brush_;
    TextureArrayManager* texArray_;
    lighting::DirectionalLight* light_;

    // Edge-detection state
    bool homePrev = false;
    bool middleMousePrev = false;
    bool textureSelectPrev = false;
    bool backPrev = false;

    // Label ring kind (which label ring is currently displayed)
    LabelRingKind labelRingKind = LabelRingKind::CONTROL;

    // Page tree (owned by handler, set on RadialMenu)
    std::vector<Page> pages_;

    std::vector<ImTextureID> textureScratch_;
};
