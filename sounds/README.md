# `sounds/`

Alert audio, desktop notifications and the scripts that produce, dispatch and
play them. The mp3 files, scripts, `phrases` and `edge_tts_say.py` are
committed; `.dynamic/` and the queue files are runtime state and ignored by
git.

## Contents

| File / folder | Purpose |
|---|---|
| `build*.mp3`, `debug*.mp3` | Build and debug start, success and error announcements. |
| `run*.mp3`, `clean.mp3`, `cloc.mp3`, `shaders*.mp3` | Run, clean, line-count and shader-phase announcements. |
| `setup-*.mp3` | Startup-step announcements dispatched by `playSetupAlert()` in `MyApp.cpp`. |
| `alert.sh` | Unified dispatcher for pre-rendered events (`alert.sh <name>`) and runtime text (`alert.sh --text <text>`); honors `ALERT_MODE`. |
| `notify.sh` | Sends an OS desktop notification (`notify-send`, then `kdialog` fallback) from `phrases` or `--text`. |
| `phrases` | `event=phrase` table shared by OS notification text and `make sounds`. |
| `play.sh` | Enqueues (`--enqueue`) and plays (`--drain`) TTS alerts one at a time. |
| `say.sh` | Synthesizes runtime text (cloc count, commit subject, compiler diagnostic) and queues it. |
| `edge_tts_say.py` | Edge neural TTS helper; tries `api.msedgeservices.com`, then the legacy host. |
| `.dynamic/`, `.queue.d/`, `.queue.lock` | Local TTS cache, playback queue and player lock; ignored. |

## Alert mode

`ALERT_MODE` is a make variable or environment variable (the Makefile exports
it so the app's setup alerts inherit the same setting). The Makefile, `make
commit`, `make cloc`, compiler diagnostics and `playSetupAlert()` all dispatch
through `alert.sh`:

| Value | Behaviour |
|---|---|
| `tts` | Spoken alerts only. This is the default and preserves the existing voice behaviour. |
| `notify` | OS desktop notifications only; no TTS synthesis or audio playback is started. |
| `both` | OS notification and spoken alert in parallel. The notification is dispatched immediately, independent of the TTS queue/synthesis. |
| `off` | No alerts. |

Examples:

```sh
ALERT_MODE=notify make debug
ALERT_MODE=both make run-debug
ALERT_MODE=notify make clean
ALERT_MODE=off make -j8 debug
export ALERT_MODE=both   # persistent for the shell and `make run` children
```

## Notes

- `make sounds` regenerates the checked-in mp3s from `phrases` through
  `say.sh --save`; the default voice is `en-US-AriaNeural`.
- `make` / `make debug` announce the build phase and result, and announce the
  first compiler diagnostic after a failure. `make commit` announces the commit
  subject and archives the full message under `logs/`.
- TTS alerts are serialized through the queue, so build and app voices never
  overlap. A missing player or edge-tts leaves the spoken alert silent; there
  is no robotic fallback. Players are tried in order: mpv, ffplay, mpg123,
  cvlc.
- OS notifications prefer `notify-send` (libnotify-bin) and fall back to
  `kdialog`. When neither is installed, notifications are a silent no-op.
  Error events use critical urgency and an error icon; the title defaults to
  `Vulkan Engine` (override with `ALERT_NOTIFICATION_TITLE`).
