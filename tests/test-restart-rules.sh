#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sed -n '/^rules_ours ()/,/^mode ()/{ /^mode ()/!p; }' tools/homemode.sh > "$tmp/rules.sh"
. "$tmp/rules.sh"
RULES=$tmp/bootd.json
RULES_MARK=$tmp/loaded
APP_ID=tld.my.simplelauncher
# The rules were written weeks before the last full boot. The launcher is in a legacy setup
# without the marker, and the TV has been running for more than five minutes.
cut () { printf '1010\n'; }
date () { case "$1" in -r) printf '1998000000\n';; *) printf '2000001010\n';; esac; }
awk () { printf '2000000000\n'; }
stat () { printf '%s\n' "$RULES_MTIME"; }
printf '{"remoteKey":"%s"}\n' "$APP_ID" > "$RULES"
RULES_MTIME=1998000000
if restart_needed; then echo "Pre-boot rules reported as pending"; exit 1; fi
RULES_MTIME=2000000145
restart_needed || { echo "Post-boot rules should require a reboot"; exit 1; }
touch "$RULES_MARK"
if restart_needed; then echo "Boot marker was ignored"; exit 1; fi
rm "$RULES"
restart_needed || { echo "Removing rules loaded at boot should require a reboot"; exit 1; }
rm "$RULES_MARK"
if restart_needed; then echo "No rules loaded or configured"; exit 1; fi
echo "Startup-rule tests passed"
