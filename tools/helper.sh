#!/bin/sh
# The Helper way of opening the launcher on Home, for the native version: the helper of the web version (1.x; tools/homehook:
# watch.sh opens the launcher whenever LG Home comes to the front, homekey.py at the moment the Home key goes down),
# packaged in tools/homehook and copied from there to its folder. The web version writes these files itself (homehook.ts).
#
#   sh helper.sh run       what the launcher starts: homemode.sh set none, then enable, in the background, the result in
#                          homemode.sh's result file (one line: "ok helper" or "failed helper: <why>")
#   sh helper.sh enable    the files copied, the boot link made, the helper started
#   sh helper.sh refresh   at each start of the launcher, while the helper is on: the files brought up to this package's,
#                          the helper started if it is not running (after an update, or when it was stopped)
#
# Switching it off is homemode.sh's (helper_off, with "set" of any other way).
#
# This file is the native version's own (scripts/gen-tools.sh copies it with the id and folders of the build).

# On webOS 5 luna-send ends before the reply when its input is at the end, as a background script's is; /dev/zero never is.
exec </dev/zero

HERE=$(cd "$(dirname "$0")" && pwd)
HOOK=/media/developer/launcher-homehook
HOOK_LINK=/var/lib/webosbrew/init.d/48-launcher-homehook
PIDFILE=/tmp/launcher-homehook-watch.pid
ALIVE=/tmp/launcher-alive
RESULT=/tmp/launcher-homemode.result
LOCK=/tmp/launcher-homemode.lock
LOG=/tmp/launcher-homehook.log
FILES="watch.sh apply.sh stock.sh diagnose.sh homekey.py boot.sh"

log () { echo "$(date '+%H:%M:%S') helper: $*" >> "$LOG"; }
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

running () { pid=$(cat "$PIDFILE" 2>/dev/null); [ -n "$pid" ] && kill -0 "$pid" 2>/dev/null; }

# The same as homemode.sh's helper_off, but the boot link is left alone.
stop () {
	pid=$(cat "$PIDFILE" 2>/dev/null)
	[ -n "$pid" ] && { pkill -P "$pid" 2>/dev/null; kill -9 "$pid" 2>/dev/null; }
	pkill -9 -f '[l]auncher-homehook/watch.sh' 2>/dev/null
	kpid=$(cat /tmp/launcher-homekey.pid 2>/dev/null)
	[ -n "$kpid" ] && kill -9 "$kpid" 2>/dev/null
	pkill -9 -f '[l]auncher-homehook/homekey.py' 2>/dev/null
	rm -f "$PIDFILE" /tmp/launcher-homekey.pid
}

same () {    # the installed copy is this package's
	for f in $FILES; do cmp -s "$HERE/homehook/$f" "$HOOK/$f" || return 1; done
}

copy () {
	mkdir -p "$HOOK" || return 1
	# under a temporary name and moved into place, so a running script is never overwritten half-way
	for f in $FILES; do cp -f "$HERE/homehook/$f" "$HOOK/$f.new" || return 1; done
	for f in $FILES; do mv -f "$HOOK/$f.new" "$HOOK/$f" || return 1; done
	chmod +x "$HOOK"/*.sh "$HOOK/homekey.py"
	# the launcher marks itself on screen in this file (watch.sh checks it); it runs without root, so the file is writable to it
	touch "$ALIVE" && chmod 666 "$ALIVE"
}

start () {
	out=$(sh "$HOOK/apply.sh" 2>&1)
	i=0
	while [ "$i" -lt 5 ]; do running && return 0; sleep 1; i=$((i + 1)); done
	echo "$out" | tail -n 1
	return 1
}

enable () {
	[ -f "$HERE/homehook/watch.sh" ] || { echo "failed helper: its files are not in the package"; return 1; }
	copy || { echo "failed helper: the files could not be copied"; return 1; }
	ln -sf "$HOOK/boot.sh" "$HOOK_LINK" || { echo "failed helper: the boot link could not be made"; return 1; }
	stop
	if why=$(start); then log "on"; echo "ok helper"; return 0; fi
	stop
	rm -f "$HOOK_LINK"
	echo "failed helper: it did not start${why:+ ($why)}"
	return 1
}

# the clean-up check for an uninstall (guard.sh): kept while a way is on, removed when none is
guard_sync () { [ -f "$HERE/guard.sh" ] && sh "$HERE/guard.sh" sync >/dev/null 2>&1; true; }

case "$1" in
	run)
		if [ -f "$LOCK" ] && [ $(( $(date +%s) - $(cat "$LOCK" 2>/dev/null || echo 0) )) -lt 120 ]; then echo "busy"; exit 0; fi
		date +%s > "$LOCK"
		rm -f "$RESULT"
		if [ -n "$(sh "$HERE/homemode.sh" chooser)" ]; then echo "failed helper: Home Chooser decides what Home opens" > "$RESULT"; rm -f "$LOCK"; echo started; exit 0; fi
		(
			fdclean
			# homemode.sh takes the lock itself only for "run"; "set" is what it runs inside it
			out=$(sh "$HERE/homemode.sh" set none 2>&1 | tail -n 1)
			case "$out" in
				"ok none") enable > "$RESULT.new" 2>&1 ;;
				*) echo "failed helper: the way that was on could not be switched off (${out#failed none: })" > "$RESULT.new" ;;
			esac
			guard_sync
			tail -n 1 "$RESULT.new" > "$RESULT"; rm -f "$RESULT.new" "$LOCK"; log "result: $(cat "$RESULT")"
		) </dev/zero >/dev/null 2>&1 &
		echo started
		;;
	enable) enable; r=$?; guard_sync; exit $r ;;
	refresh)
		[ -L "$HOOK_LINK" ] || { echo "off"; exit 0; }
		# the boot link of an earlier version (to apply.sh): to boot.sh
		[ "$(readlink "$HOOK_LINK")" = "$HOOK/boot.sh" ] || { [ -f "$HERE/homehook/boot.sh" ] && ln -sf "$HOOK/boot.sh" "$HOOK_LINK"; }
		if ! same; then
			stop
			copy || { echo "failed: the files could not be copied"; exit 1; }
			log "files brought up to the launcher's"
		fi
		[ -f "$ALIVE" ] || { touch "$ALIVE" && chmod 666 "$ALIVE"; }
		running || start >/dev/null || { echo "failed: it did not start"; exit 1; }
		echo "ok"
		;;
	*) echo "usage: sh $0 run | enable | refresh"; exit 1 ;;
esac
