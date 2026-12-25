#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build against the installed compositor, never the latest candidate by accident.
set -euo pipefail
cd "$(dirname "$0")"
runtime=$(dpkg-query -W -f='${Version}' libkwin6)
runtime="${runtime#*:}"
version="${runtime%%-*}"
base="$HOME/.local/lib/tilefullscreen"

case ${1:-upgrade} in
status)
    echo "Installed KWin $version"
    if [[ -f $base/kwin-version ]]; then
        echo "Plugin built for KWin $(cat "$base/kwin-version")"
        if [[ $(cat "$base/kwin-version") != "$version" ]]; then
            echo "Rebuild required. Run ./upgrade.sh"
            exit 1
        fi
    else
        echo "No build stamp. Run ./upgrade.sh to install a tested build."
    fi
    exit 0
    ;;
upgrade) ;;
*) echo 'Usage: ./upgrade.sh [status|upgrade]' >&2; exit 2 ;;
esac

# Distro development files can be used directly. Otherwise unpack headers
# privately, using APT's signed repository metadata without administrator access.
if [[ -z ${SDK:-} && -f /usr/include/kwin/config-kwin.h && -f /usr/include/KF6/KCMUtils/KCModule ]]; then
    SDK=/usr
fi
if [[ -z ${SDK:-} ]]; then
    cache="${XDG_CACHE_HOME:-$HOME/.cache}/tilefullscreen/$runtime"
    mkdir -p "$cache"
    if [[ ! -f $cache/ready ]]; then
        (
            cd "$cache"
            apt-get download "kwin-dev=$(dpkg-query -W -f='${Version}' libkwin6)" \
                qt6-base-dev qt6-base-dev-tools qt6-declarative-dev \
                libkf6{config,configwidgets,coreaddons,globalaccel,i18n,kcmutils,widgetsaddons,windowsystem}-dev \
                lib{drm,egl,epoxy,gl,wayland,xkbcommon}-dev \
                libxcb-{composite0,damage0,icccm4,keysyms1,randr0,render0,shape0,sync,xfixes0,xinput,xkb}-dev
            for pkg in ./*.deb; do dpkg-deb -x "$pkg" .; done
            touch ready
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
make -B -j2 SDK="$SDK" all test integration
./install-user.sh install
