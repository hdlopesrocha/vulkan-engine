# `src/events/animation/`

Tier-3 animation events.

**API reference:** [API.md](API.md)

| File | Purpose |
|---|---|
| `AnimationCommandSubmittedEvent.hpp` | Carries one serializable `AnimationCommand` from `CommandRouter` (translated from `SubmitAnimationCommand`) to `MyApp::onEvent`, which forwards it exactly once to the Animation Studio command runtime boundary. |
