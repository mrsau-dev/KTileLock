#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Scope discovery to KWin and the two KDE launchers. Never set a login-wide
# variable or copy the environment from the terminal running the installer.
set -euo pipefail
umask 077

# Inputs: KTileLock root and the process's inherited colon-separated paths.
# Return the new list in QT_PLUGIN_PATH. Keep existing providers in order,
# adding our directory only if it is missing.
add_plugin_path() {
    local root=$1 inherited=$2
    if [[ :$inherited: == *":$root:"* ]]; then
        QT_PLUGIN_PATH=$inherited
    else
        QT_PLUGIN_PATH="${inherited:+$inherited:}$root"
    fi
    export QT_PLUGIN_PATH
}

# Input: private runtime filename supplied by the KWin service. Publish one
# quoted systemd assignment atomically. Reject line breaks and never evaluate
# the inherited value as a command or as extra environment assignments.
write_environment() {
    local file=$1 value=$QT_PLUGIN_PATH tmp
    if [[ $value == *$'\n'* || $value == *$'\r'* ]]; then
        echo 'KTileLock: cannot encode a multiline plugin path.' >&2
        return 1
    fi
    value=${value//\\/\\\\}
    value=${value//\"/\\\"}
    tmp=$(mktemp "$file.XXXXXXXX")
    if ! printf 'QT_PLUGIN_PATH="%s"\n' "$value" > "$tmp" || ! mv -fT -- "$tmp" "$file"; then
        rm -f -- "$tmp"
        return 1
    fi
}

add_plugin_path "$HOME/.local/lib/ktilelock" "${QT_PLUGIN_PATH:-}"
case ${1:-} in
    kwin) write_environment "${2:?Missing runtime file}" ;;
    settings) shift; exec /usr/bin/systemsettings "$@" ;;
    *) echo 'Usage: plugin-path.sh kwin FILE | settings [ARGS...]' >&2; exit 2 ;;
esac
