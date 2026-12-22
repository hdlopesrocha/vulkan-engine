# Commands and events

Application behaviours are command-driven and event-notified:

```
input / UI widgets / menus / agent
        │  queue(Command)
        ▼
CommandManager (src/core/commands/)
        │  publish/processQueued -> onCommand
        ▼
CommandRouter (src/app/commands/)
        │  queue(Event)
        ▼
EventManager (src/core/events/)
        │  processQueued -> onEvent
        ├── Camera (TranslateCameraEvent / RotateCameraEvent)
        ├── MyApp (scene, brush, render, world, lab, export, lifecycle events)
        └── SceneContentBuilder terrain listeners (CameraMovedEvent)
```

## Contracts

- `Command` (`src/core/commands/Command.hpp`) has a stable `name()` and is
  published via `CommandManager` (`subscribe`, `unsubscribe`, `publish`,
  `queue`, `processQueued`). `MyApp::update` drains commands before events each
  frame (`updateBoot` drains both during startup).
- Concrete commands live in `src/commands/<domain>/`, one type per header:
  `app/` (close/fullscreen/theme), `camera/` (translate/rotate/pose/motion/
  orbit/zoom/reset lab), `scene/` (generate/load/tabs/test shape/tree/text/
  material/camera reset), `brush/` (apply/texture/SDF/control/paint/drag/HSV/
  select/undo/page), `render/` (quality, feature gates, grass/vegetation scale,
  texture size, debug mode, reset), `world/` (light angle, season/time/preset/
  weather enabled, layer lifecycle/visibility/renderer/repopulate), `lab/`
  (entries/preview mode) and `export/` (Blender export start/cancel).
- Concrete events live in `src/events/<domain>/`; existing core/input event
  payloads remain supported and are emitted by `CommandRouter` for the matching
  commands. Every new event is handled by subscribed `MyApp::onEvent`.
- Input publishers (`src/ui/input/`) and editor widgets (`GraphicsQualityWidget`,
  `Brush3dWidget`, `RadialMenuHandler`) take `CommandManager*` and queue
  commands. `MyApp` menus, scene/tree/test/lab callbacks and boot quit/escape
  also queue commands.

## Animation Lab authoritative boundary

`AnimationCommand` (`src/core/animation/AnimationCommand.hpp`) is the
first-class serializable command value; `AnimationCommandRuntime` executes it
through `AnimationCommandRegistry` and an `AnimationSceneHost` (CPU logical
host or `AnimationAppSceneHost` over `MyApp`). The `CommandManager` bridge uses
`SubmitAnimationCommand` → `AnimationCommandSubmittedEvent` → `MyApp::onEvent`
→ `AnimationStudioController::submitAnimationCommand`; recording occurs once
at the validated runtime boundary and `recordExternal()`/runtime submission are
idempotent by command id, so events published after execution never record a
second time. Live brush apply in `MyApp::applyBrushToScene()` submits
Create/Edit (when the brush record changed) plus a complete-snapshot
`ApplyBrush` command through the same runtime; normal keyboard/event paths
converge on it. Other scene-changing `MyApp::onEvent` handlers (camera/pose,
weather preset/enabled, season, time-of-day and layer add/remove/rename/
visibility/renderer events) translate the handled operation into one already-
executed serializable command via `AnimationStudioController::recordExternalAnimationCommand()`;
`recordExternal()` is idempotent by id, so the event phase never records a
second time. See [`animation-project.md`](animation-project.md).

## Verification

`make -j8 debug` compiles the command/event bus and translation layer. The
dependency layer graph stays acyclic with `src/commands` and `src/events`
between `world` and `render`/`ui`/`app`.
