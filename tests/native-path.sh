#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Exercise the actual .deb using a disposable Qt installation and private KWin.
# Optional inputs: an extra plugin root and its KWin ID to verify coexistence.
# Prints PASS only if the package loads with no KTileLock environment entry.
set -euo pipefail
cd "$(dirname "$0")/.."
export TMPDIR=/tmp
source tests/session-home.sh
umask 077
ulimit -c 0
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$sandbox/bin"
triplet=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
dpkg-deb -x "build/ktilelock_$(cat VERSION)_$(dpkg --print-architecture).deb" "$sandbox/package"
plugins="$sandbox/package/usr/lib/$triplet/qt6/plugins"
# Mirror the rest of the distro tree. Never overwrite the extracted binaries.
cp -as --update=none "/usr/lib/$triplet/qt6/plugins/." "$plugins/"
cp /usr/bin/kwin_wayland "$sandbox/bin/"
printf '[Paths]\nPlugins=%s\n' "$plugins" > "$sandbox/bin/qt6.conf"
printf '[Plugins]\ntilefullscreenEnabled=true\n' > "$XDG_CONFIG_HOME/kwinrc"
export LIBGL_ALWAYS_SOFTWARE=1
export peer=${2:-}
if [[ -n $peer ]]; then
    [[ $peer =~ ^[a-zA-Z0-9_-]+$ && -d ${1:-} ]] || exit 2
    printf '%sEnabled=true\n' "$peer" >> "$XDG_CONFIG_HOME/kwinrc"
fi
# Keep each directory short to stay below Linux's per-argument byte limit.
mkdir "$sandbox"/{1..5000}
paths=$(printf '%s:' "$sandbox"/{1..5000})
export QT_PLUGIN_PATH="${1:+$1:}${paths%:}"
if ! timeout 90s dbus-run-session -- bash -eu > "$sandbox/probe.log" 2>&1 <<'SESSION'
"$HOME/bin/kwin_wayland" --virtual --width 5120 --height 1440 --socket tile-test \
    --no-lockscreen --no-kactivities &
pid=$!
trap 'kill "$pid" 2>/dev/null || true; wait "$pid" || true' EXIT
export WAYLAND_DISPLAY=tile-test
for ((i=0; i<250; i++)); do
    kill -0 "$pid"
    if list=$(qdbus6 org.kde.KWin /Plugins org.freedesktop.DBus.Properties.Get \
        org.kde.KWin.Plugins LoadedPlugins 2>/dev/null) && grep -qx tilefullscreen <<< "$list"; then
        if [[ -n $peer ]]; then grep -Fxq "$peer" <<< "$list"; fi
        "$HOME/package/usr/bin/ktilelock" status > "$HOME/status"
        grep -Fxq "Running in KWin: $(<VERSION)" "$HOME/status"
        echo 'PASS: package status verified the running plugin version'
        echo 'PASS: packaged KTileLock discovered alongside 5000 extra directories'
        export QT_QPA_PLATFORM=wayland
        timeout 45s ./build/wayland-test
        CHECK_CONFINED=1 timeout 12s ./build/wayland-test
        exit 0
    fi
    sleep 0.1
done
exit 1
SESSION
then
    tail -15 "$sandbox/probe.log" >&2
    exit 1
fi
grep '^PASS:' "$sandbox/probe.log"
