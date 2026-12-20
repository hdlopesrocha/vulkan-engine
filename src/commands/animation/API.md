# `src/commands/animation/` API

- **`AnimationCommandFactory`** (`AnimationCommandFactory.hpp`):
  - `static AnimationCommand make(type, target, parameters, timeSeconds=0, frameIndex=0, sequence=0, description="", group="", seed=0)`
  - `createBrush(brushId, const BrushEntry&, time, frame, sequence)`
  - `editBrush(brushId, const BrushEntry&, time, frame, sequence)`
  - `moveBrush(brushId, position, time, frame, sequence)`, `moveBrushBy(brushId, delta, ...)`
  - `rotateBrush(brushId, yawDeg, pitchDeg, rollDeg, ...)` (hosts update both yaw/pitch/roll and the derived quaternion `rot`)
  - `scaleBrush(brushId, scale, ...)`
  - `setBrushOperation(brushId, brushMode, targetLayer, ...)`
  - `setBrushFalloff(brushId, minSize, useEffect, effectType, effectAmplitude, effectFrequency, ...)`
  - `setBrushMaterial(brushId, materialIndex, hsv, opacity, ...)`
  - `applyBrush(brushId, const BrushEntry& effectiveSnapshot, sweepStart, time, frame, sequence, seed=0)`
  - `removeBrush(brushId, ...)`
- **`SubmitAnimationCommand`** (`SubmitAnimationCommand.hpp`): derives `Command`, constructor `explicit SubmitAnimationCommand(AnimationCommand submitted)`, stores `AnimationCommand command`, `name()` returns `"SubmitAnimationCommand"`.
