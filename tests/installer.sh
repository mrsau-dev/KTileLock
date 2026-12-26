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
cat > "$HOME/bin/kbuildsycoca6" <<'STUB'
#!/usr/bin/env bash
echo 'kbuildsycoca6 running...'
echo "KConfigIni: In file $XDG_DATA_HOME/applications/other-player.desktop, line 5: Invalid escape sequence" >&2
case ${MENU_TEST:-} in
    error) exit 1 ;;
    warning) echo "In file $XDG_DATA_HOME/applications/systemsettings.desktop, line 3: Invalid key" >&2 ;;
esac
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

mkdir -p "$(dirname "$launcher")"
echo '# existing' > "$launcher"
reject ./install-user.sh install
test ! -f "$base/previous-script"
grep -qx '# existing' "$launcher"
rm "$launcher"
printf '[Plugins]\nfullscreenpreviousEnabled=true\ntilefullscreenEnabled=false\n' > "$XDG_CONFIG_HOME/kwinrc"
printf '[Profiles]\nfirefox=true\n' > "$prefs"
cp "$prefs" "$HOME/preferences-before"
# Reject unowned files and symlinks without changing their contents.
mkdir -p "$base"
echo 'user file' > "$base/uninstall.sh"
reject ./install-user.sh install
grep -qx 'user file' "$base/uninstall.sh"
rm "$base/uninstall.sh"
ln -s "$HOME" "$base/desktop"
reject ./install-user.sh install
test ! -e "$HOME/panel.sh"
unlink "$base/desktop"
rmdir "$base"
# Force failure after writing the KWin switches, then retry a clean install.
printf '#!/bin/sh\nexit 1\n' > "$HOME/bin/desktop-file-validate"
chmod +x "$HOME/bin/desktop-file-validate"
reject ./install-user.sh install
grep -q 'Restoring the previous setup' "$HOME/message"
test ! -e "$override"
test ! -e "$launcher"
test ! -e "$base"
grep -qx 'fullscreenpreviousEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
grep -qx 'tilefullscreenEnabled=false' "$XDG_CONFIG_HOME/kwinrc"
rm "$HOME/bin/desktop-file-validate"
echo 'PASS: collision protection and recovery from failed first installation'

./install-user.sh install > "$HOME/result" 2>&1
if grep -Ei 'other-player|tilefullscreen|kbuildsycoca6' "$HOME/result"; then exit 1; fi
./upgrade.sh status
mv "$base/$plugin" "$HOME/missing"
reject ./upgrade.sh status
grep -q 'incomplete' "$HOME/message"
mv "$HOME/missing" "$base/$plugin"
MENU_TEST=warning ./install-user.sh settings > "$HOME/message" 2>&1
grep -q 'KTileLock launcher warning: .*Invalid key' "$HOME/message"
MENU_TEST=error ./install-user.sh settings > "$HOME/message" 2>&1
grep -q 'KDE could not refresh' "$HOME/message"
if grep -q 'other-player' "$HOME/message"; then exit 1; fi
echo 'PASS: menu diagnostics and incomplete installation detection'
grep -Fxq 'To uninstall, run: ~/.local/lib/ktilelock/uninstall.sh' "$HOME/result"
# The literal tilde must be present in the copyable command.
# shellcheck disable=SC2088
grep -Fxq '~/.local/lib/ktilelock/uninstall.sh' README.md
test -x "$base/uninstall.sh"
cmp "build/$plugin" "$base/$plugin"
cmp desktop/kwin.conf "$override"
grep -qx 'tilefullscreenEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
# Simulate v0.0.2 with a second provider installed before the upgrade.
peer="$(dirname "$override")/peer.conf"
printf '[Service]\nEnvironment="QT_PLUGIN_PATH=/other/plugins"\n' > "$peer"
cp "$peer" "$HOME/original-peer"
printf '[Service]\nEnvironment="QT_PLUGIN_PATH=%%h/.local/lib/ktilelock"\n' > "$override"
cp "$override" "$base/desktop/kwin.conf"
rm "$base/desktop/plugin-path.sh"
QT_PLUGIN_PATH=/installer/only ./install-user.sh install
cmp "$peer" "$HOME/original-peer"
cmp desktop/kwin.conf "$override"
cmp desktop/plugin-path.sh "$base/desktop/plugin-path.sh"
test -x "$base/desktop/plugin-path.sh"
grep -Fq 'plugin-path.sh" settings' "$launcher"

# Input: inherited search path and expected complete value. The installed
# helper must recompute it for each launch without reading other drop-ins.
check_paths() {
    QT_PLUGIN_PATH="$1" "$base/desktop/plugin-path.sh" kwin "$XDG_RUNTIME_DIR/result"
    grep -Fxq "QT_PLUGIN_PATH=\"$2\"" "$XDG_RUNTIME_DIR/result"
    test "$(wc -l < "$XDG_RUNTIME_DIR/result")" -eq 1
}
check_paths '/other/plugins' "/other/plugins:$base"
rm "$peer"
check_paths '' "$base"
cp "$HOME/original-peer" "$peer"
check_paths "/first path:/other/plugins" "/first path:/other/plugins:$base"
check_paths "/first:$base:/last" "/first:$base:/last"
check_paths '/path"quoted:/back\slash' "/path\\\"quoted:/back\\\\slash:$base"
reject env QT_PLUGIN_PATH=$'/old\nUNRELATED=value' "$base/desktop/plugin-path.sh" kwin "$XDG_RUNTIME_DIR/invalid"
test ! -e "$XDG_RUNTIME_DIR/invalid"
echo 'PASS: v0.0.2 migration, both plugin orders, escaping and peer removal'

# Recreate the previous release's paths, launcher records and service file.
# A conflicting destination or modified launcher must block the move.
oldBase="$HOME/.local/lib/tilefullscreen"
mv "$base" "$oldBase"
printf '[Service]\nEnvironment="QT_PLUGIN_PATH=%%h/.local/lib/tilefullscreen"\n' > "$override"
sed -i 's|/lib/ktilelock|/lib/tilefullscreen|g' "$override" "$launcher" \
    "$XDG_DATA_HOME/applications/tilefullscreen.desktop" "$oldBase"/launchers/*.desktop
mkdir "$base"
reject ./install-user.sh install
rmdir "$base"
echo '# user changes' >> "$launcher"
reject ./install-user.sh install
test -x "$oldBase/uninstall.sh"
test ! -e "$base"
cp "$oldBase/launchers/systemsettings.desktop" "$launcher"
cp "$override" "$HOME/old-override"
cp -a "$oldBase" "$HOME/before"
reject env FAIL_RELOAD=yes ./install-user.sh install
grep -q 'Restoring the previous setup' "$HOME/message"
test ! -e "$base"
diff -r "$HOME/before" "$oldBase"
cmp "$HOME/old-override" "$override"
cmp "$launcher" "$oldBase/launchers/systemsettings.desktop"
echo 'PASS: failed service reload restores the entire previous installation'
./install-user.sh install
test ! -e "$oldBase"
test -x "$base/uninstall.sh"
grep -Fq "$base" "$launcher"
cmp desktop/kwin.conf "$override"
cmp "$prefs" "$HOME/preferences-before"
echo 'PASS: migration, collision handling and documented uninstall path'

# Simulate a prior binary, then verify a repeat install preserves the backup.
printf 'previous build\n' > "$base/$plugin"
./install-user.sh install
./install-user.sh install
grep -qx 'previous build' "$base/previous/$plugin"
cmp "build/$plugin" "$base/$plugin"
# Do not follow redirected plugin directories when removing the installation.
mv "$base/kwin" "$HOME/saved-kwin"
ln -s "$HOME/saved-kwin" "$base/kwin"
reject "$base/uninstall.sh"
cmp "build/$plugin" "$HOME/saved-kwin/plugins/tilefullscreen.so"
test -f "$override"
unlink "$base/kwin"
mv "$HOME/saved-kwin" "$base/kwin"
"$base/uninstall.sh" > "$HOME/result" 2>&1
grep -q 'KTileLock removed' "$HOME/result"
if grep -Ei 'other-player|tilefullscreen|kbuildsycoca6' "$HOME/result"; then exit 1; fi
test ! -e "$base"
test ! -e "$override"
test ! -e "$launcher"
cmp "$peer" "$HOME/original-peer"
grep -qx 'fullscreenpreviousEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
grep -qx 'tilefullscreenEnabled=false' "$XDG_CONFIG_HOME/kwinrc"
cmp "$prefs" "$HOME/preferences-before"
./uninstall.sh
echo 'PASS: upgrade, repeat install, offline removal, previous settings and profiles'

# Old installs only recorded previous-script. Later user edits must survive.
./install-user.sh install
sed -i 's/tilefullscreenEnabled=true/tilefullscreenEnabled=false/' "$XDG_CONFIG_HOME/kwinrc"
./install-user.sh install
grep -qx 'tilefullscreenEnabled=false' "$XDG_CONFIG_HOME/kwinrc"
rm "$base/previous-plugin"
echo '# my launcher' >> "$launcher"
echo '# my service' >> "$override"
touch "$base/unrelated"
reject ./install-user.sh install
./install-user.sh rollback
grep -qx '# my launcher' "$launcher"
grep -qx '# my service' "$override"
test -f "$base/unrelated"
test ! -e "$base/$plugin"
cmp "$prefs" "$HOME/preferences-before"
echo 'PASS: rollback alias, custom launchers, service edits and unrelated files'
