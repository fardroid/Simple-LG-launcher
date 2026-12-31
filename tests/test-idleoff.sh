#!/bin/sh
# Switching off when nothing plays, in the apps (tools/idleoff.sh), with a made-up TV and short times.   Run: make test
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fail=0
cat > "$T/luna-send" <<'F'
#!/bin/sh
# replies from the files beside it; a timer is over after its seconds without a touch of "key"
D=$(dirname "$0")
for a in "$@"; do case "$a" in luna://*) uri=$a ;; '{'*) body=$a ;; esac; done
case "$uri" in
	*getPowerState) echo "{ \"state\": \"$(cat "$D/power")\", \"returnValue\": true }" ;;
	*applicationManager/getForegroundAppInfo) echo "{\"returnValue\":true,\"appId\":\"$(cat "$D/app")\"}" ;;
	*media/getForegroundAppInfo) cat "$D/media" ;;
	*videooutput/getStatus) echo "{\"video\":[{\"sink\":\"MAIN\",\"connected\":$(cat "$D/picture")}]}" ;;
	*createToast) echo toast >> "$D/said"; echo '{"returnValue":true}' ;;
	*powerOff) echo "$body" >> "$D/said"; case "$body" in *"$(cat "$D/reason")"*) echo '{ "returnValue": true }' ;; *) echo '{ "returnValue": false }' ;; esac ;;
	*addNopTimer)
		n=$(echo "$body" | sed 's/.*"interval":\([0-9]*\).*/\1/'); echo '{ "returnValue": true, "timerId": "1" }'
		left=$n; mark=$(cat "$D/key")
		while [ "$left" -gt 0 ]; do sleep 1; left=$((left - 1)); k=$(cat "$D/key"); [ "$k" = "$mark" ] || { mark=$k; left=$n; }; done
		echo '{ "returnValue": true, "timerId": "1", "status": "expired" }' ;;
esac
F
chmod +x "$T/luna-send"
# case <what> <wanted> <seconds> : with the TV's files set in $T/<case>
case_ () {
	d="$T/$1"; mkdir -p "$d"; cp "$T/luna-send" "$d/"; cp tools/idleoff.sh "$d/"
	for f in "power=Active" "app=netflix" "picture=false" "reason=autoOff" "key=0"; do [ -f "$d/${f%%=*}" ] || echo "${f#*=}" > "$d/${f%%=*}"; done
	[ -f "$d/media" ] || echo '{"returnValue":true,"foregroundAppInfo":[]}' > "$d/media"
	: > "$d/said"
	LUNA_SEND="$d/luna-send" PIDFILE="$d/pid" OUT="$d/timer" LOG="$d/log" POLL=1 MINUTE=4 LEAD=2 SLACK=2 sh "$d/idleoff.sh" run 3 my.home "Soon" > /dev/null 2>&1 &
	echo $! > "$d/run"
}
end () { kill "$(cat "$T/$1/run")" 2>/dev/null; got=$(tr '\n' ' ' < "$T/$1/said" | sed 's/ $//'); if [ "$got" = "$3" ]; then echo "ok   $2"; else echo "FAIL $2 (got '$got', wanted '$3')"; cat "$T/$1/log"; fail=1; fi; }
set_ () { mkdir -p "$T/$1"; echo "$3" > "$T/$1/$2"; }
media () { mkdir -p "$T/$1"; echo "{\"returnValue\":true,\"foregroundAppInfo\":[{\"appId\":\"netflix\",\"playState\":\"$2\",\"type\":\"media\"}]}" > "$T/$1/media"; }
OFF='{"reason":"autoOff"}'

case_ menu
media paused paused; set_ paused picture true; case_ paused
media playing playing; set_ playing picture true; case_ playing
set_ unknown picture true; case_ unknown
media odd buffering; case_ odd
set_ hdmi app com.webos.app.hdmi2; case_ hdmi
set_ live app com.webos.app.livetv; case_ live
set_ home app my.home; case_ home
set_ standby power "Active Standby"; case_ standby
set_ older reason remoteKey; case_ older
case_ key
media ends playing; case_ ends
case_ gone
( sleep 3; rm "$T/gone/idleoff.sh" ) &
( while [ ! -s "$T/key/said" ]; do sleep 0.3; done; echo 1 > "$T/key/key" ) &      # a key right after the warning
( sleep 8; echo '{"returnValue":true,"foregroundAppInfo":[]}' > "$T/ends/media" ) &
sleep 16
[ "$(cat "$T/ends/said")" = "" ] && echo "ok   a film that ended a moment ago: not yet" || { echo "FAIL a film that ended a moment ago: not yet"; fail=1; }
end menu "a menu with nothing playing: the warning, then off" "toast $OFF"
end paused "paused" "toast $OFF"
end playing "a film or music" ""
end unknown "a picture from a player the TV does not name" ""
end odd "a state not known" ""
end hdmi "an input" ""
end live "live TV" ""
end home "the launcher, which counts itself" ""
end standby "in standby" ""
end older "a TV without the reason: as the remote does" "toast $OFF {\"reason\":\"remoteKey\"}"
end key "a key after the warning" "toast"
kill -0 "$(cat "$T/gone/run")" 2>/dev/null && { echo "FAIL uninstalled: it ends"; fail=1; } || echo "ok   uninstalled: it ends"
sleep 9
end ends "a film that ended: counted from its end" "toast $OFF"
exit $fail
