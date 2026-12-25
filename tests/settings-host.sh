#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use a private desktop, cache and bus so launching a KCM cannot redirect the
# user's running System Settings instance or inherit the build's plugin path.
set -euo pipefail
cd "$(dirname "$0")/.."
sandbox=$(mktemp -d)
# Input is the private home above. Give D-Bus helpers time to flush their
# state on shutdown. Return failure if cleanup still fails after retries.
cleanup() {
    sleep 0.3
    for delay in 0.2 0.5 1; do
        rm -rf -- "$sandbox" 2>/dev/null && return 0
        sleep "$delay"
    done
    rm -rf -- "$sandbox"
}
trap cleanup EXIT
unset DISPLAY WAYLAND_DISPLAY SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS XDG_ACTIVATION_TOKEN QT_PLUGIN_PATH
export HOME="$sandbox" XDG_RUNTIME_DIR="$sandbox/run" XDG_CONFIG_HOME="$sandbox/config"
export XDG_DATA_HOME="$sandbox/data" XDG_CACHE_HOME="$sandbox/cache" XDG_STATE_HOME="$sandbox/state"
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software

base="$HOME/.local/lib/tilefullscreen"
apps="$XDG_DATA_HOME/applications"
legacy="$XDG_DATA_HOME/plasma/systemsettings/externalmodules/tilefullscreen-settings.desktop"
mkdir -m 700 -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$base" "$apps" "$(dirname "$legacy")"
cp -r build/plasma "$base/"
touch "$base/previous-script"
# Simulate the previous version including Dolphin's optional trust header.
echo '#!/usr/bin/env xdg-open' > "$legacy"
sed "s|@PLUGIN_ROOT@|$base|g" desktop/legacy-external.desktop.in >> "$legacy"
sed "s|@PLUGIN_ROOT@|$base|g;s|^Name=KTileLock$|Name=Tile Fullscreen|;s|/usr/bin/systemsettings |/usr/bin/kcmshell6 |" \
    desktop/tilefullscreen.desktop.in > "$apps/tilefullscreen.desktop"

if ! timeout 30s dbus-run-session -- bash -eu > "$sandbox/host.log" 2>&1 <<'SESSION'
./install-user.sh settings
./install-user.sh settings
test ! -e "$XDG_DATA_HOME/plasma/systemsettings/externalmodules/tilefullscreen-settings.desktop"
apps="$XDG_DATA_HOME/applications"
grep -Fxq 'Name=KTileLock' "$apps/tilefullscreen.desktop"
# Only Exec lines may differ from the distro launcher.
diff -u <(grep -v '^Exec=' /usr/share/applications/systemsettings.desktop) \
        <(grep -v '^Exec=' "$apps/systemsettings.desktop")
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
# The module must load in this same process, not in a kcmshell6 child.
panel="$HOME/.local/lib/tilefullscreen/plasma/kcms/systemsettings/kcm_tilefullscreen.so"
kstart --application tilefullscreen
for ((i=0; i<100; i++)); do
    if grep -Fq "$panel" "/proc/$pid/maps"; then break; fi
    sleep 0.1
done
grep -Fq "$panel" "/proc/$pid/maps"
echo "PASS: migrated the external dialog and loaded KTileLock inside System Settings"

bash desktop/panel.sh remove
test ! -e "$apps/tilefullscreen.desktop"
test ! -e "$apps/systemsettings.desktop"
echo '# custom' > "$apps/systemsettings.desktop"
if ./install-user.sh settings; then exit 1; fi
bash desktop/panel.sh remove
grep -Fxq '# custom' "$apps/systemsettings.desktop"
echo "PASS: removal restored KDE launchers and preserved a custom entry"
SESSION
then
    tail -35 "$sandbox/host.log" >&2
    exit 1
fi
grep '^PASS:' "$sandbox/host.log"
