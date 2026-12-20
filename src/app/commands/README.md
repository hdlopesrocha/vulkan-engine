# `src/app/commands/`

Application-side command handling.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `CommandRouter.hpp/.cpp` | `ICommandHandler` subscribed to `CommandManager`; translates every concrete command in `src/commands/` (including `SubmitAnimationCommand` → `AnimationCommandSubmittedEvent`) into the matching event in `src/events/` (or existing core/input event payloads) and queues it on `EventManager`. |
| `GraphicsSettingsCommand.hpp` | Value command applying the Minimal/Maximum preset to `Settings`. Both presets keep main-scene droplets, smoke and auto bullets off; Animation Studio effect tracks own them per sequence (explicit physics/droplet env overrides remain available). |
