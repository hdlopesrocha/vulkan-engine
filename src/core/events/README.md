# `src/core/events/`

Input and event layer shared by the application and the controllers. The
folder provides the event base/manager, the per-controller page trees, the
keyboard/mouse/gamepad/Wiimote publishers and the concrete event payloads that
`MyApp` and the editor systems consume.

**API reference:** [API.md](API.md)

> **Command-driven flow:** app/input/UI intents are queued as commands on
> `CommandManager` (`src/core/commands/`). `src/app/commands/CommandRouter`
> translates each concrete command in `src/commands/` into an event in
> `src/events/` (or an existing payload here) and queues it on `EventManager`.
> Subscribed handlers (`MyApp`, `Camera`, terrain listeners) execute/react.


## Contents

| File / folder | Purpose |
|---|---|
| `Event.hpp`, `IEventHandler.hpp` | `Event` base class and the `onEvent(EventPtr)` handler interface. |
| `EventManager.hpp/.cpp` | Mutex-guarded handler list and event queue: `publish()` delivers immediately, `queue()` plus `processQueued()` delivers FIFO later. |
| `ControllerPage.hpp`, `ControllerContext.hpp` | Two-level page tree (category page -> control subpage) per controller, active-path navigation, non-propagating UI pages. |
| `ControllerManager.hpp`, `ControllerParameters.hpp` | Owns the keyboard/mouse/gamepad/Wiimote contexts, shared speed tunables and per-controller brush apply mode; can switch all four contexts together. |
| `PageCategory.hpp`, `PageControl.hpp`, `BrushApplyMode.hpp` | Enums for the active category (camera/brush/light), subpage control and Click-vs-Drag brush application. |
| `ControllerAction.hpp` | `ControllerAction` aggregate: controller-agnostic translate/rotate/scale, texture/attribute and brush-segment deltas produced by every publisher. |
| `ControllerInput.hpp` | `applyControllerAction()`, which routes `ControllerAction` deltas to the camera or selected brush according to the active page. |
| `KeyboardPublisher.hpp/.cpp` | Polls GLFW keys each frame and publishes camera/brush actions, fullscreen, close and brush-apply events. |
| `MousePublisher.hpp/.cpp` | Chains the GLFW scroll callback and maps drag/scroll to camera actions per mouse page; suppresses camera events while ImGui captures the mouse. |
| `GamepadPublisher.hpp/.cpp` | Polls the first GLFW joystick with a deadzone, caches buttons and applies stick and button actions through `ControllerManager`. |
| `NunchukPublisher.hpp/.cpp`, `WiimoteState.hpp` | Wiimote/Nunchuk support through wiiuse: background auto-connect, MotionPlus aim/color control, full sensor state snapshot for the UI. |
| `RadialMenuHandler.hpp/.cpp` | Controller-agnostic radial-menu driver: toggle detection (Home key/mouse/nunchuk/gamepad), input vectors, page setup, texture/label/HSV rings. |
| `TranslateCameraEvent.hpp`, `RotateCameraEvent.hpp`, `CameraMovedEvent.hpp` | Camera delta translation, Euler rotation, and a notification with the new world position for camera-following systems. |
| `ApplyBrushToSceneEvent.hpp`, `SetBrush*Event.hpp` | Brush application, control mode, drag mode, paint mode, SDF type, texture index and HSV component edits. |
| `SetPageEvent.hpp`, `SetLightEvent.hpp`, `SetGraphicsQualityEvent.hpp` | Switch a controller page, set light azimuth/elevation, and queue a graphics-quality preset. |
| `CloseWindowEvent.hpp`, `ToggleFullscreenEvent.hpp` | Window lifecycle requests with no payload. |

## Notes

- `EventManager::publish()` is effectively main-thread only; its dispatch
  scratch vector is reused and is not safe against concurrent publishers.
  Handlers are non-owning, so unsubscribing before destruction is the caller's
  responsibility.
- Publishers own no scene state: they map raw input to `ControllerAction` and
  let `applyControllerAction()` decide between camera and brush. The UI subpage
  sets `propagate = false`, which is how raw input reaches ImGui untouched.
- `NunchukPublisher` is compiled against the vendored `third_party/wiiuse`;
  `RadialMenuHandler` pairs with `src/ui/widgets/RadialMenu` for presentation.
