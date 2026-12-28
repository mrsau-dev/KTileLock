#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Public entry point. Download the matching release in full before running it.
# Keep the call at the end so a truncated pipe cannot run half a setup script.
set -euo pipefail

# Input: target release. Report the installed package and reject a downgrade.
# Rebuilding the same release is intentional after a KWin update or file loss.
check_upgrade() {
    local target=$1 package installed
    if ! command -v dpkg-query >/dev/null || ! command -v dpkg >/dev/null; then
        echo 'This installer requires a Kubuntu desktop with dpkg.' >&2
        return 1
    fi
    package=$(dpkg-query -W -f='${db:Status-Status} ${Version}' ktilelock 2>/dev/null) || return 0
    [[ $package == installed\ * ]] || return 0
    installed=${package#installed }
    if dpkg --compare-versions "$installed" gt "$target"; then
        echo "KTileLock $installed is newer than $target. No changes made." >&2
        return 1
    elif dpkg --compare-versions "$installed" eq "$target"; then
        echo "KTileLock $target is already installed. Rebuilding for the current KWin."
    else
        echo "Upgrading KTileLock from $installed to $target. Your preferences will be kept."
    fi
}

# Input: none. Output: a tested native package with per-user activation, or a nonzero exit.
# The private staging directory and archive are removed on exit.
install_release() {
    local release=0.4.2
    if (( EUID == 0 )); then
        echo 'Run this command from Konsole as your normal user, without sudo.' >&2
        return 1
    fi
    if [[ ${XDG_SESSION_TYPE:-} != wayland || :${XDG_CURRENT_DESKTOP:-}: != *:KDE:* ]]; then
        echo 'Sign in to Plasma (Wayland) and run this command in Konsole.' >&2
        return 1
    fi
    if ! command -v curl >/dev/null; then
        echo 'Install curl with sudo apt install curl and try again.' >&2
        return 1
    fi
    check_upgrade "$release"
    local cache="${XDG_CACHE_HOME:-$HOME/.cache}/ktilelock"
    mkdir -p "$cache"
    # The EXIT trap runs after this function returns, so keep this path in scope.
    staging=$(mktemp -d "$cache/install.XXXXXXXX")
    trap 'rm -rf -- "$staging"' EXIT
    echo "Downloading KTileLock $release from GitHub..."
    if ! curl -q --proto '=https' --proto-redir '=https' -fsSL --retry 2 \
        "https://codeload.github.com/mrsau-dev/KTileLock/tar.gz/refs/tags/v$release" \
        -o "$staging/source.tar.gz"; then
        echo 'Download failed. Check your connection and retry the install command.' >&2
        return 1
    fi
    tar -xzf "$staging/source.tar.gz" --no-same-owner -C "$staging"
    local source="$staging/KTileLock-$release"
    if [[ ! -f $source/VERSION || $(<"$source/VERSION") != "$release" ]]; then
        echo 'Unexpected release contents. Installation stopped.' >&2
        return 1
    fi
    "$source/upgrade.sh"
}

install_release
