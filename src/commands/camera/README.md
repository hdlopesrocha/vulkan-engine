# `src/commands/camera/`

Command contracts for the `camera` domain. Each command is a typed intent published through `CommandManager` and translated into events by `src/app/commands/CommandRouter`.

**API reference:** [API.md](API.md)

## Commands

- `OrbitCameraCommand` (`OrbitCameraCommand.hpp`)
- `RotateCameraCommand` (`RotateCameraCommand.hpp`)
- `SetCameraMotionCommand` (`SetCameraMotionCommand.hpp`)
- `SetCameraPoseCommand` (`SetCameraPoseCommand.hpp`)
- `TranslateCameraCommand` (`TranslateCameraCommand.hpp`)
- `ZoomCameraCommand` (`ZoomCameraCommand.hpp`)
- `ResetLabCameraCommand` (`ResetLabCameraCommand.hpp`)
