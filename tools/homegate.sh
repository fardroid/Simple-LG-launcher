#!/bin/sh
# The Swap on webOS 6 to 9 (webOS 6, 22, 23 and 24): what the TV runs instead of LG Home's program.
#
# There LG Home is a native program, /usr/bin/com.webos.app.home, and the app manager (SAM) starts it by that path whenever
# Home is asked for: the Home key, the last app closed, the TV switched on with "start with Home". takeover.sh mounts this
# script over that file; it opens the launcher, under the launcher's own id and with its own rights, and ends. The app
# manager is not restarted (doing that is what left others' TVs without sound over HDMI or with black video), and LG's file
# stays underneath.
#
# The way, its rules and its order are those of the home gate of webosbrew/home-chooser (docs/home-gate.md, Apache-2.0);
# that a script can stand in for the program is from rawinek/webos-homebar (webos10/home-takeover.sh, webOS 6 and 7):
#   - the app manager gives its launch data as the first argument; a start in the background ("preload") opens nothing;
#   - a clean end (0) keeps the app manager from trying again and from falling back to Live TV;
#   - when the launcher is gone or does not open, the script takes itself away and has the app manager start LG Home. LG Home
#     works from its own path only (its rights on the bus go by it), so the mount has to go first.
#
# This file is the native version's own (scripts/gen-tools.sh copies it with the id and folders of the build).

PATH=${GATE_PATH:-/usr/sbin:/usr/bin:/sbin:/bin}
export PATH
APP_ID=tld.my.simplelauncher
HOME_ID=com.webos.app.home
LAUNCHER=${GATE_LAUNCHER:-/media/developer/apps/usr/palm/applications/tld.my.simplelauncher}
EXE=${GATE_EXE:-/usr/bin/$HOME_ID}
DIR=${GATE_DIR:-/tmp/launcher-gate}
LUNA=luna-send
UMOUNT=umount
LOG=${GATE_LOG:-/tmp/launcher-homehook.log}
SAM=luna://com.webos.applicationManager

log () { echo "$(date '+%H:%M:%S') gate: $*" >> "$LOG" 2>/dev/null; }

# LG Home back: this script off LG's program, and the app manager asked to start it. No answer is waited for: the app manager
# serves that launch only once this process has ended. The mark ($1: why) keeps takeover.sh from mounting it again.
release () {
	echo "$1" > "$DIR/released" 2>/dev/null
	"$UMOUNT" -l "$EXE" 2>/dev/null
	if grep -q " $EXE " "${GATE_MOUNTS:-/proc/mounts}" 2>/dev/null; then
		# still there: a launch would only start this script again
		log "$2: could not take itself off $EXE; LG Home not started"
		exit 1
	fi
	log "$2: LG Home given back"
	( setsid "$LUNA" -n 1 -w 10000 -a com.webos.applicationManager "$SAM/launch" "{\"id\":\"$HOME_ID\"}" </dev/zero >/dev/null 2>&1 & )
	exit 0
}

start=$(printf '%s' "$1" | tr -d ' \t\r\n')
case "$start" in
	'{'*) ;;
	*) release refused "started without launch data" ;;
esac
case "$start" in
	*'"preload":"'[!\"]*|*'"preload":true'*) log "started in the background: nothing opened"; exit 0 ;;
esac
[ -f "$LAUNCHER/appinfo.json" ] || release missing "the launcher is not installed"

# as LG Home, the caller the app manager expects here
answer=$("$LUNA" -n 1 -w 3000 -a "$HOME_ID" "$SAM/launch" "{\"id\":\"$APP_ID\"}" </dev/zero 2>/dev/null | tr -d ' \t\r\n')
case "$answer" in
	*'"returnValue":true'*) echo opened > "$DIR/decided" 2>/dev/null; log "opened the launcher"; exit 0 ;;
esac
release refused "the launcher did not open ($(printf '%s' "${answer:-no answer}" | cut -c 1-160))"
