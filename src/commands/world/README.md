# `src/commands/world/`

Command contracts for the `world` domain. Each command is a typed intent published through `CommandManager` and translated into events by `src/app/commands/CommandRouter`.

**API reference:** [API.md](API.md)

## Commands

- `AddLayerCommand` (`AddLayerCommand.hpp`)
- `RemoveLayerCommand` (`RemoveLayerCommand.hpp`)
- `RenameLayerCommand` (`RenameLayerCommand.hpp`)
- `RepopulateLayerCommand` (`RepopulateLayerCommand.hpp`)
- `SelectLayerCommand` (`SelectLayerCommand.hpp`)
- `SetLayerRendererCommand` (`SetLayerRendererCommand.hpp`)
- `SetLayerVisibilityCommand` (`SetLayerVisibilityCommand.hpp`)
- `SetLightAngleCommand` (`SetLightAngleCommand.hpp`)
- `SetSeasonCommand` (`SetSeasonCommand.hpp`)
- `SetTimeOfDayCommand` (`SetTimeOfDayCommand.hpp`)
- `SetWeatherEnabledCommand` (`SetWeatherEnabledCommand.hpp`)
- `SetWeatherPresetCommand` (`SetWeatherPresetCommand.hpp`)
