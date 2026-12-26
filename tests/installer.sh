#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run with make installer-test. Real launchers, plugins and service files stay
# in a temporary HOME. No host D-Bus, package installs or external downloads.
set -euo pipefail
cd "$(dirname "$0")/.."
source tests/session-home.sh
export XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland
mkdir -m 700 "$XDG_RUNTIME_DIR" "$XDG_CONFIG_HOME" "$HOME/bin"
export PATH="$HOME/bin:$PATH"
cat > "$HOME/bin/systemctl" <<'STUB'
#!/usr/bin/env bash
case "$*" in
    '--user is-active --quiet plasma-kwin_wayland.service'|'--user show-environment') ;;
    '--user daemon-reload') [[ -z ${FAIL_RELOAD:-} ]] ;;
    *) exit 1 ;;
esac
STUB
cat > "$HOME/bin/sudo" <<'STUB'
#!/bin/sh
echo "$*" >> "$HOME/apt-actions"
STUB
cat > "$HOME/bin/qdbus6" <<'STUB'
#!/usr/bin/env bash
case ${SESSION_STATE:-current}:$2 in
    current:/KTileLock) cat VERSION ;;
    outdated:/KTileLock) echo '0.4.0' ;;
    legacy:/Plugins) printf 'other\ntilefullscreen\n' ;;
    unloaded:/Plugins) echo other ;;
    *) exit 1 ;;
esac
STUB
cat > "$HOME/bin/kbuildsycoca6" <<'STUB'
#!/usr/bin/env bash
echo 'kbuildsycoca6 running...'
echo "KConfigIni: In file $XDG_DATA_HOME/applications/other-player.desktop, line 5: Invalid escape sequence" >&2
case ${MENU_TEST:-} in
    error) exit 1 ;;
    warning) echo "In file $XDG_DATA_HOME/applications/systemsettings.desktop, line 3: Invalid key" >&2 ;;
esac
STUB
# Simulate a fresh account even when testing an older tag on an upgraded host.
cat > "$HOME/bin/dpkg-query" <<'STUB'
#!/usr/bin/env bash
if [[ ${!#} == ktilelock ]]; then exit 1; fi
exec /usr/bin/dpkg-query "$@"
STUB
printf '#!/bin/sh\nexit 22\n' > "$HOME/bin/curl"
chmod +x "$HOME/bin/"*

# Input: command and arguments expected to fail. Exit on unexpected success.
# The combined diagnostic remains in the private home for assertions.
reject() {
    if "$@" > "$HOME/message" 2>&1; then
        echo "Unexpected success: $*" >&2
        exit 1
    fi
}

base="$HOME/.local/lib/ktilelock"
plugin=kwin/plugins/tilefullscreen.so
override="$XDG_CONFIG_HOME/systemd/user/plasma-kwin_wayland.service.d/70-tilefullscreen.conf"
launcher="$XDG_DATA_HOME/applications/systemsettings.desktop"
prefs="$XDG_CONFIG_HOME/tilefullscreenrc"

reject env XDG_SESSION_TYPE=x11 bash install.sh
grep -q Wayland "$HOME/message"
reject bash install.sh
grep -q 'Download failed' "$HOME/message"
test ! -e "$base"
# A valid tarball with a missing release manifest must never be executed.
cat > "$HOME/bin/curl" <<'STUB'
#!/usr/bin/env bash
tar -czf "${!#}" --files-from /dev/null
STUB
reject bash install.sh
grep -q 'Unexpected release contents' "$HOME/message"
test ! -e "$base"
test -z "$(find "$XDG_CACHE_HOME/ktilelock" -name 'install.*' -print)"
reject env SDK="$HOME/not-a-real-sdk" ./upgrade.sh
grep -q 'SDK mismatch' "$HOME/message"
test ! -e "$HOME/apt-actions"
echo 'PASS: unsupported session, failed download, invalid archive and wrong SDK stop before installation'

# A failed compile must still print its diagnostic and stop before setup.
runtime=$(dpkg-query -W -f='${Version}' libkwin6)
runtime="${runtime#*:}"
mkdir -p "$HOME/sdk/include/kwin/tiles"
printf '#define KWIN_PLUGIN_VERSION_STRING "%s"\n' "${runtime%%-*}" > "$HOME/sdk/include/kwin/config-kwin.h"
touch "$HOME/sdk/include/kwin/tiles/customtile.h"
printf '#!/bin/sh\necho "simulated compiler failure" >&2\nexit 1\n' > "$HOME/bin/make"
chmod +x "$HOME/bin/make"
reject env SDK="$HOME/sdk" ./upgrade.sh
grep -q 'simulated compiler failure' "$HOME/message"
grep -q 'Build or tests failed' "$HOME/message"
test ! -e "$base"
rm "$HOME/bin/make"
echo 'PASS: a failed build prints its diagnostic and leaves the account unchanged'

# Force the missing-package path in a pseudo-terminal. The sudo stub can
# only record requests, so neither response changes system packages.
cat > "$HOME/bin/dpkg-query" <<'STUB'
#!/usr/bin/env bash
if [[ ${!#} == libqt6waylandclient6 ]]; then exit 1; fi
exec /usr/bin/dpkg-query "$@"
STUB
chmod +x "$HOME/bin/dpkg-query"
reject script -qec 'bash prerequisites.sh' /dev/null <<< n
grep -q 'No packages installed' "$HOME/message"
test ! -e "$HOME/apt-actions"
script -qec 'bash prerequisites.sh' /dev/null <<< y > "$HOME/message"
grep -qx 'apt-get update' "$HOME/apt-actions"
grep -qx 'apt-get --no-remove install libqt6waylandclient6' "$HOME/apt-actions"
rm "$HOME/bin/dpkg-query"
echo 'PASS: the APT prompt respects refusal and requests only missing packages'

# Exercise the package in an extracted prefix, never in the machine's /usr.
deb="build/ktilelock_$(cat VERSION)_$(dpkg --print-architecture).deb"
dpkg-deb -R "$deb" "$HOME/package"
prefix="$HOME/package/usr"
cli="$prefix/bin/ktilelock"
plugins="$prefix/lib/$(dpkg-architecture -qDEB_HOST_MULTIARCH)/qt6/plugins"
cmp "build/$plugin" "$plugins/$plugin"
cmp build/plasma/kcms/systemsettings/kcm_tilefullscreen.so "$plugins/plasma/kcms/systemsettings/kcm_tilefullscreen.so"
test "$(dpkg-deb -f "$deb" Package)" = ktilelock
test "$(dpkg-deb -f "$deb" Version)" = "$(<VERSION)"
test ! -d "$prefix/lib/systemd"
test ! -e "$prefix/share/applications/systemsettings.desktop"
test ! -e "$HOME/package/DEBIAN/postinst"
if grep -F QT_PLUGIN_PATH "$cli" "$prefix/share/applications/ktilelock.desktop"; then exit 1; fi
desktop-file-validate "$prefix/share/applications/ktilelock.desktop"
echo 'PASS: native package layout, metadata and unmodified System Settings launcher'

mkdir -p "$(dirname "$launcher")" "$(dirname "$override")"
echo '# another plugin' > "$(dirname "$override")/peer.conf"
echo '# custom' > "$launcher"
printf '[Profiles]\nfirefox=true\n' > "$prefs"
cp "$prefs" "$HOME/preferences-before"
QT_PLUGIN_PATH=/other/plugins "$cli" enable
grep -qx 'tilefullscreenEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
test ! -e "$override"
test ! -e "$base"
grep -qx '# custom' "$launcher"
"$cli" status > "$HOME/status"
grep -Fxq "Running in KWin: $(<VERSION)" "$HOME/status"
! grep -qi 'sign out' "$HOME/status" || exit 1
for mode in outdated legacy unloaded; do
    SESSION_STATE=$mode "$cli" status > "$HOME/status"
    grep -Fq "sign out and back in to load KTileLock $(<VERSION)" "$HOME/status"
done
reject env SESSION_STATE=offline "$cli" status
grep -q 'Could not contact KWin' "$HOME/message"
echo 'PASS: current, outdated, legacy, unloaded and unreachable KWin status'
"$cli" disable
grep -qx 'tilefullscreenEnabled=false' "$XDG_CONFIG_HOME/kwinrc"
record="$XDG_STATE_HOME/ktilelock/original"
cp "$record" "$HOME/known-good"
printf 'true\n' > "$record"
reject "$cli" uninstall
grep -q 'Check the saved settings' "$HOME/message"
! grep -q 'apt-get remove' "$HOME/apt-actions" || exit 1
cp "$HOME/known-good" "$record"
"$cli" uninstall
grep -qx 'apt-get remove ktilelock' "$HOME/apt-actions"
echo 'PASS: fresh account, unrelated launcher, per-account disable and package removal request'

# Simulate older installations. The previous config must survive a rejected
# migration and only known paths may be retired after a successful install.
mkdir -p "$base/launchers" "$base/kwin/plugins" "$base/desktop"
echo 'true' > "$base/previous-script"
echo 'absent' > "$base/previous-plugin"
echo 'plugin' > "$base/$plugin"
echo 'unrelated' > "$base/user-file"
echo 'old custom path' > "$override"
reject "$cli" enable
grep -qx 'old custom path' "$override"
echo 'managed' > "$base/launchers/systemsettings.desktop"
printf '[Service]\nEnvironment="QT_PLUGIN_PATH=%%h/.local/lib/ktilelock"\n' > "$override"
reject "$cli" enable
grep -qx '# custom' "$launcher"
cp "$base/launchers/systemsettings.desktop" "$launcher"
ln -s "$HOME" "$base/previous"
touch "$HOME/kwin-version"
reject "$cli" enable
test -f "$HOME/kwin-version"
unlink "$base/previous"
reject env FAIL_RELOAD=yes "$cli" enable
grep -q 'Restoring the old setup' "$HOME/message"
cmp "$base/launchers/systemsettings.desktop" "$launcher"
test -f "$override"
test -f "$base/$plugin"
test -f "$base/previous-script"
"$cli" enable
"$cli" enable
test ! -e "$override"
test ! -e "$launcher"
test ! -e "$base/$plugin"
grep -qx 'unrelated' "$base/user-file"
grep -qx '# another plugin' "$(dirname "$override")/peer.conf"
cmp "$prefs" "$HOME/preferences-before"
grep -qx 'tilefullscreenEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
echo 'PASS: rollback, migration, repeat enable, plugin isolation and preferences'
mv "$prefix/share/ktilelock/VERSION" "$HOME/version"
reject "$cli" status
grep -q 'Missing package' "$HOME/message"
echo broken > "$prefix/share/ktilelock/VERSION"
reject "$cli" status
grep -q 'Invalid package version' "$HOME/message"
mv "$HOME/version" "$prefix/share/ktilelock/VERSION"
mv "$plugins/$plugin" "$HOME/missing"
reject "$cli" status
grep -q 'Missing package' "$HOME/message"
mv "$HOME/missing" "$plugins/$plugin"
echo 'wrong' > "$prefix/share/ktilelock/kwin-version"
reject "$cli" enable
grep -q 'KWin version changed' "$HOME/message"
echo 'PASS: incomplete and incompatible package checks'
