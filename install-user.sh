#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Run preflight and activation as the desktop user. Only APT runs as root.
set -euo pipefail
cd "$(dirname "$0")"
case ${1:-install} in
    rollback) exec ./uninstall.sh ;;
    settings) exec /usr/bin/ktilelock enable ;;
    install) ;;
    *) echo 'Usage: ./install-user.sh [install|settings|rollback]' >&2; exit 2 ;;
esac
./packaging/ktilelock check
package="$PWD/build/ktilelock_$(cat VERSION)_$(dpkg --print-architecture).deb"
if [[ ! -f $package || -L $package ]]; then
    echo 'Build the package first with ./upgrade.sh or make package.' >&2
    exit 1
fi
if [[ $(dpkg-deb -f "$package" Package) != ktilelock ||
      $(dpkg-deb -f "$package" Version) != "$(<VERSION)" ]]; then
    echo 'Unexpected package. Rebuild KTileLock.' >&2
    exit 1
fi
echo 'Ubuntu will ask for administrator authentication to install the native plugin.'
exec </dev/tty
sudo apt-get --no-remove --reinstall install "$package"
exec /usr/bin/ktilelock enable
