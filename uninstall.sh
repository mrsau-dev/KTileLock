#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use the packaged command so removal also works offline without a checkout.
set -euo pipefail

# No arguments. Hand removal to the installed version and return its exit code.
# APT needs the terminal for confirmation when Bash reads this script from curl.
uninstall_release() {
    if [[ ! -x /usr/bin/ktilelock ]]; then
        echo 'No native KTileLock package found. For an older release, use its own uninstaller.' >&2
        return 1
    fi
    if [[ ! -t 0 ]]; then
        exec </dev/tty || {
            echo 'Open Konsole and run ktilelock uninstall to confirm removal.' >&2
            return 1
        }
    fi
    exec /usr/bin/ktilelock uninstall
}

uninstall_release
