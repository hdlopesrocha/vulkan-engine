# `src/commands/`

Application command catalog (tier 3 contract layer). Commands are typed intents for every app-level behaviour: window/app actions, camera motion, scene/tab lifecycle, test-object editing, brush editing, rendering settings, world/weather/layers, procedural texture lab and exporter control. Input publishers, UI widgets and menus publish commands through `core/commands/CommandManager`; `src/app/commands/CommandRouter` translates each command to events in `src/events/` (or the existing core/input event payloads) for subscribed handlers.

**API reference:** [API.md](API.md)

## Domains

- `app/` — close window, fullscreen, UI theme
- `camera/` — translate/rotate/pose/motion/orbit/zoom
- `scene/` — scene generation, file load, tab lifecycle, test shape/tree/text/material requests, camera reset
- `brush/` — apply, texture/SDF type/control/paint/drag modes, HSV, selection, undo, page
- `render/` — graphics quality, ray/feature toggles, grass/vegetation scale, texture-array size, debug mode, reset
- `world/` — light angles, season/time-of-day/weather preset/enabled, layer add/remove/rename/select/visibility/renderer/repopulate
- `lab/` — procedural texture lab entries and preview mode
- `export/` — Blender export start/cancel
- `animation/` — first-class serializable `AnimationCommand` builders (including complete-`BrushEntry` brush commands) and the `SubmitAnimationCommand` bridge into `CommandManager`/`CommandRouter`
