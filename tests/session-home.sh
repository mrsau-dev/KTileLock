# shellcheck shell=bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Source only from the isolated test runners. Never reuse the desktop bus.
sandbox=$(mktemp -d)
# Input is the private home above. Give D-Bus helpers time to flush their
# state on shutdown. Return failure if cleanup still fails after retries.
cleanup() {
    sleep 0.3
    for delay in 0.2 0.5 1; do
        rm -rf -- "$sandbox" 2>/dev/null && return 0
        sleep "$delay"
    done
    rm -rf -- "$sandbox"
}
trap cleanup EXIT
unset DISPLAY WAYLAND_DISPLAY SESSION_MANAGER DBUS_SESSION_BUS_ADDRESS XDG_ACTIVATION_TOKEN QT_PLUGIN_PATH
export HOME="$sandbox" XDG_RUNTIME_DIR="$sandbox/run" XDG_CONFIG_HOME="$sandbox/config"
export XDG_DATA_HOME="$sandbox/data" XDG_CACHE_HOME="$sandbox/cache" XDG_STATE_HOME="$sandbox/state"
