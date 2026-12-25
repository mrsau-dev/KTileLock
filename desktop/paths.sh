# shellcheck shell=bash
# SPDX-License-Identifier: GPL-2.0-or-later

# Input: a KTileLock installation root. Stop before writing or removing files
# through redirected subdirectories. Record absent directories deepest first
# for rollback. Ignore unrelated files the user keeps in the same directory.
check_root() {
    local root=$1 dir
    missingDirs=()
    for dir in "$root"{,/previous}/{kwin/plugins,kwin,plasma/kcms/systemsettings,plasma/kcms,plasma} \
        "$root"/{launchers,desktop,previous} "$root"; do
        if [[ -L $dir || ( -e $dir && ! -d $dir ) ]]; then
            echo "Cannot safely change KTileLock files. Check the directory at $dir." >&2
            exit 1
        fi
        if [[ ! -d $dir ]]; then missingDirs+=("$dir"); fi
    done
}
