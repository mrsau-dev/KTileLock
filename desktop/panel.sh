#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Register an already installed KCModule, or undo only our own desktop entries.
set -euo pipefail
cd "$(dirname "$0")"
umask 077

base="$HOME/.local/lib/ktilelock"
oldBase="$HOME/.local/lib/tilefullscreen"
data="${XDG_DATA_HOME:-$HOME/.local/share}"
apps="$data/applications"
legacy="$data/plasma/systemsettings/externalmodules/tilefullscreen-settings.desktop"
system=/usr/share/applications/systemsettings.desktop
records="$base/launchers"
# The preflight runs before the atomic directory rename. Verify desktop
# entries against the old installer records until the move has succeeded.
if [[ ${1:-} == check && ! -e $base && -f $oldBase/previous-script ]]; then
    records="$oldBase/launchers"
fi
entries=(systemsettings.desktop tilefullscreen.desktop)

# The path goes into a quoted Desktop Entry argument, not a shell command.
# Avoid interpreting desktop field codes, escapes or additional Qt paths.
if [[ ! $base =~ ^/[[:alnum:]_./+\ -]+$ ]]; then
    echo "Cannot safely encode this home directory in a KDE launcher." >&2
    exit 1
fi

# Input is the template filename and optional historical plugin root. Print the expanded desktop entry on stdout.
# Only the known plugin directory placeholder is replaced.
render() {
    sed "s|@PLUGIN_ROOT@|${2:-$base}|g" "$1"
}

# Inputs are a file and a template. Succeed only for the old generated entry,
# allowing the optional trust header that Dolphin adds when opening a launcher.
matches_legacy() {
    local file=$1 template=$2
    [[ -f $file && ! -L $file ]] || return 1
    cmp -s <(sed '1{\|^#!/usr/bin/env xdg-open$|d;}' "$file") <(render "$template" "$oldBase")
}

# Input is a desktop filename. A missing file or an exact installer-owned
# copy is safe to replace. Never clobber a user customization or a symlink.
managed() {
    local name=$1 file="$apps/$1"
    [[ ! -L $file ]] || return 1
    [[ ! -e $file ]] && return 0
    [[ -f $file ]] || return 1
    cmp -s "$records/$name" "$file" && return 0
    [[ $name == tilefullscreen.desktop ]] &&
        cmp -s "$file" <(render tilefullscreen.desktop.in "$oldBase" | sed \
            -e 's|^Name=KTileLock$|Name=Tile Fullscreen|' \
            -e "s|^Exec=.*|Exec=/usr/bin/env \"QT_PLUGIN_PATH=$oldBase\" /usr/bin/kcmshell6 kcm_tilefullscreen|")
}

case ${1:-} in
check|install)
    # System Settings scans Qt library paths at startup. Keep the additional
    # path local to its launchers, preserving the distro's translations,
    # desktop actions, Meta+I binding and single-instance activation metadata.
    grep -qx 'Exec=systemsettings' "$system" || {
        echo "Unsupported System Settings launcher at $system." >&2
        exit 1
    }
    if [[ -e $legacy || -L $legacy ]] && ! matches_legacy "$legacy" legacy-external.desktop.in; then
        echo "Refusing to replace a customized external module at $legacy." >&2
        exit 1
    fi
    for name in "${entries[@]}"; do
        managed "$name" || { echo "Preserving custom launcher $apps/$name." >&2; exit 1; }
    done
    if [[ $1 == check ]]; then exit 0; fi
    mkdir -p "$apps" "$records"
    stage=$(mktemp -d "$apps/.ktilelock.XXXXXX")
    trap 'rm -rf -- "$stage"' EXIT
    sed -E "s|^Exec=systemsettings( .*)?$|Exec=/usr/bin/bash \"$base/desktop/plugin-path.sh\" settings\\1|" \
        "$system" > "$stage/systemsettings.desktop"
    render tilefullscreen.desktop.in > "$stage/tilefullscreen.desktop"
    desktop-file-validate "$stage/"*.desktop
    for name in "${entries[@]}"; do
        cp -T --remove-destination "$stage/$name" "$records/$name"
        mv -fT "$stage/$name" "$apps/$name"
    done
    rm -f -- "$legacy"
    ;;
remove)
    for name in "${entries[@]}"; do
        if managed "$name"; then
            rm -f -- "$apps/$name" "$records/$name"
        else
            echo "Preserving custom launcher $apps/$name." >&2
        fi
    done
    if matches_legacy "$legacy" legacy-external.desktop.in; then
        rm -f -- "$legacy"
    fi
    ;;
*) echo "Usage: $0 check|install|remove" >&2; exit 2 ;;
esac
# KDE scans all launchers, including ones unrelated to this installation.
# Input: none. Report warnings about our two entries and any refresh failure.
# A stale menu can be refreshed at login, so it does not undo a valid install.
refresh_menu() {
    local diagnostics line
    if ! diagnostics=$(kbuildsycoca6 2>&1); then
        echo 'KDE could not refresh the application menu. Sign out and back in, or run kbuildsycoca6 to see details.' >&2
    fi
    while IFS= read -r line; do
        case $line in
            *"$apps/systemsettings.desktop"*|*"$apps/tilefullscreen.desktop"*)
                printf 'KTileLock launcher warning: %s\n' "$line" >&2 ;;
        esac
    done <<< "$diagnostics"
}

refresh_menu
