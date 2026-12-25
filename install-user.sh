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

base="$HOME/.local/lib/tilefullscreen"
service=plasma-kwin_wayland.service
override="${XDG_CONFIG_HOME:-$HOME/.config}/systemd/user/$service.d/70-tilefullscreen.conf"
state="$base/previous-script"
backup="$base/previous"
plugin=kwin/plugins/tilefullscreen.so
panel=plasma/kcms/systemsettings/kcm_tilefullscreen.so
settings=(--file kwinrc --group Plugins)
runtime=$(dpkg-query -W -f='${Version}' libkwin6)
runtime="${runtime#*:}"
version="${runtime%%-*}"

# Inputs are the built file and installed path. Replace the inode so the running
# compositor can keep its old mapping until the user signs out.
publish() {
    install -D -m 755 "$1" "$2.new"
    mv -f "$2.new" "$2"
}

case ${1:-install} in
settings)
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
    if [[ -n ${QT_PLUGIN_PATH:-} ]] || systemctl --user show-environment | grep '^QT_PLUGIN_PATH=.' >/dev/null; then
        echo "Existing Qt plugin path detected. Preserve it when configuring KWin manually." >&2
        exit 1
    fi
    if [[ -e $override && ! -f $state ]]; then
        echo "Refusing to overwrite an unmanaged service override." >&2
        exit 1
    fi

    mkdir -p "$base" "$(dirname "$override")"
    if [[ ! -f $state ]]; then
        kreadconfig6 "${settings[@]}" --key fullscreenpreviousEnabled --default false > "$state"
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
            cp "$base/kwin-version" "$backup/kwin-version"
        else
            echo unknown > "$backup/kwin-version"
        fi
    fi
    bash desktop/panel.sh install
    publish "build/$panel" "$base/$panel"
    publish "build/$plugin" "$base/$plugin"
    cp build/kwin-version "$base/kwin-version"
    printf '%s\n' '[Service]' 'Environment="QT_PLUGIN_PATH=%h/.local/lib/tilefullscreen"' > "$override"
    systemctl --user daemon-reload
    kwriteconfig6 "${settings[@]}" --key tilefullscreenEnabled --type bool true
    kwriteconfig6 "${settings[@]}" --key fullscreenpreviousEnabled --type bool false
    echo "Native plugin staged. Sign out and back in to activate it."
    ;;
previous)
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
rollback)
    test -f "$state" || { echo "No recorded install to roll back." >&2; exit 1; }
    kwriteconfig6 "${settings[@]}" --key tilefullscreenEnabled --delete
    kwriteconfig6 "${settings[@]}" --key fullscreenpreviousEnabled --type bool "$(cat "$state")"
    bash desktop/panel.sh remove
    rm -f -- "$override" "$base/$plugin" "$base/$panel" "$base/kwin-version" "$state"
    systemctl --user daemon-reload
    echo "Previous script setting restored. Sign out and back in."
    ;;
*)
    echo "Usage: $0 [install|settings|previous|rollback]" >&2
    exit 2
    ;;
esac
