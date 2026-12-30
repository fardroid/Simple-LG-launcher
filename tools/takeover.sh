#!/bin/sh
# Puts the native launcher in LG Home's place (the Swap). How depends on the webOS release; nothing restarts the app manager:
#   folder   webOS 25 and 26 (releases 10 and 11) and newer: below
#   gate     webOS 6, 22, 23 and 24 (releases 6 to 9): LG Home is a program there, and the app manager has no way to read a
#            changed app folder again (blockSystemApp or its release is missing). The program itself is covered by a small
#            script that opens the launcher: see homegate.sh
#   none     older: refused. On webOS 4.5 and 5 the TV's own setting names the Home app (defaulthome.sh)
#
# The folder way is the one of ecklf/lg-luma on webOS 10/11 (tv-helper/src/home.rs):
# a folder with an appinfo.json of LG Home's id (com.webos.app.home, type native) and links to the installed launcher's files
# is bind-mounted over LG Home's app folder, and the TV's app manager is made to read that one app again (blockSystemApp,
# then releaseBlockSystemApp). From then on everything that means "Home" starts the launcher: the Home key, Back out of the
# last app. LG's files are not changed: unmounting (disable, or a full restart without the boot link) gives LG Home back.
#
# Switching the TV on is left to the TV: it shows what was on before (lastinput.sh names Home as the last input while the
# launcher is in front). LG's "start with Home" is left as it is (up to 2.2.0 enable switched it on). About 80 s into a full
# start the TV's preload manager starts Home in the background; the launcher ends at once then (src/main.cpp), instead of
# coming in front of Live TV or an HDMI input (issue 16).
#
#   sh takeover.sh enable    put the launcher in place now, and again at every full start (boot link)
#   sh takeover.sh disable   LG Home back, boot link removed
#   sh takeover.sh apply     what the boot link runs (only when enabled)
#   sh takeover.sh method    folder | gate | none: how it is done on this TV
#   sh takeover.sh status
#
# Unlike the web version's Swap, LG Home's bus permissions are left alone: the program is a link to the installed one, so the
# bus knows it by its own id, with its own permissions. As Home it names its window and registers with the app manager under
# LG Home's id itself (src/main.cpp, register_as_home).
#
# This file is the native version's own (scripts/gen-tools.sh copies it with the id and folders of the build).

# On webOS 5 luna-send ends before the reply when its input is at the end, as a background script's is; /dev/zero never is.
exec </dev/zero

DIR=/media/developer/launcher-takeover
STAGE=$DIR/app
FLAG=$DIR/enabled
APP_ID=tld.my.simplelauncher
LAUNCHER=/media/developer/apps/usr/palm/applications/tld.my.simplelauncher
GUARD=/media/developer/launcher-guard/guard.sh
PROGRAM=simplelauncher                   # the launcher's program (appinfo.json "main")
HOME_ID=com.webos.app.home
APPDIR=/usr/palm/applications/$HOME_ID
LINK=/var/lib/webosbrew/init.d/46-launcher-takeover
HOOK=/media/developer/launcher-homehook
HOOK_LINK=/var/lib/webosbrew/init.d/48-launcher-homehook
LOG=/tmp/launcher-homehook.log
SAM=luna://com.webos.applicationManager
HERE=$(cd "$(dirname "$0")" && pwd)
EXE=/usr/bin/$HOME_ID
GATE_DIR=/tmp/launcher-gate
GATE=$GATE_DIR/home-gate
GATE_ROOT=${GATE#/tmp}                   # how the mount table names it when /tmp is a file system of its own
MOUNTINFO=/proc/self/mountinfo
STAGE_ROOT=${STAGE#/media/developer}     # the end of the stage's path, however /media is mounted
PROC=/proc
RELEASE_FILE=/etc/starfish-release
BLOCK_SCHEMA=/etc/palm/schemas/sam/applicationManager.blockSystemApp.schema
CHECKPOINTS="/mnt/lg/cmn_data/checkpoint/$HOME_ID /tmp/checkpoint/$HOME_ID"
# tests/test-takeover.sh sets the paths above to its own
[ -n "$TAKEOVER_TEST" ] && . "$TAKEOVER_TEST"

log () { echo "$(date '+%H:%M:%S') takeover: $*" | tee -a "$LOG"; }

# The webOS release (10 is webOS 25); nothing when the TV does not say.
major () {
	m=$(sed -n 's/.*release \([0-9][0-9]*\)\..*/\1/p' "$RELEASE_FILE" 2>/dev/null | head -n 1)
	[ -n "$m" ] || m=$(nyx-cmd OSInfo query webos_release 2>/dev/null | sed -n 's/^\([0-9][0-9]*\)\..*/\1/p')
	echo "$m"
}

# How the Swap is done on this TV (see the top). The gate only where LG Home is the program the gate covers.
method () {
	m=$(major)
	if [ -z "$m" ] || [ "$m" -ge 10 ]; then echo folder
	elif [ "$m" -ge 6 ] && [ -f "$EXE" ] && grep -q '"main"[[:space:]]*:[[:space:]]*"file:///usr/bin/com\.webos\.app\.home"' "$APPDIR/appinfo.json" 2>/dev/null; then echo gate
	else echo none
	fi
}

# What covers LG Home's app folder now (the last mount there is the one seen): ours | foreign | none. Ours: our stage by the
# mount table, or our name in the appinfo.json seen there. Anything else is another launcher's, and never taken off.
folder_state () {
	root=$(awk -v d="$APPDIR" '$5 == d { root = $4 } END { sub(/\/\/deleted$/, "", root); print root }' "$MOUNTINFO")
	case "$root" in '') echo none; return ;; *"$STAGE_ROOT") echo ours; return ;; esac
	grep -q "\"vendor\"[[:space:]]*:[[:space:]]*\"$APP_ID\"" "$APPDIR/appinfo.json" 2>/dev/null && echo ours || echo foreign
}
mounted () { if [ "$METHOD" = gate ]; then [ "$(gate_state)" = ours ]; else [ "$(folder_state)" = ours ]; fi; }

# Is the launcher what the app manager has for Home now (its native manifest, not LG's)?
is_ours () { luna-send -n 1 "$SAM/getAppInfo" "{\"id\":\"$HOME_ID\"}" 2>/dev/null | grep -q '"main"[[:space:]]*:[[:space:]]*"[^"]*'"$PROGRAM"'"'; }

# The app manager reads one app's appinfo.json again: block it and release it at once.
# A newer app manager (webOS 26) refuses a block without forceBlockSystemApp when its schema names it (as rawinek/webos-homebar
# and lg-luma found). The release is sent whatever the block answered, so that Home is never left blocked.
reread () {
	force=''
	grep -q '"forceBlockSystemApp"' "$BLOCK_SCHEMA" 2>/dev/null && force=',"forceBlockSystemApp":false'
	answer=$(luna-send -n 1 "$SAM/blockSystemApp" "{\"id\":\"$HOME_ID\"$force}" 2>/dev/null | tr -d ' \t\r\n')
	case "$answer" in *'"returnValue":true'*|*[Aa]lready*blocked*) ;; *) log "the app manager refused to block Home: $(printf '%s' "${answer:-no answer}" | cut -c 1-200)" ;; esac
	i=0
	while :; do
		answer=$(luna-send -n 1 "$SAM/releaseBlockSystemApp" "{\"id\":\"$HOME_ID\"}" 2>/dev/null | tr -d ' \t\r\n')
		case "$answer" in *'"returnValue":true'*|*[Nn]ot*blocked*) return 0 ;; esac
		i=$((i + 1)); [ "$i" -ge 3 ] && break; sleep 1
	done
	log "the app manager refused to release Home: $(printf '%s' "${answer:-no answer}" | cut -c 1-200)"
	return 1
}

wait_ours () {    # yes | no: wait up to 8 s for the app manager to report it
	i=0
	while [ "$i" -lt 8 ]; do
		if [ "$1" = yes ]; then is_ours && return 0; else is_ours || return 0; fi
		sleep 1; i=$((i + 1))
	done
	return 1
}

# LG's own Home: on webOS 10 the Flutter runner with its id.
home_running () { luna-send -n 1 -w 5000 "$SAM/running" '{}' 2>/dev/null | grep -q "\"id\":\"$HOME_ID\""; }

# LG's own Home, closed through the app manager, so that it knows it is gone: a Home whose process was only killed stayed in its
# list of running apps, and the launcher as Home waited behind it with a black screen (seen on webOS 10.3.2, just after a full
# start). Its process (on webOS 10 the Flutter runner with its id) is killed only if it does not close, and then it is closed again.
stop_lg_home () {
	home_running || return 0
	luna-send -n 1 -w 8000 "$SAM/closeByAppId" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
	i=0; while home_running && [ "$i" -lt 5 ]; do sleep 1; i=$((i + 1)); done
	home_running || { log "closed LG Home"; return 0; }
	for p in $(ls /proc | grep -E '^[0-9]+$'); do
		cmd=$(tr '\0' ' ' < "/proc/$p/cmdline" 2>/dev/null)
		case "$cmd" in
			*flutter-client*" -i $HOME_ID"*|"/usr/bin/$HOME_ID"*) kill "$p" 2>/dev/null && log "stopped LG Home (pid $p)" ;;
		esac
	done
	sleep 1
	luna-send -n 1 -w 8000 "$SAM/closeByAppId" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
}

front () { luna-send -n 1 "$SAM/getForegroundAppInfo" '{}' 2>/dev/null | sed -n 's/.*"appId"[[:space:]]*:[[:space:]]*"\([^"]*\)".*/\1/p'; }

stage () {
	[ -f "$LAUNCHER/appinfo.json" ] || { log "the launcher is not installed"; return 1; }
	mkdir -p "$STAGE"
	# everything of the launcher's, linked: the program too, so the bus knows it by its own path (and its own id), and an
	# update of the launcher reaches Home at its next start (the start-up picture it writes is the one the TV shows)
	for f in "$LAUNCHER"/*; do
		name=$(basename "$f")
		[ "$name" = appinfo.json ] && continue
		ln -sfn "$f" "$STAGE/$name"
	done
	cat > "$STAGE/appinfo.json" <<EOF
{
  "id": "$HOME_ID",
  "version": "1.0.0",
  "vendor": "tld.my.simplelauncher",
  "type": "native",
  "main": "$PROGRAM",
  "title": "Home",
  "icon": "icon.png",
  "largeIcon": "largeIcon.png",
  "iconColor": "#5245d0",
  "bgColor": "#000000",
  "visible": false,
  "splashBackground": "splash-wallpaper.jpg",
  "appCategory": ["home"]
}
EOF
	# (no nativeLifeCycleInterfaceVersion, as lg-luma's: the registration as LG Home is registerNativeApp, which the app manager
	# refuses under a version 2 manifest; with an explicit 1 it did not start the launcher at all, seen on webOS 10.3.2)
}

# The Home key helper must not open the launcher over itself.
helper_stop () {
	[ -f "$HOOK/watch.sh" ] || return 0
	pkill -9 -f '[l]auncher-homehook/watch.sh' 2>/dev/null
	pkill -9 -f '[l]auncher-homehook/homekey.py' 2>/dev/null
	rm -f /tmp/launcher-homehook-watch.pid /tmp/launcher-homekey.pid
}

# ---------- the gate (webOS 6 to 9; homegate.sh), as webosbrew/home-chooser's service/src/gate-mount.c and watcher/gate.c ----------

# The places the gate is mounted at: LG Home's program, and the copies of it in jails, where a shared root takes the mount too.
gate_points () { awk -v r="$GATE_ROOT" -v e="$EXE" '{ root = $4; sub(/\/\/deleted$/, "", root); if (substr(root, length(root) - length(r) + 1) == r && substr($5, length($5) - length(e) + 1) == e) print $5 }' "$MOUNTINFO"; }
# What covers LG Home's program now (the last mount there is the one seen): ours | foreign | none
gate_state () {
	awk -v r="$GATE_ROOT" -v e="$EXE" '$5 == e { root = $4; sub(/\/\/deleted$/, "", root); s = substr(root, length(root) - length(r) + 1) == r ? "ours" : "foreign" } END { print s ? s : "none" }' "$MOUNTINFO"
}

# LG keeps a saved image of its running Home, which the app manager would bring back instead of starting the program: an empty
# folder covers each while the gate is on (webos-homebar's home-takeover.sh, webOS 6 and 7).
hide_checkpoints () {
	mkdir -p "$DIR/no-checkpoint"
	for c in $CHECKPOINTS; do
		[ -d "$c" ] || continue
		grep -qF " $c " "$MOUNTINFO" || mount --bind "$DIR/no-checkpoint" "$c"
	done
}
show_checkpoints () {
	for c in $CHECKPOINTS; do
		awk -v c="$c" '$5 == c { r = $4 } END { exit r !~ /\/no-checkpoint$/ }' "$MOUNTINFO" && umount "$c" 2>/dev/null
	done
	return 0
}

gate_unmount () {
	n=0
	while [ -n "$(gate_points)" ] && [ "$n" -lt 8 ]; do
		gate_points | while read -r point; do umount -l "$point" 2>/dev/null; done
		n=$((n + 1))
	done
	show_checkpoints
	if [ -n "$(gate_points)" ]; then log "the gate could not be taken off $EXE"; return 1; fi
	rm -f "$GATE" "$GATE.new"
	return 0
}

gate_mount () {
	src=$DIR/homegate.sh
	[ -f "$src" ] || { log "no $src"; return 1; }
	case "$(gate_state)" in
		ours) cmp -s "$src" "$GATE" && return 0; gate_unmount || return 1 ;;     # an update brought a new one
	esac
	[ "$(gate_state)" = none ] || { log "another launcher's program is mounted over LG Home: left alone"; return 1; }
	# a copy in memory: the mount never holds a file of the launcher's, and a full start leaves nothing
	mkdir -p "$GATE_DIR" && chmod 700 "$GATE_DIR" && cp -f "$src" "$GATE.new" && chmod 755 "$GATE.new" && mv -f "$GATE.new" "$GATE" || { log "could not write $GATE"; return 1; }
	hide_checkpoints
	mount --bind "$GATE" "$EXE"
	if [ "$(gate_state)" != ours ]; then log "the mount over LG Home's program did not take"; gate_unmount; return 1; fi
	log "the gate is in LG Home's place"
}

as_sam () { luna-send -n 1 -w 5000 -a com.webos.applicationManager "$@" </dev/zero 2>/dev/null | tr -d ' \t\r\n'; }

# LG Home loaded ahead by the TV (in memory only: a full start puts LG's own policy back).
preload () { as_sam luna://com.webos.service.preloadmanager/setPreloadPolicy "{\"application\":{\"id\":\"$HOME_ID\",\"isEnabled\":$1}}" | grep -q '"returnValue":true'; }

# The LG Home that was already running goes, once: it is the old program still. Never the gate itself, which is "Home" to the
# app manager for a moment. 0: not running, or closed; 1: no answer yet, or not sure what runs.
close_stock () {
	list=$(as_sam "$SAM/running" '{}')
	case "$list" in *'"returnValue":true'*) ;; *) return 1 ;; esac
	entry=$(printf '%s\n' "$list" | tr '{}' '\n\n' | grep "\"id\":\"$HOME_ID\"")
	[ -n "$entry" ] || return 0
	for pid in $(printf '%s\n' "$entry" | sed -n 's/.*"process[iI]d":"\([0-9]*\)".*/\1/p') none; do
		[ "$pid" = none ] && break
		case "$(readlink "$PROC/$pid/exe" 2>/dev/null)" in "$EXE"|"$EXE "*) ;; *) return 1 ;; esac
	done
	[ -n "$(printf '%s\n' "$entry" | sed -n 's/.*"process[iI]d":"\([0-9]*\)".*/\1/p')" ] || return 1
	rm -f "$GATE_DIR/decided"
	as_sam "$SAM/closeByAppId" "{\"id\":\"$HOME_ID\",\"forceMode\":true}" | grep -q '"returnValue":true' || return 1
	closed=yes
	log "closed LG Home"
}

# Closing LG Home can leave nothing on the screen, and the TV does not always open Home again then (seen by Home Chooser on
# webOS 6.5.2 during a start): after 20 s with nothing in front and no run of the gate, Home is asked for once.
settle () {
	sleep 20
	[ -f "$GATE_DIR/decided" ] && return 0
	now=$(as_sam "$SAM/getForegroundAppInfo" '{}')
	case "$now" in *'"returnValue":true'*) ;; *) return 0 ;; esac
	case "$now" in *'"appId":"'[!\"]*) return 0 ;; esac
	[ "$(gate_state)" = ours ] || return 0
	log "nothing on the screen after LG Home closed: Home asked for"
	as_sam "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null
}

# LG Home no longer loaded ahead, and the one running closed: tried every 10 s for 2 minutes, as the TV answers late in a start.
clear_stock () {
	tries=0; off=no; gone=no; closed=no
	while [ "$(gate_state)" = ours ]; do
		[ "$off" = yes ] || { preload false && off=yes; }
		[ "$gone" = yes ] || { close_stock && gone=yes; }
		[ "$off$gone" = yesyes ] && break
		tries=$((tries + 1)); [ "$tries" -ge "${1:-12}" ] && break
		sleep 10
	done
	[ "$closed" = yes ] && settle
	return 0
}

take_gate () {
	rm -f "$GATE_DIR/released" "$GATE_DIR/decided"
	gate_mount || return 1
	helper_stop
	preload false
	close_stock
	# does this TV really start the gate as Home, and the launcher from it? Home is asked for, with a second launch after 6 s, and
	# the launcher has to be in front, opened by the gate, within 15 s. If not, everything is taken back.
	i=0
	as_sam "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null
	while [ "$i" -lt 15 ]; do
		[ -f "$GATE_DIR/decided" ] && [ "$(front)" = "$APP_ID" ] && break
		# a Home that was loaded already came up as itself: it is closed, and the next launch is the gate's
		[ "$i" = 3 ] && close_stock
		[ "$i" = 6 ] && as_sam "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null
		sleep 1; i=$((i + 1))
	done
	if ! [ -f "$GATE_DIR/decided" ] || [ "$(front)" != "$APP_ID" ]; then
		log "Home did not open the launcher: LG Home put back"
		give_back_gate
		as_sam "$SAM/launch" "{\"id\":\"$APP_ID\"}" >/dev/null
		return 1
	fi
	log "the launcher is the TV's Home"
}

give_back_gate () {
	gate_unmount; r=$?
	preload true
	rm -f "$GATE_DIR/released" "$GATE_DIR/decided"
	return $r
}

give_back () {
	[ "$(folder_state)" = foreign ] && { log "another launcher is in LG Home's place: left alone"; return 0; }
	if mounted; then umount "$APPDIR" 2>/dev/null || umount -l "$APPDIR"; fi
	reread
	wait_ours no || log "the app manager has not reported LG Home back yet"
	# the launcher running as Home goes (LG Home starts in its place when Home is next asked for)
	luna-send -n 1 "$SAM/closeByAppId" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
}

take () {
	[ "$(folder_state)" = foreign ] && { log "another launcher is in LG Home's place: left alone"; return 1; }
	stage || return 1
	if ! mounted; then
		mount --bind "$STAGE" "$APPDIR" || { log "the mount did not take"; return 1; }
	fi
	if ! is_ours; then
		reread
		if ! wait_ours yes; then
			log "the app manager did not take the launcher as Home: LG Home put back"
			give_back
			return 1
		fi
	fi
	helper_stop
	was=$(front)
	stop_lg_home
	luna-send -n 1 "$SAM/closeByAppId" "{\"id\":\"$APP_ID\"}" >/dev/null 2>&1
	case "$was" in
		"$HOME_ID"|"$APP_ID"|'')
			# Home again: the launcher in front within 15 s, with a second launch after 6 s (just after the old Home stopped
			# the app manager may take the first one without starting anything, as lg-luma found)
			luna-send -n 1 -w 10000 "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
			i=0
			while [ "$i" -lt 15 ]; do
				sleep 1; i=$((i + 1))
				[ "$(front)" = "$HOME_ID" ] && is_ours && break
				[ "$i" = 6 ] && luna-send -n 1 -w 10000 "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
			done
			if [ "$(front)" != "$HOME_ID" ]; then
				log "the launcher did not come up as Home: LG Home put back"
				give_back
				luna-send -n 1 -w 10000 "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
				return 1
			fi
			;;
	esac
	log "the launcher is the TV's Home"
}

METHOD=$(method)

case "$1" in
	enable)
		[ "$METHOD" = none ] && { echo "refused: this webOS ($(major)) has no way to put a launcher in LG Home's place"; exit 1; }
		mkdir -p "$DIR"
		touch "$FLAG"
		cp -f "$0" "$DIR/takeover.sh" 2>/dev/null
		[ "$HERE" = "$DIR" ] || cp -f "$HERE/homegate.sh" "$DIR/homegate.sh" 2>/dev/null
		printf '#!/bin/sh\n# Puts the launcher in LG Home'"'"'s place at every full start. Remove with: sh %s disable\nsh %s apply >/dev/null 2>&1 &\n' "$DIR/takeover.sh" "$DIR/takeover.sh" > "$LINK"
		chmod +x "$LINK" "$DIR/takeover.sh"
		# the helper is not needed at start-up any more
		[ -L "$HOOK_LINK" ] && mv -f "$HOOK_LINK" "$DIR/48-launcher-homehook.off"
		if [ "$METHOD" = gate ]; then
			take_gate || { rm -f "$FLAG" "$LINK"; exit 1; }
			( clear_stock ) </dev/zero >/dev/null 2>&1 &
			exit 0
		fi
		take || { rm -f "$FLAG" "$LINK"; exit 1; }
		;;
	apply)
		[ -f "$FLAG" ] || exit 0
		if [ "$METHOD" = gate ]; then
			# at a full start: at once, before LG Home is asked for; only the apps folder is waited for (it can come late)
			i=0; until [ -f "$LAUNCHER/appinfo.json" ] || [ "$i" -ge 30 ]; do sleep 1; i=$((i + 1)); done
			if [ ! -f "$LAUNCHER/appinfo.json" ]; then
				[ -f "$GUARD" ] && { sh "$GUARD" check; [ $? = 3 ] && exit 0; }
				[ -f "$LAUNCHER/appinfo.json" ] || { log "the launcher is not there: LG Home stays"; exit 0; }
			fi
			gate_mount && clear_stock
			[ -f "$GUARD" ] && sh "$GUARD" watch-start
			exit 0
		fi
		# at a full start: wait until the app manager answers
		i=0; until luna-send -n 1 "$SAM/getAppInfo" "{\"id\":\"$HOME_ID\"}" 2>/dev/null | grep -q returnValue || [ "$i" -ge 30 ]; do sleep 1; i=$((i + 1)); done
		# the launcher's folder empty: an uninstall is guard.sh's to decide (it takes this way back too: exit 3)
		if [ ! -f "$LAUNCHER/appinfo.json" ] && [ -f "$GUARD" ]; then sh "$GUARD" check; [ $? = 3 ] && exit 0; fi
		take
		# the watcher for an uninstall (guard.sh): the Swap is taken back at once, not at the next full start
		[ -f "$GUARD" ] && sh "$GUARD" watch-start
		;;
	disable)
		rm -f "$FLAG" "$LINK"
		was=$(front)
		# with the gate the launcher is an app of its own and keeps the screen, and so it is when the folder is another launcher's;
		# otherwise it was Home itself, and goes with it
		stays=no; { [ "$METHOD" = gate ] || [ "$(folder_state)" = foreign ]; } && [ "$was" = "$APP_ID" ] && stays=yes
		if [ "$METHOD" = gate ]; then give_back_gate; else give_back; fi
		[ -e "$DIR/48-launcher-homehook.off" ] && mv -f "$DIR/48-launcher-homehook.off" "$HOOK_LINK"
		[ -x "$HOOK/apply.sh" ] && sh "$HOOK/apply.sh" >/dev/null 2>&1
		[ "$stays" = yes ] && [ -f "$LAUNCHER/appinfo.json" ] || luna-send -n 1 -w 10000 "$SAM/launch" "{\"id\":\"$HOME_ID\"}" >/dev/null 2>&1
		log "the Swap is off"
		;;
	refresh)
		# at each start of the launcher, while it is on: the copy the boot link runs brought up to the installed launcher's (an
		# update reaches the next full start), and the links of the stage made again (a file the update added)
		[ -f "$FLAG" ] || { echo "off"; exit 0; }
		if [ "$HERE" != "$DIR" ] && ! cmp -s "$0" "$DIR/takeover.sh"; then
			cp -f "$0" "$DIR/takeover.sh" && chmod +x "$DIR/takeover.sh" && log "updated its copy from the installed launcher"
		fi
		if [ "$METHOD" = gate ]; then
			[ "$HERE" = "$DIR" ] || cmp -s "$HERE/homegate.sh" "$DIR/homegate.sh" || cp -f "$HERE/homegate.sh" "$DIR/homegate.sh"
			# the gate gave LG Home back because the launcher was not there (Home pressed during an update): it is again. One that
			# gave it back for another reason stays off until the Swap is chosen again or a full start.
			[ "$(cat "$GATE_DIR/released" 2>/dev/null)" = missing ] && rm -f "$GATE_DIR/released"
			[ -f "$GATE_DIR/released" ] || gate_mount >/dev/null
			echo "ok"; exit 0
		fi
		stage >/dev/null 2>&1
		echo "ok"
		;;
	method) echo "$METHOD" ;;
	status)
		echo "method: $METHOD"
		echo "enabled: $([ -f "$FLAG" ] && echo yes || echo no)"
		echo "mounted: $(mounted && echo yes || echo no)"
		[ "$METHOD" = gate ] || echo "Home is the launcher: $(is_ours && echo yes || echo no)"
		echo "boot link: $([ -e "$LINK" ] && echo yes || echo no)"
		;;
	*) echo "usage: sh $0 enable | disable | apply | refresh | method | status"; exit 1 ;;
esac
