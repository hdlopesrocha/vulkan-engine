# `src/`

All engine C++ sources grouped into acyclic layers: `core` ← `geometry` ← `world` ← `commands`/`events` (contract layer) ← `render`/`server` ← `ui` ← `app`. External assets, shaders, tests, scripts and docs stay at repository root.

**API reference:** [API.md](API.md)

## Contents

| File / folder | Purpose |
|---|---|
| `app/` | Composition root and `commands/` translator. |
| `commands/` | Concrete application commands (tier 3 contract catalog). |
| `core/` | Foundation including `commands/` bus framework. |
| `events/` | Concrete application events (tier 3 contract catalog). |
| `geometry/` | Submodule. |
| `render/` | Submodule. |
| `server/` | Submodule. |
| `ui/` | Submodule. |
| `world/` | Submodule. |
