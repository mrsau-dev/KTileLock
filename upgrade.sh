#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build against the installed compositor, never the latest candidate by accident.
set -euo pipefail
cd "$(dirname "$0")"
case ${1:-upgrade} in
upgrade)
    echo '[1/4] Checking your desktop and build tools...'
    bash ./prerequisites.sh
    ;;
status) ;;
*) echo 'Usage: ./upgrade.sh [status|upgrade]' >&2; exit 2 ;;
esac
runtime=$(dpkg-query -W -f='${Version}' libkwin6) || {
    echo 'KWin 6 was not found. This installer is for Kubuntu with Plasma 6.' >&2
    exit 1
}
runtime="${runtime#*:}"
version="${runtime%%-*}"
base="$HOME/.local/lib/ktilelock"

if [[ ${1:-upgrade} == status ]]; then
    echo "Installed KWin $version"
    if [[ ! -f $base/previous-script || ! -s $base/kwin/plugins/tilefullscreen.so ||
          ! -s $base/plasma/kcms/systemsettings/kcm_tilefullscreen.so ||
          ! -x $base/uninstall.sh || ! -s $base/kwin-version ]]; then
        echo 'KTileLock is missing or incomplete. Run ./upgrade.sh to install it.'
        exit 1
    fi
    built=$(<"$base/kwin-version")
    echo "KTileLock built for KWin $built"
    if [[ $built != "$version" ]]; then
        echo "Rebuild required. Run ./upgrade.sh"
        exit 1
    fi
    exit 0
fi
echo "[2/4] Preparing development files for KWin $version..."
if [[ $version != 6.6.* && -z ${SDK:-} && ! -f /usr/include/kwin/tiles/customtile.h ]]; then
    echo "KWin $version needs compatible tile headers. This release was tested on 6.6.7." >&2
    exit 1
fi

# Distro development files can be used directly. Otherwise unpack headers
# privately, using APT's signed repository metadata without administrator access.
if [[ -z ${SDK:-} && -f /usr/include/kwin/config-kwin.h && -f /usr/include/KF6/KCMUtils/KCModule ]]; then
    SDK=/usr
fi
if [[ -z ${SDK:-} ]]; then
    cache="${XDG_CACHE_HOME:-$HOME/.cache}/ktilelock/$runtime"
    mkdir -p "$cache"
    if [[ ! -f $cache/ready ]]; then
        (
            cd "$cache"
            # Avoid mixing packages from interrupted APT runs.
            downloads=$(mktemp -d "$cache/packages.XXXXXXXX")
            trap 'rm -rf -- "$downloads"' EXIT
            cd "$downloads"
            apt-get -qq download "kwin-dev=$(dpkg-query -W -f='${Version}' libkwin6)" \
                qt6-base-dev qt6-base-dev-tools qt6-declarative-dev \
                libkf6{config,configwidgets,coreaddons,globalaccel,i18n,kcmutils,widgetsaddons,windowsystem}-dev \
                lib{drm,egl,epoxy,gl,wayland,xkbcommon}-dev \
                libxcb-{composite0,damage0,icccm4,keysyms1,randr0,render0,shape0,sync,xfixes0,xinput,xkb}-dev || {
                echo "Cannot download files for KWin $version. Try sudo apt update and check that kwin-dev matches libkwin6." >&2
                exit 1
            }
            for pkg in ./*.deb; do dpkg-deb -x "$pkg" "$cache"; done
            touch "$cache/ready"
        )
    fi
    SDK="$cache/usr"
fi

if ! grep -Fqx "#define KWIN_PLUGIN_VERSION_STRING \"$version\"" "$SDK/include/kwin/config-kwin.h"; then
    echo "KWin SDK mismatch. The installed plugin was left untouched." >&2
    exit 1
fi
if [[ $version != 6.6.* && ! -f $SDK/include/kwin/tiles/customtile.h ]]; then
    echo "KWin $version needs a review of the private tile headers in vendor/kwin before rebuilding." >&2
    exit 1
fi
echo '[3/4] Building and testing in a temporary desktop. This can take a few minutes...'
# The test suite prints synthetic application IDs. Keep the complete output
# for diagnosis on failure and show only a summary on a successful setup.
log=$(mktemp)
trap 'rm -f -- "$log"' EXIT
make -s -B -j2 SDK="$SDK" all test integration > "$log" 2>&1 || {
    cat "$log" >&2
    echo 'Build or tests failed. The plugin was not installed. Check the first error above.' >&2
    exit 1
}
echo 'KTileLock passed the fullscreen and settings tests.'
echo '[4/4] Installing KTileLock for your account...'
./install-user.sh install
