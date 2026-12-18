# `src/ui/input/` API

| Header | Public contract |
|---|---|
| `KeyboardPublisher.hpp` | `update(GLFWwindow*, CommandManager*, const Camera&, float, ControllerManager*, Brush3dManager*, bool)`. |
| `MousePublisher.hpp` | `attachWindow(GLFWwindow*)`; `update(CommandManager*, const Camera&, ControllerManager*, Brush3dManager*, bool)`. |
| `GamepadPublisher.hpp` | `update(CommandManager*, const Camera&, float, ControllerManager*, Brush3dManager*, bool)`. |
| `NunchukPublisher.hpp` | `applyControls(CommandManager*, const Camera&, float, ControllerManager*, Brush3dManager*, const Octree*)`. |
| `ControllerInput.hpp` | `applyControllerAction(const ControllerContext&, CommandManager*, Brush3dManager*, const ControllerAction&)`. |
| `ControllerContext.hpp`, `ControllerPage.hpp`, `ControllerManager.hpp`, `ControllerParameters.hpp`, `ControllerAction.hpp` | Page tree, controller tunables and action aggregate. |
| `Brush3dManager.hpp` | Brush entry list, selection and shared control/paint/drag modes. |
| `SetBrush*Event.hpp`, `SetPageEvent.hpp` | Legacy event payloads emitted by `CommandRouter` and consumed by `MyApp`. |

Command vocabulary enums live in `src/core/types/`: `BrushControlMode`,
`BrushPaintMode`, `BrushDragMode`, `PageCategory`, `PageControl`.
