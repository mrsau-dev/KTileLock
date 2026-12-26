#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Build as a normal user. Stage only the two plugins and their public files.
set -euo pipefail
cd "$(dirname "$0")/.."
umask 022
version=$(<VERSION)
arch=$(dpkg --print-architecture)
triplet=$(dpkg-architecture -qDEB_HOST_MULTIARCH)
plugins="usr/lib/$triplet/qt6/plugins"
package="build/ktilelock_${version}_${arch}.deb"
runtime=$(dpkg-query -W -f='${Version}' libkwin6)
runtime="${runtime#*:}"
[[ $(<build/kwin-version) == "${runtime%%-*}" ]] || {
    echo 'Rebuild for the installed KWin before packaging.' >&2
    exit 1
}

# Keep the temporary Debian control directory outside the source tree so
# successive builds cannot include old binaries or local maintainer scripts.
stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
root="$stage/debian/ktilelock"
plugin=kwin/plugins/tilefullscreen.so
panel=plasma/kcms/systemsettings/kcm_tilefullscreen.so
install -Dm644 debian/control "$stage/debian/control"
cat > "$stage/debian/changelog" <<EOF
ktilelock ($version) unstable; urgency=medium

  * Local build for KWin $runtime.

 -- mrsau-dev <156191307+mrsau-dev@users.noreply.github.com>  $(LC_ALL=C date -R)
EOF
install -Dm644 "build/$plugin" "$root/$plugins/$plugin"
install -Dm644 "build/$panel" "$root/$plugins/$panel"
install -Dm644 desktop/ktilelock.desktop "$root/usr/share/applications/ktilelock.desktop"
desktop-file-validate "$root/usr/share/applications/ktilelock.desktop"
install -Dm644 LICENSE "$root/usr/share/doc/ktilelock/copyright"
install -Dm644 build/kwin-version "$root/usr/share/ktilelock/kwin-version"
install -Dm644 VERSION "$root/usr/share/ktilelock/VERSION"
install -Dm755 packaging/ktilelock "$root/usr/bin/ktilelock"
sed -i "s/@MULTIARCH@/$triplet/g" "$root/usr/bin/ktilelock"
mkdir "$root/DEBIAN"
(
    cd "$stage"
    dpkg-shlibdeps -Tdebian/substvars "debian/ktilelock/$plugins/$plugin" "debian/ktilelock/$plugins/$panel"
    dpkg-gencontrol -pktilelock -v"$version" -Pdebian/ktilelock -Tdebian/substvars
)
dpkg-deb --root-owner-group --build "$root" "$package"
