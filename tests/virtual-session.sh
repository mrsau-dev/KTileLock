#!/usr/bin/env bash
# Never send test shortcuts to the user's actual compositor.
set -euo pipefail

cd "$(dirname "$0")/.."
# shellcheck source=tests/session-home.sh
source tests/session-home.sh
export LIBGL_ALWAYS_SOFTWARE=1
if [[ ${KTILELOCK_TEST_NATIVE:-} != 1 ]]; then export QT_PLUGIN_PATH="$PWD/build"; fi
mkdir -m 700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME"
printf '[Plugins]\ntilefullscreenEnabled=true\n' > "$XDG_CONFIG_HOME/kwinrc"
# An explicit profile keeps manual toggles local to this window. Editing a
# different app must not silently revert the user's choice to this profile.
printf '[Profiles]\norg.example.windowed=false\n' > "$XDG_CONFIG_HOME/tilefullscreenrc"

if ! dbus-run-session -- bash -eu > "$sandbox/session.log" 2>&1 <<'SESSION'
QT_LOGGING_RULES='ktilelock.indicator.debug=true' kwin_wayland --virtual --width 5120 --height 1440 --socket tile-test \
    --no-lockscreen --no-kactivities &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
export WAYLAND_DISPLAY=tile-test
for ((i=0; i<100; i++)); do
    kill -0 "$pid"
    if qdbus6 org.kde.KWin /Plugins org.freedesktop.DBus.Properties.Get \
        org.kde.KWin.Plugins LoadedPlugins 2>/dev/null | grep -qx tilefullscreen; then
        export QT_QPA_PLATFORM=wayland
        running=$(qdbus6 org.kde.KWin /KTileLock org.kde.KTileLock.version)
        [[ $running == "$(<VERSION)" ]] || { echo "Unexpected running version $running" >&2; exit 1; }
        echo "PASS: running KTileLock $running reports its own version"
        CHECK_PROFILE_EDIT=1 CHECK_WINDOWED=1 PROBE_APP=org.example.windowed timeout 15s ./build/wayland-test
        echo 'PASS: changing an unrelated profile preserved a manual lock'
        timeout 35s ./build/wayland-test
        CHECK_CONFINED=1 timeout 8s ./build/wayland-test
        timeout 8s ./build/settings-test
        echo 'CHECK_DISABLED'
        CHECK_WINDOWED=1 PROBE_APP=org.example.silent timeout 15s ./build/wayland-test
        CHECK_CONFINED=1 PROBE_APP=org.example.tileprobe timeout 8s ./build/wayland-test
        exit 0
    fi
    sleep 0.1
done
echo "Virtual KWin did not load KTileLock" >&2
exit 1
SESSION
then
    grep -E "PASS:|Step |test|tilefullscreen|KTileLock|Unexpected running version|[Ss]egmentation|[Ee]rror:" "$sandbox/session.log" >&2 || true
    exit 1
fi
# Markers bound the windowed actions so fullscreen badges cannot mask a
# missing shortcut confirmation. Disabled feedback must suppress both icons.
awk '
    /CHECK_DISABLED/ { disabled = 1 }
    /WINDOWED_LOCK/ { phase = "lock" }
    /WINDOWED_RESIZE/ { phase = "entry" }
    /WINDOWED_UNLOCK/ { phase = "unlock" }
    /WINDOWED_MONITOR/ { phase = "" }
    /ktilelock.indicator: (Lock|Unlock) shown/ {
        if (disabled) exit 1
        shown++
        if (phase == "lock" && /: Lock shown/) locked++
        if (phase == "entry" && /: Lock shown/) entries++
        if (phase == "unlock" && /: Unlock shown/) unlocked++
    }
    /ktilelock.indicator: Fade started/ { fading++ }
    /ktilelock.indicator: Badge faded/ { faded++ }
    END {
        if (locked != 1 || entries != 2 || unlocked != 1) exit 1
        if (fading < 2 || faded < 2 || faded >= shown) exit 1
    }
' "$sandbox/session.log" || {
    grep -E 'ktilelock.indicator|CHECK_DISABLED' "$sandbox/session.log" >&2 || true
    echo "Unexpected lock indicator lifecycle" >&2
    exit 1
}
echo 'PASS: manual and remembered lock, fade, cancellation, focus and settings opt-out'
grep '^PASS:' "$sandbox/session.log"
