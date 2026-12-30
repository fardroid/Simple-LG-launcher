#!/bin/sh
# Every way of opening the launcher on Home, switched on with the real scripts of tools/ on a stand-in TV, then taken back:
# switched off, and uninstalled (tools/guard.sh). What is left on the TV has to be what was there before.   Run: make test
# The scripts run as they are, with their folders moved under a temporary one; luna-send, mount and the rest are stand-ins.
# PART=1..4 runs a part of it by itself (make test runs the four side by side; without PART: all).
S="$(cd "$(dirname "$0")/../tools" && pwd)"
R="$(mktemp -d)"; fail=0
check () { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (got '$2', wanted '$3')"; fail=1; fi; }
ID=tld.my.simplelauncher
mkdir -p "$R/bin"
cat > "$R/bin/mount" <<'F'
#!/bin/sh
echo "1 1 0:1 $2 $3 rw" >> "$T/proc/self/mountinfo"; echo "x $3 tmpfs rw 0 0" >> "$T/proc/mounts"
F
cat > "$R/bin/umount" <<'F'
#!/bin/sh
for p in "$@"; do :; done
for f in "$T/proc/self/mountinfo:5" "$T/proc/mounts:2"; do
	awk -v p="$p" -v c="${f##*:}" '{ l[NR] = $0; if ($c == p) last = NR } END { for (i = 1; i <= NR; i++) if (i != last) print l[i] }' "${f%:*}" > "$T/mi.new"; cat "$T/mi.new" > "${f%:*}"
done
F
cat > "$R/bin/luna-send" <<'F'
#!/bin/sh
# state in $T/st: front, record (defaultApps), general (the last input), preload, idle (from the override, when asked to rescan)
st=$T/st; major=$(cat "$st/major"); ok='{"returnValue":true}'
echo "$*" >> "$T/calls"
home () {
	if grep -q "/usr/bin/com.webos.app.home " "$T/proc/self/mountinfo"; then GATE_PATH="$PATH" sh "$T/tmp/launcher-gate/home-gate" '{"reason":"hotKey"}' >/dev/null 2>&1
	else echo com.webos.app.home > "$st/front"; fi
}
case "$*" in
	*setPreloadPolicy*) echo "$*" | sed 's/.*"isEnabled":\([a-z]*\).*/\1/' > "$st/preload"; echo "$ok" ;;
	*listApps*) printf '{"returnValue":true,"apps":[{"id":"com.webos.app.home"}'; late=$(cat "$st/late" 2>/dev/null || echo 0); [ "$late" -gt 0 ] && echo $((late - 1)) > "$st/late"
		{ [ -f "$T/media/developer/apps/usr/palm/applications/tld.my.simplelauncher/appinfo.json" ] || [ "$late" -gt 0 ]; } && printf ',{"id":"tld.my.simplelauncher"}'; echo ']}' ;;
	*/dev/remove*) rm -rf "$T/media/developer/apps/usr/palm/applications/tld.my.simplelauncher"; echo "$ok" ;;
	*/running*) echo '{"returnValue":true,"running":[]}' ;;
	*getForegroundAppInfo*) printf '{"returnValue":true,"appId":"%s"}\n' "$(cat "$st/front")" ;;
	*launchDefaultApp*) a=$(sed -n 's/.*"home":"\([^"]*\)".*/\1/p' "$st/record"); echo "${a:-com.webos.app.home}" > "$st/front"; echo "$ok" ;;
	*/launch*com.webos.app.home\"*) home; echo "$ok" ;;
	*/launch*tld.my.simplelauncher*) echo tld.my.simplelauncher > "$st/front"; echo "$ok" ;;
	*setDefaultApp*) [ "$major" -ge 9 ] || { echo '{"returnValue":false,"errorText":"Unknown method"}'; exit; }
		[ -f "$st/settings-dead" ] && { echo '{"returnValue":false}'; exit; }
		echo "$*" | sed -n 's/.*"appId":"\([^"]*\)".*/{"home":"\1"}/p' > "$st/record"; echo "$ok" ;;
	*getSystemSettings*defaultApps*) printf '{"returnValue":true,"settings":{"defaultApps":%s}}\n' "$(cat "$st/record")" ;;
	*setSystemSettings*defaultApps*) [ -f "$st/settings-dead" ] && { echo '{"returnValue":false}'; exit; }; echo "$*" | sed -n 's/.*"defaultApps":\({[^}]*}\).*/\1/p' > "$st/record"; echo "$ok" ;;
	*getSystemSettings*) printf '{"returnValue":true,"settings":%s}\n' "$(cat "$st/general")" ;;
	*setSystemSettings*) echo "$ok" ;;
	*getProfiles*) a=$(sed -n 's/.*"appId":"\([^"]*\)".*/\1/p' "$T"/var/webos-profile/override/*.json 2>/dev/null | head -n 1); printf '{"returnValue":true,"idleApp":{"appId":"%s"}}\n' "${a:-com.webos.app.home}" ;;
	*getAppInfo*) if [ "$major" -ge 10 ] && grep -q "/usr/palm/applications/com.webos.app.home " "$T/proc/mounts"; then echo '{"returnValue":true,"appInfo":{"main":"simplelauncher","appCategory":["home"]}}'
		elif [ "$major" -ge 6 ] && [ "$major" -le 9 ]; then echo '{"returnValue":true,"appInfo":{}}'; else echo '{"returnValue":true,"appInfo":{"main":".","appCategory":["home"]}}'; fi ;;
	*tvpower/power/reboot*) echo restart >> "$st/restarted"; echo "$ok" ;;
	*getPowerState*) exit 0 ;;
	*) echo "$ok" ;;
esac
F
for c in sleep pkill sync nohup; do printf '#!/bin/sh\nexit 0\n' > "$R/bin/$c"; done
printf '#!/bin/sh\nexec "$@"\n' > "$R/bin/nohup"; printf '#!/bin/sh\nexec "$@"\n' > "$R/bin/setsid"
printf '#!/bin/sh\ncat "$T/st/release"\n' > "$R/bin/nyx-cmd"
command -v md5sum >/dev/null 2>&1 || printf '#!/bin/sh\nmd5 -r "$1"\n' > "$R/bin/md5sum"
# sed -i without a suffix, as on the TV (macOS wants one)
sed --version >/dev/null 2>&1 || printf '#!/bin/sh\nif [ "$1" = -i ]; then shift; exec /usr/bin/sed -i "" "$@"; fi\nexec /usr/bin/sed "$@"\n' > "$R/bin/sed"
chmod +x "$R/bin/"*
PATH="$R/bin:$PATH"; export PATH

# A TV of release $1 with the launcher installed.
tv () {
	T="$R/tv"; export T; rm -rf "$T"
	mkdir -p "$T/st" "$T/proc/self" "$T/tmp" "$T/etc/palm/schemas/sam" "$T/usr/bin" "$T/usr/palm/applications/com.webos.app.home" "$T/var/lib/webosbrew/init.d" "$T/var/luna/preferences" "$T/var/webos-profile/override" "$T/media/developer/apps/usr/palm/applications/$ID/tools"
	: > "$T/proc/self/mountinfo"; : > "$T/proc/mounts"; echo 99999 > "$T/proc/uptime"; : > "$T/calls"
	echo "Rockhopper release $1 (name)" > "$T/etc/starfish-release"; echo "$1" > "$T/st/release"; echo "${1%%.*}" > "$T/st/major"
	echo $ID > "$T/st/front"; echo true > "$T/st/preload"; echo '{"lastInputApp":"com.webos.app.hdmi1","physicalLastInputApp":"com.webos.app.hdmi1","homeAutoLaunch":"on"}' > "$T/st/general"
	echo '{"home":"com.webos.app.home"}' > "$T/st/record"
	main='file:///usr/bin/com.webos.app.home'
	case "$1" in
		4.*|5.*) echo '{"home":"com.webos.app.fullhome"}' > "$T/st/record"; mkdir -p "$T/usr/palm/applications/com.webos.app.fullhome"; echo '{}' > "$T/usr/palm/applications/com.webos.app.fullhome/appinfo.json" ;;
		1?.*) main=.; printf '{\n  "firstAppByPowerOnReason": {\n    "remoteKey": "{LAST_APP}",\n    "localKey": "{LAST_APP}",\n    "upDownKey": "{LAST_APP}"\n  }\n}\n' > "$T/etc/palm/bootd.json" ;;
	esac
	echo stock > "$T/usr/bin/com.webos.app.home"; echo "{ \"main\": \"$main\" }" > "$T/usr/palm/applications/com.webos.app.home/appinfo.json"
	A="$T/media/developer/apps/usr/palm/applications/$ID"; echo '{}' > "$A/appinfo.json"; echo x > "$A/simplelauncher"
	( cd "$S/.." && sh scripts/gen-tools.sh $ID "$A/tools" ) 2>/dev/null
	# the same scripts, their folders under $T
	for f in "$A"/tools/*.sh "$A"/tools/homehook/*; do
		sed -E "s#(^|[^A-Za-z0-9_.}/])/(media/developer|var/|tmp/|etc/|proc/|usr/palm/|usr/bin/|mnt/lg/)#\1$T/\2#g; s#^PROC=/proc#PROC=$T/proc#; s#\\\$\{GATE\#/tmp\}#/launcher-gate/home-gate#; s#file://$T/usr#file:///usr#g" "$f" > "$f.n" && cat "$f.n" > "$f" && rm "$f.n"
	done
	mkdir -p "$T/media/developer/simplelauncher"; echo 1 > "$T/media/developer/simplelauncher/config.json"
	before=$(state)
}
# What the TV would do and what it keeps, the launcher's own app folder and the logs left out.
state () {
	for f in front record general preload; do [ "$f" = front ] || echo "$f=$(cat "$T/st/$f")"; done
	echo "mounts=$(cat "$T/proc/self/mountinfo")"
	( cd "$T" && find etc var usr media/developer tmp \( -type f -o -type l -o -name 'launcher-*' \) 2>/dev/null | grep -vE "applications/$ID/|media/developer/simplelauncher/|tmp/.*\.log$|tmp/launcher-homemode" | sort )
}
way () { ( sh "$A/tools/homemode.sh" set "$1" ) 2>&1 | tail -n 1; /bin/sleep 0.3; }
# The app's folder goes, as the Homebrew Channel or LG's own uninstall leaves the TV; then the guard looks.
uninstall () { rm -rf "$A"; WAIT_ROUNDS=2 sh "$T/media/developer/launcher-guard/guard.sh" check >/dev/null 2>&1; settled; }
# the watcher (guard.sh watch) may have seen it first and be at it still: until it is done, 10 s at most
settled () { n=0; while [ -e "$T/tmp/launcher-guard.lock" ] && [ "$n" -lt 50 ]; do /bin/sleep 0.2; n=$((n + 1)); done; /bin/sleep 0.3; }
home_opens () { echo none > "$T/st/front"; if [ "$(cat "$T/st/major")" -ge 6 ] && [ "$(cat "$T/st/major")" -le 9 ]; then luna-send "luna://x/launch" '{"id":"com.webos.app.home"}' >/dev/null; else luna-send launchDefaultApp >/dev/null; fi; /bin/sleep 0.2; cat "$T/st/front"; }

for c in 4.10.2-29:default 5.6.1-1:default 6.5.3-1:mount 7.6.0-1:mount 8.3.0-1:mount 9.2.4-48:mount 10.3.2-33:default 10.3.2-33:mount 11.2.0-1:default 11.2.0-1:mount; do
	turn=$((${turn:-0} % 3 + 1)); [ "${PART:-$turn}" = "$turn" ] || continue
	r=${c%%:*}; m=${c#*:}; stock=com.webos.app.home; case $r in 4.*|5.*) stock=com.webos.app.fullhome ;; esac
	tv $r
	check "webOS $r, $m: on" "$(way $m)" "ok $m"
	check "webOS $r, $m: off says so" "$(way none)" "ok none"
	check "webOS $r, $m: off: Home opens LG Home" "$(home_opens)" "$stock"
	check "webOS $r, $m: off: the TV's settings and mounts as before" "$(state | grep -E '^[a-z]+=')" "$(echo "$before" | grep -E '^[a-z]+=')"
	check "webOS $r, $m: off: nothing left that runs at start-up or that the TV reads" "$(state | grep -E '^(etc|var|usr)/' | grep -v launcher-guard)" "$(echo "$before" | grep -E '^(etc|var|usr)/')"
	tv $r; way $m >/dev/null; uninstall
	check "webOS $r, $m: uninstalled while on: Home opens LG Home" "$(home_opens)" "$stock"
	check "webOS $r, $m: uninstalled while on: the TV as before, no file left" "$(state)" "$before"
	check "webOS $r, $m: the launcher's data is gone too" "$([ -e "$T/media/developer/simplelauncher" ] && echo there)" ""
	tv $r; way $m >/dev/null; touch "$T/st/settings-dead"; uninstall; rm -f "$T/st/settings-dead"
	# the next full start: the memory is empty, the start-up scripts run
	rm -rf "$T/tmp"; mkdir -p "$T/tmp"; : > "$T/proc/self/mountinfo"; : > "$T/proc/mounts"; echo true > "$T/st/preload"
	for l in "$T"/var/lib/webosbrew/init.d/*; do [ -f "$l" ] && WAIT_ROUNDS=2 sh "$l" >/dev/null 2>&1; done; /bin/sleep 1; settled
	check "webOS $r, $m: uninstalled while the TV's settings did not answer: right after the next full start" "$(state)" "$before"
done

[ "${PART:-4}" = 4 ] || { rm -rf "$R"; exit $fail; }

# The Helper, the webOS 26 access, one way after another, and a power cut while a way is being switched on.
for r in 6.5.3-1 10.3.2-33 11.2.0-1; do
	tv $r; sh "$A/tools/helper.sh" enable >/dev/null 2>&1; [ -L "$T/var/lib/webosbrew/init.d/48-launcher-homehook" ] || ln -s "$T/media/developer/launcher-homehook/boot.sh" "$T/var/lib/webosbrew/init.d/48-launcher-homehook"
	sh "$A/tools/guard.sh" sync on >/dev/null 2>&1
	uninstall
	check "webOS $r, helper: uninstalled while on: the TV as before, no file left" "$(state)" "$before"
done
tv 11.2.0-1; mkdir -p "$T/var/luna-service2-dev/client-permissions.d"; P="$T/var/luna-service2-dev/client-permissions.d/$ID.app.json"; echo '{"x":["y"]}' > "$P"
sh "$A/tools/webos26-access.sh" install >/dev/null 2>&1; way mount >/dev/null
check "webOS 26, the access script: on" "$(grep -c hbchannel.service.group "$P")" "1"
rm -f "$P"; uninstall
check "webOS 26, the access script and the Swap: uninstalled: the TV as before, no file left" "$(state)" "$before"
tv 10.3.2-33; said=$(for m in default mount default none mount default; do way $m; done | tr '\n' ' ')
check "webOS 25: one way after another: each is taken" "$said" "ok default ok mount ok default ok none ok mount ok default "
uninstall
check "webOS 25: one way after another, then uninstalled: the TV as before, no file left" "$(state)" "$before"
# Settings → Uninstall the launcher. The TV's list of apps names it for some seconds more (seen on webOS 10.3.2)
for m in none default mount; do
	tv 10.3.2-33; way $m >/dev/null; sh "$A/tools/guard.sh" sync on >/dev/null 2>&1; echo 4 > "$T/st/late"; sh "$A/tools/guard.sh" uninstall >/dev/null 2>&1
	n=0; while { [ -d "$T/media/developer/simplelauncher" ] || [ -d "$T/media/developer/launcher-guard" ]; } && [ "$n" -lt 40 ]; do /bin/sleep 0.2; n=$((n + 1)); done; settled
	check "webOS 25, $m: uninstalled from Settings, the TV's list late: its data deleted" "$(ls -d "$T/media/developer/simplelauncher" "$T/media/developer/launcher-guard" 2>/dev/null)" ""
	check "webOS 25, $m: uninstalled from Settings: the TV as before, no file left" "$(state)" "$before"
done
# another launcher in LG Home's place (its own folder over LG Home's): neither the Swap nor an uninstall takes it off
tv 10.3.2-33; echo "1 1 8:1 /developer/luma/home $T/usr/palm/applications/com.webos.app.home rw" > "$T/proc/self/mountinfo"; echo "x $T/usr/palm/applications/com.webos.app.home ext4 rw 0 0" > "$T/proc/mounts"; before=$(state)
check "webOS 25, another launcher in LG Home's place: the Swap says why it does not go on" "$(way mount | sed 's/[0-9:]* takeover/takeover/')" "failed mount: takeover: another launcher is in LG Home's place: left alone"
check "webOS 25, another launcher in LG Home's place: it is still there" "$(state | grep '^mounts=')" "$(echo "$before" | grep '^mounts=')"
sh "$A/tools/guard.sh" sync on >/dev/null 2>&1; uninstall
check "webOS 25, another launcher in LG Home's place: and after an uninstall, the TV as before" "$(state)" "$before"
tv 7.6.0-1; for m in mount none mount mount; do way $m >/dev/null; done; uninstall
check "webOS 22: the Swap off and on again, then uninstalled: the TV as before, no file left" "$(state)" "$before"
tv 7.6.0-1; way mount >/dev/null; rm -rf "$A"; home_opens >/dev/null
check "webOS 22: the Home button before the check has run: LG Home all the same" "$(home_opens)" "com.webos.app.home"
WAIT_ROUNDS=2 sh "$T/media/developer/launcher-guard/guard.sh" check >/dev/null 2>&1; settled
check "webOS 22: and then the check: the TV as before, no file left" "$(state)" "$before"
for r in 5.6.1-1 10.3.2-33; do
	tv $r; way default >/dev/null
	# the power goes just after the TV has taken the launcher as its Home app
	rm -f "$T"/media/developer/launcher-defaulthome/orig "$T/media/developer/launcher-defaulthome/settings.orig"; rm -rf "$T/tmp"; mkdir -p "$T/tmp"
	uninstall
	check "webOS $r: a switch cut short, then uninstalled: Home opens LG Home" "$(home_opens | sed 's/fullhome/home/')" "com.webos.app.home"
	tv $r; way default >/dev/null; touch "$T/st/settings-dead"
	check "webOS $r: the TV refuses LG Home back: Off says it failed" "$(way none | cut -c 1-11)" "failed none"
	rm -f "$T/st/settings-dead"
	check "webOS $r: and works at the next try" "$(way none)$(state | grep '^record=')" "ok none$(echo "$before" | grep '^record=')"
done

# Home Chooser (webosbrew) decides what Home opens: none of the ways goes on beside it, and one that is on can be switched off.
chosen () { mkdir -p "$T/var/lib/webosbrew/homechooser" "$A/../org.webosbrew.homechooser" "$A/../com.example.other"; printf '%s\n' "$1" > "$T/var/lib/webosbrew/homechooser/home"; }
by () { sh "$A/tools/homemode.sh" status | sed -n 's/^chooser=//p'; }
tv 10.3.2-33
check "Home Chooser not there: nothing said" "$(by)" ""
chosen $ID; check "Home Chooser: this launcher chosen" "$(by)" "$ID"
chosen com.example.other; check "Home Chooser: another one chosen" "$(by)" "com.example.other"
before=$(state)
check "Home Chooser: no way goes on beside it" "$(way default) / $(way mount)" "failed default: Home Chooser decides what Home opens / failed mount: Home Chooser decides what Home opens"
sh "$A/tools/homemode.sh" run default >/dev/null; said=$(cat "$T/tmp/launcher-homemode.result")
sh "$A/tools/helper.sh" run >/dev/null; said="$said / $(cat "$T/tmp/launcher-homemode.result")"
check "Home Chooser: nor from the launcher, the Helper either" "$said" "failed default: Home Chooser decides what Home opens / failed helper: Home Chooser decides what Home opens"
check "Home Chooser: and nothing was changed on the TV" "$(state)" "$before"
check "Home Chooser: the next switch is not held up" "$(ls "$T"/tmp/*.lock 2>/dev/null)" ""
chosen com.webos.app.home; check "Home Chooser: LG Home in its file is no choice" "$(by)" ""
printf 'a b"; reboot' > "$T/var/lib/webosbrew/homechooser/home"; check "Home Chooser: nor is what is no app's id" "$(by)" ""
chosen com.example.gone; check "Home Chooser: nor an app that is not installed" "$(by)" ""
chosen com.example.other; rm -rf "$A/../org.webosbrew.homechooser"; check "Home Chooser uninstalled: its file decides nothing" "$(by) $(way default)" " ok default"
chosen com.example.other; check "Home Chooser came later: the way that is on can be switched off" "$(way none)$(sh "$A/tools/homemode.sh" status | grep '^mode=')" "ok nonemode=none"
rm -rf "$R"
exit $fail
