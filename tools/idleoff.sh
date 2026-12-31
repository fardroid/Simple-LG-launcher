#!/bin/sh
# Switching the TV off when nothing plays, in the apps (Settings → Home screen → TV power). On its own screens the launcher counts
# itself (src/data/idle_off.h); this runs beside it, so it goes on when the TV unloads the launcher from memory.
#
#   sh idleoff.sh start <minutes> <the launcher's app id> <what is said a minute before>   (one already running is replaced)
#   sh idleoff.sh stop
#
# The TV counts the time without a key itself, over any app (com.webos.service.nop: a timer that every key starts anew). The timer
# runs only while nothing plays, so the time counts from the last key or from the end of the film, whichever came later. Nothing is
# counted with the launcher in front, on the inputs and in live TV (the TV does not say whether anyone watches those), and wherever
# the TV does not make clear that nothing plays.

# On webOS 5 luna-send ends before the reply when its input is at the end, as a background script's is; /dev/zero never is.
exec </dev/zero

LUNA="${LUNA_SEND:-luna-send}"
PIDFILE="${PIDFILE:-/tmp/launcher-idleoff.pid}"
OUT="${OUT:-/tmp/launcher-idleoff.timer}"
LOG="${LOG:-/tmp/launcher-idleoff.log}"
POLL="${POLL:-30}"                # seconds between two looks at what plays
MINUTE="${MINUTE:-60}"            # (shorter in the tests)
LEAD="${LEAD:-15}"                # the last timer starts so long before the warning
SLACK="${SLACK:-6}"               # the TV's timers are up to 4 s early and 3 s late
POWER=luna://com.webos.service.tvpower/power
TIMER=

log () { echo "$(date '+%H:%M:%S') $*" >> "$LOG"; }
ask () { "$LUNA" -n 1 -w 5000 "$1" "${2:-{\}}" 2>/dev/null | tr -d ' \r\n'; }

timer_stop () {
	[ -n "$TIMER" ] && kill "$TIMER" 2>/dev/null && wait "$TIMER" 2>/dev/null
	TIMER=
	rm -f "$OUT"
}
timer_start () {
	timer_stop
	"$LUNA" -n 2 luna://com.webos.service.nop/addNopTimer "{\"clientName\":\"auto-off\",\"interval\":$1,\"subscribe\":true}" > "$OUT" 2>/dev/null &
	TIMER=$!
}
timer_done () { grep -q '"expired"' "$OUT" 2>/dev/null; }

# True when it is certain that nothing plays (WHY: why not).
quiet () {
	case "$(ask $POWER/getPowerState)" in
		*'"state":"Active"'*|*'"state":"ScreenSaver"'*|*'"state":"ScreenOff"'*) ;;
		*) WHY="the TV is off"; return 1 ;;
	esac
	front=$(ask luna://com.webos.applicationManager/getForegroundAppInfo | sed -n 's/.*"appId":"\([^"]*\)".*/\1/p')
	case "$front" in
		"") WHY="no app in front"; return 1 ;;
		"$HOME_ID") WHY="the launcher"; return 1 ;;
		com.webos.app.livetv*|com.webos.app.hdmi*|com.webos.app.externalinput*) WHY="$front"; return 1 ;;
	esac
	media=$(ask luna://com.webos.media/getForegroundAppInfo)
	case "$media" in *'"foregroundAppInfo":['*) ;; *) WHY="the TV does not say what plays"; return 1 ;; esac
	states=$(echo "$media" | tr ',{' '\n\n' | sed -n 's/^"playState":"\([^"]*\)".*/\1/p')
	for s in $states; do
		case "$s" in paused|ended|stopped) ;; *) WHY="$front: $s"; return 1 ;; esac
	done
	# a player the list above does not know: there is a picture all the same
	if [ -z "$states" ]; then
		case "$(ask luna://com.webos.service.videooutput/getStatus)" in
			*'"connected":true'*) WHY="$front: a picture"; return 1 ;;
			*'"video":['*) ;;
			*) WHY="the TV does not say what it shows"; return 1 ;;
		esac
	fi
	return 0
}

# The last minute: the warning, then the TV goes off, unless a key was pressed or something plays.
last_minute () {
	timer_start $((MINUTE + LEAD))
	sleep "$LEAD"
	quiet || return
	log "$front: nothing plays for $MINUTES min: the TV goes off in a minute"
	ask luna://com.webos.notification/createToast "{\"sourceId\":\"$HOME_ID\",\"message\":\"$SAY\"}" >/dev/null
	left=$((MINUTE + SLACK))
	while [ "$left" -gt 0 ] && ! timer_done; do sleep 1; left=$((left - 1)); done
	# (a key after the warning starts the timer anew, and it is not over in time)
	timer_done || { log "a key: the TV stays on"; return; }
	quiet || { log "the TV stays on: $WHY"; return; }
	for reason in autoOff remoteKey; do
		case "$(ask $POWER/powerOff "{\"reason\":\"$reason\"}")" in *'"returnValue":true'*) log "switched off ($reason)"; return ;; esac
	done
	log "the TV did not switch off"
}

run () {
	MINUTES="$1"; HOME_ID="$2"; SAY="$3"
	echo $$ > "$PIDFILE"
	trap 'timer_stop; exit 0' TERM INT
	log "started: $MINUTES min"
	wait_s=$((MINUTES * MINUTE - MINUTE - LEAD))
	was=
	seen=$(date +%s)
	# (the launcher uninstalled: this file is gone)
	while [ -f "$0" ] && [ "$(cat "$PIDFILE" 2>/dev/null)" = "$$" ]; do
		now=$(date +%s)
		# the TV slept meanwhile: that time does not count
		[ $((now - seen)) -gt $((POLL + 60)) ] && timer_stop
		seen=$now
		if quiet; then
			[ "$was" = quiet ] || log "$front: nothing plays"
			was=quiet
			[ -n "$TIMER" ] || timer_start "$wait_s"
			if timer_done; then last_minute; timer_stop; seen=$(date +%s); continue; fi
			case "$(cat "$OUT" 2>/dev/null)" in *'"returnValue":false'*) log "this TV has no idle timer"; break ;; esac
		else
			[ "$was" = "$WHY" ] || log "not counted: $WHY"
			was="$WHY"
			timer_stop
		fi
		sleep "$POLL"
	done
	timer_stop
}

stop () {
	pid=$(cat "$PIDFILE" 2>/dev/null)
	rm -f "$PIDFILE"
	case "$(tr '\0' ' ' < "/proc/$pid/cmdline" 2>/dev/null)" in *idleoff.sh*) kill "$pid" 2>/dev/null ;; esac
}

case "$1" in
	start)
		stop
		( setsid nohup sh "$0" run "$2" "$3" "$4" >/dev/null 2>&1 & )
		echo started ;;
	stop) stop; echo stopped ;;
	run) run "$2" "$3" "$4" ;;
	*) echo "usage: idleoff.sh start <minutes> <app id> <text> | stop"; exit 1 ;;
esac
