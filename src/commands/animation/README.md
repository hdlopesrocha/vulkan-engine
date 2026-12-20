# `src/commands/animation/`

Tier-3 command contract helpers for the command-driven Animation Lab. The
runtime command payload itself is the serializable `AnimationCommand` data
value in `src/core/animation/AnimationCommand.hpp`; this folder builds concrete
commands and bridges them through the existing typed `CommandManager`.

**API reference:** [API.md](API.md)

| File | Purpose |
|---|---|
| `AnimationCommandFactory.hpp/.cpp` | Static builders for generic commands plus brush commands (`CreateBrush`, `EditBrush`, `MoveBrush`, `RotateBrush`, `ScaleBrush`, `SetBrushOperation`, `SetBrushFalloff`, `SetBrushMaterial`, `ApplyBrush`, `RemoveBrush`). Brush builders snapshot the complete `BrushEntry` via `brushEntryToJson`; `ApplyBrush` also records sweep start, target layer, operation and seed. |
| `SubmitAnimationCommand.hpp` | Typed `Command` wrapper carrying one `AnimationCommand`; `CommandRouter` translates it to `AnimationCommandSubmittedEvent` for `MyApp` to submit at the single Animation Lab runtime boundary. |
