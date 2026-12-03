# `.github/agents/`

Custom agent definitions used by GitHub Copilot.

## Contents

| File | Purpose |
|---|---|
| `ds.agent.md` | Stub custom-agent definition with the standard `name`/`description` front matter; fill it in to describe a specialized agent. |

## Notes

- The engine's real contributor/agent rules live in
  [`../../AGENTS.md`](../../AGENTS.md), not in these per-agent files.
- When adding an agent, keep the YAML front matter and point it at the relevant
  folder READMEs and design notes rather than duplicating project rules.
