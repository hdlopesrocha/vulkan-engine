# `src/core/commands/`

Command-bus foundation (tier 0): `Command` base class, `ICommandHandler` and the
`CommandManager` registry/queue. Concrete application commands live in
`src/commands/`; their outcome events live in `src/events/` (plus the existing
core/input events). Input, UI widgets and app menus queue commands instead of
mutating app state or publishing imperative events directly.

**API reference:** [API.md](API.md)

## Contents

| File | Purpose |
|---|---|
| `Command.hpp` | `Command` base class and `CommandPtr` alias. |
| `ICommandHandler.hpp` | Handler interface (`onCommand(CommandPtr)`). |
| `CommandManager.hpp/.cpp` | Subscribe/unsubscribe, immediate `publish()`, queued `queue()`/`processQueued()` main-thread drain. |
