# `src/events/`

Application event catalog (tier 3 contract layer). Events are facts/requests published through `EventManager` after a command is translated by `CommandRouter`, then subscribed by `IEventHandler`s such as `MyApp`, `Camera`, scene terrain listeners and UI controllers. Existing low-level input events remain in `src/core/events/` and `src/ui/input/` and are published by the router for compatibility.

**API reference:** [API.md](API.md)

## Domains

- `app/`, `camera/`, `scene/`, `brush/`, `render/`, `world/`, `lab/`, `export/`, `animation/` (see [`animation/README.md`](animation/README.md))
