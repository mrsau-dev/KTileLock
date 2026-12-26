#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use a private session. Only the development test injects a build directory.
# In native mode the distro search path must find the package unaided.
set -euo pipefail
cd "$(dirname "$0")/.."
source tests/session-home.sh
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME/applications"
if [[ ${KTILELOCK_TEST_NATIVE:-} == 1 ]]; then
    export root
    root="/usr/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)/qt6/plugins"
else
    export root="$PWD/build" QT_PLUGIN_PATH="$PWD/build"
    cp desktop/ktilelock.desktop "$XDG_DATA_HOME/applications/"
fi
if ! timeout 30s dbus-run-session -- bash -eu > "$sandbox/host.log" 2>&1 <<'SESSION'
kbuildsycoca6
kstart --application systemsettings
for ((i=0; i<100; i++)); do
    if pid=$(qdbus6 org.freedesktop.DBus /org/freedesktop/DBus \
        org.freedesktop.DBus.GetConnectionUnixProcessID org.kde.systemsettings 2>/dev/null); then
        break
    fi
    sleep 0.1
done
[[ ${pid:-} =~ ^[0-9]+$ ]]
trap 'kill "$pid" 2>/dev/null || true' EXIT
panel="$root/plasma/kcms/systemsettings/kcm_tilefullscreen.so"
kstart --application ktilelock
for ((i=0; i<100; i++)); do
    if grep -Fq "$panel" "/proc/$pid/maps"; then break; fi
    sleep 0.1
done
grep -Fq "$panel" "/proc/$pid/maps"
echo "PASS: KTileLock loaded inside the distribution's System Settings launcher"
SESSION
then
    tail -15 "$sandbox/host.log" >&2
    exit 1
fi
grep '^PASS:' "$sandbox/host.log"
