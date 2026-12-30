#!/bin/sh
# Switches how the launcher replaces LG Home, from Settings → Home screen → "How the launcher opens" (or by hand).
# One way at a time: the way that is on now is switched off and checked to be off before the new one is switched on,
# and a way that does not take is undone, so the TV is never left with two of them or none half-done.
#
#   sh homemode.sh status            prints mode=<none|helper|default|mount>, can_default=<yes|no>, can_mount=<yes|no>,
#                                    release=<webOS release>,
#                                    restart=<yes|no> (the TV needs a full restart to read the start-up rules there are now),
#                                    chooser=<app id> (what Home Chooser has the Home button open; empty: it decides nothing)
#   sh homemode.sh chooser           that app's id alone, or nothing
#   sh homemode.sh set <none|default|mount>
#   sh homemode.sh run <none|default|mount>     what the launcher starts: set, in the background, with the result in $RESULT
#
# The ways:
#   default  tools/defaulthome.sh: the TV's own choice of Home app (webOS 4.5 and 5, webOS 25 and newer)
#   mount    tools/takeover.sh: the launcher mounted in LG Home's place (webOS 6 to 24: its program; 25 and newer: its folder)
#   helper   the Home key helper (src/homehook): the launcher installs and starts it itself, after "set none" here
#   none     LG Home is Home; the launcher is an ordinary app
#
# Home Chooser (webosbrew/home-chooser) is an app of its own that decides what the Home button opens. While a launcher is chosen
# there, this one or another, none of these ways is switched on: both write the same settings of the TV, and Home Chooser puts
# its choice back whenever it changes. Switching a way off works as ever.
#
# The run takes the launcher away from the screen for a moment with "mount" (and when "mount" is switched off), so the
# launcher does not wait for the answer: it reads $RESULT (one line: "ok <mode>" or "failed <mode>: <why>").

# On webOS 5 luna-send ends before the reply when its input is at the end, as a background script's is; /dev/zero never is.
exec </dev/zero

HERE=$(cd "$(dirname "$0")" && pwd)
TAKEOVER_DIR=/media/developer/launcher-takeover
DEFAULT_DIR=/media/developer/launcher-defaulthome
HOOK=/media/developer/launcher-homehook
HOOK_LINK=/var/lib/webosbrew/init.d/48-launcher-homehook
DEFAULT_LINK=/var/lib/webosbrew/init.d/45-launcher-defaulthome
TAKEOVER_LINK=/var/lib/webosbrew/init.d/46-launcher-takeover
RULES=/var/luna/preferences/bootd.json
RULES_MARK=/tmp/launcher-rules-loaded
APP_ID=tld.my.simplelauncher
IDLE=/var/webos-profile/override/$(echo "$APP_ID" | tr . _)_profile.json
CHOOSER=org.webosbrew.homechooser
CHOICE=/var/lib/webosbrew/homechooser/home
APPS=/media/developer/apps/usr/palm/applications
RESULT=/tmp/launcher-homemode.result
LOCK=/tmp/launcher-homemode.lock
LOG=/tmp/launcher-homehook.log
AM=luna://com.webos.service.applicationmanager

log () { echo "$(date '+%H:%M:%S') homemode: $*" >> "$LOG"; }
# A script started through the Homebrew Channel's service inherits its open sockets (file descriptors 3 and up), and one that
# stays running keeps them open, which can hold that service up (Hearth 2.2.0, its pull request 54). fdclean closes every
# descriptor above 2 in the shell that runs it: called in the ( ... ) that starts a background script, just before it.
# A shell that cannot name a two-digit descriptor (dash) closes 3 to 9 only.
fdclean () {
	_w=0; ( eval "exec 10>&-" ) 2>/dev/null && _w=1
	for _f in /proc/self/fd/*; do
		_n=${_f##*/}
		case "$_n" in ''|*[!0-9]*|0|1|2) continue ;; esac
		[ "${#_n}" -gt 1 ] && [ "$_w" = 0 ] && continue
		eval "exec $_n>&-" 2>/dev/null
	done
}

helper_on () {
	[ -L "$HOOK_LINK" ] && return 0
	pid=$(cat /tmp/launcher-homehook-watch.pid 2>/dev/null)
	[ -n "$pid" ] && kill -0 "$pid" 2>/dev/null
}

# The Home app way's start-up rules (tools/defaulthome.sh) are read by the TV only at a full start: does it need one so that
# what it has in memory is what is on disk? The boot link writes $RULES_MARK at a full start while the rules are ours (about 45 s
# in); before it has run, rules on disk from before the start were read. Standby keeps both (/proc/uptime leaves out the time
# asleep, so it is small only just after a full start).
rules_ours () { [ -f "$RULES" ] && grep -q "\"$APP_ID\"" "$RULES"; }
rules_loaded () {
	[ -f "$RULES_MARK" ] && return 0
	up=$(cut -d. -f1 /proc/uptime 2>/dev/null)
	[ -n "$up" ] && [ "$up" -lt 300 ] && rules_ours && [ $(( $(date +%s) - $(date -r "$RULES" +%s) )) -gt "$up" ]
}
restart_needed () {
	if rules_ours; then ! rules_loaded; else [ -f "$RULES_MARK" ]; fi
}

# The launcher chosen in Home Chooser: its file holds the app's id and nothing else (its docs/settings-app.md, "Persistence"),
# and no file, or LG Home in it, is no choice. A file left after Home Chooser or the launcher itself went decides nothing.
chooser () {
	[ -f "$CHOICE" ] && [ -d "$APPS/$CHOOSER" ] || return 0
	id=$(tr -d ' \t\r\n' < "$CHOICE" 2>/dev/null)
	case "$id" in ''|*[!A-Za-z0-9._-]*|com.webos.app.home|com.webos.app.fullhome) return 0 ;; esac
	[ -d "$APPS/$id" ] && echo "$id"
	return 0
}
chooser_first () { [ "$1" != none ] && [ -n "$(chooser)" ] && echo "failed $1: Home Chooser decides what Home opens"; }

mode () {
	if [ -f "$TAKEOVER_DIR/enabled" ]; then echo mount
	elif [ -f "$DEFAULT_DIR/enabled" ]; then echo default
	elif helper_on; then echo helper
	else echo none
	fi
}

# LG Home names itself a Home app on webOS 4.5, 5, 25 and newer, where the TV's setting chooses it. On webOS 6 to 24 it does
# not, and the Home key opens LG Home by its id whatever the setting says.
can_default () {
	case "$(sed -n 's/.*release \([0-9][0-9]*\)\..*/\1/p' /etc/starfish-release 2>/dev/null | head -n 1)" in
		6|7|8|9) return 1 ;;
		4|5) luna-send -n 1 luna://com.webos.settingsservice/getSystemSettings '{"category":"general","keys":["defaultApps"]}' 2>/dev/null | tr -d ' \\' | grep -q '"home":"' || return 1
			AM=luna://com.webos.applicationManager ;;
	esac
	luna-send -n 1 "$AM/getAppInfo" '{"id":"com.webos.app.home","properties":["id","appCategory"]}' 2>/dev/null | grep -q '"appCategory"[^]]*"home"'
}

# The same as the launcher's own "helper off" (homehookcmd.ts, STOP_WATCHER): the watcher and the Home key helper
# stopped, the boot link removed. Its files stay, so switching it on again is quick.
helper_off () {
	pid=$(cat /tmp/launcher-homehook-watch.pid 2>/dev/null)
	[ -n "$pid" ] && { pkill -P "$pid" 2>/dev/null; kill -9 "$pid" 2>/dev/null; }
	pkill -9 -f '[l]auncher-homehook/watch.sh' 2>/dev/null
	kpid=$(cat /tmp/launcher-homekey.pid 2>/dev/null)
	[ -n "$kpid" ] && kill -9 "$kpid" 2>/dev/null
	pkill -9 -f '[l]auncher-homehook/homekey.py' 2>/dev/null
	rm -f /tmp/launcher-homehook-watch.pid /tmp/launcher-homekey.pid "$HOOK_LINK" "$TAKEOVER_DIR/48-launcher-homehook.off"
}

all_off () {
	[ -f "$TAKEOVER_DIR/enabled" ] && sh "$HERE/takeover.sh" disable >/dev/null 2>&1
	[ -f "$DEFAULT_DIR/enabled" ] && KEEP_FRONT=1 sh "$HERE/defaulthome.sh" disable >/dev/null 2>&1
	# takeover.sh disable starts the helper again if it had been on before; it is not wanted now
	helper_off
	# what a way left without being on (an interrupted switch, a power cut, a hand-made change): its boot link, and the
	# start-up rules when they name the launcher (LG's own never do)
	[ -f "$DEFAULT_DIR/enabled" ] || rm -f "$DEFAULT_LINK"
	[ -f "$TAKEOVER_DIR/enabled" ] || rm -f "$TAKEOVER_LINK"
	if [ -f "$RULES" ] && grep -q "\"$APP_ID\"" "$RULES"; then rm -f "$RULES" "$DEFAULT_DIR/bootd.stock.md5"; sync; log "start-up rules: LG's again"; fi
	# and the Home app way's idle app (defaulthome.sh): LG Home again when the last app closes, at once
	if [ ! -f "$DEFAULT_DIR/enabled" ] && [ -f "$IDLE" ]; then
		rm -f "$IDLE"; sync
		luna-send -n 1 -w 10000 luna://com.webos.service.systemprofile/debug/rescan '{}' >/dev/null 2>&1
		log "idle app: LG Home again"
	fi
	[ "$(mode)" = none ]
}

# Turns on a way again after a switch to another one failed, so the TV is left as it was. "helper" is the launcher's to start.
restore () {
	case "$1" in
		default) sh "$HERE/defaulthome.sh" enable >/dev/null 2>&1 ;;
		mount) sh "$HERE/takeover.sh" enable >/dev/null 2>&1 ;;
		*) return 0 ;;
	esac
	if [ "$(mode)" = "$1" ]; then log "back to $1"; echo " (back to $1)"; else log "$1 could not be turned on again"; echo " ($1 could not be turned on again)"; fi
}

set_mode () {
	want=$1
	was=$(mode)
	if [ "$was" = "$want" ]; then
		# chosen again: the official way sets itself up again, which also brings the wake-up guard of a newer launcher
		[ "$want" = default ] && sh "$HERE/defaulthome.sh" enable >/dev/null 2>&1
		# Off chosen again (and "Remove everything"): what was left without being on goes too
		[ "$want" = none ] && all_off
		echo "ok $want"; return 0
	fi
	log "switching from $was to $want"
	if ! all_off; then echo "failed $want: $was could not be switched off (now: $(mode))"; return 1; fi
	case "$want" in
		none) echo "ok none" ;;
		default)
			out=$(sh "$HERE/defaulthome.sh" enable 2>&1)
			if [ "$(mode)" = default ]; then echo "ok default"; else echo "failed default: $(echo "$out" | tail -n 1)$(restore "$was")"; return 1; fi
			;;
		mount)
			out=$(sh "$HERE/takeover.sh" enable 2>&1)
			# takeover.sh puts LG Home back itself when the TV does not take the launcher
			if [ "$(mode)" = mount ] && sh "$HERE/takeover.sh" status | grep -q '^mounted: yes'; then echo "ok mount"
			else sh "$HERE/takeover.sh" disable >/dev/null 2>&1; helper_off; echo "failed mount: $(echo "$out" | tail -n 1)$(restore "$was")"; return 1; fi
			;;
	esac
}

# the clean-up check for an uninstall (guard.sh): kept while a way is on, removed when none is
guard_sync () { [ -f "$HERE/guard.sh" ] && sh "$HERE/guard.sh" sync >/dev/null 2>&1; true; }

case "$1" in
	status)
		echo "mode=$(mode)"
		echo "can_default=$(can_default && echo yes || echo no)"
		echo "can_mount=$([ "$(sh "$HERE/takeover.sh" method)" = none ] && echo no || echo yes)"
		echo "release=$(nyx-cmd OSInfo query webos_release 2>/dev/null)"
		echo "restart=$(restart_needed && echo yes || echo no)"
		echo "chooser=$(chooser)"
		;;
	chooser) chooser ;;
	set)
		case "$2" in none|default|mount) ;; *) echo "usage: sh $0 set none|default|mount"; exit 1 ;; esac
		chooser_first "$2" && exit 1
		set_mode "$2"; r=$?
		guard_sync
		exit $r
		;;
	run)
		case "$2" in none|default|mount) ;; *) echo "failed $2: unknown mode" > "$RESULT"; exit 1 ;; esac
		# one switch at a time; a lock older than two minutes is left over from a run that never finished
		if [ -f "$LOCK" ] && [ $(( $(date +%s) - $(cat "$LOCK" 2>/dev/null || echo 0) )) -lt 120 ]; then echo "busy"; exit 0; fi
		date +%s > "$LOCK"
		rm -f "$RESULT"
		if chooser_first "$2" > "$RESULT.new"; then mv -f "$RESULT.new" "$RESULT"; rm -f "$LOCK"; echo started; exit 0; fi
		( fdclean; set_mode "$2" > "$RESULT.new" 2>&1; guard_sync; tail -n 1 "$RESULT.new" > "$RESULT"; rm -f "$RESULT.new" "$LOCK"; log "result: $(cat "$RESULT")" ) </dev/zero >/dev/null 2>&1 &
		echo started
		;;
	*) echo "usage: sh $0 status | chooser | set <none|default|mount> | run <none|default|mount>"; exit 1 ;;
esac
