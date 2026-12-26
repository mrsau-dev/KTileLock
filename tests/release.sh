#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Exercise the public pipe commands and publication logic without KDE,
# credentials, network traffic or any changes to the host package database.
set -euo pipefail
cd "$(dirname "$0")/.."
source tests/session-home.sh
unset GH_TOKEN GITHUB_TOKEN
export XDG_CURRENT_DESKTOP=KDE XDG_SESSION_TYPE=wayland
export PATH="$HOME/bin:$PATH"
export target
target=$(<VERSION)
mkdir -p "$HOME/bin" "$HOME/KTileLock-$target"
for file in install.sh uninstall.sh packaging/publish.sh; do bash -n "$file"; done

# Input: a command and arguments. Save the expected error for assertions.
# Exit the test immediately if a failing path unexpectedly succeeds.
reject() {
    if "$@" > "$HOME/error" 2>&1; then
        echo "Unexpected success: $*" >&2
        exit 1
    fi
}

cat > "$HOME/bin/dpkg-query" <<'STUB'
#!/usr/bin/env bash
[[ ${!#} == ktilelock && -n ${installed:-} ]] || exit 1
echo "installed $installed"
STUB
cat > "$HOME/bin/curl" <<'STUB'
#!/usr/bin/env bash
set -eu
[[ " $* " == *" https://codeload.github.com/mrsau-dev/KTileLock/tar.gz/refs/tags/v$target "* ]]
touch "$HOME/downloaded"
tar -C "$HOME" -czf "${!#}" "KTileLock-$target"
STUB
cat > "$HOME/KTileLock-$target/upgrade.sh" <<'STUB'
#!/bin/sh
touch "$HOME/ran-upgrade"
STUB
chmod +x "$HOME/bin/"* "$HOME/KTileLock-$target/upgrade.sh"
cp VERSION "$HOME/KTileLock-$target/"
unset installed
cat install.sh | bash
test -f "$HOME/ran-upgrade"
installed=0.0.1 bash install.sh > "$HOME/output"
grep -Fq "Upgrading KTileLock from 0.0.1 to $target" "$HOME/output"
installed=$target bash install.sh > "$HOME/output"
grep -Fq 'already installed' "$HOME/output"
rm "$HOME/downloaded" "$HOME/ran-upgrade"
reject env installed=1:"$target" bash install.sh
grep -Fq 'newer than' "$HOME/error"
test ! -e "$HOME/downloaded"
echo 0.0.0 > "$HOME/KTileLock-$target/VERSION"
reject bash install.sh
grep -Fq 'Unexpected release contents' "$HOME/error"
test ! -e "$HOME/ran-upgrade"
test -z "$(find "$XDG_CACHE_HOME/ktilelock" -name 'install.*' -print)"
echo 'PASS: fresh install, upgrade, rebuild, downgrade protection and wrong archive'

# Replace only the absolute executable in a private copy. Never call the
# installed CLI. The fake CLI verifies that confirmation comes from the tty.
# Expand HOME only in the child shell, after it inherits the sandbox.
# shellcheck disable=SC2016
sed 's|/usr/bin/ktilelock|"$HOME/bin/ktilelock"|g' uninstall.sh > "$HOME/remove.sh"
if grep -Fq /usr/bin/ktilelock "$HOME/remove.sh"; then exit 1; fi
reject bash "$HOME/remove.sh"
grep -Fq 'No native KTileLock package' "$HOME/error"
cat > "$HOME/bin/ktilelock" <<'STUB'
#!/usr/bin/env bash
[[ $1 == uninstall && -t 0 ]] || exit 1
read -r answer
[[ $answer == confirm ]] && touch "$HOME/confirmed"
STUB
chmod +x "$HOME/bin/ktilelock"
(cd "$HOME" && script -qec 'cat remove.sh | bash' /dev/null <<< confirm > "$HOME/output")
test -f "$HOME/confirmed"
echo 'PASS: piped removal hands confirmation back to the terminal'

cat > "$HOME/bin/gh" <<'STUB'
#!/usr/bin/env bash
set -eu
if [[ $1 == api ]]; then
    echo "${previous_tag:-}"
    exit 0
fi
[[ "$*" == "release create v$target --verify-tag --latest --title KTileLock v$target --notes-file "*' install.sh uninstall.sh' ]]
cp "$9" "$HOME/release-notes"
STUB
chmod +x "$HOME/bin/gh"
reject bash packaging/publish.sh "v$target-beta"
reject bash packaging/publish.sh v0.0.0
reject env previous_tag="v$target" bash packaging/publish.sh "v$target"
reject env previous_tag=v999.0.0 bash packaging/publish.sh "v$target"
test ! -e "$HOME/release-notes"
previous_tag=v0.0.1 bash packaging/publish.sh "v$target"
grep -q '^- ' "$HOME/release-notes"
if grep -q '^## ' "$HOME/release-notes"; then exit 1; fi
echo 'PASS: only a matching newer stable tag publishes both scripts and release notes'
