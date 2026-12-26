#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Use the packaged command so removal also works offline without a checkout.
set -euo pipefail
if [[ ! -x /usr/bin/ktilelock ]]; then
    echo 'No native KTileLock package found. For an older release, use its own uninstaller.' >&2
    exit 1
fi
exec /usr/bin/ktilelock uninstall
