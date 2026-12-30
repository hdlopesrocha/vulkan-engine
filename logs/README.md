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
| `<task>/<case>.log` | agent/test runs | Per-task run logs; one folder per task. Safe to delete. |
| `<task>/<case>.png` | test scripts, agent runs | Per-task captures (see below). Ignored by `/logs/**/*.png`. |
| `<task>/summary.csv` | test scripts, agent runs | Machine-readable result tables. Ignored by `/logs/**/*.csv`. |

## Per-task logs and captures

Agents and the test scripts keep every log, capture and result table here, one
folder per task (`logs/<task>/`, e.g. `logs/atmosphere/`, `logs/stars/`,
`logs/ray-transport/`, ...). These directories are ignored by git
(`/logs/**/*.png`, `/logs/**/*.csv`), so captures and result tables are never
committed: they are per-run artifacts.

Rules, in short:

- **all agent-written logs must live under `logs/<task>/`**, one folder per
  task; never write logs to the repository root, `bin/`, `/tmp`, or beside
  sources;
- one file per case: `<case>.log` next to any `<case>.png`/`summary.csv`, so a
  capture always has the run that produced it;
- keep the names stable so a re-run overwrites instead of accumulating;
- reference captures from documentation by relative path
  (`../logs/atmosphere/report_noon.png`) instead of copying them into `docs/`;
- never write an image outside `logs/<task>/` and never redirect `make` output
  yourself; see the capture workflow below.

## Capture workflow

This is the convention every test script and agent run follows:

- **One folder per task** (`logs/<task>/`, e.g. `logs/atmosphere/`,
  `logs/stars/`, `logs/displacement/`), one stable file per case: `<case>.log`
  next to `<case>.png`/`summary.csv`, so a capture always has the run that
  produced it. A re-run overwrites instead of accumulating.
- **Logs stay one level deep.** The ignore rule is `/logs/**/*.png`, so
  `logs/atmosphere/x.png` is ignored but `logs/atmosphere/deep/x.png` is not.
  Machine-readable tables use `logs/<task>/summary.csv` and the same rule.
- **Never write images in the repository root, `docs/`, or next to sources.**
  The committed `docs/renderdoc/data/` dataset is report *input*, not agent
  output; it predates this rule.
- **Do not copy captures into `docs/`.** Reference them by relative path
  (`![](../logs/stars/night.png)`, `\includegraphics{../logs/...}`); the PDFs
  and LaTeX intermediates are themselves ignored build artifacts.
- **Prefer the sanctioned headless exit over killing the app.**
  `VULKAN_BENCH_EXIT_AFTER=<frames>` renders N ready frames, writes
  `bin/screenshot.png` (inside the ignored `bin/`) and exits cleanly; copy that
  file afterwards.

A minimal loop:

```sh
OUT=logs/my-task
mkdir -p "$OUT"
for case in baseline variant; do
    ( cd bin && rm -f screenshot.png
      # ./app does not tee; redirect the BINARY, never `make`.
      env SOME_VULKAN_FLAG=1 VULKAN_HIDE_UI=1 VULKAN_BENCH_EXIT_AFTER=4 \
          ./app > "../$OUT/$case.log" 2>&1 )
    grep -qE 'Validation Error|VUID-' "$OUT/$case.log" && { echo "FAIL: $case"; exit 1; }
    cp bin/screenshot.png "$OUT/$case.png"
done
```

Before finishing, verify the convention held:

```sh
git status --porcelain | grep -E '\.(png|jpe?g)$'   # must print nothing
git check-ignore -v logs/my-task/baseline.png
```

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
- `run.log` is overwritten by the next run. Copy it to `logs/<task>/` before
  reproducing an intermittent failure if you need to keep both captures.
- Commit-message archives are local only. They are not committed to git; copy
  one elsewhere if it must survive a fresh checkout.
- Logs can contain machine-specific paths, GPU/driver names and captured scene
  data. They are local debugging artifacts, not release notes.
- If the application hits the bounded frame-timeline wait, the log may contain a
  `stale timeline` warning. The binary frame-slot fence remains the authoritative
  throttle; the warning is rate-limited and only printed after the GPU timeline
  has not advanced for a full stall window.

## Prompt queue (`logs/prompts/`)

`logs/prompts/` is the local, Git-ignored prompt queue. Never commit prompt
files, queue metadata or session folders. The existing structure is preserved:
legacy prompts may live directly in `logs/prompts/`, while per-session prompts
may use `logs/prompts/<session-name>/<prompt-files>`. Inspect regular prompt
files recursively without assuming extensions or naming conventions; local
metadata files such as `README.md` and `QUEUE.md` are not prompts. Do not use
GitHub APIs to inspect or manipulate this local directory.

A prompt coordinator/manager maintains the queue and states each prompt
independently as `PENDING`, `PLANNING`, `READY`, `RUNNING`, `BLOCKED` or
`COMPLETED` in the ignored local inventory `logs/prompts/QUEUE.md`. New prompts
must be accepted without overwriting existing requests and may be planned while
other agents are working, respecting the parallel-work ownership rules in
`AGENTS.md`.

Before launching an execution agent, the manager writes a concrete plan:
objective/expected result; relevant files/subsystems; implementation stages and
dependencies; parallel opportunities; explicit file ownership; documentation
requirements; build/verification requirements; acceptance criteria; and commit
strategy. The execution agent receives the complete original prompt, the plan
and the acceptance criteria. Creating a plan or launching an agent does not mark
a prompt complete.

### Prompt lifecycle and cleanup

A prompt moves through `PENDING → PLANNING → READY → RUNNING → COMPLETED`
(blocked/failed/incomplete work stays `BLOCKED` or `PENDING`). Only completion
after implementation, documentation, verification, error fixes and sanctioned
commits (`MSG="scope: subject" make commit`) allows deletion of that exact
prompt file. An executing agent owns deletion of its own prompt; when a manager
delegates to subagents, the manager deletes the original prompt only after all
subtasks are integrated and verified.

Never delete a prompt merely because it was planned or an agent was launched.
Never delete pending, planning, ready, running, blocked, failed or incomplete
prompts. Delete only the exact prompt file by explicit path—never broad wildcard
or recursive deletion, never the session directory, and preserve all other
prompts and metadata. If a task cannot be completed, keep its prompt and report
why it remains pending/blocked. Prompt deletion is a local action and is not
committed.
