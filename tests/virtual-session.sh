#!/usr/bin/env bash
# Never send test shortcuts to the user's actual compositor.
set -euo pipefail

cd "$(dirname "$0")/.."
sandbox=$(mktemp -d)
trap 'rm -rf -- "$sandbox"' EXIT
unset DISPLAY WAYLAND_DISPLAY SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS XDG_ACTIVATION_TOKEN
export HOME="$sandbox" XDG_RUNTIME_DIR="$sandbox/run" XDG_CONFIG_HOME="$sandbox/config"
export XDG_DATA_HOME="$sandbox/data" XDG_CACHE_HOME="$sandbox/cache"
export QT_PLUGIN_PATH="$PWD/build" LIBGL_ALWAYS_SOFTWARE=1
mkdir -m 700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME"
printf '[Plugins]\ntilefullscreenEnabled=true\n' > "$XDG_CONFIG_HOME/kwinrc"

if ! dbus-run-session -- bash -eu > "$sandbox/session.log" 2>&1 <<'SESSION'
kwin_wayland --virtual --width 5120 --height 1440 --socket tile-test \
    --no-lockscreen --no-kactivities &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
export WAYLAND_DISPLAY=tile-test
for ((i=0; i<100; i++)); do
    kill -0 "$pid"
    if qdbus6 org.kde.KWin /Plugins org.freedesktop.DBus.Properties.Get \
        org.kde.KWin.Plugins LoadedPlugins 2>/dev/null | grep -qx tilefullscreen; then
        export QT_QPA_PLATFORM=wayland
        timeout 30s ./build/wayland-test
        CHECK_CONFINED=1 timeout 8s ./build/wayland-test
        timeout 8s ./build/settings-test
        CHECK_CONFINED=1 PROBE_APP=org.example.tileprobe timeout 8s ./build/wayland-test
        exit 0
    fi
    sleep 0.1
done
echo "Virtual KWin did not load tilefullscreen" >&2
exit 1
SESSION
then
    grep -E "PASS:|Step |test|tilefullscreen|[Ss]egmentation|[Ee]rror:" "$sandbox/session.log" >&2 || true
    exit 1
fi
grep '^PASS:' "$sandbox/session.log"
