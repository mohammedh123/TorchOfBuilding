#!/usr/bin/env bash
# A real update of the packed app, in a plain distribution with an X server on $DISPLAY (.github/workflows/linux-app.yml).
#   update_test.sh <the app's folder> <folder for pictures>
# TOB_UPDATE_URL serves the same app as version 99.0.0. The app finds it by itself, "Update now" (the window's default button) is
# pressed, and the new version must then run from the same folder, with the player's own file still in it.
set -e
app=$1 shots=$2
echo mine > "$app/data/builds/mine.json"
export HOME=$(mktemp -d) TOB_SETTINGS_DIR=$(mktemp -d)
version=${app##*/TorchOfBuilding-}; version=${version%-linux-app-x64}
# As a player who has started it before: the patch notes and the question about sharing builds would open over the update.
mkdir -p "$TOB_SETTINGS_DIR/TorchOfBuilding"
printf '[General]\npatchNotesSeen=%s\n\n[feedback]\nshareBuilds=no\n' "$version" > "$TOB_SETTINGS_DIR/TorchOfBuilding/TorchOfBuilding.ini"
old=$(sha256sum < "$app/TorchOfBuilding")
openbox > /dev/null 2>&1 &   # a window manager: without one no window gets the keys
sleep 1
"$app/TorchOfBuilding" > /tmp/first.txt 2>&1 & first=$!
for i in $(seq 60); do
    window=$(xdotool search --onlyvisible --name '^Update available$' 2> /dev/null | head -1) || true
    [ -z "$window" ] || break
    sleep 1
done
[ -n "$window" ] || { scrot "$shots/no_update.png"; echo "no update window"; cat /tmp/first.txt; exit 1; }
sleep 1
scrot "$shots/update_offered.png"
xdotool windowactivate --sync "$window" key Return
# Until the updater says it is through and the app runs again: on a busy machine moving the files takes a while.
for i in $(seq 120); do
    running=$(for p in /proc/[0-9]*; do [ "$(readlink $p/exe)" != "$app/TorchOfBuilding" ] || echo "${p#/proc/}"; done)
    grep -qE '^(OK|FAILED)' "$app/.update/update.log" 2> /dev/null && [ -n "$running" ] && [ "$running" != "$first" ] && break
    sleep 1
done
echo "update took about $i s"
sleep 8   # its window, for the picture; and it must still run then
scrot "$shots/update_done.png"
running=$(for p in /proc/[0-9]*; do [ "$(readlink $p/exe)" != "$app/TorchOfBuilding" ] || echo "${p#/proc/}"; done)
cat "$app/.update/update.log" || cat /tmp/first.txt
[ -n "$running" ] && [ "$running" != "$first" ] && [ "$(sha256sum < "$app/TorchOfBuilding")" != "$old" ] &&
    [ "$(cat "$app/data/builds/mine.json")" = mine ] && [ ! -e "$app/.update/package.zip" ] ||
    { echo "the update failed: running '$running', first was $first"; exit 1; }
echo "updated itself and started again"
