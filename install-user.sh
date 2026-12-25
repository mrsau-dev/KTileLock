#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Only change the current user's files. Never restart the compositor here.
set -euo pipefail
cd "$(dirname "$0")"
umask 077
if [[ $EUID == 0 ]]; then
    echo "Run as your desktop user, without sudo." >&2
    exit 1
fi

base="$HOME/.local/lib/ktilelock"
legacyBase="$HOME/.local/lib/tilefullscreen"
service=plasma-kwin_wayland.service
override="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/$service.d/70-tilefullscreen.conf"
state="$base/previous-script"
backup="$base/previous"
plugin=kwin/plugins/tilefullscreen.so
panel=plasma/kcms/systemsettings/kcm_tilefullscreen.so
settings=(--file kwinrc --group Plugins)
if [[ ${1:-} == rollback ]]; then
    exec bash ./uninstall.sh
fi
runtime=$(dpkg-query -W -f='${Version}' libkwin6)
runtime="${runtime#*:}"
version="${runtime%%-*}"

# Inputs are the built file and installed path. Replace the inode so the running
# compositor can keep its old mapping until the user signs out.
publish() {
    local tmp
    mkdir -p -- "$(dirname "$2")"
    tmp=$(mktemp "$2.XXXXXXXX")
    if ! install -m 755 "$1" "$tmp" || ! mv -fT -- "$tmp" "$2"; then
        rm -f -- "$tmp"
        return 1
    fi
}

# shellcheck source=desktop/paths.sh
source desktop/paths.sh

# Input: list of files the installer may replace. Save only those files
# in a private directory, including the original launchers on an upgrade.
# Arm rollback only once the complete snapshot is available.
prepare_recovery() {
    local path
    recovery=$(mktemp -d)
    trap 'rm -rf -- "$recovery"' EXIT
    targets=("$@")
    for path in "${targets[@]}"; do
        if [[ $fresh == true && $path == "$root/"* && -e $path ]]; then
            echo "Preserving the existing file at $path." >&2
            exit 1
        fi
        if [[ -L $path || ( -e $path && ! -f $path ) ]]; then
            echo "Preserving an unexpected file at $path." >&2
            exit 1
        fi
        if [[ -f $path ]]; then
            cp -a --parents -- "$path" "$recovery"
        fi
    done
    trap recover_install EXIT
}

# Input: a KWin key and the value captured before the first installation.
# Restore just that key, leaving unrelated preferences in kwinrc untouched.
restore_key() {
    if [[ $2 == absent ]]; then
        kwriteconfig6 "${settings[@]}" --key "$1" --delete
    else
        kwriteconfig6 "${settings[@]}" --key "$1" "$2"
    fi
}

# Input: the failed install's exit status and snapshot. Restore only managed
# files, moving a migrated installation back first. Keep recovery data on
# any restoration error and always return failure to the caller.
recover_install() {
    local path failed=false
    echo 'KTileLock installation failed. Restoring the previous setup...' >&2
    if [[ $migrate == true && ! -e $legacyBase ]]; then
        mv -T -- "$base" "$legacyBase" || failed=true
    fi
    if [[ $failed == false ]]; then
        for path in "${targets[@]}"; do
            if [[ -f $recovery$path ]]; then
                cp -aT --remove-destination -- "$recovery$path" "$path" || failed=true
            else
                rm -f -- "$path" || failed=true
            fi
        done
    fi
    # Remove only empty directories created by this attempt.
    for path in "${missingDirs[@]}"; do
        rmdir -- "$path" 2>/dev/null || true
    done
    if [[ $keysChanged == true ]]; then
        restore_key tilefullscreenEnabled "$oldPlugin" || failed=true
        restore_key fullscreenpreviousEnabled "$oldScript" || failed=true
    fi
    if [[ $serviceChanged == true ]]; then
        systemctl --user daemon-reload || echo 'Sign out fully to reload user services.' >&2
    fi
    if [[ $failed == true ]]; then
        echo "Recovery incomplete. Saved copies are in $recovery." >&2
    else
        rm -rf -- "$recovery"
    fi
    exit 1
}

case ${1:-install} in
settings)
    check_root "$base"
    if [[ ! -f $state || ! -f $base/$panel ]]; then
        echo "Install KTileLock before registering its settings page." >&2
        exit 1
    fi
    bash desktop/panel.sh install
    echo "Close and reopen System Settings from the application menu."
    ;;
install)
    if [[ ! -f build/$plugin || ! -f build/$panel || ! -f build/kwin-version ]] ||
        [[ $(cat build/kwin-version) != "$version" ]]; then
        echo "A matching build is required. Run ./upgrade.sh first." >&2
        exit 1
    fi
    if ! environment=$(systemctl --user show-environment); then
        echo 'Cannot check your KDE session. Run the installer from Konsole while signed in.' >&2
        exit 1
    fi
    if [[ -n ${QT_PLUGIN_PATH:-} ]] || grep -q '^QT_PLUGIN_PATH=.' <<< "$environment"; then
        echo "Existing Qt plugin path detected. Preserve it when configuring KWin manually." >&2
        exit 1
    fi
    # Upgrade only a recognized installation. Never merge two directories
    # or follow a symlink when moving an existing plugin and its backup.
    migrate=false
    root=$base
    if [[ -f $legacyBase/previous-script ]]; then
        if [[ -L $legacyBase || -L $legacyBase/previous-script || ! -f $legacyBase/$plugin ||
              -e $base || -L $base ]]; then
            echo 'Cannot migrate the previous KTileLock installation safely. No files moved.' >&2
            exit 1
        fi
        migrate=true
        root=$legacyBase
    fi
    check_root "$root"
    fresh=false
    if [[ ! -f $root/previous-script ]]; then fresh=true; fi
    bash desktop/panel.sh check
    if [[ -e $override || -L $override ]]; then
        if [[ $migrate == true ]]; then
            expected=$(sed 's|/lib/ktilelock|/lib/tilefullscreen|' desktop/kwin.conf)
        else
            expected=$(<desktop/kwin.conf)
        fi
        if [[ -L $override || ! -f $override || ( $migrate == false && ! -f $state ) ]] ||
            ! cmp -s "$override" <(printf '%s\n' "$expected"); then
            echo 'Preserving your custom KWin service configuration.' >&2
            exit 1
        fi
    fi
    # All paths in the snapshot refer to their original locations.
    data="${XDG_DATA_HOME:-$HOME/.local/share}"
    tools=(desktop/{panel.sh,paths.sh,tilefullscreen.desktop.in,legacy-external.desktop.in,kwin.conf} uninstall.sh)
    keysChanged=false
    serviceChanged=false
    prepare_recovery "$root"{,/previous}/{kwin-version,"$plugin","$panel"} \
        "$root"/{previous-script,previous-plugin} "${tools[@]/#/$root/}" \
        "$root"/launchers/{systemsettings,tilefullscreen}.desktop \
        "$data"/applications/{systemsettings,tilefullscreen}.desktop \
        "$data/plasma/systemsettings/externalmodules/tilefullscreen-settings.desktop" "$override"
    if [[ $migrate == true ]]; then
        mv -T -- "$legacyBase" "$base"
    fi

    mkdir -p "$base" "$(dirname "$override")"
    if [[ ! -f $state ]]; then
        # Distinguish an absent key from a deliberately disabled plugin.
        oldPlugin=$(kreadconfig6 "${settings[@]}" --key tilefullscreenEnabled --default absent)
        oldScript=$(kreadconfig6 "${settings[@]}" --key fullscreenpreviousEnabled --default absent)
        printf '%s\n' "$oldPlugin" > "$base/previous-plugin"
        printf '%s\n' "$oldScript" > "$state"
    fi
    # Keep the old binary, but never assume an unstamped build is compatible.
    if [[ -f $base/$plugin ]] && ! cmp -s "$base/$plugin" "build/$plugin"; then
        publish "$base/$plugin" "$backup/$plugin"
        if [[ -f $base/$panel ]]; then
            publish "$base/$panel" "$backup/$panel"
        else
            rm -f -- "$backup/$panel"
        fi
        if [[ -f $base/kwin-version ]]; then
            cp --remove-destination "$base/kwin-version" "$backup/kwin-version"
        else
            echo unknown > "$backup/kwin-version"
        fi
    fi
    # Keep recovery tools outside the temporary download and the build cache.
    for file in "${tools[@]}"; do
        publish "$file" "$base/$file"
    done
    publish "build/$panel" "$base/$panel"
    publish "build/$plugin" "$base/$plugin"
    cp --remove-destination build/kwin-version "$base/kwin-version"
    install -m 600 desktop/kwin.conf "$override"
    serviceChanged=true
    if ! systemctl --user daemon-reload; then
        echo 'Could not reload the KWin user service configuration.' >&2
        exit 1
    fi
    # Respect changes made in KDE after the initial installation.
    if [[ $fresh == true ]]; then
        keysChanged=true
        kwriteconfig6 "${settings[@]}" --key tilefullscreenEnabled --type bool true
        kwriteconfig6 "${settings[@]}" --key fullscreenpreviousEnabled --type bool false
    fi
    bash desktop/panel.sh install
    trap - EXIT
    rm -rf -- "$recovery"
    echo "KTileLock $(cat VERSION) installed. Save your work, then sign out and back in."
    echo 'Open System Settings → Window Management → KTileLock.'
    echo 'To uninstall, run: ~/.local/lib/ktilelock/uninstall.sh'
    ;;
previous)
    check_root "$base"
    if [[ ! -f $backup/$plugin || ! -f $backup/kwin-version || ! -f $state ]] ||
        [[ $(cat "$backup/kwin-version") != "$version" ]]; then
        echo "No previous native build for this KWin version." >&2
        exit 1
    fi
    publish "$backup/$plugin" "$base/$plugin"
    if [[ -f $backup/$panel ]]; then
        publish "$backup/$panel" "$base/$panel"
    else
        bash desktop/panel.sh remove
        rm -f -- "$base/$panel"
    fi
    cp "$backup/kwin-version" "$base/kwin-version"
    echo "Previous native version restored. Sign out and back in."
    ;;
*)
    echo "Usage: $0 [install|settings|previous|rollback]" >&2
    exit 2
    ;;
esac
