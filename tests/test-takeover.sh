#!/bin/sh
# Tests for the Swap (tools/takeover.sh, tools/homegate.sh) and the Home app way on webOS 4.5 and 5 (tools/defaulthome.sh),
# with a stand-in for the TV: a fake luna-send with the app manager's state in files, and a fake mount table.   Run: make test
S="$(cd "$(dirname "$0")/../tools" && pwd)"
T="$(mktemp -d)"; fail=0
check () { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1 (got '$2', wanted '$3')"; fail=1; fi; }
mkdir -p "$T/bin" "$T/usr/bin" "$T/apps/com.webos.app.home" "$T/launcher/tools" "$T/init.d" "$T/proc/77" "$T/proc/88" "$T/tmp"
EXE="$T/usr/bin/com.webos.app.home"
echo stock > "$EXE"
echo '{}' > "$T/launcher/appinfo.json"
echo '{ "id": "com.webos.app.home", "type": "native", "main": "file:///usr/bin/com.webos.app.home" }' > "$T/apps/com.webos.app.home/appinfo.json"
ln -s "$EXE" "$T/proc/77/exe"; ln -s /bin/sh "$T/proc/88/exe"

# mount and umount keep a table like /proc/self/mountinfo (the bind's source in field 4, the place in field 5)
cat > "$T/bin/mount" <<'F'
#!/bin/sh
[ -f "$T/no-mount" ] && exit 1
echo "1 1 0:1 $2 $3 rw" >> "$T/mountinfo"
[ -f "$T/jail" ] && echo "1 1 0:1 $2 /jail$3 rw" >> "$T/mountinfo"
exit 0
F
cat > "$T/bin/umount" <<'F'
#!/bin/sh
for p in "$@"; do :; done
awk -v p="$p" '{ l[NR] = $0; if ($5 == p) last = NR } END { for (i = 1; i <= NR; i++) if (i != last) print l[i] }' "$T/mountinfo" > "$T/mi.new"; mv "$T/mi.new" "$T/mountinfo"
F
# the app manager: a launch of Home runs what is at its path now (the gate, when mounted), others come to the front
cat > "$T/bin/luna-send" <<'F'
#!/bin/sh
echo "$*" >> "$T/calls"
case "$*" in
	*setPreloadPolicy*) echo '{"returnValue":true}' ;;
	*/running*) cat "$T/running" ;;
	*closeByAppId*) echo '{"returnValue":true,"running":[]}' > "$T/running"; echo '{"returnValue":true}' ;;
	*getForegroundAppInfo*) printf '{"returnValue":true,"appId":"%s"}\n' "$(cat "$T/front")" ;;
	*applicationManager/launch*com.webos.app.home\"*)
		if [ -f "$T/sam-ignores-gate" ] || ! grep -q "home-gate $T/usr/bin/" "$T/mountinfo"; then echo com.webos.app.home > "$T/front"; else
			GATE_PATH="$T/bin:$PATH" GATE_LAUNCHER="$T/launcher" GATE_EXE="$T/usr/bin/com.webos.app.home" GATE_DIR="$T/tmp/launcher-gate" GATE_MOUNTS="$T/mounts" GATE_LOG="$T/log" sh "$T/tmp/launcher-gate/home-gate" '{"reason":"hotKey","id":"com.webos.app.home"}' >/dev/null 2>&1
		fi; echo '{"returnValue":true}' ;;
	*applicationManager/launch*tld.my.simplelauncher*) if [ -f "$T/launch-fails" ]; then echo '{"returnValue":false}'; else echo tld.my.simplelauncher > "$T/front"; echo '{"returnValue":true}'; fi ;;
	*releaseBlockSystemApp*) echo '{ "returnValue": true }' ;;
	*blockSystemApp*) echo '{"returnValue":true}' ;;
	*getSystemSettings*defaultApps*) printf '{"returnValue":true,"settings":{"defaultApps":%s}}\n' "$(cat "$T/record")" ;;
	*setSystemSettings*defaultApps*) [ -f "$T/record-fails" ] && { echo '{"returnValue":false}'; exit 0; }; echo "$*" | sed -n 's/.*"defaultApps":\({[^}]*}\).*/\1/p' > "$T/record"; echo '{"returnValue":true}' ;;
	*launchDefaultApp*) sed -n 's/.*"home":"\([^"]*\)".*/\1/p' "$T/record" > "$T/front"; echo '{"returnValue":true}' ;;
	*getAppInfo*com.webos.app.home*) if grep -q "/launcher-takeover/app $T/apps/com.webos.app.home " "$T/mountinfo"; then echo '{"returnValue":true,"appInfo":{"main":"simplelauncher"}}'; else echo '{"returnValue":true,"appInfo":{"main":"/usr/bin/com.webos.app.home","appCategory":["home"]}}'; fi ;;
	*getAppInfo*) echo '{"returnValue":true,"appInfo":{"appCategory":["home"]}}' ;;
	*) echo '{"returnValue":true}' ;;
esac
F
printf '#!/bin/sh\nexit 0\n' > "$T/bin/sleep"
printf '#!/bin/sh\nexec "$@"\n' > "$T/bin/setsid"
printf '#!/bin/sh\nexit 0\n' > "$T/bin/pkill"
chmod +x "$T/bin/"*
export T

# ---- homegate.sh ----
gate () { rm -rf "$T/g"; mkdir -p "$T/g"; : > "$T/calls"; PATH="$T/bin:$PATH" GATE_PATH="$T/bin:$PATH" GATE_LAUNCHER="$T/launcher" GATE_EXE="$EXE" GATE_DIR="$T/g" GATE_MOUNTS="$T/mounts" GATE_LOG="$T/log" sh "$S/homegate.sh" "$@"; echo $?; }
launched () { grep -c "applicationManager/launch.*$1" "$T/calls"; }
: > "$T/mounts"; : > "$T/mountinfo"; echo '{"returnValue":true,"running":[]}' > "$T/running"; echo other > "$T/front"
check "gate: the Home key opens the launcher and it ends well" "$(gate '{"reason":"hotKey","parameters":{"launchType":"homeKey"}}')" "0"
check "gate: under the launcher's own id, asked for as LG Home" "$(grep -c -- '-a com.webos.app.home .*"id":"tld.my.simplelauncher"' "$T/calls")" "1"
check "gate: and says so" "$(cat "$T/g/decided")" "opened"
check "gate: loaded ahead by the TV (preload): nothing opened" "$(gate '{"preload":"full"}')$(launched .)" "00"
check "gate: the same as a plain true" "$(gate '{ "preload" : true }')$(launched .)" "00"
check "gate: an empty preload is an ordinary start" "$(gate '{"preload":""}')$(launched simplelauncher)" "01"
mv "$T/launcher/appinfo.json" "$T/launcher/x"
check "gate: the launcher uninstalled: LG Home given back" "$(gate '{"reason":"hotKey"}'; /bin/sleep 0.3; cat "$T/g/released"; launched 'com.webos.app.home"')" "$(printf '0\nmissing\n1')"
mv "$T/launcher/x" "$T/launcher/appinfo.json"; touch "$T/launch-fails"
check "gate: the launcher does not open: LG Home given back" "$(gate '{"reason":"hotKey"}'; /bin/sleep 0.3; cat "$T/g/released"; launched 'com.webos.app.home"')" "$(printf '0\nrefused\n1')"
echo "x $EXE tmpfs rw 0 0" > "$T/mounts"
check "gate: it cannot take itself off: nothing launched (it would only start itself again)" "$(gate '{"reason":"hotKey"}'; /bin/sleep 0.3; launched 'com.webos.app.home"')" "$(printf '1\n0')"
: > "$T/mounts"; rm -f "$T/launch-fails"

# ---- takeover.sh ----
cat > "$T/env" <<E
DIR="$T/takeover"; STAGE=\$DIR/app; FLAG=\$DIR/enabled
LAUNCHER="$T/launcher"; GUARD="$T/no-guard"; APPDIR="$T/apps/com.webos.app.home"
LINK="$T/init.d/46"; HOOK="$T/no-hook"; HOOK_LINK="$T/init.d/48"; LOG="$T/log"; EXE="$EXE"
GATE_DIR="$T/tmp/launcher-gate"; GATE=\$GATE_DIR/home-gate; GATE_ROOT=/launcher-gate/home-gate
MOUNTINFO="$T/mountinfo"; PROC="$T/proc"; RELEASE_FILE="$T/release"; BLOCK_SCHEMA="$T/schema"; CHECKPOINTS="$T/checkpoint"
E
mkdir -p "$T/checkpoint"
release () { echo "Rockhopper release $1 (some-name)" > "$T/release"; }
tk () { PATH="$T/bin:$PATH" TAKEOVER_TEST="$T/env" sh "$S/takeover.sh" "$@"; }
fresh () { tk disable >/dev/null 2>&1; rm -rf "$T/takeover" "$T/tmp/launcher-gate" "$T/no-mount" "$T/sam-ignores-gate" "$T/jail"; : > "$T/mountinfo"; : > "$T/calls"; echo tld.my.simplelauncher > "$T/front"; echo '{"returnValue":true,"running":[]}' > "$T/running"; }
ours () { grep -c "home-gate $EXE " "$T/mountinfo"; }
for r in 4.4.3-1:none 4.10.2-29:none 5.6.1-1:none 6.5.3-1:gate 7.6.0-1902:gate 8.3.0-1:gate 9.2.4-48:gate 10.3.2-33:folder 11.2.0-3709:folder; do
	release "${r%%:*}"; check "swap: webOS ${r%%:*}" "$(tk method)" "${r#*:}"
done
release 9.2.4-48; echo '{ "type": "flutter", "main": "." }' > "$T/apps/com.webos.app.home/other"; mv "$T/apps/com.webos.app.home/appinfo.json" "$T/keep"; mv "$T/apps/com.webos.app.home/other" "$T/apps/com.webos.app.home/appinfo.json"
check "swap: webOS 9 where LG Home is not that program: none" "$(tk method)" "none"
mv "$T/keep" "$T/apps/com.webos.app.home/appinfo.json"
release 5.6.1-1; fresh
check "swap: webOS 5: refused, nothing left on" "$(tk enable | grep -c refused; [ -e "$T/takeover/enabled" ] && echo on)" "1"

release 6.5.3-1; fresh
echo '{"returnValue":true,"running":[{"id":"com.webos.app.home","processid":"77"}]}' > "$T/running"
tk enable >/dev/null; /bin/sleep 0.5
check "swap, webOS 6: on, the gate over LG Home's program" "$(ours)$(tk status | grep -c '^mounted: yes')" "11"
check "swap, webOS 6: Home opened the launcher" "$(cat "$T/front")" "tld.my.simplelauncher"
check "swap, webOS 6: the LG Home that ran is closed" "$(grep -c 'closeByAppId.*com.webos.app.home' "$T/calls")" "1"
check "swap, webOS 6: LG Home is not loaded ahead any more" "$(grep -c '"isEnabled":false' "$T/calls" | grep -vc '^0$')" "1"
check "swap, webOS 6: its saved image is covered" "$(grep -c "no-checkpoint $T/checkpoint " "$T/mountinfo")" "1"
check "swap, webOS 6: the app manager never asked to block or restart" "$(grep -ci 'block' "$T/calls")" "0"
check "swap, webOS 6: the copies for the next start are there" "$([ -f "$T/takeover/homegate.sh" ] && [ -x "$T/init.d/46" ] && echo yes)" "yes"
tk refresh >/dev/null
check "swap, webOS 6: a refresh does not mount it twice" "$(ours)" "1"
echo missing > "$T/tmp/launcher-gate/released"; "$T/bin/umount" "$EXE"; tk refresh >/dev/null
check "swap, webOS 6: given back while the launcher was away (an update): in place again" "$(ours)" "1"
echo refused > "$T/tmp/launcher-gate/released"; "$T/bin/umount" "$EXE"; tk refresh >/dev/null
check "swap, webOS 6: given back because the launcher did not open: stays off" "$(ours)" "0"
: > "$T/mountinfo"; rm -rf "$T/tmp/launcher-gate"; : > "$T/calls"; tk apply >/dev/null
check "swap, webOS 6: a full start puts it back" "$(ours)" "1"
tk disable >/dev/null
check "swap, webOS 6: off: nothing mounted, no boot link" "$(wc -l < "$T/mountinfo" | tr -d ' ')$([ -e "$T/init.d/46" ] && echo link)" "0"
check "swap, webOS 6: off: LG Home may be loaded ahead again" "$(grep -c '"isEnabled":true' "$T/calls")" "1"
check "swap, webOS 6: off: the launcher keeps the screen" "$(cat "$T/front")" "tld.my.simplelauncher"

release 9.2.1-1; fresh; touch "$T/jail"; tk enable >/dev/null; /bin/sleep 0.3
check "swap, webOS 24: the copies in the jails are there" "$(grep -c "/jail$EXE " "$T/mountinfo")" "1"
tk disable >/dev/null
check "swap, webOS 24: and go with it" "$(grep -c "$EXE " "$T/mountinfo")" "0"

release 7.6.0-1; fresh
echo '{"returnValue":true,"running":[{"id":"com.webos.app.home","processid":"88"}]}' > "$T/running"; tk enable >/dev/null; /bin/sleep 0.3
check "swap: the gate itself is never closed as if it were LG Home" "$(grep -c 'closeByAppId' "$T/calls")" "0"
fresh; touch "$T/sam-ignores-gate"
check "swap: a TV that does not start the gate: undone, failed" "$(tk enable >/dev/null; echo $?)$(ours)$([ -e "$T/takeover/enabled" ] && echo on)" "10"
fresh; echo "1 1 8:1 /other/launcher $EXE rw" > "$T/mountinfo"
check "swap: another launcher's mount is left alone" "$(tk enable >/dev/null; echo $?)$(grep -c '/other/launcher' "$T/mountinfo")" "11"
fresh; touch "$T/no-mount"
check "swap: no mount: failed, off" "$(tk enable >/dev/null; echo $?)$([ -e "$T/takeover/enabled" ] && echo on)" "1"
fresh

# webOS 25 and newer: the folder. The launcher's own is known by the mount table; another launcher's is never taken off
sed "s#^DIR=[^;]*; STAGE=[^;]*;#DIR=\"$T/launcher-takeover\"; STAGE=\$DIR/app; STAGE_ROOT=/launcher-takeover/app;#" "$T/env" > "$T/env.folder"
release 10.3.2-33; HOMEDIR="$T/apps/com.webos.app.home"
tf () { PATH="$T/bin:$PATH" TAKEOVER_TEST="$T/env.folder" sh "$S/takeover.sh" "$@"; }
infront () { echo "$1" > "$T/front"; : > "$T/calls"; }
infront netflix
check "swap, webOS 25: on, over LG Home's folder" "$(tf enable >/dev/null; echo $?)$(grep -c "/launcher-takeover/app $HOMEDIR " "$T/mountinfo")$(tf status | grep -c '^mounted: yes')" "011"
check "swap, webOS 25: a full start does not mount it twice" "$(tf apply >/dev/null; grep -c "$HOMEDIR " "$T/mountinfo")" "1"
check "swap, webOS 25: off: LG Home's folder is seen again" "$(tf disable >/dev/null; grep -c "$HOMEDIR " "$T/mountinfo")" "0"
echo "1 1 8:1 /developer/luma/home $HOMEDIR rw" > "$T/mountinfo"; infront tld.my.simplelauncher
check "swap, webOS 25: another launcher is in that place: refused, left alone" "$(tf enable >/dev/null; echo $?)$(grep -c '/luma/home' "$T/mountinfo")$([ -e "$T/launcher-takeover/enabled" ] && echo on)" "11"
check "swap, webOS 25: and the app manager is not asked about Home" "$(grep -ci 'block\|closeByAppId\|/launch ' "$T/calls")" "0"
check "swap, webOS 25: the reason is said last (homemode.sh shows it)" "$(tf enable 2>&1 | tail -n 1 | grep -c 'another launcher')" "1"
infront tld.my.simplelauncher
check "swap, webOS 25: off leaves the other one, and the launcher on the screen" "$(tf disable >/dev/null; grep -c '/luma/home' "$T/mountinfo")$(grep -c '/launch ' "$T/calls")" "10"
sed 's/"type"/"vendor": "tld.my.simplelauncher", "type"/' "$HOMEDIR/appinfo.json" > "$T/v"; cp "$HOMEDIR/appinfo.json" "$T/keep"; cp "$T/v" "$HOMEDIR/appinfo.json"
check "swap, webOS 25: a mount that says it is ours is taken off, whatever the table calls it" "$(tf disable >/dev/null; grep -c "$HOMEDIR " "$T/mountinfo")" "0"
cp "$T/keep" "$HOMEDIR/appinfo.json"; rm -rf "$T/launcher-takeover"; : > "$T/mountinfo"

# ---- forceBlockSystemApp (webOS 26) ----
reread () { : > "$T/calls"; ( sed -n '/^reread () {/,/^}/p' "$S/takeover.sh"; echo 'log () { :; }'; echo "SAM=luna://com.webos.applicationManager; HOME_ID=com.webos.app.home; BLOCK_SCHEMA=$T/schema"; echo reread ) | PATH="$T/bin:$PATH" sh; grep -c 'forceBlockSystemApp":false' "$T/calls"; grep -c '/releaseBlockSystemApp' "$T/calls"; }
rm -f "$T/schema"
check "block: without the schema's word, no extra parameter" "$(reread)" "$(printf '0\n1')"
echo '{"properties":{"forceBlockSystemApp":{}}}' > "$T/schema"
check "block: webOS 26: forceBlockSystemApp is sent, and the release once" "$(reread)" "$(printf '1\n1')"

# ---- defaulthome.sh on webOS 4.5 and 5 ----
cat > "$T/dhenv" <<E
DIR="$T/dh"; FLAG=\$DIR/enabled; BEFORE=\$DIR/before; ORIG=\$DIR/orig; AUTO_LEFT=\$DIR/left; STOCK=\$DIR/stock-home
LAUNCHER="$T/launcher"; LINK="$T/init.d/45"; HOOK_LINK="$T/init.d/48"; TAKEOVER_FLAG="$T/none"; LOG="$T/log"; GUARD="$T/no-guard"
WATCH_PID="$T/wp"; RULES="$T/rules"; IDLE="$T/idle"; PROFILES="$T"; COPIES="$T/copies"; RELEASE_FILE="$T/release"; SYSAPPS="$T/apps"
E
dh () { PATH="$T/bin:$PATH" DEFAULTHOME_TEST="$T/dhenv" sh "$S/defaulthome.sh" "$@"; }
for r in 4.10.2-29 5.6.1-1; do
	release "$r"; rm -rf "$T/dh"; : > "$T/calls"; echo '{"home":"com.webos.app.fullhome","other":"x.y"}' > "$T/record"
	dh enable >/dev/null
	check "Home app, webOS $r: the setting names the launcher, the rest stays" "$(cat "$T/record")" '{"home":"tld.my.simplelauncher","other":"x.y"}'
	check "Home app, webOS $r: nothing else of the TV's is changed" "$(ls "$T/rules" "$T/idle" 2>/dev/null | wc -l | tr -d ' ')$(grep -cE 'setDefaultApp|lastInput|rescan|reconfigure' "$T/calls")" "00"
	dh disable >/dev/null
	check "Home app, webOS $r: off: the Home that was there before" "$(cat "$T/record")$([ -e "$T/init.d/45" ] && echo link)" '{"home":"com.webos.app.fullhome","other":"x.y"}'
done
echo '"{\"home\":\"com.webos.app.home\"}"' > "$T/record"; rm -rf "$T/dh"; dh enable >/dev/null
check "Home app, webOS 5: a setting given as text is read too" "$(cat "$T/record")" '{"home":"tld.my.simplelauncher"}'
echo '{"home":"another.launcher"}' > "$T/record"; dh disable >/dev/null
check "Home app, webOS 5: off leaves a choice made since" "$(cat "$T/record")" '{"home":"another.launcher"}'
for bad in '{}' '{"home":"com.webos.app.home","n":{"a":1}}' '{"home":"com.webos.app.home","n":["a"]}'; do
	echo "$bad" > "$T/record"; rm -rf "$T/dh"; r=$(dh enable >/dev/null; echo $?)
	check "Home app, webOS 5: a setting that cannot be read whole is not written over: $bad" "$r$(cat "$T/record")$([ -e "$T/dh/enabled" ] && echo on)" "1$bad"
done
rm -rf "$T"
exit $fail
