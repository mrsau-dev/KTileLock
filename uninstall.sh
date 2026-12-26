#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run from a checkout or the installed copy. No network, build tools or GUI required.
set -euo pipefail
cd "$(dirname "$0")"
if (( EUID == 0 )); then
    echo 'Run the uninstaller as your normal user without sudo.' >&2
    exit 1
fi

base="$HOME/.local/lib/ktilelock"
override="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/plasma-kwin_wayland.service.d/70-tilefullscreen.conf"
state="$base/previous-script"
if [[ ! -f $state ]]; then
    echo 'No KTileLock installation recorded for this account.'
    exit 0
fi

# shellcheck source=desktop/paths.sh
source desktop/paths.sh
check_root "$base"

# Inputs: a KWin key, its installed value and the old value file.
# Restore the original value only while we still own the current setting.
# Pre-0.0.1 installations did not save the old native plugin key.
restore_setting() {
    local key=$1 installed=$2 record=$3 old=absent current
    local options=(--file kwinrc --group Plugins --key "$key")
    current=$(kreadconfig6 "${options[@]}" --default absent)
    if [[ $current != "$installed" ]]; then return 0; fi
    if [[ -f $record ]]; then old=$(<"$record"); fi
    if [[ $old == absent ]]; then
        kwriteconfig6 "${options[@]}" --delete
    else
        kwriteconfig6 "${options[@]}" "$old"
    fi
}

restore_setting tilefullscreenEnabled true "$base/previous-plugin"
restore_setting fullscreenpreviousEnabled false "$state"
if [[ -e $override || -L $override ]]; then
    if [[ ! -L $override ]] && cmp -s "$base/desktop/kwin.conf" "$override"; then
        rm -- "$override"
    else
        echo "Kept your modified service configuration at $override." >&2
    fi
fi
bash desktop/panel.sh remove
if ! systemctl --user daemon-reload; then
    echo 'Could not refresh user services. Sign out fully or restart to reload them.' >&2
fi

# Delete known paths only. Leave profiles, the download cache and unrelated files alone.
for root in "$base" "$base/previous"; do
    rm -f -- "$root/kwin/plugins/tilefullscreen.so" \
        "$root/plasma/kcms/systemsettings/kcm_tilefullscreen.so" "$root/kwin-version"
    rmdir --ignore-fail-on-non-empty "$root"/{kwin/plugins,kwin,plasma/kcms/systemsettings,plasma/kcms,plasma} 2>/dev/null || true
done
rm -f -- "$base/launchers/"{tilefullscreen,systemsettings}.desktop \
    "$base/desktop/"{kwin.conf,panel.sh,paths.sh,plugin-path.sh,tilefullscreen.desktop.in,legacy-external.desktop.in} \
    "$base/previous-plugin" "$state" "$base/uninstall.sh"
rmdir --ignore-fail-on-non-empty "$base"/{launchers,desktop,previous} "$base" 2>/dev/null || true
echo 'KTileLock removed. Your preferences are saved. Sign out and back in to finish.'
