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
    '--user is-active --quiet plasma-kwin_wayland.service'|'--user show-environment'|'--user daemon-reload') ;;
    *) exit 1 ;;
esac
STUB
cat > "$HOME/bin/sudo" <<'STUB'
#!/bin/sh
echo "$*" >> "$HOME/apt-actions"
STUB
printf '#!/bin/sh\nexit 0\n' > "$HOME/bin/kbuildsycoca6"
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
./install-user.sh install > "$HOME/result"
grep -Fxq 'To uninstall, run: ~/.local/lib/ktilelock/uninstall.sh' "$HOME/result"
# The literal tilde must be present in the copyable command.
# shellcheck disable=SC2088
grep -Fxq '~/.local/lib/ktilelock/uninstall.sh' README.md
test -x "$base/uninstall.sh"
cmp "build/$plugin" "$base/$plugin"
cmp desktop/kwin.conf "$override"
grep -qx 'tilefullscreenEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
# Recreate the previous release's paths, launcher records and service file.
# A conflicting destination or modified launcher must block the move.
oldBase="$HOME/.local/lib/tilefullscreen"
mv "$base" "$oldBase"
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
"$base/uninstall.sh"
test ! -e "$base"
test ! -e "$override"
test ! -e "$launcher"
grep -qx 'fullscreenpreviousEnabled=true' "$XDG_CONFIG_HOME/kwinrc"
grep -qx 'tilefullscreenEnabled=false' "$XDG_CONFIG_HOME/kwinrc"
cmp "$prefs" "$HOME/preferences-before"
./uninstall.sh
echo 'PASS: upgrade, repeat install, offline removal, previous settings and profiles'

# Old installs only recorded previous-script. Later user edits must survive.
./install-user.sh install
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
