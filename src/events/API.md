# `src/events/` API

Every event derives from `Event` (`src/core/events/Event.hpp`). See each domain `API.md` and header for payload fields.

## Animation

- **`AnimationCommandSubmittedEvent`** (`animation/AnimationCommandSubmittedEvent.hpp`): carries `AnimationCommand command`; published by `CommandRouter` for `SubmitAnimationCommand` and consumed once by `MyApp` → `AnimationStudioController::submitAnimationCommand`.
