#!/bin/sh
# Unified alert dispatcher for build, debug, clean, run, shader, cloc, commit
# and app setup alerts.
#
# Usage: alert.sh <event-name>       pre-rendered event (e.g. build-success)
#        alert.sh --text <text...>   dynamic text (diagnostic, cloc, commit)
#
# Delivery is chosen by ALERT_MODE (exported by the Makefile, inherited by the
# app when launched through make):
#   tts    - spoken alerts only (default, existing behaviour)
#   notify - OS desktop notifications only (sounds/notify.sh)
#   both   - OS notification and spoken alert in parallel
#   off    - no alerts
#
# In both modes the notification is launched independently of the TTS queue, so
# it appears immediately even while the neural voice synthesizes or plays.
# Pre-rendered TTS sounds are still enqueued synchronously so request order is
# preserved across nested makes and app setup steps; playback is backgrounded.
# Every missing dependency leaves its side silent instead of failing the build.

dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || exit 0

mode=$(printf '%s' "${ALERT_MODE:-tts}" | tr '[:upper:]' '[:lower:]')
want_tts=0
want_notify=0
case $mode in
tts|speech|sound)
	want_tts=1 ;;
notify|notification|os|desktop)
	want_notify=1 ;;
both|all)
	want_tts=1
	want_notify=1 ;;
off|none|silent|0)
	;;
*)
	want_tts=1 ;;
esac

if [ "${1:-}" = "--text" ]; then
	shift
	text=$*
	[ -n "$text" ] || exit 0
	if [ "$want_notify" = 1 ]; then
		nohup sh "$dir/notify.sh" --text "$text" </dev/null >/dev/null 2>&1 &
	fi
	if [ "$want_tts" = 1 ]; then
		nohup sh "$dir/say.sh" "$text" </dev/null >/dev/null 2>&1 &
	fi
	exit 0
fi

name=${1:-}
[ -n "$name" ] || exit 0
if [ "$want_notify" = 1 ]; then
	nohup sh "$dir/notify.sh" "$name" </dev/null >/dev/null 2>&1 &
fi
if [ "$want_tts" = 1 ]; then
	sound=$dir/$name.mp3
	if [ -f "$sound" ]; then
		sh "$dir/play.sh" --enqueue "$sound" 2>/dev/null
		nohup sh "$dir/play.sh" --drain </dev/null >/dev/null 2>&1 &
	fi
fi
exit 0
