#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Exercise resize gestures only on a private compositor and temporary profiles.
# With no argument use the Qt test client. Browser tests use temporary profiles.
set -euo pipefail
cd "$(dirname "$0")/.."
source tests/session-home.sh
ulimit -c 0
export LIBGL_ALWAYS_SOFTWARE=1 KTILELOCK_VIRTUAL_PROBE=1
export QT_PLUGIN_PATH="$PWD/build/fixture"
if [[ ${KTILELOCK_TEST_NATIVE:-} != 1 ]]; then export QT_PLUGIN_PATH="$QT_PLUGIN_PATH:$PWD/build"; fi
mkdir -m 700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME"
printf '[Plugins]\ntilefullscreenEnabled=true\nresizeprobeEnabled=true\n' > "$XDG_CONFIG_HOME/kwinrc"
printf '[%%General]\nConfined=true\nPersist=false\n' > "$XDG_CONFIG_HOME/tilefullscreenrc"
export client=${1:-qt}
case $client in qt|google-chrome|brave-browser) ;; *) exit 2;; esac
export KTILELOCK_VIDEO_TEST=0
export KTILELOCK_RESIZE_DISABLED=0
export KTILELOCK_MOVE_DISABLED=0
export KTILELOCK_TEST_MODIFIER=Meta
export KTILELOCK_CROSS_TEST=0
if [[ ${3:-} == cross ]]; then export KTILELOCK_CROSS_TEST=1; fi
if [[ ${2:-} == move-disabled && $client == qt ]]; then
    export KTILELOCK_MOVE_DISABLED=1
    echo 'MoveLocked=false' >> "$XDG_CONFIG_HOME/tilefullscreenrc"
fi
if [[ ${2:-} == video && $client != qt ]]; then export KTILELOCK_VIDEO_TEST=1; fi
if [[ ${2:-} == disabled && $client == qt ]]; then
    export KTILELOCK_RESIZE_DISABLED=1
    export KTILELOCK_TEST_MODIFIER=Alt
    printf '\n[MouseBindings]\nCommandAllKey=Alt\n' >> "$XDG_CONFIG_HOME/kwinrc"
    echo 'ResizeLocked=false' >> "$XDG_CONFIG_HOME/tilefullscreenrc"
fi
if ! timeout 38s dbus-run-session -- bash -eu > "$sandbox/resize.log" 2>&1 <<'SESSION'
layout=(--width 1920 --height 1080)
if [[ $KTILELOCK_CROSS_TEST == 1 ]]; then layout=(--width 1280 --height 800 --output-count 3); fi
kwin_wayland --virtual "${layout[@]}" --socket ktilelock-resize-test \
    --no-lockscreen --no-kactivities &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
export WAYLAND_DISPLAY=ktilelock-resize-test
for ((i=0;i<100;i++)); do
    if list=$(qdbus6 org.kde.KWin /Plugins org.freedesktop.DBus.Properties.Get \
        org.kde.KWin.Plugins LoadedPlugins 2>/dev/null) && grep -qx resizeprobe <<< "$list" \
        && grep -qx tilefullscreen <<< "$list"; then
        break
    fi
    sleep 0.1
done
grep -qx resizeprobe <<< "$list" && grep -qx tilefullscreen <<< "$list" || exit 1
test -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY"
if [[ $client == qt ]]; then
    QT_QPA_PLATFORM=wayland CHECK_RESIZE=1 ./build/wayland-test &
else
    page=about:blank
    if [[ $KTILELOCK_VIDEO_TEST == 1 ]]; then page="file://$PWD/tests/fullscreen.html"; fi
    "$client" --ozone-platform=wayland --user-data-dir="$HOME/test-profile" \
        --no-first-run --no-default-browser-check --disable-background-networking \
        --disable-sync --window-size=800,500 "$page" &
fi
app=$!
trap 'kill "$app" "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
for ((i=0;i<270;i++)); do
    kill -0 "$app" "$pid"
    if grep -qE '^PASS: (fullscreen drag|disabled movement)' "$HOME/resize.log"; then
        if [[ $client == qt ]]; then
            [[ $(grep -c '^Client left press' "$HOME/resize.log") == $((1 + KTILELOCK_RESIZE_DISABLED)) ]]
            [[ $(grep -c '^Client right press' "$HOME/resize.log") == "$KTILELOCK_CROSS_TEST" ]]
            ! grep -q 'Unexpected resize cancellation key' "$HOME/resize.log" || exit 1
        fi
        exit 0
    fi
    sleep 0.1
done
exit 1
SESSION
then
    grep -E 'Resize |resizeprobe|tilefullscreen|Client (left|right)|Unexpected|fatal|FATAL|error:|ERROR:|symbol|^PASS:' "$sandbox/resize.log" | uniq | tail -n 24 >&2 || true
    exit 1
fi
grep '^PASS:' "$sandbox/resize.log"
