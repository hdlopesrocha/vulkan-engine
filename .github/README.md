# `.github/`

GitHub/Copilot metadata for the repository. Nothing here is compiled or used at
runtime.

## Contents

| File / folder | Purpose |
|---|---|
| `copilot-instructions.md` | Copilot-facing copy of the project rules: architecture, Vulkan guidelines, validation, documentation policy and the definition of done. |
| `agents/` | Custom agent definitions (see `agents/README.md`). |

## Notes

- [`../AGENTS.md`](../AGENTS.md) is the canonical instruction set. Keep
  `copilot-instructions.md` in sync when a rule changes; the documentation
  policy ("every code change updates the affected README") applies to both.
- This directory is intentionally small: work happens in the engine sources,
  not in GitHub automation.
