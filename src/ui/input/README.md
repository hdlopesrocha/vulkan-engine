# `src/ui/input/`

Input publishers and controller input state. Publishers map raw keyboard, mouse,
gamepad, nunchuk/Wiimote input into commands queued on `CommandManager`
(`src/core/commands/`): camera translate/rotate, window close/fullscreen, brush
apply and brush/page/light commands. They no longer publish imperative events
directly; `src/app/commands/CommandRouter` translates commands to events for
`MyApp`, `Camera` and terrain listeners.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `KeyboardPublisher.hpp/.cpp` | Polls GLFW keyboard and queues camera/brush/window commands. |
| `MousePublisher.hpp/.cpp` | Scroll callback + drag/scroll camera commands per mouse page. |
| `GamepadPublisher.hpp/.cpp` | Polls the first GLFW gamepad, caches buttons/sticks and queues controller commands. |
| `NunchukPublisher.hpp/.cpp`, `WiimoteState.hpp` | Wiiuse auto-connect/polling and Nunchuk controller commands. |
| `ControllerContext.hpp`, `ControllerPage.hpp`, `ControllerManager.hpp`, `ControllerParameters.hpp`, `ControllerAction.hpp`, `ControllerInput.hpp` | Per-controller two-level page tree, shared tunables, aggregated action record and `applyControllerAction()` routing to camera/brush commands. |
| `Brush3dManager.hpp` | Shared brush list selection/control/paint/drag state. |
| `SetBrush*Event.hpp`, `SetPageEvent.hpp` | Legacy editor event payloads still emitted by `CommandRouter` from the corresponding brush/page commands and handled by `MyApp`. |

Shared command vocabulary enums moved to `src/core/types/`:
`BrushControlMode.hpp`, `BrushPaintMode.hpp`, `BrushDragMode.hpp`,
`PageCategory.hpp`, `PageControl.hpp`.
