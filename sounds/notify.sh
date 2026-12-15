#!/bin/sh
# Send an OS desktop notification for an alert.
#
# Usage: notify.sh <event-name>      body is looked up in sounds/phrases
#        notify.sh --text <text...>  body is the given runtime text
#
# notify-send (libnotify-bin) is preferred; kdialog is the KDE fallback. When
# neither is installed the alert is a silent no-op, mirroring play.sh when no
# audio player exists. Error events use critical urgency and an error icon.
#
# This script is synchronous; alert.sh backgrounds it so builds and the app
# never wait for the notification daemon.

dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd) || exit 0
title=${ALERT_NOTIFICATION_TITLE:-Vulkan Engine}
urgency=normal
icon=dialog-information

if [ "${1:-}" = "--text" ]; then
	shift
	body=$*
else
	name=${1:-}
	[ -n "$name" ] || exit 0
	body=$(awk -F= -v name="$name" '
		$1 == name { sub(/^[^=]*=/, ""); print; found = 1; exit }
		END { if (!found) exit 1 }
	' "$dir/phrases" 2>/dev/null) || exit 0
	case $name in
	*-error) urgency=critical; icon=dialog-error ;;
	esac
fi
[ -n "$body" ] || exit 0

if command -v notify-send >/dev/null 2>&1; then
	notify-send -a "$title" -u "$urgency" -i "$icon" "$title" "$body" \
		</dev/null >/dev/null 2>&1
elif command -v kdialog >/dev/null 2>&1; then
	kdialog --title "$title" --passivepopup "$body" 5 \
		</dev/null >/dev/null 2>&1
fi
exit 0
