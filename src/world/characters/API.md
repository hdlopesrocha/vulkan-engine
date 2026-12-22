# `src/world/characters/` API

- `class CharacterInstance`: `initialize(definition, library, error=nullptr)`, `shutdown()`, `initialized()`, `definition()`, `skeleton()`, `library()`, `pose()` (const/mutable), `resetPose()`, `regionTemplate(region)`, `setRegionTemplate(region, key)`, `setRegionVisible(region,visible)`, `isRegionVisible(region)`, `worldScale()`, `evaluateSdf(worldPoint)`, `evaluateNormal(worldPoint,outNormal)`, `conservativeStep(approx,error,lipschitz)`. Copy/move re-retain/release library references.
- `class CharacterGait`: `static evaluate(skeleton, parameters, timeSeconds, outPose, outSample=nullptr)`, `static footSoleClearance(footPitchRadians)`, `static kFootLength`.
- `struct GaitSample`: `timeSeconds`, `cyclePhase`, `rootZ`, `leftFootContact`, `rightFootContact`, `leftStance`, `rightStance`, `leftFootPlantZ`, `rightFootPlantZ`, `leftAnkleTarget`, `rightAnkleTarget`, `leftSoleClearance`, `rightSoleClearance`, `leftFootPitch`, `rightFootPitch`.
- `struct CharacterDiagnostics`: character/region/bone/template/body counters, reuse ratio, GPU snapshot bytes, CPU pose-update timings, ignored property count, scene time, configured flag.
- `class HumanWalkAnimation`: `kDurationSeconds=4.0`, `kFrameCount=120`, `kFrameRate=30.0`; `static buildProject(scenePath, gait, inPlace, renderSettings)` and `static buildProject(scenePath, gait=CharacterGaitParameters{})`.
