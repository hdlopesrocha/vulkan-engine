# `src/commands/` API

Every command derives from `Command` (`src/core/commands/Command.hpp`) and implements `const char* name() const`. See each domain `API.md` and header for fields.

## Animation commands

See [`animation/API.md`](animation/API.md): `AnimationCommandFactory` builders
and `SubmitAnimationCommand` (serializable command bridge through
`CommandManager` → `CommandRouter` → `AnimationCommandSubmittedEvent`).
