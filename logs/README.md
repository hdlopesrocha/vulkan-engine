# `logs/` — build, run and commit logs

This directory holds **local runtime logs**. It is intentionally not a source
directory: `*.log` is ignored by git, so only this README is tracked. Every file
here can be deleted safely; the build/run targets recreate the directory.

## Files

| File | Produced by | Contents |
|------|-------------|----------|
| `build.log` | `make`, `make debug`, `make -j8 debug`, `make shaders` | Complete stdout + stderr of the last build, including shader compilation and the linker. The build's exit code is preserved (the Makefile uses `PIPESTATUS`), so a failed build leaves the full diagnostic here. |
| `run.log` | `make run`, `make run-debug` | Complete stdout + stderr of the last application run (CWD is `bin/`). Overwritten on every run. |
| `<commit-hash>.log` | `MSG="scope: subject" make commit` | Full commit message of that commit, archived after the commit completes. Only the subject is spoken by the alert voice. |
| `final-*.log`, `refactor-*.log` | manual/agent validation runs | Ad-hoc captures from scene/refactor validation. Safe to delete. |
| `<area>/<case>.png` | test scripts, agent runs | Per-feature captures (see below). Ignored by `/logs/**/*.png`. |
| `<area>/summary.csv` | test scripts, agent runs | Machine-readable result tables. Ignored by `/logs/**/*.csv`. |

## Per-feature captures

Agents and the test scripts keep their visual evidence here, one folder per
feature area (`logs/atmosphere/`, `logs/stars/`, `logs/atmosphere-reference/`,
`logs/cloud-shadow-consistency/`, ...). These directories are ignored by git
(`/logs/**/*.png`, `/logs/**/*.csv`), so captures and result tables are never
committed: they are per-run artifacts.

Rules, in short:

- one folder per area, one file per case: `<case>.png` next to `<case>.log`, so a
  capture always has the run that produced it;
- keep the names stable so a re-run overwrites instead of accumulating;
- reference captures from documentation by relative path
  (`../logs/atmosphere/report_noon.png`) instead of copying them into `docs/`;
- the full convention and a copy-paste capture loop live in the root README,
  section "Agent workflow: logs and captures".

## Typical checks

```bash
# Build diagnostics (the first error/warning is also spoken after a build)
grep -n "error:\|warning:" logs/build.log

# Validation and API errors from the last run
grep -n "Validation Error\|VUID\|ERROR\|Device lost" logs/run.log

# Pipeline/GPU stalls and the per-pass dump
grep -n "stale timeline\|frame-slot fence\|\[stall\]\|\[gpu\]" logs/run.log

# Shader/pipeline compilation progress during bring-up
grep -n "graphics pipeline\|pipeline cache\|persistent" logs/run.log
```

Validation is enabled in every debug build. Code submitted with validation
errors is considered incorrect; investigate the message in `run.log` before
changing shaders or synchronization.

## Important rules

- **Do not redirect make output yourself.** `make -j8 debug` already tees to
  `logs/build.log`, and `make run` / `make run-debug` already tee to
  `logs/run.log`. Extra `> logs/...` redirection duplicates or truncates them.
- `run.log` is overwritten by the next run. Copy it to a different name (under
  `logs/` or `/tmp`) before reproducing an intermittent failure if you need to
  keep both captures.
- Commit-message archives are local only. They are not committed to git; copy
  one elsewhere if it must survive a fresh checkout.
- Logs can contain machine-specific paths, GPU/driver names and captured scene
  data. They are local debugging artifacts, not release notes.
- If the application hits the bounded frame-timeline wait, the log may contain a
  `stale timeline` warning. The binary frame-slot fence remains the authoritative
  throttle; the warning is rate-limited and only printed after the GPU timeline
  has not advanced for a full stall window.
