#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use a private desktop, cache and bus so launching a KCM cannot redirect the
# user's running System Settings instance or inherit the build's plugin path.
set -euo pipefail
cd "$(dirname "$0")/.."
# shellcheck source=tests/session-home.sh
source tests/session-home.sh
export QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software

base="$HOME/.local/lib/ktilelock"
oldBase="$HOME/.local/lib/tilefullscreen"
apps="$XDG_DATA_HOME/applications"
legacy="$XDG_DATA_HOME/plasma/systemsettings/externalmodules/tilefullscreen-settings.desktop"
umask 077
mkdir -p "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$base" "$apps" "$(dirname "$legacy")"
cp -r build/plasma "$base/"
touch "$base/previous-script"
# Simulate the previous version including Dolphin's optional trust header.
echo '#!/usr/bin/env xdg-open' > "$legacy"
sed "s|@PLUGIN_ROOT@|$oldBase|g" desktop/legacy-external.desktop.in >> "$legacy"
sed "s|@PLUGIN_ROOT@|$oldBase|g;s|^Name=KTileLock$|Name=Tile Fullscreen|;s|/usr/bin/systemsettings |/usr/bin/kcmshell6 |" \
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
panel="$HOME/.local/lib/ktilelock/plasma/kcms/systemsettings/kcm_tilefullscreen.so"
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
