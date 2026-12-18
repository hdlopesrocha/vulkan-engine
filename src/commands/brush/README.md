# `src/commands/brush/`

Command contracts for the `brush` domain. Each command is a typed intent published through `CommandManager` and translated into events by `src/app/commands/CommandRouter`.

**API reference:** [API.md](API.md)

## Commands

- `ApplyBrushCommand` (`ApplyBrushCommand.hpp`)
- `SelectBrushCommand` (`SelectBrushCommand.hpp`)
- `SetBrushControlModeCommand` (`SetBrushControlModeCommand.hpp`)
- `SetBrushDragModeCommand` (`SetBrushDragModeCommand.hpp`)
- `SetBrushHSVCommand` (`SetBrushHSVCommand.hpp`)
- `SetBrushPaintModeCommand` (`SetBrushPaintModeCommand.hpp`)
- `SetBrushSdfTypeCommand` (`SetBrushSdfTypeCommand.hpp`)
- `SetBrushTextureCommand` (`SetBrushTextureCommand.hpp`)
- `SetPageCommand` (`SetPageCommand.hpp`)
- `UndoBrushCommand` (`UndoBrushCommand.hpp`)
