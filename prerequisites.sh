#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Check the active desktop before asking to install any system packages.
set -euo pipefail

# Input: a message. Output: diagnostic on stderr and unsuccessful exit.
stop() {
    echo "KTileLock: $*" >&2
    exit 1
}

# Input: command name and Ubuntu package name. Output: enqueue only absent tools.
require_tool() {
    if ! command -v "$1" >/dev/null; then
        missing["$2"]=1
    fi
}

# Input: the missing package names. Output: installs only after an explicit yes.
# stdin may be a download pipe. Read the decision from the terminal instead.
install_tools() {
    local answer
    printf 'Missing Ubuntu packages: %s\n' "$*"
    command -v sudo >/dev/null || stop "Ask an administrator to install: $*"
    if ! read -r -p 'Use sudo to install these with APT? [y/N] ' answer </dev/tty ||
        [[ $answer != [Yy] && $answer != [Yy][Ee][Ss] ]]; then
        stop "No packages installed. To install them yourself, run: sudo apt install $*"
    fi
    exec </dev/tty
    sudo apt-get update || stop 'Could not update package lists. Check your network and Ubuntu repositories.'
    sudo apt-get --no-remove install "$@" || stop 'APT did not finish installing the required tools.'
}

(( EUID != 0 )) || stop 'Run as your normal desktop user without sudo.'
[[ ${XDG_SESSION_TYPE:-} == wayland && :${XDG_CURRENT_DESKTOP:-}: == *:KDE:* ]] ||
    stop 'Choose Plasma (Wayland) at sign-in, then run this command in Konsole.'
if ! command -v apt-get >/dev/null || ! command -v dpkg-query >/dev/null; then
    stop 'This installer requires a Kubuntu desktop with APT.'
fi
systemctl --user is-active --quiet plasma-kwin_wayland.service ||
    stop 'The Plasma Wayland user service is not active. Run this in your desktop session.'
[[ -x /usr/bin/systemsettings && -x /usr/bin/kwin_wayland ]] ||
    stop 'KDE System Settings and KWin Wayland must be installed.'
declare -A missing=()
require_tool g++ build-essential
require_tool make build-essential
require_tool dpkg-shlibdeps dpkg-dev
require_tool dpkg-gencontrol dpkg-dev
require_tool dpkg-architecture dpkg-dev
require_tool qdbus6 qdbus-qt6
require_tool dbus-run-session dbus-daemon
require_tool desktop-file-validate desktop-file-utils
require_tool kstart kde-cli-tools
require_tool kbuildsycoca6 libkf6service-bin
require_tool kreadconfig6 libkf6config-bin
require_tool kwriteconfig6 libkf6config-bin
if [[ $(dpkg-query -W -f='${db:Status-Status}' libqt6waylandclient6 2>/dev/null) != installed ]]; then
    missing[libqt6waylandclient6]=1
fi
if (( ${#missing[@]} )); then
    install_tools "${!missing[@]}"
fi
